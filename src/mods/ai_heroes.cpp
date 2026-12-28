// AI heroes (setting ai_heroes, 0-3; issue #552). Experimental, off by default (Mods: Experimental).
//
// Up to three more heroes of any class play beside the person's, each played by the port. An AI
// hero is a real local co-op player: it has a controller of its own that nobody holds
// (d3_ai_players), a profile of its own (key "ai:<n>", src/nn/account/account.cpp) and a hero
// saved there, so its level, gear, sets, skills, gems and paragon all work as any hero's do. The
// port only presses its controller (d3_ai_pad), so the game's rules for walking, aiming, cooldowns
// and resources still apply. AI hero 1 is player 4, 2 is player 3 and 3 is player 2, which leaves
// the first slots to people; a controller attached to a slot always wins.
//
// The setting ai_hero_control (0 the person's hero, 1-3 an AI hero) moves the person's controller to
// that hero, to change its gear and skills in the game's own menus or just to play it. The port
// plays the person's hero meanwhile. It goes back to 0 when the game starts. While a screen or
// dialog belongs to an AI hero (choosing its hero when it joins) the controller is that hero's too.
//
// What an AI hero does, most urgent first: drinks a potion when hurt, comes back when too far away
// (one screen holds everybody), leaves dangerous ground, backs off when nearly dead, fights
// what is near the leader, follows. Nobody can help a fallen hero up in local co-op: it gets up
// itself, beside somebody who still stands (the death menu's "Ally"). kRules says how to use the
// skills that need care; RuleOf works the others out from what the game says about them.
//
// An AI hero's HUD is small, like a follower's (D3ModAiHeroSmallHud, in the patched
// UIConsoleHUD.cpp), unless ai_hero_full_hud is on. With ai_hero_share on, it is given what the
// person's hero has of Kanai's Cube, the Altar of Rites and the story (Share below).
//
// The camera and the "too far apart" rules of local co-op see the played hero as the active one
// and the AI heroes as players who put their controller down (D3ModAiHeroActivity, in the
// patched LocalPlayerClamping.cpp), so the camera follows the person.
//
// Nothing here runs with a player from another machine in the game, and nothing at all with the
// setting off.
#include "X/Client/CGame.h"
#include "X/Client/CPlayer.h"
#include "X/Client/Camera/CameraManager.h"
#include "X/Client/Console/GamerProfile.h"
#include "X/Client/Console/Online.h"
#include "X/Client/Input/Input.h"
#include "X/Client/Movement/CActorMovement.h"
#include "X/Client/RActors/RActors.h"
#include "X/Client/UserInterface/UI.h"
#include "X/Common/ActorCommon.h"
#include "X/Common/ActorCommonData.h"
#include "X/Common/ActorCommonDataSwig.h"
#include "X/Common/Attributes/FastAttribute.h"
#include "X/Common/Definitions/HeroDefinition.h"
#include "X/Common/Definitions/PowerDefinition.h"
#include "X/Common/Definitions/SkillKitDefinition.h"
#include "X/Common/Game.h"
#include "X/Common/GameCommonData.h"
#include "X/Common/GameTemplate.h"
#include "X/Common/Gizmo.h"
#include "X/Common/Nav/NavCellPath.h"
#include "X/Common/Nav/NavZone.h"
#include "X/Common/Networking/GameMessage.h"
#include "X/Common/Player.h"
#include "X/Common/Powers/PowersCommon.h"
#include "X/Common/Quests/Quests.h"
#include "X/Common/SNO/SNOFiles.h"
#include "X/Common/WorldPlace.h"

#include "../host/window.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <atomic>
#include <chrono>
#include <string>
#include <unordered_map>
#include <vector>

namespace Console { namespace UIOnlineActions {
BOOL CanLocalPlayerJoin();
BOOL IsLocalJoinInProgress();
void LocalPlayerJoin(int32 nControllerIndex, BOOL bForceChooseHero);
void SetGameParamsForHero(const D3::Account::SavedDefinition & tAccount, const D3::Hero::SavedDefinition & tHero, Online::GameParams & tParams);
} }  // X/Client/UserInterface/Console/OnlineActions.cpp
namespace Console { namespace Screens {
BOOL IsScreenSetOpen();
BOOL IsModalDialogVisible();
BOOL IsScreenTransitioning();
} }  // X/Client/UserInterface/Console/ConsoleScreenManager.cpp
namespace Console { namespace GamerProfile { void SignOut(int32 nUserIdx); } }  // X/Client/Console/GamerProfileNX64.cpp
namespace Controller { int32 GetButtonFromSlot(int32 nSlot, const Player * ptPlayer); int32 GetPotionButton(const Player * ptPlayer); }
namespace UIMultiplayerDeathMenu { namespace Console {
BOOL IsActiveForController(const int32 nControllerIndex);
BOOL CanReviveAtCorpse(const int32 nControllerIndex);
void OnButton4(const int32 nControllerIndex);
} }  // X/Client/UserInterface/Console/UIConsoleMultiplayerDeathMenu.cpp
namespace UIJoinRift {
BOOL IsActive();
void OnButton1(const UIID & id, const int32 nControllerIndex);
}  // X/Client/UserInterface/Console/UIConsoleJoinRift.cpp
BOOL PlayersAreLocalToEachOther(const Player & tPlayer0, const Player & tPlayer1);  // X/Common/Player.cpp
BOOL ACDWarpToACD(ActorCommonData & tACDToWarp, const ActorCommonData & tACDTarget, const PlayerWarpReason eReason, float flMinWarpRadius);  // X/Common/World.cpp
int32 PlayerGetNumAvailableSkillSlots(const ActorCommonData & tACDPlayer);  // X/Common/Player.cpp
PlayerSavedQuest * PlayerGetSavedQuest(Player & tPlayer, SNO snoQuest);  // X/Common/Player.cpp
PlayerSavedQuest * PlayerAddSavedQuest(Player & tPlayer, SNO snoQuest);  // X/Common/Player.cpp
void PlayerSendHeroStateExtractedLegendariesToClient(const Player & tPlayer);  // X/Server/SPlayer.cpp
void ACDInventoryEquipmentOrSkillChanged(ActorCommonData & tACD);  // X/Common/ActorInventory.cpp
uint32 CGameGetPredictedServerTime();
void MessageSendToServer(GameMessageType eType, void * pMessage, uint32 dwMessageSize, const Player * ptPlayer);
uint64_t D3ModNpadMaskForButton(int32 eButton);  // src/mods/npad_mask_for_button.inc

namespace {

const int kSlots = 4;

int64_t NowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// What the port knows about each controller's hero from one look to the next.
struct Mind
{
    ACDID idTarget = ACDID_INVALID;
    int64_t nCast[6] = {};        // when each skill slot was pressed last
    int64_t nPotion = 0;
    int64_t nHeldUntil = 0;       // a press lasts a few frames
    int nHeld = -1;
    int64_t nDress = 0;
    int64_t nFell = 0;
};

struct Slot
{
    bool bMine = false;           // the port put this player in the party
    bool bRefused = false;        // the join was backed out of; not asked again this game
    int64_t nAsked = 0;           // when it was last asked to join or leave
};

Mind g_minds[kSlots];
Slot g_slots[kSlots];             // by controller, 1-3 used
int g_nDrive;                     // the controller the person plays, 0-3
unsigned g_nPlayed;               // the controllers the port plays, a bit each
unsigned g_nPresent;              // the AI heroes in the game, a bit each

// For the server's thread: which heroes are AI heroes, by controller, and which of them the port
// plays, so that they gather their own loot.
std::atomic<uint64_t> g_arHeroIds[kSlots];
std::atomic<unsigned> g_nGather;
std::atomic<int> g_nLeadNow;  // the controller of the hero the person plays; -1 without AI heroes

int ControllerOf(int nHero)       // AI hero 1-3
{
    return kSlots - nHero;
}

// The players whose controller the port plays, a bit each.
unsigned Pads()
{
    unsigned nPads = 0;
    for (int c = 1; c < kSlots; ++c)
        nPads |= (unsigned)g_slots[c].bMine << c;
    return nPads;
}

// How a skill is used.
enum Use
{
    USE_MAIN,    // the attack that fills in, and builds the resource
    USE_SPEND,   // an attack that needs resource
    USE_SPIN,    // held down while walking through the enemies
    USE_PACK,    // worth its cooldown on three or more enemies, or an elite
    USE_BUFF,    // whenever there is a fight
    USE_ALWAYS,  // kept up between fights too
    USE_GUARD,   // when hurt, crowded, or facing an elite
    USE_ESCAPE,  // gets away from danger
};

struct Rule
{
    const char * szPower;
    Use eUse;
    int nEvery;       // milliseconds between uses
    float flReserve;  // the resource to have before using it
    float flRange;
};

const Rule kRules[] = {
    {"Barbarian_Whirlwind", USE_SPIN, 0, 10, 30},
    {"Barbarian_Rend", USE_SPEND, 2500, 20, 12},
    {"Barbarian_GroundStomp", USE_PACK, 4000, 0, 14},
    {"Barbarian_FuriousCharge", USE_PACK, 4000, 0, 30},
    {"Barbarian_WrathOfTheBerserker", USE_BUFF, 2000, 0, 40},
    {"Barbarian_BattleRage", USE_ALWAYS, 60000, 20, 99},
    {"Barbarian_IgnorePain", USE_GUARD, 4000, 0, 40},
    {"X1_Barbarian_WarCry_v2", USE_ALWAYS, 20000, 0, 99},
    {"X1_Crusader_FistOfTheHeavens", USE_SPEND, 400, 30, 40},
    {"X1_Crusader_SteedCharge", USE_BUFF, 2000, 0, 40},
    {"X1_Crusader_IronSkin", USE_GUARD, 3000, 0, 40},
    {"X1_Crusader_AkaratsChampion", USE_BUFF, 2000, 0, 40},
    {"X1_Crusader_LawsOfHope", USE_BUFF, 5000, 0, 40},
    {"X1_Crusader_Condemn", USE_PACK, 1000, 40, 12},
    {"X1_Crusader_Provoke", USE_PACK, 4000, 0, 14},
    {"DemonHunter_Multishot", USE_SPEND, 300, 25, 45},
    {"X1_DemonHunter_EvasiveFire", USE_MAIN, 0, 0, 40},
    {"DemonHunter_Preparation", USE_BUFF, 20000, 0, 45},
    {"X1_DemonHunter_Vengeance", USE_BUFF, 2000, 0, 45},
    {"DemonHunter_Vault", USE_ESCAPE, 1500, 0, 99},
    {"X1_DemonHunter_Companion", USE_PACK, 5000, 0, 45},
    {"X1_Monk_MysticAlly_v2", USE_PACK, 3000, 0, 30},
    {"Monk_CycloneStrike", USE_PACK, 2500, 50, 20},
    {"Monk_WayOfTheHundredFists", USE_MAIN, 0, 0, 9},
    {"X1_Monk_DashingStrike", USE_ESCAPE, 2500, 0, 99},
    {"X1_Monk_Epiphany", USE_BUFF, 2000, 0, 30},
    {"Monk_Serenity", USE_GUARD, 3000, 0, 20},
    {"P6_Necro_SkeleBomb", USE_PACK, 2000, 0, 45},
    {"P6_Necro_CommandSkeletons", USE_BUFF, 3000, 50, 45},
    {"P6_Necro_Revive", USE_BUFF, 1500, 0, 45},
    {"P6_Necro_SiphonBlood", USE_MAIN, 0, 0, 38},
    {"P6_Necro_Decrepify", USE_PACK, 6000, 10, 45},
    {"P6_Necro_BloodRush", USE_ESCAPE, 2000, 0, 99},
    {"P6_Necro_BoneArmor", USE_GUARD, 4000, 0, 14},
    {"P6_Necro_LandOfTheDead", USE_PACK, 2000, 0, 45},
    {"Witchdoctor_PoisonDart", USE_MAIN, 0, 0, 38},
    {"Witchdoctor_FetishArmy", USE_BUFF, 2000, 0, 45},
    {"Witchdoctor_Piranhas", USE_PACK, 2000, 60, 38},
    {"Witchdoctor_SpiritWalk", USE_GUARD, 3000, 0, 40},
    {"Witchdoctor_SoulHarvest", USE_PACK, 5000, 12, 16},
    {"Witchdoctor_Horrify", USE_ALWAYS, 8000, 20, 99},
    {"Witchdoctor_SummonZombieDog", USE_BUFF, 5000, 0, 45},
    {"Witchdoctor_Gargantuan", USE_BUFF, 5000, 0, 45},
    {"Wizard_Hydra", USE_PACK, 5000, 15, 38},
    {"Wizard_Blizzard", USE_PACK, 5000, 40, 38},
    {"Wizard_SpectralBlade", USE_MAIN, 0, 0, 13},
    {"Wizard_StormArmor", USE_ALWAYS, 100000, 25, 99},
    {"x1_Wizard_blackHole", USE_PACK, 3000, 20, 38},
    {"Wizard_Teleport", USE_ESCAPE, 2000, 15, 99},
};

// The first list of each class's skills in the Skills menu.
bool IsPrimaryCategory(SkillCategory eCategory)
{
    return eCategory == SKILLCAT_BARB_1 || eCategory == SKILLCAT_WIZ_1 || eCategory == SKILLCAT_WITCHDOC_1 || eCategory == SKILLCAT_DHUNTER_1 ||
           eCategory == SKILLCAT_MONK_1 || eCategory == SKILLCAT_CRUSADER_1 || eCategory == SKILLCAT_NECROMANCER_1;
}

// A skill the table doesn't name is judged by what the game says about it.
Rule RuleOf(SNO snoPower, const ActorCommonData & tHero)
{
    static std::unordered_map<int, const Rule *> s_mapKnown;
    auto it = s_mapKnown.find((int)snoPower);
    if (it == s_mapKnown.end())
    {
        const Rule * ptRule = NULL;
        for (const Rule & tRule : kRules)
        {
            if (SNOFileLookupGUID(POWER_SNO, tRule.szPower) == snoPower)
                ptRule = &tRule;
        }
        it = s_mapKnown.emplace((int)snoPower, ptRule).first;
    }
    if (it->second)
        return *it->second;
    // The attack that fills in is one from the class's Primary list. PowerIsPrimary only says "an
    // attack", which Impale, Strafe and most others are too.
    const bool bCooldown = PowerGetCastingCooldown(AutoPowerDefinitionR(snoPower), tHero) > 0;
    const ActiveSkillEntry * ptEntry = SkillKitGetMatchingActiveSkillEntry(tHero.GetSkillKit(), snoPower);
    if (ptEntry && IsPrimaryCategory(ptEntry->eCategoryNew))
        return Rule{"", USE_MAIN, 0, 0, 34};
    if (PowerIsOffensive(snoPower) || PowerIsPrimary(snoPower, tHero.id))
    {
        if (bCooldown)
            return Rule{"", USE_PACK, 3000, 0, 30};
        // A channelled one is held.
        return Rule{"", USE_SPEND, PowerIsChannelled(tHero, AutoPowerDefinitionR(snoPower)) ? 0 : 400, 0, 34};
    }
    return bCooldown ? Rule{"", USE_BUFF, 3000, 0, 40} : Rule{"", USE_ALWAYS, 30000, 0, 99};
}

// Ground and things in the air that hurt: how far to stay from the middle of it, 0 if harmless.
float HazardRadius(SNO snoActor)
{
    static const struct { const char * szPart; float flRadius; } kKinds[] = {
        {"desecrator_damage", 9}, {"plagued_endcloud", 13}, {"iceclusters", 17}, {"molten_deathstart", 14},
        {"molten_deathexpl", 14}, {"molten_trail", 5}, {"petsweep", 14}, {"thunderstorm_impact", 17},
        {"teleportmine", 6}, {"frozenpulse", 15}, {"orbiter_projectile", 5}, {"orbiter_focalpoint", 5},
        {"corpsebomber_projectile", 6}, {"corpsebomber_slime", 6}, {"firenova", 8}, {"firering", 10},
        {"lr_boss_morluspellcaster", 9}, {"firestorm", 9},
    };
    static std::unordered_map<int, float> s_mapKnown;
    auto it = s_mapKnown.find((int)snoActor);
    if (it != s_mapKnown.end())
        return it->second;
    std::string sName = SNOToString(ACTOR_SNO, snoActor).str();
    for (char & c : sName)
        c = (char)tolower((unsigned char)c);
    float flRadius = 0;
    for (const auto & tKind : kKinds)
    {
        if (sName.find(tKind.szPart) != std::string::npos)
            flRadius = fmaxf(flRadius, tKind.flRadius);
    }
    return s_mapKnown[(int)snoActor] = flRadius;
}

struct Hazard { float x, y, flRadius; };

// How deep a spot is in dangerous ground.
float Danger(const std::vector<Hazard> & arHazards, float x, float y)
{
    float flSum = 0;
    for (const Hazard & t : arHazards)
        flSum += fmaxf(0, t.flRadius + 2 - hypotf(t.x - x, t.y - y));
    return flSum;
}

bool IsRanged(PlayerClass eClass)
{
    return eClass == PLAYER_CLASS_DEMONHUNTER || eClass == PLAYER_CLASS_WIZARD || eClass == PLAYER_CLASS_WITCHDOCTOR ||
           eClass == PLAYER_CLASS_NECROMANCER;
}

float Resource(const ActorCommonData & tHero, PlayerClass eClass)
{
    static const int kKind[] = {RESOURCE_TYPE_HATRED, RESOURCE_TYPE_FURY, RESOURCE_TYPE_ARCANUM, RESOURCE_TYPE_MANA,
                                RESOURCE_TYPE_SPIRIT, RESOURCE_TYPE_FAITH, RESOURCE_TYPE_ESSENCE};
    return eClass >= 0 && eClass < 7 ? tHero.AttributesGetFloat(MakeAttribKey(ATTRIBUTE_RESOURCE_CUR, kKind[eClass])) : 0;
}

float Health(const ActorCommonData & tACD)
{
    const float flMost = tACD.AttributesGetFloat(FastAttribKey(ATTRIBUTE_HITPOINTS_MAX_TOTAL));
    return flMost > 0 ? tACD.AttributesGetFloat(FastAttribKey(ATTRIBUTE_HITPOINTS_CUR)) / flMost : 1;
}

// The controller button (D3_PAD_*) the game reads as <eButton>, or -1.
int PadOf(int32 eButton)
{
    const uint64_t qwMask = D3ModNpadMaskForButton(eButton);
    return qwMask ? __builtin_ctzll(qwMask) : -1;
}

// Turns a short way to go into the first leg of a path round what is in between. False when it
// can't be walked.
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
        if (hypotf(tPoint.x - wpFrom.x, tPoint.y - wpFrom.y) < 2)
            continue;
        dx = tPoint.x - wpFrom.x;
        dy = tPoint.y - wpFrom.y;
        return true;
    }
    return false;
}

// The latest skill of the kind of <snoLike> that a hero of <nLevel> has and doesn't use, or SNO_NONE.
SNO LearnedLike(const Player & tPlayer, SNO snoKit, SNO snoLike, int nLevel)
{
    const ActiveSkillEntry * ptLike = SkillKitGetMatchingActiveSkillEntry(snoKit, snoLike);
    if (!ptLike)
        return SNO_NONE;
    ScopedSkillKitDefinitionLockR pdefKit(snoKit);
    const int nCount = pdefKit->serActiveSkillEntries.dwSize / sizeof(ActiveSkillEntry);
    const ActiveSkillEntry * ptBest = NULL;
    for (int i = 0; i < nCount; ++i)
    {
        const ActiveSkillEntry & t = pdefKit->arActiveSkillEntries[i];
        if (t.eCategoryNew != ptLike->eCategoryNew || t.nMasteryReq > nLevel || (ptBest && t.nMasteryReq <= ptBest->nMasteryReq))
            continue;
        bool bUsed = false;
        for (int nSlot = 0; nSlot < 6; ++nSlot)
            bUsed = bUsed || tPlayer.tHeroStateData.tSavedData.tActiveSkills[nSlot].snoSkill == t.snoPower;
        if (!bUsed)
            ptBest = &t;
    }
    return ptBest ? ptBest->snoPower : SNO_NONE;
}

// Puts a starter skill in an empty slot, one at a time, with the request the Skills menu sends.
// A hero too young for that one gets the latest of its kind. Never over a skill the person chose.
void FillSkills(Player & tPlayer, const ActorCommonData & tHero)
{
    static const char * const kStart[7][6] = {
        {"X1_DemonHunter_EvasiveFire", "DemonHunter_Multishot", "DemonHunter_Vault", "X1_DemonHunter_Companion", "DemonHunter_Preparation", "X1_DemonHunter_Vengeance"},
        {"Barbarian_Rend", "Barbarian_Whirlwind", "Barbarian_GroundStomp", "Barbarian_IgnorePain", "Barbarian_BattleRage", "Barbarian_WrathOfTheBerserker"},
        {"Wizard_SpectralBlade", "Wizard_Hydra", "Wizard_StormArmor", "Wizard_Blizzard", "x1_Wizard_blackHole", "Wizard_Teleport"},
        {"Witchdoctor_PoisonDart", "Witchdoctor_Piranhas", "Witchdoctor_SoulHarvest", "Witchdoctor_SpiritWalk", "Witchdoctor_Horrify", "Witchdoctor_FetishArmy"},
        {"Monk_WayOfTheHundredFists", "Monk_CycloneStrike", "X1_Monk_MysticAlly_v2", "X1_Monk_DashingStrike", "Monk_Serenity", "X1_Monk_Epiphany"},
        {"X1_Crusader_Provoke", "X1_Crusader_FistOfTheHeavens", "X1_Crusader_SteedCharge", "X1_Crusader_IronSkin", "X1_Crusader_LawsOfHope", "X1_Crusader_AkaratsChampion"},
        {"P6_Necro_SiphonBlood", "P6_Necro_SkeleBomb", "P6_Necro_CommandSkeletons", "P6_Necro_Revive", "P6_Necro_BoneArmor", "P6_Necro_BloodRush"},
    };
    const int nClass = tPlayer.ePlayerClassPortrait;
    if (nClass < 0 || nClass >= 7)
        return;
    const int nLevel = tHero.AttributesGetInt(FastAttribKey(ATTRIBUTE_LEVEL));
    for (int i = 0; i < PlayerGetNumAvailableSkillSlots(tHero) && i < 6; ++i)
    {
        if (tPlayer.tHeroStateData.tSavedData.tActiveSkills[i].snoSkill != SNO_NONE)
            continue;
        SNO snoPower = SNOFileLookupGUID(POWER_SNO, kStart[nClass][i]);
        const ActiveSkillEntry * ptEntry = snoPower == SNO_NONE ? NULL : SkillKitGetMatchingActiveSkillEntry(tHero.GetSkillKit(), snoPower);
        if (ptEntry && ptEntry->nMasteryReq > nLevel)
            snoPower = LearnedLike(tPlayer, tHero.GetSkillKit(), snoPower, nLevel);
        if (!ptEntry || snoPower == SNO_NONE)
            continue;
        AssignSkillMessage tMessage;
        memset(&tMessage, 0, sizeof tMessage);
        tMessage.snoPower = snoPower;
        tMessage.nRuneType = -1;
        tMessage.nSlot = i;
        fprintf(stderr, "ai heroes: player %d learns %s\n", tPlayer.nControllerIndex + 1, SNOToString(POWER_SNO, snoPower).str());
        MessageSendToServer(CMSG_TRY_ASSIGN_SKILL_TO_SLOT, &tMessage, sizeof tMessage, &tPlayer);
        return;
    }
}

// Whether the game lets the skill start now, as far as the hero itself goes. It looks for corpses
// only round a target: the enemy, or the hero when there is none.
bool CanStart(const ActorCommonData & tHero, SNO snoPower, const ActorCommonData * ptFoe)
{
    Target tAt;
    tAt.InitializeFromPlace((ptFoe ? *ptFoe : tHero).GetPlace());
    const uint32 kBlocked = 1u << PS_NEED_COOLDOWN_BIT | 1u << PS_NEED_HEALTH_BIT | 1u << PS_NEED_CHARGES_BIT | 1u << PS_NEED_RESOURCE_BIT |
                            1u << PS_NOT_IN_TOWN | 1u << PS_WRONG_WEAPON | 1u << PS_POWER_DISABLED | 1u << PS_NEED_CORPSES;
    return !(PowerACDCanStartPowerFailureReasons(tHero, AutoPowerDefinitionR(snoPower), &tAt, FALSE, FALSE) & kBlocked);
}

// One look at the world, 20 times a second, and what the hero's controller does about it.
// Returns true when an enemy was targeted in engagement range.
bool Think(Player & tPlayer, ActorCommonData & tHero, ActorCommonData & tLeader, Mind & tMind, int64_t nNow, float flFollow)
{
    const WorldPlace tHere = tHero.GetPlace(), tLead = tLeader.GetPlace();
    const Vector3D p = tHere.wp;
    const PlayerClass eClass = tPlayer.ePlayerClassPortrait;
    const bool bRanged = IsRanged(eClass);
    const int nSkills = PlayerGetNumAvailableSkillSlots(tHero) < 6 ? PlayerGetNumAvailableSkillSlots(tHero) : 6;
    const auto & arSkills = tPlayer.tHeroStateData.tSavedData.tActiveSkills;
    Rule arRules[6];
    float flReach = bRanged ? 32 : 7;  // how close to stand to the enemy
    for (int i = 0; i < nSkills; ++i)
    {
        if (arSkills[i].snoSkill == SNO_NONE)
            continue;
        arRules[i] = RuleOf(arSkills[i].snoSkill, tHero);
        if (bRanged && arRules[i].eUse == USE_MAIN)
            flReach = fminf(flReach, arRules[i].flRange - 1);
    }
    const bool bTown = ACDIsInTown(tHero);
    const float flHealth = Health(tHero);
    const float flFar = hypotf(tLead.wp.x - p.x, tLead.wp.y - p.y);

    // The most useful enemy: near this hero and the leader, elites and the weakened first.
    ActorCommonData * ptFoe = NULL;
    float flBest = 1e9f, flAwayX = 0, flAwayY = 0;
    int nClose = 0;
    std::vector<Hazard> arHazards;
    std::vector<Vector3D> arCrowd;
    ACDIterator it;
    while (ActorCommonDataIterate(it))
    {
        ActorCommonData * a = it.ptElement;
        if (!a || a == &tHero || !a->IsInWorld() || a->IsHidden())
            continue;
        const WorldPlace tAt = a->GetPlace();
        if (tAt.idSWorld != tHere.idSWorld || fabsf(tAt.wp.z - p.z) > 9)
            continue;
        const float d = hypotf(tAt.wp.x - p.x, tAt.wp.y - p.y);
        if (PlayerGetByACD(a->id))
            continue;
        if (!a->IsMonster())
        {
            const float flRadius = d < 60 && !a->IsItem() ? HazardRadius(a->GetActorSNO()) : 0;
            if (flRadius > 0)
                arHazards.push_back({tAt.wp.x, tAt.wp.y, flRadius});
            continue;
        }
        if (!a->IsAlive() || !a->IsTargetable() || !ACDIsHostile(tHero, *a, FALSE))
            continue;
        if (d < 12)
        {
            ++nClose;
            flAwayX += (p.x - tAt.wp.x) / fmaxf(1, d);
            flAwayY += (p.y - tAt.wp.y) / fmaxf(1, d);
        }
        const float flParty = hypotf(tAt.wp.x - tLead.wp.x, tAt.wp.y - tLead.wp.y);
        if (flParty > 42)
            continue;
        arCrowd.push_back(tAt.wp);
        const float flScore = d + .4f * flParty + 12 * Health(*a) - (a->IsElite() ? 18 : 0) - (a->id == tMind.idTarget ? 8 : 0);
        if (flScore < flBest)
        {
            flBest = flScore;
            ptFoe = a;
        }
    }
    tMind.idTarget = ptFoe ? ptFoe->id : ACDID_INVALID;
    int nPack = 0;
    float flFoe = 1e9f;
    if (ptFoe)
    {
        const Vector3D wpFoe = ptFoe->GetPlace().wp;
        flFoe = hypotf(wpFoe.x - p.x, wpFoe.y - p.y);
        for (const Vector3D & wp : arCrowd)
            nPack += hypotf(wp.x - wpFoe.x, wp.y - wpFoe.y) < 18;
    }
    const bool bElite = ptFoe && ptFoe->IsElite();

    // The skill to press now: the most urgent one that is ready, worth it and in range.
    auto choose = [&](bool bEscape) {
        static const int kUrgent[] = {1, 3, 2, 4, 5, 7, 6, 8};  // by Use
        int nPick = -1, nTop = 0;
        for (int i = 0; i < nSkills; ++i)
        {
            const Rule & r = arRules[i];
            if (arSkills[i].snoSkill == SNO_NONE || (r.eUse == USE_ESCAPE) != bEscape || kUrgent[r.eUse] <= nTop)
                continue;
            if (tMind.nCast[i] && nNow - tMind.nCast[i] < r.nEvery)
                continue;
            if (r.flReserve > 0 && Resource(tHero, eClass) < r.flReserve)
                continue;
            if (r.eUse != USE_ALWAYS && r.eUse != USE_ESCAPE && flFoe > r.flRange)
                continue;
            if (r.eUse == USE_PACK && nPack < 3 && !bElite)
                continue;
            if (r.eUse == USE_GUARD && flHealth > .6f && nClose < 3 && !(bElite && flFoe < 20))
                continue;
            if (!CanStart(tHero, arSkills[i].snoSkill, ptFoe))
                continue;
            nPick = i;
            nTop = kUrgent[r.eUse];
        }
        return nPick;
    };
    int nButton = -1, nPressed = -1;  // the button, and the skill slot it is for
    auto press = [&](int nSlot) {
        const int nPad = nSlot < 0 ? -1 : PadOf(Controller::GetButtonFromSlot(nSlot, &tPlayer));
        if (nPad < 0)
            return false;
        nButton = nPad;
        nPressed = nSlot;
        return true;
    };
    float dx = 0, dy = 0;  // where to push the stick, in the world
    auto toward = [&](const WorldPlace & tAt, float flStop) {
        dx = tAt.wp.x - p.x;
        dy = tAt.wp.y - p.y;
        const float flLen = hypotf(dx, dy);
        if (flLen <= flStop)
            return false;
        float tx = dx * fminf(1, 32 / flLen), ty = dy * fminf(1, 32 / flLen);
        if (flLen > 7 && Leg(tPlayer, tHere, tx, ty))
        {
            dx = tx;
            dy = ty;
        }
        return true;
    };
    const float flDanger = Danger(arHazards, p.x, p.y);
    // The sturdy ones stay in and fight until it costs them something.
    const bool bSturdy = !bRanged && flHealth > .7f;

    if (flFar > 36)
    {
        toward(tLead, 3);
        if (flFar > 45 && !bTown)
            press(choose(true));
    }
    else if (flDanger > 0 && !bSturdy)
    {
        // The nearest spot out of it that can be walked to, and not away from the leader.
        float flLeast = 1e9f, bx = 0, by = 0;
        for (int i = 0; i < 16; ++i)
        {
            for (float r : {7.f, 13.f, 20.f})
            {
                const float ax = cosf(i * .3927f) * r, ay = sinf(i * .3927f) * r;
                float flFoes = 0;
                for (const Vector3D & wp : arCrowd)
                    flFoes += hypotf(wp.x - p.x - ax, wp.y - p.y - ay) < 9;
                const float flCost = 10 * Danger(arHazards, p.x + ax, p.y + ay) + 2 * Danger(arHazards, p.x + ax / 2, p.y + ay / 2) + r +
                                     3 * flFoes + .3f * hypotf(tLead.wp.x - p.x - ax, tLead.wp.y - p.y - ay);
                float tx = ax, ty = ay;
                if (flCost < flLeast && Leg(tPlayer, tHere, tx, ty))
                {
                    flLeast = flCost;
                    bx = tx;
                    by = ty;
                }
            }
        }
        dx = bx;
        dy = by;
        if (flDanger > 6 || flHealth < .5f)
            press(choose(true));
    }
    else if (flHealth < .3f && nClose > 1 && nNow % 3000 < 1800)
    {
        const float flLen = fmaxf(.1f, hypotf(flAwayX, flAwayY));
        dx = flAwayX * 14 / flLen;
        dy = flAwayY * 14 / flLen;
        Leg(tPlayer, tHere, dx, dy);
        if (!press(choose(true)))
            press(choose(false));
    }
    else if (ptFoe)
    {
        const int nPick = choose(false);
        const bool bWalking = toward(ptFoe->GetPlace(), flReach);
        const float flLen = fmaxf(.1f, hypotf(dx, dy));
        press(nPick);
        if (nPick >= 0 && arRules[nPick].eUse == USE_SPIN)
        {
            // Through the enemy and out the other side, weaving, with the button held.
            const float flSide = nNow % 1800 < 900 ? 5.f : -5.f;
            const float tx = dx + dx / flLen * 8 - dy / flLen * flSide, ty = dy + dy / flLen * 8 + dx / flLen * flSide;
            dx = tx;
            dy = ty;
        }
        else if (bWalking)
        {
            // Never into dangerous ground after it.
            if (!bSturdy && nButton < 0 && Danger(arHazards, p.x + dx / flLen * 6, p.y + dy / flLen * 6) > 0)
                dx = dy = 0;
        }
        else if (bRanged && flReach > 20 && nClose > 1 && nNow % 1600 < 500)
        {
            // Crowded: step back between casts.
            dx = -dx;
            dy = -dy;
            nButton = -1;
        }
    }
    else if (flFar > flFollow)
    {
        toward(tLead, 3);
    }

    if (nButton < 0 && !ptFoe && !bTown)
    {
        const int nPick = choose(false);
        if (nPick >= 0 && arRules[nPick].eUse == USE_ALWAYS)
            press(nPick);
    }
    if (nNow < tMind.nHeldUntil)
        nButton = tMind.nHeld;
    else if (nButton >= 0)
    {
        tMind.nHeld = nButton;
        tMind.nHeldUntil = nNow + 130;
        // Only now is it used: one that was ready while another was still held gets its turn next.
        if (nPressed >= 0)
            tMind.nCast[nPressed] = nNow;
    }
    if (flHealth < .5f && !bTown && nNow - tMind.nPotion > 1500)
    {
        const int nPad = PadOf(Controller::GetPotionButton(&tPlayer));
        if (nPad >= 0)
        {
            nButton = nPad;
            if (nNow - tMind.nPotion > 1700)
                tMind.nPotion = nNow;
        }
    }

    // The stick is pushed the way that spot is on the screen.
    int x = 0, y = 0;
    const float flLen = hypotf(dx, dy);
    Vector2D tFrom, tTo;
    if (flLen > .01f && WorldPointToScreenPoint(p, tFrom, -1) &&
        WorldPointToScreenPoint(Vector3D(p.x + dx * 10 / flLen, p.y + dy * 10 / flLen, p.z), tTo, -1))
    {
        const float sx = tTo.x - tFrom.x, sy = tFrom.y - tTo.y, flScale = 30000.f / fmaxf(1.f, hypotf(sx, sy));
        x = (int)(sx * flScale);
        y = (int)(sy * flScale);
    }
    d3_ai_pad(tPlayer.nControllerIndex, x, y, nButton);
    return ptFoe != NULL;
}

// A fallen AI hero gets up after ten seconds, as "Ally" in the death menu does, when the game
// allows that and somebody still stands. With everybody down the person decides.
void Fallen(int nController, Mind & tMind, int64_t nNow, bool bStanding)
{
    if (!tMind.nFell)
    {
        tMind.nFell = nNow;
        fprintf(stderr, "ai heroes: player %d died\n", nController + 1);
    }
    if (!bStanding || nNow - tMind.nFell < 10000 || !UIMultiplayerDeathMenu::Console::IsActiveForController(nController) ||
        !UIMultiplayerDeathMenu::Console::CanReviveAtCorpse(nController))
        return;
    UIMultiplayerDeathMenu::Console::OnButton4(nController);
    tMind.nFell = nNow;
}

bool AllLocal()
{
    for (Player * pt = PlayerGetFirstInGame(); pt; pt = PlayerGetNextInGame(pt))
    {
        if (!PlayerIsLocal(pt))
            return false;
    }
    return true;
}

bool InParty(int nController)
{
    return Console::Online::PartyIsInParty() && Console::Online::PartyIsInParty(nController);
}

// Brings the AI heroes that are wanted in and sends the others away, one at a time.
void JoinAndLeave(int nWanted, int64_t nNow)
{
    static int64_t s_nInGameSince;
    static int s_nLastWanted;
    Player * ptFirst = LocalPlayerGet();
    ActorCommonData * ptLeader = ptFirst ? ACDTryToGet(ptFirst->idPlayerACD) : NULL;
    const bool bLoading = CGameLoadingScreenIsEnabled();
    const bool bInGame = ptLeader && ptLeader->IsInWorld() && !bLoading;
    const bool bJoining = Console::UIOnlineActions::IsLocalJoinInProgress();
    const bool bBusy = bJoining || Console::Screens::IsScreenSetOpen() || Console::Screens::IsModalDialogVisible() ||
                       Console::Screens::IsScreenTransitioning();
    if (!ptFirst || nWanted != s_nLastWanted)
    {
        for (Slot & t : g_slots)
            t.bRefused = false;
    }
    s_nLastWanted = nWanted;
    if (!bInGame)
        s_nInGameSince = 0;
    else if (!s_nInGameSince)
        s_nInGameSince = nNow;

    // One at a time: a join that starts before the last player's setup is done leaves that player
    // without the "setup done" mark, and the game never saves a hero that lacks it.
    bool bSettling = false;
    for (int c = 1; c < kSlots; ++c)
    {
        const Player * pt = PlayerGetByControllerIndex(c);
        bSettling = bSettling || (g_slots[c].bMine && nNow - g_slots[c].nAsked < 30000 && (pt || InParty(c)) && !(pt && pt->bDidFirstTimeSetup));
    }

    for (int nHero = 1; nHero < kSlots; ++nHero)
    {
        const int c = ControllerOf(nHero);
        Slot & t = g_slots[c];
        const bool bIn = PlayerGetByControllerIndex(c) != NULL || InParty(c);
        const bool bWant = nHero <= nWanted;
        if (t.bMine && !bIn && !bBusy && !bLoading && nNow - t.nAsked > 3000)
        {
            // It left, or the person backed out of choosing its hero.
            t.bMine = false;
            t.bRefused = bWant;
        }
        if (bBusy || bLoading)
            continue;
        if (bWant && !bIn && !t.bMine && !t.bRefused && !bSettling && !d3_input_has_controller(c) && bInGame && nNow - s_nInGameSince > 3000 &&
            AllLocal() && !GameTypeIsPvP() && !GameIsWeeklyChallenge() && Console::UIOnlineActions::CanLocalPlayerJoin())
        {
            fprintf(stderr, "ai heroes: AI hero %d joins as player %d\n", nHero, c + 1);
            t.bMine = true;
            t.nAsked = nNow;
            // Before the join, as it signs the player in at once and picks the profile by this key.
            d3_ai_players(Pads(), g_nDrive);
            Console::UIOnlineActions::LocalPlayerJoin(c, d3_mod_on("ai_hero_choose"));
            return;
        }
        if (!bWant && bIn && t.bMine && nNow - t.nAsked > 15000)
        {
            fprintf(stderr, "ai heroes: AI hero %d leaves\n", nHero);
            t.nAsked = nNow;
            if (Player * ptPlayer = PlayerGetByControllerIndex(c))
            {
                CPlayerLocalPlayerLeave(ptPlayer);
            }
            else if (!ptFirst)
            {
                Console::Online::PartyRemovePlayer(c);
                Console::GamerProfile::SignOut(c);
            }
            return;
        }
    }
}

// The Greater Rift prompt asks every player: the ones nobody holds a controller for say yes.
void AcceptRift(unsigned nPresent, int64_t nNow)
{
    static int64_t s_nNext;
    if (!UIJoinRift::IsActive() || nNow < s_nNext)
        return;
    s_nNext = nNow + 1000;
    for (int c = 0; c < kSlots; ++c)
    {
        if (c != g_nDrive && (c == 0 || (nPresent >> c & 1)) && !(c > 0 && d3_input_has_controller(c)))
            UIJoinRift::OnButton1(GetUIIDNone(), c);
    }
}

// Whose controller the person's is now.
int Drive(unsigned nPads)
{
    int c = 0;
    if (Console::Screens::IsScreenSetOpen() || Console::Screens::IsModalDialogVisible())
        c = UI_GetPrimaryUIController();
    else
    {
        const int nHero = d3_mod_int("ai_hero_control", 0);
        if (nHero > 0 && nHero < kSlots && PlayerGetByControllerIndex(ControllerOf(nHero)))
            c = ControllerOf(nHero);
    }
    return c > 0 && c < kSlots && (nPads >> c & 1) && !d3_input_has_controller(c) ? c : 0;
}

}  // namespace

// Once per input update (X/Client/Input/InputNX64.cpp's patch), on the thread that runs the UI.
void D3ModAiHeroesUpdate()
{
    static bool s_bStarted;
    if (!s_bStarted)
    {
        s_bStarted = true;
        if (d3_mod_int("ai_hero_control", 0) != 0)
            d3_mod_set("ai_hero_control", "0");
    }
    int nWanted = d3_mod_int("ai_heroes", 0);
    nWanted = nWanted < 0 ? 0 : nWanted > kSlots - 1 ? kSlots - 1 : nWanted;
    bool bAny = nWanted > 0;
    for (const Slot & t : g_slots)
        bAny = bAny || t.bMine;
    static bool s_bWasAny;
    if (!bAny && !s_bWasAny)
        return;
    s_bWasAny = bAny;

    const int64_t nNow = NowMs();
    static int64_t s_nNext;
    const bool bLook = nNow >= s_nNext;
    if (bLook)
    {
        s_nNext = nNow + 50;
        JoinAndLeave(nWanted, nNow);
    }
    const unsigned nPads = Pads();
    unsigned nPresent = 0;
    for (int c = 1; c < kSlots; ++c)
    {
        nPresent |= (unsigned)(g_slots[c].bMine && PlayerGetByControllerIndex(c)) << c;
    }
    g_nDrive = Drive(nPads);
    d3_ai_players(nPads, g_nDrive);
    g_nPresent = nPresent;
    const bool bAllLocal = nPresent && AllLocal();
    unsigned nGather = 0;
    for (int c = 1; c < kSlots; ++c)
    {
        const bool bAi = bAllLocal && (nPresent >> c & 1) && !d3_input_has_controller(c);
        const Player * pt = bAi ? PlayerGetByControllerIndex(c) : NULL;
        g_arHeroIds[c] = pt ? pt->uHeroId : 0;
        nGather |= (unsigned)(pt && c != g_nDrive) << c;
    }
    g_nGather = CGameLoadingScreenIsEnabled() ? 0 : nGather;
    g_nLeadNow = bAllLocal && !CGameLoadingScreenIsEnabled() ? g_nDrive : -1;

    // While anything holds the game up, or somebody from another machine plays, the pads stay idle.
    // The person's own hero is played only while they play an AI hero.
    unsigned nPlayed = nPresent;
    for (int c = 1; c < kSlots; ++c)
    {
        if (d3_input_has_controller(c))
            nPlayed &= ~(1u << c);
    }
    if (g_nDrive)
        nPlayed = (nPlayed & ~(1u << g_nDrive)) | 1u;
    const bool bScreen = Console::Screens::IsScreenSetOpen() || Console::Screens::IsModalDialogVisible();
    Player * ptLeads = PlayerGetByControllerIndex(g_nDrive);
    ActorCommonData * ptLeader = ptLeads ? ACDTryToGet(ptLeads->idPlayerACD) : NULL;
    if (!nPresent || !ptLeader || CGameLoadingScreenIsEnabled() || !AllLocal())
    {
        g_nPlayed = 0;
        return;
    }
    g_nPlayed = nPlayed;
    AcceptRift(nPresent, nNow);
    if (!bLook || bScreen || !ptLeader->IsInWorld() || CGameInScriptedSequence())
        return;
    int nStanding = 0;
    for (Player * pt = PlayerGetFirstInGame(); pt; pt = PlayerGetNextInGame(pt))
    {
        const ActorCommonData * ptHero = ACDTryToGet(pt->idPlayerACD);
        nStanding += ptHero && ptHero->IsAlive();
    }
    int nPlace = 0;
    for (int c = 0; c < kSlots; ++c)
    {
        Player * ptPlayer = nPlayed >> c & 1 ? PlayerGetByControllerIndex(c) : NULL;
        ActorCommonData * ptHero = ptPlayer ? ACDTryToGet(ptPlayer->idPlayerACD) : NULL;
        if (!ptHero)
            continue;
        Mind & tMind = g_minds[c];
        if (!ptHero->IsAlive())
        {
            Fallen(c, tMind, nNow, nStanding > 0);
            continue;
        }
        tMind.nFell = 0;
        if (!ptHero->IsInWorld() || ptHero->GetPlace().idSWorld != ptLeader->GetPlace().idSWorld)
            continue;
        if (c > 0 && nNow > tMind.nDress)
        {
            tMind.nDress = nNow + 1500;
            FillSkills(*ptPlayer, *ptHero);
        }
        Think(*ptPlayer, *ptHero, *ptLeader, tMind, nNow, 9.f + 3.f * nPlace++);
    }
}

// AI hero 1-3 for its hero's id, 0 for anybody else's. Any thread.
int D3ModAiHeroOfId(uint64_t uHeroId)
{
    for (int c = 1; uHeroId && c < kSlots; ++c)
    {
        if (g_arHeroIds[c] == uHeroId)
            return kSlots - c;
    }
    return 0;
}

int D3ModAiHeroOf(const Player * ptPlayer)
{
    return ptPlayer ? D3ModAiHeroOfId(ptPlayer->uHeroId) : 0;
}

// Whether AI hero <nHero> gathers what drops for it (src/mods/salvage.cpp): not while the person
// plays it. Any thread.
bool D3ModAiHeroGathers(int nHero)
{
    return nHero > 0 && nHero < kSlots && (g_nGather >> ControllerOf(nHero) & 1);
}

// Whether this player's HUD is an AI hero's small one (X/Client/UserInterface/Console/
// UIConsoleHUD.cpp's patch): not while the person plays that hero.
bool D3ModAiHeroSmallHud(const Player * ptPlayer)
{
    const int nHero = D3ModAiHeroOf(ptPlayer);
    return nHero > 0 && d3_mod_int("ai_hero_control", 0) != nHero && !d3_mod_on("ai_hero_full_hud");
}

namespace {

// How far the story quests went, merged: a quest the person's hero is further in, or finished,
// is that far for the AI hero too. Returns how many changed.
int ShareQuestHistory(const Player & tFrom, Player & tTo)
{
    const int32 kFinished = -3;
    int nNew = 0;
    for (const PlayerQuestHistoryEntry & tHas : tFrom.tHeroStateData.tQuestHistory)
    {
        if (tHas.snoQuest == SNO_NONE)
            continue;
        for (PlayerQuestHistoryEntry & t : tTo.tHeroStateData.tQuestHistory)
        {
            if (t.snoQuest != SNO_NONE && t.snoQuest != tHas.snoQuest)
                continue;
            if (t.snoQuest == SNO_NONE ||
                (t.nStepUID != tHas.nStepUID && t.nStepUID != kFinished &&
                 (tHas.nStepUID == kFinished || QuestStepIsReachableByStep(tHas.snoQuest, t.nStepUID, tHas.nStepUID))))
            {
                t = tHas;
                ++nNew;
            }
            break;
        }
    }
    if (nNew)
        tTo.uConsoleSyncFlags |= 1 << PCSF_QUEST_HISTORY;
    return nNew;
}

// The quests begun and not finished, for the AI hero to go on with. Those it has finished stay so.
int ShareSavedQuests(const Player & tFrom, Player & tTo)
{
    int nNew = 0;
    for (const PlayerSavedQuest & tHas : tFrom.tHeroStateData.tSavedQuest)
    {
        if (tHas.snoQuest == SNO_NONE)
            continue;
        bool bFinished = false;
        for (const PlayerQuestHistoryEntry & t : tTo.tHeroStateData.tQuestHistory)
            bFinished = bFinished || (t.snoQuest == tHas.snoQuest && t.nStepUID == -3);
        PlayerSavedQuest * pt = PlayerGetSavedQuest(tTo, tHas.snoQuest);
        if (bFinished || (pt && (pt->nCurrentStepUID == tHas.nCurrentStepUID ||
                                 !QuestStepIsReachableByStep(tHas.snoQuest, pt->nCurrentStepUID, tHas.nCurrentStepUID))))
            continue;
        if (!pt)
            pt = PlayerAddSavedQuest(tTo, tHas.snoQuest);
        if (!pt)
            break;
        *pt = tHas;
        ++nNew;
    }
    if (nNew)
        tTo.uConsoleSyncFlags |= 1 << PCSF_SAVED_QUESTS;
    return nNew;
}

// The legendary powers extracted in Kanai's Cube.
int ShareCube(const Player & tFrom, Player & tTo)
{
    const ExtractedLegendariesData & tHas = tFrom.tCrafterSavedData.tExtractedLegendariesData;
    ExtractedLegendariesData & t = tTo.tCrafterSavedData.tExtractedLegendariesData;
    const int32 nMost = sizeof(t.gbidExtractedLegendaries) / sizeof(t.gbidExtractedLegendaries[0]);
    int nNew = 0;
    for (int32 i = 0; i < tHas.nExtractedLegendariesCount && t.nExtractedLegendariesCount < nMost; ++i)
    {
        const GBID gbid = tHas.gbidExtractedLegendaries[i];
        bool bHas = false;
        for (int32 j = 0; !bHas && j < t.nExtractedLegendariesCount; ++j)
            bHas = t.gbidExtractedLegendaries[j] == gbid;
        // Contains also knows other items with the same power, but looks each of them up.
        if (bHas || t.Contains(gbid))
            continue;
        t.gbidExtractedLegendaries[t.nExtractedLegendariesCount++] = gbid;
        ++nNew;
    }
    if (nNew)
        PlayerSendHeroStateExtractedLegendariesToClient(tTo);
    return nNew;
}

// The seals broken at the Altar of Rites, and their powers.
int ShareAltar(const ActorCommonData & tFrom, ActorCommonData & tTo)
{
    const uint32 dwHad = tTo.AttributesGetInt(ATTRIBUTE_DARK_ALCHEMY_UNLOCKED_NODES);
    const uint32 dwNew = tFrom.AttributesGetInt(ATTRIBUTE_DARK_ALCHEMY_UNLOCKED_NODES) & ~dwHad;
    if (!dwNew)
        return 0;
    tTo.AttributesSetInt(ATTRIBUTE_DARK_ALCHEMY_UNLOCKED_NODES, dwHad | dwNew);
    tTo.ApplyAllPassives(FALSE);
    // One seal lifts the level requirement of worn gear.
    ACDInventoryEquipmentOrSkillChanged(tTo);
    int nNew = 0;
    for (uint32 dw = dwNew; dw; dw &= dw - 1)
        ++nNew;
    return nNew;
}

// Setting ai_hero_share, once a second: each AI hero gets what the person's own hero (player 1) has
// and it lacks. It only ever adds, only to AI heroes, and is saved with them. What a quest gave as a
// reward isn't shared, so an AI hero still gets its own.
void Share()
{
    struct Seen { uint64_t uFrom, uTo; uint32 dwJoined; int32 nPowers; };
    static Seen s_seen[kSlots];
    static uint32 s_dwLast;
    const uint32 dwNow = GameGetServerTime();
    if (dwNow < s_dwLast)  // another game
        memset(s_seen, 0, sizeof s_seen);
    else if (dwNow - s_dwLast < 60)
        return;
    s_dwLast = dwNow;
    if (!d3_mod_on("ai_hero_share"))
    {
        memset(s_seen, 0, sizeof s_seen);
        return;
    }
    Player * ptFrom = NULL;
    for (Player * pt = PlayerGetFirstInGame(); pt; pt = PlayerGetNextInGame(pt))
    {
        if (pt->nControllerIndex == 0)
            ptFrom = pt;
    }
    const ActorCommonData * ptHas = ptFrom ? ACDTryToGet(ptFrom->idPlayerACD) : NULL;
    if (!ptHas || !ptHas->IsInWorld() || ptHas->IsLoading())
        return;
    for (Player * pt = PlayerGetFirstInGame(); pt; pt = PlayerGetNextInGame(pt))
    {
        ActorCommonData * ptHero = D3ModAiHeroOf(pt) && PlayersAreLocalToEachOther(*pt, *ptFrom) ? ACDTryToGet(pt->idPlayerACD) : NULL;
        const int c = pt->nControllerIndex;
        if (!ptHero || c <= 0 || c >= kSlots || !ptHero->IsInWorld() || ptHero->IsLoading())
            continue;
        Seen & tSeen = s_seen[c];
        const bool bFirst = tSeen.uFrom != ptFrom->uHeroId || tSeen.uTo != pt->uHeroId || tSeen.dwJoined != pt->dwJoinTime;
        const int32 nPowers = ptFrom->tCrafterSavedData.tExtractedLegendariesData.nExtractedLegendariesCount;
        const int nCube = bFirst || tSeen.nPowers != nPowers ? ShareCube(*ptFrom, *pt) : 0;
        const int nSeals = ShareAltar(*ptHas, *ptHero);
        // Quests under way are the same for everybody once in the game, so only as it joins.
        const int nBegun = bFirst ? ShareSavedQuests(*ptFrom, *pt) : 0;
        const int nQuests = ShareQuestHistory(*ptFrom, *pt);
        HeroStateData & tTo = pt->tHeroStateData;
        const HeroStateData & tHas = ptFrom->tHeroStateData;
        if (tTo.eHighestUnlockedAct < tHas.eHighestUnlockedAct)
            tTo.eHighestUnlockedAct = tHas.eHighestUnlockedAct;
        const uint32 dwWays = tHas.tSavedData.m_ActivatedWaypoints & ~tTo.tSavedData.m_ActivatedWaypoints;
        if (dwWays)
        {
            tTo.tSavedData.m_ActivatedWaypoints |= dwWays;
            ptHero->MarkHeroStateWaypointsChanged();
        }
        tSeen = Seen{ptFrom->uHeroId, pt->uHeroId, pt->dwJoinTime, nPowers};
        if (nCube || nSeals || nQuests || nBegun || dwWays)
            fprintf(stderr, "ai heroes: AI hero %d gets %d cube powers, %d altar seals, %d story quests, %d begun quests%s\n",
                    kSlots - c, nCube, nSeals, nQuests, nBegun, dwWays ? ", waypoints" : "");
    }
}

}  // namespace

// Each server update (D3ModCheatsUpdate): a hero the port plays that is in another world than the
// person's for two seconds is brought there. A Town Portal takes every local hero along by starting
// the same recall on each, and skips one that already has; a skill used at that moment stops the
// hero's own recall, and it stayed behind. So is one that has been too far away for three seconds,
// such as behind a wall or a gap the person's hero jumped over.
void D3ModAiHeroesServerUpdate()
{
    static uint32 s_dwApart[kSlots];
    const int nLead = g_nLeadNow;
    if (nLead < 0)
        return;
    Share();
    Player * ptLead = NULL;
    for (Player * pt = PlayerGetFirstInGame(); pt; pt = PlayerGetNextInGame(pt))
    {
        if (pt->nControllerIndex == nLead && pt->uHeroId && (nLead == 0 || g_arHeroIds[nLead] == pt->uHeroId))
            ptLead = pt;
    }
    ActorCommonData * ptTo = ptLead ? ACDTryToGet(ptLead->idPlayerACD) : NULL;
    if (!ptTo || !ptTo->IsInWorld() || ptTo->IsLoading())
        return;
    const uint32 dwNow = GameGetServerTime();
    for (Player * pt = PlayerGetFirstInGame(); pt; pt = PlayerGetNextInGame(pt))
    {
        const int c = pt->nControllerIndex;
        if (pt == ptLead || c < 0 || c >= kSlots || !PlayersAreLocalToEachOther(*pt, *ptLead) || (c != 0 && !(g_nGather >> c & 1)))
            continue;
        ActorCommonData * ptHero = ACDTryToGet(pt->idPlayerACD);
        bool bSameWorld = false, bFar = false;
        if (ptHero)
        {
            const WorldPlace tIs = ptHero->GetPlace(), tLead = ptTo->GetPlace();
            bSameWorld = tIs.idSWorld == tLead.idSWorld;
            bFar = bSameWorld && hypotf(tIs.wp.x - tLead.wp.x, tIs.wp.y - tLead.wp.y) > 50;
        }
        if (!ptHero || !ptHero->IsAlive() || ptHero->IsLoading() || (bSameWorld && !bFar))
        {
            s_dwApart[c] = 0;
        }
        else if (!s_dwApart[c] || dwNow < s_dwApart[c])
        {
            s_dwApart[c] = dwNow;
        }
        else if (dwNow - s_dwApart[c] >= (bFar ? 180u : 120u))
        {
            s_dwApart[c] = 0;
            const BOOL bDone = ACDWarpToACD(*ptHero, *ptTo, WARP_COMPANION, 5.0f);
            fprintf(stderr, "ai heroes: player %d was %s: %s\n", c + 1, bFar ? "too far away" : "in another world", bDone ? "brought along" : "can't be brought along");
        }
    }
}

// Whether the port plays this controller now.
bool D3ModAiHeroPlayed(int32 nController)
{
    return nController >= 0 && nController < kSlots && (g_nPlayed >> nController & 1);
}

// What local co-op's camera takes a living player for (X/Client/Console/LocalPlayerClamping.cpp's
// patch): 0 what the game says, 1 active, 2 inactive.
int D3ModAiHeroActivity(int32 nController)
{
    if (!g_nPlayed)
        return 0;
    return D3ModAiHeroPlayed(nController) ? 2 : 1;
}

// Whether the hero an AI hero's profile played last can't be in this game, so that another has to be
// chosen (X/Client/UserInterface/Console/OnlineActions.cpp's patch, as it joins). The hero list goes
// by the same: seasonal or not, hardcore, solo, dead.
bool D3ModAiHeroMustChoose(int32 nController)
{
    if (nController <= 0 || nController >= kSlots || !g_slots[nController].bMine || GameIsStartUp() ||
        !Console::GamerProfile::IsHeroLoaded(nController))
        return false;
    const D3::Hero::SavedDefinition & tHero = Console::GamerProfile::GetHero(nController);
    Console::Online::GameParams tGame, tNeeds;
    Console::Online::PartyGetGameParams(tGame);
    Console::UIOnlineActions::SetGameParamsForHero(Console::GamerProfile::GetAccount(nController), tHero, tNeeds);
    const bool bMust = (tHero.digest().player_flags() & (1 << PLAYERFLAG_DECEASED)) != 0 || !tNeeds.m_bIsHardcore != !tGame.m_bIsHardcore ||
                       !tNeeds.m_bIsSeasonal != !tGame.m_bIsSeasonal || !tNeeds.unk_14 != !tGame.unk_14;
    if (bMust)
        fprintf(stderr, "ai heroes: player %d's last hero can't join this game, choose another\n", nController + 1);
    return bMust;
}

// The A button is also "use" (X/Client/CPlayerInput.cpp's patch): an AI hero attacking beside a
// chest, a portal or a person must not use it.
bool D3ModAiHeroMayUse(int32 nController)
{
    return !D3ModAiHeroPlayed(nController);
}

// One combat tick for an autonomous hero (used by playtest.cpp in rift-fight mode).
// Returns true when a hostile enemy was targeted in engagement range.
bool D3ModAiHeroFightStep(Player & tPlayer, ActorCommonData & tHero, int64_t nNow)
{
    const int c = tPlayer.nControllerIndex;
    if (c < 0 || c >= kSlots)
        return false;
    return Think(tPlayer, tHero, tHero, g_minds[c], nNow, 999.f);
}

void D3ModAiHeroResetMind(int32 nController)
{
    if (nController >= 0 && nController < kSlots)
        g_minds[nController] = Mind{};
}
