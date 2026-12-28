// SPDX-License-Identifier: GPL-3.0-or-later
// The server calls this for the sole paid player at QuestShowTieredRiftEndScreen.
// Only write the layout. The player chooses the hero and account later in make.
#include "X/Server/SGame.h"
#include "X/Server/Definitions/DungeonFinderDefinition.h"
#include "X/Sigma/RefString.h"
#include "X/Common/Protobuf/Leaderboard.pb.h"

#include <errno.h>
#include <stdio.h>
#include <string>
#include <sys/stat.h>

extern "C" const char * d3_save_dir(void);
DungeonFinderLevelInstance * SWorldGlobalsGetDungeonFinderLevelData(int32 nFloor);
DungeonFinderPylonInstance * SWorldGlobalsGetDungeonFinderPylonData();

namespace {

bool WriteSnapshot(const std::string & bytes, uint32 seed)
{
    const std::string dir = std::string(d3_save_dir()) + "/challenge_snapshots";
    if (mkdir(dir.c_str(), 0755) != 0 && errno != EEXIST)
        return false;

    for (unsigned i = 1; i <= 99999; ++i)
    {
        char name[64];
        snprintf(name, sizeof(name), "/rift_%08x_%03u.dat", seed, i);
        const std::string path = dir + name;
        FILE * f = fopen(path.c_str(), "wbx");
        if (!f)
        {
            if (errno == EEXIST)
                continue;
            return false;
        }
        const bool ok = fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
        if (fclose(f) != 0 || !ok)
        {
            remove(path.c_str());
            return false;
        }
        fprintf(stderr, "challenge recorder: saved %s\n", path.c_str());
        return true;
    }
    return false;
}

bool Capture(D3::Leaderboard::RiftSnapshot & rift, uint32 tier, int32 ms)
{
    const DungeonFinderData & data = SGameGlobalsGet().tDungeonFinderData;
    // Keep the internal depth. A displayed Greater Rift 1 has depth 0.
    if (ms <= 0 || !data.dwInitialSeed || data.snoBossSpawned <= 0 || data.snoDungeonFinderEngine <= 0)
        return false;
    rift.set_rift_tier(tier);
    rift.set_completion_milliseconds(ms);
    rift.set_rift_seed(data.dwInitialSeed);
    rift.set_sno_boss(data.snoBossSpawned);
    rift.set_sno_dungeon_finder(data.snoDungeonFinderEngine);

    // SWorld resets unused slots to SNO_NONE when opening a rift. These are
    // zero-based array indices, unlike the floor numbers stored on pylons.
    for (int i = 0; i < 10; ++i)
    {
        const DungeonFinderLevelInstance & src = *SWorldGlobalsGetDungeonFinderLevelData(i);
        if (src.snoTilesetWorld == SNO_NONE)
            break;
        if (src.snoTilesetWorld <= 0)
            return false;
        auto * floor = rift.add_floors();
        floor->set_sno_world(src.snoTilesetWorld);
        floor->set_population_hash(XHashKey<const char *>(src.szPopulationName));
    }
    const DungeonFinderPylonInstance * pylons = SWorldGlobalsGetDungeonFinderPylonData();
    for (int i = 0; i < 5; ++i)
    {
        const DungeonFinderPylonInstance & src = pylons[i];
        if (src.snoActorPylon == SNO_NONE)
            break;
        if (src.snoActorPylon <= 0 || src.nRiftFloor < 1 || src.nRiftFloor > rift.floors_size())
            return false;
        auto * pylon = rift.add_pylons();
        pylon->set_sno_pylon(src.snoActorPylon);
        pylon->set_rift_floor(src.nRiftFloor);
        pylon->set_position_x(src.wpPos.x);
        pylon->set_position_y(src.wpPos.y);
    }
    return rift.floors_size() > 0;
}

} // namespace

void D3ModRecordRift(uint32 tier, int32 ms)
{
    D3::Leaderboard::RiftSnapshot rift;
    if (!Capture(rift, tier, ms))
    {
        fprintf(stderr, "challenge recorder: incomplete rift data (tier %u, %d ms)\n", tier, ms);
        return;
    }
    std::string bytes(rift.ByteSize(), '\0');
    if (!rift.SerializeToArray(&bytes[0], (int)bytes.size()) || !WriteSnapshot(bytes, rift.rift_seed()))
        fprintf(stderr, "challenge recorder: could not write snapshot\n");
}
