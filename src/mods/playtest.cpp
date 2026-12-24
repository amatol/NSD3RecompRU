// SPDX-License-Identifier: GPL-3.0-or-later
// Autonomous closed-loop playtest bot (D3_PLAYTEST; issue #574). Off by default, no Mods menu
// entry.
//
// Milestone 1 (D3_PLAYTEST=rift or 1): from a town with a Nephalem Obelisk, walks to the obelisk,
// opens a Nephalem Rift, walks into the portal that opens, confirms the hero arrives in the rift
// world, and exits with code 0 on pass or 1 on failure. Each step logs one line prefixed with
// "playtest: " to stderr, ending with "playtest: pass" or "playtest: fail <step>: <reason>".
//
// Reads game state directly from the decomp and drives player 1 through d3_ai_pad
// (src/host/window.h), reusing the NavCellPath + WorldPointToScreenPoint pattern from
// src/mods/ai_heroes.cpp. Run with D3_WINDOW_HIDDEN=1 (D3_HEADLESS=1 skips input) and
// D3_INPUT_SCRIPT to navigate the title / Continue menus into town (see tools/playtest.py).

#include "X/Client/CGame.h"
#include "X/Client/CPlayer.h"
#include "X/Client/Camera/CameraManager.h"
#include "X/Client/Movement/CActorMovement.h"
#include "X/Client/RActors/RActors.h"
#include "X/Client/UserInterface/Controls/UIWindowControl.h"
#include "X/Client/UserInterface/UI.h"
#include "X/Client/UserInterface/UIID.h"
#include "X/Common/ActorCommonData.h"
#include "X/Common/Nav/NavCellPath.h"
#include "X/Common/Nav/NavZone.h"
#include "X/Common/Player.h"
#include "X/Common/SNO/SNOFiles.h"
#include "X/Common/World.h"
#include "X/Common/WorldPlace.h"

#include "../host/window.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

#include <chrono>
#include <string>

namespace Console { namespace Screens {
BOOL IsScreenSetOpen();
BOOL IsModalDialogVisible();
BOOL IsScreenTransitioning();
} }  // X/Client/UserInterface/Console/ConsoleScreenManager.cpp

extern UIID UIDLG_RIFT_ENTRY_MAIN;  // X/Client/UserInterface/UIGlobals.cpp
extern "C" void d3_mods_clean_exit(void);  // src/host/mod_settings.cpp

namespace {

// Actor SNOs for the Nephalem Obelisk and the Nephalem Rift portal it opens.
constexpr SNO kSnoObelisk = 364715;
constexpr SNO kSnoRiftPortal = 345935;

// Per-step time limits (ms).
constexpr int64_t kTimeoutWaitTownMs = 90000;
constexpr int64_t kTimeoutGoObeliskMs = 30000;
constexpr int64_t kTimeoutOpenRiftMs = 15000;
constexpr int64_t kTimeoutFindPortalMs = 15000;
constexpr int64_t kTimeoutGoPortalMs = 25000;
constexpr int64_t kTimeoutEnterRiftMs = 30000;
constexpr int64_t kStuckTimeoutMs = 6000;

enum State
{
    S_WAIT_TOWN,
    S_GO_OBELISK,
    S_OPEN_RIFT,
    S_FIND_PORTAL,
    S_GO_PORTAL,
    S_ENTER_RIFT,
    S_DONE,
};

const char * StepName(State eState)
{
    switch (eState)
    {
    case S_WAIT_TOWN: return "wait_town";
    case S_GO_OBELISK: return "go_obelisk";
    case S_OPEN_RIFT: return "open_rift";
    case S_FIND_PORTAL: return "find_portal";
    case S_GO_PORTAL: return "go_portal";
    case S_ENTER_RIFT: return "enter_rift";
    case S_DONE: return "done";
    }
    return "unknown";
}

int64_t NowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

std::string WorldName(SWorldID idSWorld)
{
    const SNO snoWorld = WorldCommonGetWorldSNO(idSWorld);
    const std::string sName = SNOToString(WORLD_SNO, snoWorld).str();
    if (!sName.empty())
        return sName;
    char szBuf[32];
    snprintf(szBuf, sizeof szBuf, "world_%d", (int)snoWorld);
    return szBuf;
}

void Finish(bool bPass, const char * szStep, const char * szReason)
{
    d3_ai_pad(0, 0, 0, -1);
    if (bPass)
        fprintf(stderr, "playtest: pass\n");
    else
        fprintf(stderr, "playtest: fail %s: %s\n", szStep, szReason);
    fflush(stderr);
    d3_mods_clean_exit();
    _exit(bPass ? 0 : 1);
}

// First leg of a client-side nav path toward (dx, dy) from tPlace (same pattern as ai_heroes.cpp).
bool Leg(const Player & tPlayer, WorldPlace tPlace, float & dx, float & dy)
{
    RActor * ptRActor = RActorTryToGet(tPlayer.idPlayerRActor);
    if (!ptRActor || !ptRActor->ptCActorMovement)
        return false;
    const Vector3D wpFrom = tPlace.wp;
    tPlace.wp.x += dx;
    tPlace.wp.y += dy;
    PathPoint2DList listPath;
    listPath.SetPool(NavCellPathGetPointPool());
    const PathResult eResult = ptRActor->ptCActorMovement->FindPath(tPlace, listPath, 1, 0, NULL);
    if (eResult == PATH_RESULT_NOT_NECESSARY)
        return (NavCellGetStaticFlags(tPlace) & 1) != 0;
    if (eResult != PATH_RESULT_FOUND)
        return false;
    for (POS pos = listPath.GetHeadPosition(); pos;)
    {
        const auto & tPoint = listPath.GetNext(pos);
        if (hypotf(tPoint.x - wpFrom.x, tPoint.y - wpFrom.y) < 2.f)
            continue;
        dx = tPoint.x - wpFrom.x;
        dy = tPoint.y - wpFrom.y;
        return true;
    }
    return false;
}

// Projects a world-space direction (dx, dy) to screen-space left-stick coordinates and sends it.
void PushStick(const Vector3D & p, float dx, float dy)
{
    int x = 0, y = 0;
    const float flLen = hypotf(dx, dy);
    Vector2D tFrom, tTo;
    if (flLen > .01f && WorldPointToScreenPoint(p, tFrom, -1) &&
        WorldPointToScreenPoint(Vector3D(p.x + dx * 10.f / flLen, p.y + dy * 10.f / flLen, p.z), tTo, -1))
    {
        const float sx = tTo.x - tFrom.x, sy = tFrom.y - tTo.y;
        const float flScale = 30000.f / fmaxf(1.f, hypotf(sx, sy));
        x = (int)(sx * flScale);
        y = (int)(sy * flScale);
    }
    d3_ai_pad(0, x, y, -1);
}

// Nearest gizmo with the given SNO in the same world. Portals have no collision and can carry the
// hidden flag, so bIncludeHidden must be true when searching for the rift portal.
ActorCommonData * FindGizmoBySno(SWorldID idSWorld, const Vector3D & p, SNO snoActor, bool bIncludeHidden)
{
    ActorCommonData * ptBest = NULL;
    float flBest = 1e9f;
    ACDIterator it;
    while (ActorCommonDataIterate(it))
    {
        ActorCommonData * a = it.ptElement;
        if (!a || !a->IsInWorld() || !a->IsGizmo())
            continue;
        if (!bIncludeHidden && a->IsHidden())
            continue;
        if (a->GetActorSNO() != snoActor)
            continue;
        const WorldPlace tAt = a->GetPlace();
        if (tAt.idSWorld != idSWorld)
            continue;
        const float d = hypotf(tAt.wp.x - p.x, tAt.wp.y - p.y);
        if (d < flBest)
        {
            flBest = d;
            ptBest = a;
        }
    }
    return ptBest;
}

bool IsRiftDialogActive()
{
    return UI_GetWindowFromID(UIDLG_RIFT_ENTRY_MAIN).IsActive() != FALSE;
}

struct Bot
{
    int nEnabled = -1;  // -1 uninitialized, 0 off, 1 rift smoke test
    State eState = S_WAIT_TOWN;
    int64_t nNextTick = 0;
    int64_t nStateSince = 0;
    int64_t nReadySince = 0;
    int64_t nTapUntil = 0;
    int nTapButton = -1;
    int64_t nLastAction = 0;
    int nTries = 0;
    bool bMenuLogged = false;
    bool bAccepted = false;
    SWorldID idTownWorld = SWORLDID_INVALID;
    float flBestDist = 1e9f;
    int64_t nBestDistAt = 0;

    void Enter(State eNext, int64_t nNow)
    {
        eState = eNext;
        nStateSince = nNow;
        nLastAction = nNow;
        nTries = 0;
        flBestDist = 1e9f;
        nBestDistAt = nNow;
    }

    void Tap(int nButton, int64_t nNow, int64_t nHoldMs = 160)
    {
        nTapButton = nButton;
        nTapUntil = nNow + nHoldMs;
        d3_ai_pad(0, 0, 0, nButton);
    }

    // Walks toward ptTarget; returns 1 on arrival, -1 if stuck for kStuckTimeoutMs, 0 while walking.
    int WalkTo(const Player & tPlayer, const WorldPlace & tHere, const ActorCommonData & tTarget, float flExtraRange, int64_t nNow)
    {
        const Vector3D wpTarget = tTarget.GetPlace().wp;
        float dx = wpTarget.x - tHere.wp.x;
        float dy = wpTarget.y - tHere.wp.y;
        const float flDist = hypotf(dx, dy);
        const float flStop = fmaxf(1.5f, tTarget.GetRadius()) + flExtraRange;
        if (flDist <= flStop)
            return 1;
        if (flDist < flBestDist - 0.5f)
        {
            flBestDist = flDist;
            nBestDistAt = nNow;
        }
        else if (nNow - nBestDistAt > kStuckTimeoutMs)
        {
            return -1;
        }
        float tx = dx * fminf(1.f, 32.f / flDist);
        float ty = dy * fminf(1.f, 32.f / flDist);
        if (flDist > 7.f && Leg(tPlayer, tHere, tx, ty))
        {
            dx = tx;
            dy = ty;
        }
        PushStick(tHere.wp, dx, dy);
        return 0;
    }
};

Bot g_bot;

void Init(int64_t nNow)
{
    const char * szEnv = getenv("D3_PLAYTEST");
    if (!szEnv || !*szEnv || strcmp(szEnv, "0") == 0 || strcmp(szEnv, "off") == 0)
    {
        g_bot.nEnabled = 0;
        return;
    }
    if (strcmp(szEnv, "1") != 0 && strcmp(szEnv, "rift") != 0)
    {
        fprintf(stderr, "playtest: unknown D3_PLAYTEST=%s (expected rift or 1)\n", szEnv);
        fflush(stderr);
        g_bot.nEnabled = 0;
        return;
    }
    g_bot.nEnabled = 1;
    g_bot.Enter(S_WAIT_TOWN, nNow);
    fprintf(stderr, "playtest: started (mode rift)\n");
    fflush(stderr);
}

}  // namespace

// Called once per input update (patches/X/Client/Input/InputNX64.cpp.patch).
void D3ModPlaytestUpdate()
{
    const int64_t nNow = NowMs();
    if (g_bot.nEnabled < 0)
        Init(nNow);
    if (g_bot.nEnabled == 0 || g_bot.eState == S_DONE)
        return;

    if (nNow < g_bot.nNextTick)
        return;
    g_bot.nNextTick = nNow + 50;

    // Finish any active button tap cleanly before issuing new inputs.
    if (g_bot.nTapButton >= 0)
    {
        if (nNow < g_bot.nTapUntil)
        {
            d3_ai_pad(0, 0, 0, g_bot.nTapButton);
            return;
        }
        g_bot.nTapButton = -1;
        d3_ai_pad(0, 0, 0, -1);
        return;
    }

    Player * ptPlayer = LocalPlayerGet();
    ActorCommonData * ptHero = ptPlayer ? ACDTryToGet(ptPlayer->idPlayerACD) : NULL;
    const bool bLoading = CGameLoadingScreenIsEnabled() != FALSE;
    const bool bInWorld = ptHero && ptHero->IsInWorld() && !ptHero->IsLoading() && !bLoading;
    const bool bBusy = Console::Screens::IsScreenSetOpen() || Console::Screens::IsModalDialogVisible() ||
                       Console::Screens::IsScreenTransitioning();

    switch (g_bot.eState)
    {
    case S_WAIT_TOWN:
    {
        if (nNow - g_bot.nStateSince > kTimeoutWaitTownMs)
        {
            const bool bHasObelisk = bInWorld && FindGizmoBySno(ptHero->GetPlace().idSWorld, ptHero->GetPlace().wp, kSnoObelisk, false) != NULL;
            char szReason[192];
            snprintf(szReason, sizeof szReason,
                     "timed out waiting for town with Nephalem Obelisk (in_world=%d obelisk=%d busy=%d world=%s)",
                     bInWorld ? 1 : 0, bHasObelisk ? 1 : 0, bBusy ? 1 : 0,
                     bInWorld ? WorldName(ptHero->GetPlace().idSWorld).c_str() : "none");
            Finish(false, StepName(S_WAIT_TOWN), szReason);
        }

        if (!bInWorld || bBusy)
        {
            g_bot.nReadySince = 0;
            return;
        }
        const WorldPlace tHere = ptHero->GetPlace();
        if (!FindGizmoBySno(tHere.idSWorld, tHere.wp, kSnoObelisk, false))
        {
            g_bot.nReadySince = 0;
            return;
        }
        if (!g_bot.nReadySince)
        {
            g_bot.nReadySince = nNow;
            return;
        }
        if (nNow - g_bot.nReadySince < 1500)
            return;

        g_bot.idTownWorld = tHere.idSWorld;
        fprintf(stderr, "playtest: entered world %s\n", WorldName(tHere.idSWorld).c_str());
        fflush(stderr);
        g_bot.Enter(S_GO_OBELISK, nNow);
        return;
    }

    case S_GO_OBELISK:
    {
        if (nNow - g_bot.nStateSince > kTimeoutGoObeliskMs)
            Finish(false, StepName(S_GO_OBELISK), "timed out walking to Nephalem Obelisk");
        if (!bInWorld)
            return;

        const WorldPlace tHere = ptHero->GetPlace();
        // If a rift portal is already open in town, skip straight to entering it.
        if (FindGizmoBySno(tHere.idSWorld, tHere.wp, kSnoRiftPortal, true))
        {
            fprintf(stderr, "playtest: found portal\n");
            fflush(stderr);
            g_bot.Enter(S_GO_PORTAL, nNow);
            return;
        }
        ActorCommonData * ptObelisk = FindGizmoBySno(tHere.idSWorld, tHere.wp, kSnoObelisk, false);
        if (!ptObelisk)
            Finish(false, StepName(S_GO_OBELISK), "Nephalem Obelisk disappeared");

        const int nWalk = g_bot.WalkTo(*ptPlayer, tHere, *ptObelisk, 4.0f, nNow);
        if (nWalk < 0)
            Finish(false, StepName(S_GO_OBELISK), "stuck on the way to Nephalem Obelisk");
        if (nWalk > 0)
        {
            fprintf(stderr, "playtest: reached obelisk\n");
            fflush(stderr);
            g_bot.bMenuLogged = false;
            g_bot.bAccepted = false;
            g_bot.Enter(S_OPEN_RIFT, nNow);
            g_bot.Tap(D3_PAD_A, nNow);
        }
        return;
    }

    case S_OPEN_RIFT:
    {
        if (nNow - g_bot.nStateSince > kTimeoutOpenRiftMs)
            Finish(false, StepName(S_OPEN_RIFT), "timed out opening Nephalem Rift dialog");

        if (bInWorld && FindGizmoBySno(ptHero->GetPlace().idSWorld, ptHero->GetPlace().wp, kSnoRiftPortal, true))
        {
            fprintf(stderr, "playtest: found portal\n");
            fflush(stderr);
            g_bot.Enter(S_GO_PORTAL, nNow);
            return;
        }
        if (IsRiftDialogActive())
        {
            if (!g_bot.bMenuLogged)
            {
                g_bot.bMenuLogged = true;
                g_bot.nLastAction = nNow;
                fprintf(stderr, "playtest: opened rift menu\n");
                fflush(stderr);
                return;
            }
            if (!g_bot.bAccepted && nNow - g_bot.nLastAction >= 400)
            {
                g_bot.bAccepted = true;
                fprintf(stderr, "playtest: accepted rift\n");
                fflush(stderr);
                g_bot.Enter(S_FIND_PORTAL, nNow);
                g_bot.Tap(D3_PAD_A, nNow);
            }
            return;
        }
        // Retry interacting with the obelisk if the dialog did not open yet.
        if (nNow - g_bot.nLastAction >= 2000 && g_bot.nTries < 3)
        {
            ++g_bot.nTries;
            g_bot.nLastAction = nNow;
            g_bot.Tap(D3_PAD_A, nNow);
        }
        return;
    }

    case S_FIND_PORTAL:
    {
        if (nNow - g_bot.nStateSince > kTimeoutFindPortalMs)
            Finish(false, StepName(S_FIND_PORTAL), "rift portal did not appear");

        // If the rift entry dialog stayed open, press confirm once more.
        if (IsRiftDialogActive() && nNow - g_bot.nLastAction >= 1500 && g_bot.nTries < 3)
        {
            ++g_bot.nTries;
            g_bot.nLastAction = nNow;
            g_bot.Tap(D3_PAD_A, nNow);
            return;
        }
        if (!bInWorld)
            return;
        const WorldPlace tHere = ptHero->GetPlace();
        if (FindGizmoBySno(tHere.idSWorld, tHere.wp, kSnoRiftPortal, true))
        {
            fprintf(stderr, "playtest: found portal\n");
            fflush(stderr);
            g_bot.Enter(S_GO_PORTAL, nNow);
        }
        return;
    }

    case S_GO_PORTAL:
    {
        if (nNow - g_bot.nStateSince > kTimeoutGoPortalMs)
            Finish(false, StepName(S_GO_PORTAL), "timed out walking to rift portal");
        if (!bInWorld)
            return;

        const WorldPlace tHere = ptHero->GetPlace();
        if (tHere.idSWorld != g_bot.idTownWorld)
        {
            fprintf(stderr, "playtest: entered world %s\n", WorldName(tHere.idSWorld).c_str());
            g_bot.eState = S_DONE;
            Finish(true, StepName(S_DONE), "");
            return;
        }
        ActorCommonData * ptPortal = FindGizmoBySno(tHere.idSWorld, tHere.wp, kSnoRiftPortal, true);
        if (!ptPortal)
            Finish(false, StepName(S_GO_PORTAL), "rift portal disappeared");

        const int nWalk = g_bot.WalkTo(*ptPlayer, tHere, *ptPortal, 3.5f, nNow);
        if (nWalk < 0)
            Finish(false, StepName(S_GO_PORTAL), "stuck on the way to rift portal");
        if (nWalk > 0)
        {
            fprintf(stderr, "playtest: reached portal\n");
            fflush(stderr);
            g_bot.Enter(S_ENTER_RIFT, nNow);
            g_bot.Tap(D3_PAD_A, nNow);
        }
        return;
    }

    case S_ENTER_RIFT:
    {
        if (nNow - g_bot.nStateSince > kTimeoutEnterRiftMs)
            Finish(false, StepName(S_ENTER_RIFT), "world did not change after using rift portal");
        if (!bInWorld)
            return;

        const WorldPlace tHere = ptHero->GetPlace();
        if (tHere.idSWorld != g_bot.idTownWorld)
        {
            fprintf(stderr, "playtest: entered world %s\n", WorldName(tHere.idSWorld).c_str());
            g_bot.eState = S_DONE;
            Finish(true, StepName(S_DONE), "");
            return;
        }
        // Retry pressing confirm if still standing in town at the portal.
        if (nNow - g_bot.nLastAction >= 3000 && g_bot.nTries < 3)
        {
            ++g_bot.nTries;
            g_bot.nLastAction = nNow;
            g_bot.Tap(D3_PAD_A, nNow);
        }
        return;
    }

    case S_DONE:
        return;
    }
}
