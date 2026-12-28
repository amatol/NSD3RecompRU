// SPDX-License-Identifier: GPL-3.0-or-later
// Autonomous closed-loop playtest bot (D3_PLAYTEST; issue #574). Off by default, no Mods menu
// entry.
//
// Modes:
//   D3_PLAYTEST=rift (or 1): from an Adventure Mode town, walks to the Nephalem Obelisk, opens a
//       Nephalem Rift, enters the portal, confirms the hero arrives in the rift world, and exits
//       with code 0 on pass or 1 on failure.
//   D3_PLAYTEST=rift-fight: enters the rift as above, moves and fights (reusing ai_heroes.cpp)
//       for a set time (D3_PLAYTEST_FIGHT_SECONDS, default 25), portals back to town, and passes
//       only if the hero moved, killed at least one monster, and returned to town alive.
//
// Each step logs one line prefixed with "playtest: " to stderr, ending with "playtest: pass" or
// "playtest: fail <step>: <reason>". Run with D3_WINDOW_HIDDEN=1 (D3_HEADLESS=1 skips input) and
// D3_INPUT_SCRIPT to navigate the title / Continue menus into town (see tools/playtest.py).

#include "X/Client/CGame.h"
#include "X/Client/CPlayer.h"
#include "X/Client/Camera/CameraManager.h"
#include "X/Client/Movement/CActorMovement.h"
#include "X/Client/RActors/RActors.h"
#include "X/Client/UserInterface/Controls/UIWindowControl.h"
#include "X/Client/UserInterface/UI.h"
#include "X/Client/UserInterface/UIID.h"
#include "X/Common/ActorCommon.h"
#include "X/Common/ActorCommonData.h"
#include "X/Common/ActorCommonDataSwig.h"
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
#include <unordered_set>
#include <vector>

namespace Console { namespace Screens {
BOOL IsScreenSetOpen();
BOOL IsModalDialogVisible();
BOOL IsScreenTransitioning();
} }  // X/Client/UserInterface/Console/ConsoleScreenManager.cpp

extern UIID UIDLG_RIFT_ENTRY_MAIN;  // X/Client/UserInterface/UIGlobals.cpp
extern "C" void d3_mods_clean_exit(void);  // src/host/mod_settings.cpp
bool D3ModAiHeroFightStep(Player & tPlayer, ActorCommonData & tHero, int64_t nNow);  // src/mods/ai_heroes.cpp
void D3ModAiHeroResetMind(int32 nController);  // src/mods/ai_heroes.cpp

namespace {

// Actor SNOs for the Nephalem Obelisk and the Nephalem Rift portal it opens.
constexpr SNO kSnoObelisk = 364715;
constexpr SNO kSnoRiftPortal = 345935;

// Per-step time limits (ms).
constexpr int64_t kTimeoutWaitTownMs = 90000;
constexpr int64_t kTimeoutGoObeliskMs = 45000;
constexpr int64_t kTimeoutOpenRiftMs = 15000;
constexpr int64_t kTimeoutFindPortalMs = 15000;
constexpr int64_t kTimeoutGoPortalMs = 25000;
constexpr int64_t kTimeoutEnterRiftMs = 30000;
constexpr int64_t kDefaultFightMs = 25000;
constexpr int64_t kTimeoutReturnTownMs = 60000;
constexpr int64_t kStuckTimeoutMs = 6000;

// Pass thresholds for rift-fight mode.
constexpr float kMinMoveDist = 15.0f;

// Approximate Nephalem Obelisk world coordinates for each Adventure Mode town hub.
// In Acts II-V the obelisk sits 82-132 yards from the spawn point, outside the client's ACD
// streaming radius until the hero walks closer.
struct TownHint
{
    const char * szWorld;
    float x;
    float y;
};

constexpr TownHint kTownHints[] = {
    {"X1_Tristram_Adventure_Mode_Hub", 370.f, 596.f},
    {"caOUT_RefugeeCamp", 361.f, 259.f},
    {"a3dun_hub_keep", 471.f, 390.f},
    {"a4dun_heaven_hub_keep", 466.f, 383.f},
    {"X1_Westmarch_Hub", 603.f, 752.f},
};

bool TownObeliskHint(const std::string & sWorld, float & x, float & y)
{
    for (const TownHint & t : kTownHints)
    {
        if (sWorld == t.szWorld)
        {
            x = t.x;
            y = t.y;
            return true;
        }
    }
    return false;
}

enum Mode
{
    M_OFF = 0,
    M_RIFT = 1,
    M_RIFT_FIGHT = 2,
};

enum State
{
    S_WAIT_TOWN,
    S_GO_OBELISK,
    S_OPEN_RIFT,
    S_FIND_PORTAL,
    S_GO_PORTAL,
    S_ENTER_RIFT,
    S_FIGHT,
    S_RETURN_TOWN,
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
    case S_FIGHT: return "fight";
    case S_RETURN_TOWN: return "return_town";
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

// Nearest alive, targetable hostile monster in the same world within flMaxDist.
ActorCommonData * FindNearestFoe(const ActorCommonData & tHero, const WorldPlace & tHere, float flMaxDist)
{
    ActorCommonData * ptBest = NULL;
    float flBest = flMaxDist;
    ACDIterator it;
    while (ActorCommonDataIterate(it))
    {
        ActorCommonData * a = it.ptElement;
        if (!a || a == &tHero || !a->IsInWorld() || a->IsHidden() || !a->IsMonster())
            continue;
        if (!a->IsAlive() || !a->IsTargetable() || !ACDIsHostile(tHero, *a, FALSE))
            continue;
        const WorldPlace tAt = a->GetPlace();
        if (tAt.idSWorld != tHere.idSWorld || fabsf(tAt.wp.z - tHere.wp.z) > 15.f)
            continue;
        const float d = hypotf(tAt.wp.x - tHere.wp.x, tAt.wp.y - tHere.wp.y);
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
    int nMode = -1;  // -1 uninitialized, 0 off, 1 rift, 2 rift-fight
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
    bool bHasTownHint = false;
    float flHintX = 0.f;
    float flHintY = 0.f;
    bool bSawObelisk = false;
    float flBestDist = 1e9f;
    int64_t nBestDistAt = 0;

    // rift-fight state
    int64_t nFightMs = kDefaultFightMs;
    bool bHasLastPos = false;
    Vector3D wpRiftStart = {};
    Vector3D wpLastPos = {};
    float flMoved = 0.f;
    std::unordered_set<ACDID> setSeenFoes;
    std::unordered_set<ACDID> setKilledFoes;
    float flExploreAngle = 0.f;
    int64_t nExploreSince = 0;
    Vector3D wpExploreAnchor = {};
    int64_t nExploreAnchorAt = 0;
    std::vector<Vector2D> arVisited;
    int64_t nLastVisitedAt = 0;
    int64_t nPortalCastAt = 0;
    int64_t nClearUntil = 0;
    int nClearTries = 0;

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

    // Walks toward world point (txGoal, tyGoal); returns 1 on arrival, -1 if stuck, 0 while walking.
    int WalkToPoint(const Player & tPlayer, const WorldPlace & tHere, float txGoal, float tyGoal, float flStop, int64_t nNow)
    {
        float dx = txGoal - tHere.wp.x;
        float dy = tyGoal - tHere.wp.y;
        const float flDist = hypotf(dx, dy);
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

    // Walks toward ptTarget; returns 1 on arrival, -1 if stuck for kStuckTimeoutMs, 0 while walking.
    int WalkTo(const Player & tPlayer, const WorldPlace & tHere, const ActorCommonData & tTarget, float flExtraRange, int64_t nNow)
    {
        const Vector3D wpTarget = tTarget.GetPlace().wp;
        const float flStop = fmaxf(1.5f, tTarget.GetRadius()) + flExtraRange;
        return WalkToPoint(tPlayer, tHere, wpTarget.x, wpTarget.y, flStop, nNow);
    }

    void UpdateRiftMetrics(const ActorCommonData & tHero, const WorldPlace & tHere, int64_t nNow)
    {
        if (bHasLastPos)
        {
            const float flStep = hypotf(tHere.wp.x - wpLastPos.x, tHere.wp.y - wpLastPos.y);
            if (flStep > 0.25f && flStep < 30.f)
                flMoved += flStep;
        }
        bHasLastPos = true;
        wpLastPos = tHere.wp;

        if (nNow - nLastVisitedAt >= 1000)
        {
            nLastVisitedAt = nNow;
            if (arVisited.size() < 256)
                arVisited.push_back(Vector2D{tHere.wp.x, tHere.wp.y});
        }

        ACDIterator it;
        while (ActorCommonDataIterate(it))
        {
            ActorCommonData * a = it.ptElement;
            if (!a || a == &tHero || !a->IsInWorld() || !a->IsMonster())
                continue;
            const WorldPlace tAt = a->GetPlace();
            if (tAt.idSWorld != tHere.idSWorld)
                continue;
            if (a->IsAlive())
            {
                if (!a->IsHidden() && a->IsTargetable() && ACDIsHostile(tHero, *a, FALSE))
                    setSeenFoes.insert(a->id);
            }
            else if (setSeenFoes.count(a->id) && setKilledFoes.insert(a->id).second)
            {
                if (setKilledFoes.size() == 1)
                {
                    fprintf(stderr, "playtest: first kill\n");
                    fflush(stderr);
                }
            }
        }
    }

    // Walks along walkable nav cells when no monsters are within sight yet.
    void Explore(const Player & tPlayer, const WorldPlace & tHere, int64_t nNow)
    {
        // If we made little progress over 2.5 seconds, rotate heading to escape corners/dead ends.
        if (hypotf(tHere.wp.x - wpExploreAnchor.x, tHere.wp.y - wpExploreAnchor.y) >= 8.f)
        {
            wpExploreAnchor = tHere.wp;
            nExploreAnchorAt = nNow;
        }
        else if (nNow - nExploreAnchorAt >= 2500)
        {
            if (arVisited.size() < 256)
                arVisited.push_back(Vector2D{tHere.wp.x + cosf(flExploreAngle) * 12.f, tHere.wp.y + sinf(flExploreAngle) * 12.f});
            flExploreAngle += 2.1f;
            wpExploreAnchor = tHere.wp;
            nExploreAnchorAt = nNow;
            nExploreSince = nNow;
        }

        float flBestScore = -1e9f;
        float flBestDx = 0.f, flBestDy = 0.f;
        float flBestAngle = flExploreAngle;
        constexpr int kDirs = 16;
        for (int i = 0; i < kDirs; ++i)
        {
            const float flAng = i * (6.2831853f / kDirs);
            float dx = cosf(flAng) * 32.f;
            float dy = sinf(flAng) * 32.f;
            if (!Leg(tPlayer, tHere, dx, dy))
                continue;
            const float flStepLen = hypotf(dx, dy);
            if (flStepLen < 3.f)
                continue;
            const float px = tHere.wp.x + dx;
            const float py = tHere.wp.y + dy;
            float flMinVis = 60.f;
            for (const Vector2D & v : arVisited)
                flMinVis = fminf(flMinVis, hypotf(px - v.x, py - v.y));
            const float flAlign = cosf(flAng - flExploreAngle);
            const float flScore = flMinVis + fminf(flStepLen, 24.f) + 10.f * flAlign;
            if (flScore > flBestScore)
            {
                flBestScore = flScore;
                flBestDx = dx;
                flBestDy = dy;
                flBestAngle = flAng;
            }
        }
        if (flBestScore > -1e8f)
        {
            if (nNow - nExploreSince > 1500)
            {
                flExploreAngle = flBestAngle;
                nExploreSince = nNow;
            }
            PushStick(tHere.wp, flBestDx, flBestDy);
        }
        else
        {
            flExploreAngle += 1.0f;
            PushStick(tHere.wp, cosf(flExploreAngle) * 10.f, sinf(flExploreAngle) * 10.f);
        }
    }
};

Bot g_bot;

void Init(int64_t nNow)
{
    const char * szEnv = getenv("D3_PLAYTEST");
    if (!szEnv || !*szEnv || strcmp(szEnv, "0") == 0 || strcmp(szEnv, "off") == 0)
    {
        g_bot.nMode = M_OFF;
        return;
    }
    if (strcmp(szEnv, "1") == 0 || strcmp(szEnv, "rift") == 0)
    {
        g_bot.nMode = M_RIFT;
    }
    else if (strcmp(szEnv, "rift-fight") == 0)
    {
        g_bot.nMode = M_RIFT_FIGHT;
        if (const char * szSec = getenv("D3_PLAYTEST_FIGHT_SECONDS"))
        {
            const int nSec = atoi(szSec);
            if (nSec >= 5 && nSec <= 120)
                g_bot.nFightMs = (int64_t)nSec * 1000;
        }
    }
    else
    {
        fprintf(stderr, "playtest: unknown D3_PLAYTEST=%s (expected rift, rift-fight, or 1)\n", szEnv);
        fflush(stderr);
        g_bot.nMode = M_OFF;
        return;
    }
    g_bot.Enter(S_WAIT_TOWN, nNow);
    fprintf(stderr, "playtest: started (mode %s)\n", g_bot.nMode == M_RIFT_FIGHT ? "rift-fight" : "rift");
    fflush(stderr);
}

void OnEnteredRift(const Player & tPlayer, const WorldPlace & tHere, int64_t nNow)
{
    fprintf(stderr, "playtest: entered world %s\n", WorldName(tHere.idSWorld).c_str());
    fflush(stderr);
    if (g_bot.nMode == M_RIFT)
    {
        g_bot.eState = S_DONE;
        Finish(true, StepName(S_DONE), "");
        return;
    }
    D3ModAiHeroResetMind(tPlayer.nControllerIndex);
    g_bot.bHasLastPos = true;
    g_bot.wpRiftStart = tHere.wp;
    g_bot.wpLastPos = tHere.wp;
    g_bot.flMoved = 0.f;
    g_bot.setSeenFoes.clear();
    g_bot.setKilledFoes.clear();
    g_bot.arVisited.clear();
    g_bot.arVisited.push_back(Vector2D{tHere.wp.x, tHere.wp.y});
    g_bot.nLastVisitedAt = nNow;
    g_bot.nExploreSince = nNow;
    g_bot.wpExploreAnchor = tHere.wp;
    g_bot.nExploreAnchorAt = nNow;
    g_bot.Enter(S_FIGHT, nNow);
}

}  // namespace

// Called once per input update (patches/X/Client/Input/InputNX64.cpp.patch).
void D3ModPlaytestUpdate()
{
    const int64_t nNow = NowMs();
    if (g_bot.nMode < 0)
        Init(nNow);
    if (g_bot.nMode == M_OFF || g_bot.eState == S_DONE)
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
            const bool bInTown = bInWorld && ACDIsInTown(*ptHero) != FALSE;
            const bool bHasObelisk = bInWorld && FindGizmoBySno(ptHero->GetPlace().idSWorld, ptHero->GetPlace().wp, kSnoObelisk, false) != NULL;
            char szReason[256];
            snprintf(szReason, sizeof szReason,
                     "timed out waiting for Adventure Mode town (in_world=%d town=%d obelisk=%d busy=%d world=%s)",
                     bInWorld ? 1 : 0, bInTown ? 1 : 0, bHasObelisk ? 1 : 0, bBusy ? 1 : 0,
                     bInWorld ? WorldName(ptHero->GetPlace().idSWorld).c_str() : "none");
            Finish(false, StepName(S_WAIT_TOWN), szReason);
        }

        if (!bInWorld || bBusy)
        {
            g_bot.nReadySince = 0;
            return;
        }
        const WorldPlace tHere = ptHero->GetPlace();
        const std::string sWorld = WorldName(tHere.idSWorld);
        const bool bObelisk = FindGizmoBySno(tHere.idSWorld, tHere.wp, kSnoObelisk, false) != NULL;
        const bool bPortal = FindGizmoBySno(tHere.idSWorld, tHere.wp, kSnoRiftPortal, true) != NULL;
        float flHintX = 0.f, flHintY = 0.f;
        const bool bHint = ACDIsInTown(*ptHero) && TownObeliskHint(sWorld, flHintX, flHintY);
        if (!bObelisk && !bPortal && !bHint)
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
        g_bot.bHasTownHint = bHint;
        g_bot.flHintX = flHintX;
        g_bot.flHintY = flHintY;
        g_bot.bSawObelisk = bObelisk;
        fprintf(stderr, "playtest: entered world %s\n", sWorld.c_str());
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
        if (ptObelisk)
        {
            if (!g_bot.bSawObelisk)
            {
                g_bot.bSawObelisk = true;
                g_bot.flBestDist = 1e9f;
                g_bot.nBestDistAt = nNow;
            }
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
        if (g_bot.bSawObelisk)
            Finish(false, StepName(S_GO_OBELISK), "Nephalem Obelisk disappeared");
        if (!g_bot.bHasTownHint)
            Finish(false, StepName(S_GO_OBELISK), "no Nephalem Obelisk found (use an Adventure Mode save)");

        // Walk toward the town's obelisk area until the obelisk streams into client ACDs.
        const int nWalk = g_bot.WalkToPoint(*ptPlayer, tHere, g_bot.flHintX, g_bot.flHintY, 10.0f, nNow);
        if (nWalk < 0)
            Finish(false, StepName(S_GO_OBELISK), "stuck walking toward Nephalem Obelisk area");
        if (nWalk > 0)
        {
            char szReason[192];
            snprintf(szReason, sizeof szReason, "no Nephalem Obelisk in %s (use an Adventure Mode save)",
                     WorldName(tHere.idSWorld).c_str());
            Finish(false, StepName(S_GO_OBELISK), szReason);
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
            OnEnteredRift(*ptPlayer, tHere, nNow);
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
            OnEnteredRift(*ptPlayer, tHere, nNow);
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

    case S_FIGHT:
    {
        const int64_t nHardTimeout = g_bot.nFightMs + 35000;
        if (nNow - g_bot.nStateSince > nHardTimeout)
        {
            char szReason[192];
            snprintf(szReason, sizeof szReason, "timed out fighting in rift (moved=%.1f kills=%zu)",
                     g_bot.flMoved, g_bot.setKilledFoes.size());
            Finish(false, StepName(S_FIGHT), szReason);
        }
        if (!bInWorld)
            return;
        if (!ptHero->IsAlive())
            Finish(false, StepName(S_FIGHT), "hero died");

        const WorldPlace tHere = ptHero->GetPlace();
        if (tHere.idSWorld == g_bot.idTownWorld)
            Finish(false, StepName(S_FIGHT), "returned to town unexpectedly during fight");

        g_bot.UpdateRiftMetrics(*ptHero, tHere, nNow);

        if (nNow - g_bot.nStateSince >= g_bot.nFightMs &&
            g_bot.flMoved >= kMinMoveDist && !g_bot.setKilledFoes.empty())
        {
            fprintf(stderr, "playtest: finished fighting (moved=%.1f kills=%zu)\n",
                    g_bot.flMoved, g_bot.setKilledFoes.size());
            fflush(stderr);
            d3_ai_pad(0, 0, 0, -1);
            g_bot.nPortalCastAt = 0;
            g_bot.nClearUntil = 0;
            g_bot.nClearTries = 0;
            g_bot.Enter(S_RETURN_TOWN, nNow);
            return;
        }

        // Reuse ai_heroes.cpp for combat when an enemy is within engagement range.
        if (D3ModAiHeroFightStep(*ptPlayer, *ptHero, nNow))
            return;

        // Otherwise walk toward the nearest visible monster, or explore walkable nav cells.
        if (ActorCommonData * ptFar = FindNearestFoe(*ptHero, tHere, 160.f))
        {
            const Vector3D wp = ptFar->GetPlace().wp;
            float dx = wp.x - tHere.wp.x;
            float dy = wp.y - tHere.wp.y;
            const float flDist = hypotf(dx, dy);
            if (flDist > 7.f)
            {
                float tx = dx * fminf(1.f, 32.f / flDist);
                float ty = dy * fminf(1.f, 32.f / flDist);
                if (Leg(*ptPlayer, tHere, tx, ty))
                {
                    dx = tx;
                    dy = ty;
                }
            }
            PushStick(tHere.wp, dx, dy);
        }
        else
        {
            g_bot.Explore(*ptPlayer, tHere, nNow);
        }
        return;
    }

    case S_RETURN_TOWN:
    {
        if (nNow - g_bot.nStateSince > kTimeoutReturnTownMs)
            Finish(false, StepName(S_RETURN_TOWN), "timed out returning to town");
        if (!bInWorld)
            return;
        if (!ptHero->IsAlive())
            Finish(false, StepName(S_RETURN_TOWN), "hero died");

        const WorldPlace tHere = ptHero->GetPlace();
        if (tHere.idSWorld == g_bot.idTownWorld)
        {
            if (g_bot.flMoved < kMinMoveDist)
                Finish(false, StepName(S_RETURN_TOWN), "hero did not move in rift");
            if (g_bot.setKilledFoes.empty())
                Finish(false, StepName(S_RETURN_TOWN), "no monster killed in rift");
            fprintf(stderr, "playtest: returned to town %s (moved=%.1f kills=%zu)\n",
                    WorldName(tHere.idSWorld).c_str(), g_bot.flMoved, g_bot.setKilledFoes.size());
            g_bot.eState = S_DONE;
            Finish(true, StepName(S_DONE), "");
            return;
        }

        // If enemies are close enough to interrupt the 4-second Town Portal channel, disengage
        // away from them (toward the cleared rift entrance) before channeling.
        ActorCommonData * ptThreat = FindNearestFoe(*ptHero, tHere, 30.f);
        const bool bChanneling = g_bot.nPortalCastAt != 0 && (nNow - g_bot.nPortalCastAt < 6500);
        if (!bChanneling)
        {
            if (ptThreat && g_bot.nClearTries < 120)
            {
                ++g_bot.nClearTries;
                // Blend away from the nearest threat and back toward the rift entrance.
                const Vector3D wpFoe = ptThreat->GetPlace().wp;
                float ax = tHere.wp.x - wpFoe.x;
                float ay = tHere.wp.y - wpFoe.y;
                const float flALen = fmaxf(0.1f, hypotf(ax, ay));
                float rx = g_bot.wpRiftStart.x - tHere.wp.x;
                float ry = g_bot.wpRiftStart.y - tHere.wp.y;
                const float flRLen = fmaxf(0.1f, hypotf(rx, ry));
                float dx = (ax / flALen) * 20.f + (rx / flRLen) * 14.f;
                float dy = (ay / flALen) * 20.f + (ry / flRLen) * 14.f;
                if (!Leg(*ptPlayer, tHere, dx, dy))
                {
                    dx = (ax / flALen) * 22.f;
                    dy = (ay / flALen) * 22.f;
                    Leg(*ptPlayer, tHere, dx, dy);
                }
                PushStick(tHere.wp, dx, dy);
                return;
            }
            ++g_bot.nTries;
            g_bot.nPortalCastAt = nNow;
            fprintf(stderr, "playtest: casting town portal\n");
            fflush(stderr);
            g_bot.Tap(D3_PAD_RIGHT, nNow);
            return;
        }

        // If an enemy reaches melee range mid-channel, disengage and retry.
        if (FindNearestFoe(*ptHero, tHere, 14.f) && g_bot.nClearTries < 120)
        {
            g_bot.nPortalCastAt = 0;
            return;
        }

        // Stand still while Town Portal channels.
        d3_ai_pad(0, 0, 0, -1);
        return;
    }

    case S_DONE:
        return;
    }
}
