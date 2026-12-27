// Fixed monster levels (setting zone_levels, "Fixed monster levels" on the Gameplay page; issue
// 511): no level scaling. Each zone's monsters have a level of their own, as in Diablo 2.
//
//   0         off: monsters are at the level of the highest hero in the game
//   campaign  in the campaign
//   all       in the campaign, and in Adventure Mode until a hero there is level 70
//
// The levels are in zone_levels.h; <save folder>/zone_levels.txt changes them ("zone = level"
// lines, read again within a second or so of changing). A zone in neither, such as the secret
// levels, set dungeons and mods' own zones, keeps the game's level.
//
// The game gives a monster its level once, when it is made (sAttributesInitForMonster,
// X/Server/Actors/Actors.cpp), and its life, damage, experience and loot follow from that
// level, so that is where the zone's level goes in. Chests and other things that drop loot get
// theirs in GizmoAddBySNO, and loot lying in a scene in GizmoPlaceLootForScene
// (X/Server/SGizmo.cpp). All of it runs on the server, so in a shared game the host's setting
// counts. While it is on:
//   - difficulty gives no extra experience (Experience.cpp, Quests.cpp, ScriptUtil.cpp): at
//     the high ones a single kill is worth several levels, which would skip whole zones;
//   - a monster above the hero is worth its own experience, up to five levels above, where the
//     game pays only the hero's level's worth: a hero who is behind catches up;
//   - low-level heroes aren't raised to the highest one's level in a shared game (SPlayer.cpp).
#include "X/Common/ActorCommonData.h"
#include "X/Common/Game.h"
#include "X/Common/GameCommonData.h"
#include "X/Common/GameTemplate.h"
#include "X/Common/Definitions/LevelAreaDefinition.h"
#include "X/Common/NPC.h"
#include "X/Common/SNO/SNOFiles.h"

#include "zone_levels.h"

#include <stdio.h>
#include <sys/stat.h>
#include <time.h>

#include <algorithm>
#include <map>
#include <mutex>

extern "C" const char * d3_save_dir(void);  // src/nn/fs/fs.cpp

namespace {

const int kMaxLevel = 70;
const int kXpLevelsAbove = 5;

std::mutex gLock;  // the server's thread, and the client's for the HUD
std::vector<D3ZoneLevels::Custom> gCustom;
std::map<int, int> gLevels;  // level area -> level, until the file changes
int gRiftAct = 0;            // the act of the town the open rift was opened in

std::string sPath()
{
    return std::string(d3_save_dir()) + "/zone_levels.txt";
}

// The file as it is first written: every built-in row, commented out.
void sWriteTemplate(const std::string & path)
{
    FILE * fp = fopen(path.c_str(), "w");
    if (!fp) return;
    fputs("# Fixed monster levels (Mods > Gameplay). One zone per line: name = level, 1 to 70.\n"
          "# The name is one from the list below, or the zone's name as the game shows it, such as\n"
          "#   Fields of Misery = 14\n"
          "# A * at the end matches every zone that starts that way. Level 0: monsters there follow\n"
          "# your hero's level, as in the original game. Monsters already placed keep their level.\n"
          "#\n"
          "# These are the built-in levels. To change one, remove the # in front and edit the number.\n\n",
          fp);
    for (const D3ZoneLevels::Row & r : D3ZoneLevels::kRows)
    {
        fprintf(fp, "#%s = %d    # %s\n", r.szArea, r.nLevel, r.szNote);
    }
    fclose(fp);
}

// Reads the file when it changed, looking at most once a second. Under gLock.
void sReadFile()
{
    static time_t s_tLooked = 0, s_tFile = (time_t)-1;
    static long long s_llSize = -1;
    const time_t tNow = time(NULL);
    if (tNow == s_tLooked) return;
    s_tLooked = tNow;

    const std::string path = sPath();
    struct stat st;
    if (stat(path.c_str(), &st) != 0)
    {
        sWriteTemplate(path);
        if (stat(path.c_str(), &st) != 0) return;
    }
    if (st.st_mtime == s_tFile && (long long)st.st_size == s_llSize) return;
    s_tFile = st.st_mtime;
    s_llSize = (long long)st.st_size;

    gCustom.clear();
    gLevels.clear();
    FILE * fp = fopen(path.c_str(), "r");
    if (!fp) return;
    char szLine[512];
    for (int nLine = 1; fgets(szLine, sizeof szLine, fp); nLine++)
    {
        D3ZoneLevels::Custom c;
        bool bBlank = false;
        if (D3ZoneLevels::ParseLine(szLine, c, bBlank)) gCustom.push_back(c);
        else if (!bBlank) fprintf(stderr, "zone levels: zone_levels.txt line %d isn't \"zone = level\" with a level from 0 to 70\n", nLine);
    }
    fclose(fp);
    fprintf(stderr, "zone levels: %d of your own in zone_levels.txt\n", (int)gCustom.size());
}

bool sActive()
{
    const char * szMode = d3_mod_str("zone_levels");
    if (!strcmp(szMode, "campaign")) return GameIsStoryMode();
    if (strcmp(szMode, "all")) return false;
    // GameGetMonsterLevel: the highest hero's level, the same on every machine.
    return GameIsStoryMode() || (GameIsAdventureMode() && GameGetMonsterLevel() < kMaxLevel);
}

int sActOfTown(const std::string & area)
{
    if (area.compare(0, 3, "a1_") == 0) return 1;
    if (area.compare(0, 3, "a2_") == 0) return 2;
    if (area.compare(0, 3, "a3_") == 0 || area.compare(0, 3, "a4_") == 0) return 3;
    if (area.compare(0, 3, "x1_") == 0) return 5;
    return 0;
}

int sLevelOfArea(SNO snoLevelArea)
{
    if (snoLevelArea == SNO_NONE || LevelAreaIsTown(snoLevelArea)) return 0;
    std::lock_guard<std::mutex> lock(gLock);
    sReadFile();
    const CRefString sName = SNOToString(LEVELAREA_SNO, snoLevelArea);
    const std::string area = D3ZoneLevels::Lower(sName.str());
    if (area.compare(0, 6, "x1_lr_") == 0 || area.compare(0, 6, "p4_lr_") == 0)
    {
        if (!gRiftAct) return 0;
        const std::string rift = "rift_act" + std::to_string(gRiftAct);
        return D3ZoneLevels::Find(gCustom, rift.c_str(), "");
    }
    const auto it = gLevels.find((int)snoLevelArea);
    if (it != gLevels.end()) return it->second;
    CRefString sShown;
    if (!gCustom.empty()) sShown = LevelAreaGetLocalizedName(snoLevelArea);
    return gLevels[(int)snoLevelArea] = D3ZoneLevels::Find(gCustom, area.c_str(), sShown.str());
}

}  // namespace

// The level for something made in a level area: <nLevel>, unless it is -1 ("the game's level"),
// the mod is on and the zone has a level.
int32 D3ModZoneLevelAt(SNO snoLevelArea, int32 nLevel)
{
    if (nLevel != -1 || !sActive()) return nLevel;
    const int nZone = sLevelOfArea(snoLevelArea);
    return nZone > 0 ? nZone : nLevel;
}

// The same for a monster or gizmo just made. What fights for the heroes, and merchants, whose
// wares go by their level, keep the game's level.
int32 D3ModZoneLevel(const ActorCommonData & tACD, int32 nLevel)
{
    if (nLevel != -1 || !sActive() || tACD.IsPlayerTeam() || NPCCanTrade(tACD)) return nLevel;
    return D3ModZoneLevelAt(ACDGetLevelArea(tACD), nLevel);
}

// The level the HUD shows. A guest can't see the host's setting, so it shows the game's.
int32 D3ModZoneLevelShown(SNO snoLevelArea, int32 nLevel)
{
    const int nParts = (int)GameGetParts();
    if (nParts != GAME_PARTS_CLIENT_SERVER && nParts != GAME_PARTS_CLIENT_SERVER_NETWORK) return nLevel;
    const int32 nZone = D3ModZoneLevelAt(snoLevelArea, -1);
    return nZone > 0 ? nZone : nLevel;
}

// A Nephalem Rift is being opened from an obelisk in this level area.
void D3ModZoneRiftOpened(SNO snoLevelArea)
{
    const CRefString sName = SNOToString(LEVELAREA_SNO, snoLevelArea);
    std::lock_guard<std::mutex> lock(gLock);
    gRiftAct = sActOfTown(D3ZoneLevels::Lower(sName.str()));
}

// The difficulty's bonus experience: none while levels are fixed.
float D3ModZoneDifficultyXp(float flBonus)
{
    return sActive() ? 0.0f : flBonus;
}

// The level whose experience a hero gets for a monster above them. The game's is the hero's own.
int32 D3ModZoneXpLevel(int32 nPlayerLevel, int32 nVictimLevel)
{
    return sActive() ? std::min(nVictimLevel, nPlayerLevel + kXpLevelsAbove) : nPlayerLevel;
}

// The level low-level heroes are raised to in a shared game: 1 is not at all.
int32 D3ModZoneUpscaling(int32 nLevel)
{
    return sActive() ? 1 : nLevel;
}
