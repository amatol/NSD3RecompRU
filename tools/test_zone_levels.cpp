// The zone levels' matching and file reading (src/mods/zone_levels.h). No game files needed:
//   c++ -std=c++17 tools/test_zone_levels.cpp -o /tmp/test_zone_levels && /tmp/test_zone_levels
#include "../src/mods/zone_levels.h"

#include <stdio.h>

#include <set>

using namespace D3ZoneLevels;

static int failures;
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); failures++; } } while (0)

int main()
{
    std::vector<Custom> none, mine;
    std::set<std::string> seen;
    for (const Row & r : kRows)
    {
        CHECK(r.nLevel >= 1 && r.nLevel <= 70);
        CHECK(seen.insert(Lower(r.szArea)).second);  // no zone listed twice
    }

    // An exact name beats a prefix, the longest prefix beats a shorter one, any case.
    CHECK(Find(none, "A1_trOUT_Highlands", "") == 15);
    CHECK(Find(none, "a1_trout_highlands2", "") == 16);
    CHECK(Find(none, "A3_Dun_Keep_Level04", "") == 38);
    CHECK(Find(none, "A3_Dun_Keep_Level05", "") == 39);
    CHECK(Find(none, "A2_caOUT_StingingWinds_Alcarnus_Tier1", "") == 25);
    CHECK(Find(none, "X1_WESTM_ZONE_03", "") == 63);
    CHECK(Find(none, "p2_TotallyNotACowLevel", "") == 0);
    CHECK(Find(none, "", "") == 0);

    Custom c;
    bool blank;
    CHECK(ParseLine("Fields of Misery = 14  # mine\r\n", c, blank) && c.area == "fields of misery" && c.nLevel == 14);
    mine.push_back(c);
    CHECK(ParseLine("A1_trDun_* = 30", c, blank));
    mine.push_back(c);
    CHECK(ParseLine("a1_trdun_level01=0", c, blank));
    mine.push_back(c);
    CHECK(!ParseLine("  # a comment = 3", c, blank) && blank);
    CHECK(!ParseLine("\n", c, blank) && blank);
    CHECK(!ParseLine("Fields of Misery = 71", c, blank) && !blank);
    CHECK(!ParseLine("Fields of Misery = 1o", c, blank) && !blank);
    CHECK(!ParseLine("Fields of Misery", c, blank) && !blank);
    CHECK(!ParseLine("= 5", c, blank) && !blank);
    CHECK(Find(mine, "A1_trOut_TristramFields_A", "Fields of Misery") == 14);
    CHECK(Find(mine, "A1_trOut_TristramFields_B", "The Festering Woods") == 13);
    CHECK(Find(mine, "A1_trDun_Level04", "Cathedral Level 2") == 30);
    CHECK(Find(mine, "A1_trDun_Level01", "Cathedral Level 1") == 0);

    printf(failures ? "zone levels: %d failed\n" : "zone levels: ok\n", failures);
    return failures != 0;
}
