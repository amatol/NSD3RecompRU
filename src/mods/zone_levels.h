// Fixed monster levels per zone (setting zone_levels, issue 511): the built-in levels, the
// player's own file, and matching a zone to its row. No game headers, so it can be tested alone.
//
// Rows name the game's level areas, any case; a trailing * matches every area that starts
// with the text. The longest matching row wins, and an exact name beats any *.
//
// The levels follow the story: about 20 at the end of Act I, 35 of Act II, 50 of Act III, 60
// of Act IV and 70 of Act V. Side dungeons are at, or one above, the zone they are found in.
#pragma once

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

namespace D3ZoneLevels {

struct Row
{
    const char * szArea;
    int nLevel;
    const char * szNote;
};

static const Row kRows[] = {
    // Act I
    {"A1_trOut_Old_Tristram_Road*", 1, "Old Tristram Road"},
    {"A1_trOUT_NewTristram_AttackArea", 1, "New Tristram, under attack"},
    {"A1_trOUT_NewTristramOverlook", 1, "Overlook Road"},
    {"A1_trOut_OldTristram_Cellar*", 2, "Cellars on Old Tristram Road"},
    {"A1_trOut_oldTristram_TreeCave", 2, "Mass Grave"},
    {"A1_trOut_Old_Tristram", 3, "The Old Ruins"},
    {"A1_trDun_Cave_Old_Ruins_Random01", 3, "The Cave Under the Well"},
    {"A1_trOUT_Adria'sHut", 3, "Adria's Hut"},
    {"A1_trOut_AdriasCellar", 3, "The Hidden Cellar"},
    {"A1_trDun_Cain_Intro", 4, "Leoric's Passage"},
    {"A1_trDun_Blacksmith_Cellar", 4, "Cellar of the Damned"},
    {"A1_trOut_TristramWilderness*", 5, "The Weeping Hollow"},
    {"A1_trOut_Wilderness_*", 5, "Cemetery of the Forsaken and around it"},
    {"A1_trdun_Crypt_Special_*", 5, "Defiled Crypt"},
    {"A1_trDun_FalseSecretPassage_*", 5, "Defiled Crypt"},
    {"A1_trDun_Event_JarOfSouls", 5, "Defiled Crypt"},
    {"A1_Fields_Den*", 5, "Den of the Fallen"},
    {"A1_trDun_CrownRoom", 6, "Chancellor's Tomb"},
    {"x1_A1_Challenge_Wilderness_*", 6, "Chamber of Bone, Cursed Tomb, Ghoul Swarm"},
    {"A1_trOUT_Graveyard", 6, "Cathedral Garden"},
    {"A1_trOUT_Church", 6, "Cathedral"},
    {"A1_trDun_Level01", 7, "Cathedral Level 1"},
    {"A1_trDun_Level04", 7, "Cathedral Level 2"},
    {"A1_trDun_Level05_Templar", 8, "Cathedral Level 3"},
    {"A1_trDun_Level06", 8, "Cathedral Level 4"},
    {"A1_trDun_Level07B", 9, "The Royal Crypts"},
    {"A1_trDun_Level07D", 10, "Crypt of the Skeleton King"},
    {"A1_trDun_Tyrael_Level09", 10, "Desolate Chamber"},
    {"A1_trOut_TristramFields_A", 11, "Fields of Misery"},
    {"A1_trOut_TristramFields_Forsaken_Grounds", 11, "Forsaken Grounds"},
    {"A1_trOut_TristramFields_Secluded_Grove", 11, "The Secluded Grove"},
    {"A1_trOut_ForlornFarm", 11, "Forlorn Farm"},
    {"A1_trOut_Fields_Vendor_Curios*", 11, "House of Curios, Lonely Dwelling"},
    {"A1_trOut_BatesFarmCellar", 11, "Farmer's Cellar"},
    {"A1_trOut_Scoundrel_Event_Old_Mill_2", 11, "The Old Mill"},
    {"A1_Fields_*", 12, "Khazra Den, Lost Mine, Scavenger's Den"},
    {"A1_trDun_Crypt_Flooded_Memories_*", 12, "Decaying Crypt"},
    {"P6_Cave_01", 12, "The Excavation"},
    {"A1_trOut_TristramFields_B", 13, "The Festering Woods"},
    {"A1_trdun_Cave_Nephalem_*", 13, "Warrior's Rest, Crypt of the Ancients, Drowned Temple"},
    {"A1_trOut_TristramFields_ExitA", 13, "Drowned Temple"},
    {"A1_trOUT_FishingVillage*", 14, "Wortham"},
    {"A1_trOut_TownAttack_ChapelCellar", 14, "Wortham Chapel Cellar"},
    {"A1_trOUT_Highlands*", 15, "Southern Highlands"},
    {"A1_trOut_MysticWagon", 15, "Karyna's Lost Wagon"},
    {"A1_Highlands_*", 16, "Cave of the Moon Clan, Watch Tower"},
    {"A1_C6_SpiderCave_*", 16, "Caverns of Araneae"},
    {"A1_trOUT_Highlands2", 16, "Northern Highlands"},
    {"A1_trOUT_Highlands_Northern_Master", 16, "Northern Highlands"},
    {"A1_trDun_Cave_Highlands_Random01_VendorRescue", 16, "Highlands Cave"},
    {"A1_trDun_Crypt_Event_Tower_Of_Power", 16, "The Lyceum"},
    {"A1_trOUT_Highlands3", 17, "Leoric's Hunting Grounds"},
    {"A1_trOUT_Leoric*", 17, "Leoric's Manor"},
    {"p4_Leroics_Manor_Palace_Wing", 17, "Royal Quarters"},
    {"A1_trDun_Leoric*", 18, "Halls of Agony Levels 1 and 2"},
    {"A1_trOut_Highlands_DunExterior_A", 18, "Highlands Passage"},
    {"A1_trDun_Jail_*", 19, "The Cursed Hold"},
    {"A1_trDun_Leoric03", 19, "Halls of Agony Level 3"},
    {"A1_trDun_ButchersLair_02", 20, "Chamber of Suffering"},
    {"A1_trDun_TyraelJail", 20, "Cells of the Condemned"},

    // Act II
    {"A2_caOUT_StingingWinds*", 21, "Howling Plateau, Sundered Canyon, Stinging Winds"},
    {"A2_caOUT_HowlingPlateau*", 21, "Howling Plateau and Black Canyon Mines"},
    {"A2_caOUT_StingingWinds_PostBridge", 22, "Black Canyon Mines"},
    {"A2_caOut_Stranded2", 22, "Abandoned Mineworks"},
    {"A2_caOut_Mine_Abandoned_Cellar", 22, "Fuad's Cellar"},
    {"A2_Event_*", 22, "Hadi's Claim Mine, Abandoned Cellar"},
    {"A2_CultistCellar*", 22, "Secret Altar, Hidden Conclave"},
    {"A2_caOUT_StingingWinds_FallenCamp01", 23, "The Lost Caravan"},
    {"A2_caOUT_Borderlands*", 23, "Khasim Outpost, Command Post"},
    {"A2_Cave_Random01*", 23, "Sirocco Caverns"},
    {"x1_A2_Challenge_StingingWinds_*", 23, "Deserted Fortress, Fallen Warband, Forsaken Outpost"},
    {"A2_caOUT_StingingWinds_PreAlcarnus", 24, "Road to Alcarnus"},
    {"A2_Rockworm_Cellar_Cave", 24, "Tunnels of the Rockworm"},
    {"A2_caOut_Interior_*", 24, "Blood Cellar, Deserted Cellar"},
    {"A2_caOut_ZakarwaMerchantCellar", 24, "Rotting Cellar"},
    {"A2_caOUT_StingingWinds_Alcarnus_*", 25, "Alcarnus"},
    {"A2_caOUT_Alcarnus_*", 25, "Alcarnus and its cellars"},
    {"A2_caOut_Cellar_Alcarnus_Main", 26, "Lair of the Witch"},
    {"A2_Caldeum", 26, "City of Caldeum"},
    {"A2_c1Dun_Swr_Caldeum_01", 27, "Sewers of Caldeum"},
    {"A2_Dun_Swr_*", 27, "The Wretched Pit"},
    {"A2_Dun_Aqd_Swr-to-Oasis_Level01", 27, "Ruined Cistern"},
    {"A2_caOut_Oasis*", 28, "Dahlgur Oasis and its cellars"},
    {"A2_trDun_Cave_Oasis_*", 28, "Ancient Cave, Flooded Cave"},
    {"A2_dun_Oasis_Cave_MapDungeon*", 28, "Mysterious Cave"},
    {"A2_dun_Aqd_Oasis_RandomFacePuzzle_*", 28, "Tomb of Khan Dakab, Tomb of Sardar"},
    {"a2dun_Aqd_Oasis_*", 29, "Waterlogged Passage, Hidden Aqueducts"},
    {"A2_c3Dun_Aqd_Oasis_Level01", 29, "Hidden Channel"},
    {"A2_dun_Aqd_*", 29, "Ancient Waterway and its channels"},
    {"A2_dun_Zolt_Head_Random01", 29, "The Forgotten Ruins"},
    {"A2_dun_Cave_BloodVial_*", 29, "Cave of the Betrayer"},
    {"A2_caOut_Oasis_Exit", 30, "Ancient Path"},
    {"A2_caOut_Oasis2", 30, "Desolate Sands"},
    {"A2_caOUT_Boneyard_*", 30, "Desolate Sands"},
    {"A2_trDun_Boneyard_*", 30, "Vile Cavern, Cave of Burrowing Horror"},
    {"x1_A2_Challenge_Boneyards_*", 30, "Blood Carvers, Dust Bowl, Abandoned Outpost"},
    {"A2_dun_PortalRoulette_A", 30, "The Veiled Treasure"},
    {"A2_dun_Zolt_Random_*", 30, "The Ruins, The Fowl Lair"},
    {"A2_c2dun_Zolt_TreasureHunter", 30, "Chamber of the Lost Idol"},
    {"A2_cadun_Zolt_Timed01_*", 30, "The Crumbling Vault, Vault Treasure Room"},
    {"A2_dun_Zolt_Blood02_*", 31, "Vault of the Assassin"},
    {"A2_Dun_Zolt_*", 32, "Archives of Zoltun Kulle, Storm Halls, Unknown Depths"},
    {"x1_A2_Challenge_ShadowRealm_*", 32, "Realm of Shade, Horadric Guardians, Chittering Spire"},
    {"A2_Dun_Zolt_ShadowRealm_Level01", 33, "Realm of Shadow"},
    {"A2_Dun_Zolt_BossFight_Level04", 33, "Soulstone Chamber"},
    {"A2_Dun_Swr_Caldeum_Sewers_01", 33, "Flooded Causeway"},
    {"A2_p6_Moor*", 33, "Shrouded Moors, Forgotten Well"},
    {"A2_P6_Cave_Moors_to_Church_01", 33, "The Sacred Path"},
    {"A2_p6_Church_*", 34, "Temple of the Firstborn"},
    {"P6_Envy_boss", 35, "Sanctum of Blood"},
    {"A2_Caldeum_Uprising", 34, "City of Caldeum, the uprising"},
    {"A2_Belial_Room_*", 35, "Imperial Palace"},

    // Act III
    {"A3_dun_rmpt_*", 36, "Skycrown Battlements"},
    {"A3_dun_rmpt_Level02", 37, "Stonefort"},
    {"A3_Dun_Keep_Level*", 38, "The Keep Depths Levels 1 and 2"},
    {"A3_Dun_Keep_Master", 38, "The Keep Depths"},
    {"A3_Dun_Keep_Level05", 39, "The Keep Depths Level 3"},
    {"A3_Dun_Keep_TheBreach_Level04", 39, "The Breach"},
    {"A3_Gluttony_Boss", 40, "The Larder"},
    {"A3_Battlefield_*", 41, "The Battlefields"},
    {"A3_Battlefield_B", 42, "Fields of Slaughter"},
    {"A3_Battlefield_C", 42, "Edge of the Abyss"},
    {"A3_Dun_Keep_Random_*", 42, "Fortified Bunker, Barracks, Battlefield Stores, Foundry"},
    {"A3_dun_IceCaves_*", 42, "Caverns of Frost, Icefall Caves"},
    {"A3_dun_Bridge_Interior_*", 42, "Bridge Stores"},
    {"A3_Bridge_*", 43, "The Bridge of Korsikk, Rakkis Crossing"},
    {"A3_Dun_Battlefield_Gate", 44, "The Arreat Gate"},
    {"A3_dun_ruins_frost_city_*", 44, "The Ruins of Sescheron"},
    {"p4_Forest_Snow_*", 44, "Eternal Woods, The Icy Pit"},
    {"X1_P4_Forest_Snow_Cellar_A", 44, "Dismal Abode"},
    {"x1_P4_Forest_Ancient_*", 45, "Ancient City, Ancient Tower"},
    {"A3_Dun_Crater_*", 45, "Arreat Crater Level 1"},
    {"A3_dun_Crater_ST_Level*", 46, "Tower of the Damned"},
    {"A3_dun_Crater_ST_Level04", 46, "Heart of the Damned"},
    {"A3_Dun_Crater_Level_02", 47, "Arreat Crater Level 2"},
    {"A3_dun_Crater_ST_Level01B", 48, "Tower of the Cursed Level 1"},
    {"A3_dun_Crater_ST_Level02B", 48, "Tower of the Cursed Level 2"},
    {"A3_dun_Crater_ST_Level04B", 48, "Heart of the Cursed"},
    {"A3_Dun_Crater_Level_03", 49, "The Core of Arreat"},
    {"A3_AzmodanFight", 50, "Heart of Sin"},

    // Act IV
    {"A4_dun_Heaven_1000_Monsters_*", 51, "The Diamond Gates, The Vestibule of Light"},
    {"A4_dun_Garden_of_Hope_*", 52, "Gardens of Hope 1st Tier"},
    {"A4_dun_Hell_Portal_*", 53, "Hell Rift"},
    {"A4_dun_LibraryOfFate", 53, "Library of Fate"},
    {"A4_dun_Garden_of_Hope_02", 54, "Gardens of Hope 2nd Tier"},
    {"A4_dun_Garden_of_Hope_A", 54, "Gardens of Hope 2nd Tier"},
    {"A4_dun_Garden_of_Hope_B", 55, "Gardens of Hope 3rd Tier"},
    {"A4_dun_Spire_SigilRoom_*", 55, "Blessed Chancel, Holy Sanctum, Radiant Chapel"},
    {"A4_dun_Garden3_SpireEntrance", 55, "The Crystal Colonnade"},
    {"A4_dun_Spire_*", 56, "The Silver Spire Level 1"},
    {"A4_dun_Spire_02", 57, "The Silver Spire Level 2"},
    {"A4_dun_CorruptSpire_SideDungeon_*", 57, "Besieged Tower"},
    {"a4dun_spire_exterior", 58, "The Great Span"},
    {"A4_dun_Spire_03", 58, "The Silver Spire Level 4"},
    {"A4_dun_Spire_04", 59, "The Silver Spire Level 5"},
    {"a4dun_spire_DiabloEntrance", 59, "The Pinnacle of Heaven"},
    {"A4_P6_*", 59, "The Realms of Fate"},
    {"A4_dun_Diablo_Arena*", 60, "The Crystal Arch"},
    {"a4dun_Diablo_ShadowRealm_01", 60, "Realm of Terror"},

    // Act V
    {"X1_Westm_*", 61, "Westmarch: the gates and the houses"},
    {"X1_WESTM_ZONE_01*", 61, "Westmarch Commons"},
    {"X1_Abattoir_*", 61, "Plague Tunnels, Repository of Bones"},
    {"x1_A5_Challenge_Westm_*", 62, "Dread Cemetery"},
    {"X1_Westm_Graveyard_DeathOrb", 62, "Briarthorn Cemetery"},
    {"X1_WestM_DeathOrb_*", 62, "Gideon's Row, Nobles' Rest Courtyard"},
    {"X1_WESTM_ZONE_03", 63, "Westmarch Heights"},
    {"x1_Urzael_Arena", 63, "Tower of Korelan"},
    {"x1_P2_Forest_Coast_*", 64, "Greyhollow Island"},
    {"x1_P4_Forest_Coast_*", 64, "Tidal Cave and Greyhollow's cellars"},
    {"P4_Forest_Coast_Future_Hermit", 64, "Forsaken Repose"},
    {"x1_Bog_*", 64, "Blood Marsh"},
    {"x1_BogCave_*", 64, "Perilous Cave, Caverns of Luray"},
    {"x1_Bog_01_Part2", 65, "Paths of the Drowned"},
    {"x1_Catacombs_*", 65, "Passage to Corvus, Unearthed Ruins"},
    {"x1_Catacombs_Level02", 66, "Ruins of Corvus"},
    {"x1_Adria_Boss_Arena", 66, "The Great Hall"},
    {"P4_A5_bounty_grounds_*", 66, "Act V's bounty grounds"},
    {"x1_Heaven_Pandemonium_Portal", 67, "The Pandemonium Gate"},
    {"X1_PandExt_*", 67, "Path of War, Abandoned Siege Camp"},
    {"X1_Pand_*", 67, "Battlefields of Eternity, Realm of the Banished"},
    {"X1_Pand_BatteringRam", 68, "The Ram"},
    {"x1_fortress_level_01*", 68, "Pandemonium Fortress Level 1"},
    {"x1_fortress_level_02*", 69, "Pandemonium Fortress Level 2"},
    {"X1_fortress_malthael*", 70, "Pandemonium Fortress Level 3"},
    {"X1_Malthael_Boss_Arena", 70, "Heart of the Fortress"},

    // Nephalem Rifts, by the town they are opened in. Acts III and IV share one.
    {"rift_act1", 15, "Rifts opened in New Tristram"},
    {"rift_act2", 30, "Rifts opened in the Hidden Camp"},
    {"rift_act3", 45, "Rifts opened in Bastion's Keep"},
    {"rift_act5", 65, "Rifts opened in the Survivors' Enclave"},
};

struct Custom
{
    std::string area;
    int nLevel;
};

inline std::string Lower(const char * sz)
{
    std::string s(sz ? sz : "");
    for (char & c : s) c = (char)tolower((unsigned char)c);
    return s;
}

// How well <pattern> matches <area> (both lower case): 0 not at all, more is better.
inline size_t Match(const std::string & pattern, const std::string & area)
{
    if (pattern.empty() || area.empty()) return 0;
    if (pattern.back() != '*') return pattern == area ? (size_t)-1 : 0;
    const size_t n = pattern.size() - 1;
    return area.compare(0, n, pattern, 0, n) == 0 ? n + 1 : 0;
}

// The fixed level of a zone, or 0 when it has none (it keeps the game's level). A row of the
// player's file, by the zone's internal name or the name the game shows, beats every
// built-in one; there, level 0 gives the zone the game's level back.
inline int Find(const std::vector<Custom> & custom, const char * szArea, const char * szShown)
{
    const std::string area = Lower(szArea), shown = Lower(szShown);
    size_t best = 0;
    int nLevel = 0;
    for (const Custom & c : custom)
    {
        const size_t n = Match(c.area, area), m = Match(c.area, shown);
        const size_t score = n > m ? n : m;
        if (score && score >= best) { best = score; nLevel = c.nLevel; }  // a later line wins a tie
    }
    if (best) return nLevel;
    for (const Row & r : kRows)
    {
        const size_t score = Match(Lower(r.szArea), area);
        if (score > best) { best = score; nLevel = r.nLevel; }
    }
    return nLevel;
}

// One line of the player's file, "zone = level". False for a line that isn't one;
// <bBlank> tells an empty line or a comment from a mistake.
inline bool ParseLine(const char * szLine, Custom & out, bool & bBlank)
{
    std::string line(szLine);
    const size_t hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    const auto trim = [](std::string s) {
        const char * kSpace = " \t\r\n";
        const size_t a = s.find_first_not_of(kSpace);
        return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(kSpace) - a + 1);
    };
    if (line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);  // Notepad's byte order mark
    line = trim(line);
    bBlank = line.empty();
    const size_t eq = line.rfind('=');
    if (eq == std::string::npos) return false;
    const std::string area = trim(line.substr(0, eq)), level = trim(line.substr(eq + 1));
    char * end = nullptr;
    const long n = strtol(level.c_str(), &end, 10);
    if (area.empty() || level.empty() || *end || n < 0 || n > 70) return false;
    out.area = Lower(area.c_str());
    out.nLevel = (int)n;
    return true;
}

}  // namespace D3ZoneLevels
