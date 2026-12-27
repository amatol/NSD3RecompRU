// SPDX-License-Identifier: GPL-3.0-or-later
// Checks persistent controller-key -> player-slot matching (src/host/controller_slots.cpp):
// first-seen auto-binding to controllers.txt, stable player slots across reversed enumeration
// order, solo-play fallback when only player 2's pad is connected (without overwriting saved
// bindings), preserving an absent player's slot when a new pad connects, duplicate model keys
// without serials, and manual edits/deletions of controllers.txt. No game files or SDL needed:
//
//   c++ -std=c++17 -g -I src/host tools/test_controller_slots.cpp \
//       src/host/controller_slots.cpp -o build/test_controller_slots && build/test_controller_slots
#include "controller_slots.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

static int g_failures;
#define CHECK(x)                                                                         \
    do                                                                                   \
    {                                                                                    \
        if (!(x))                                                                        \
        {                                                                                \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #x);              \
            g_failures++;                                                                \
        }                                                                                \
    } while (0)

static std::string MakeTempDir()
{
#ifdef _WIN32
    char base[MAX_PATH];
    GetTempPathA(sizeof base, base);
    char dir[MAX_PATH];
    snprintf(dir, sizeof dir, "%sd3-cslots-%lu", base, (unsigned long)GetCurrentProcessId());
    _mkdir(dir);
    return dir;
#else
    char tmpl[] = "/tmp/d3-cslots-XXXXXX";
    return mkdtemp(tmpl) ? std::string(tmpl) : std::string();
#endif
}

static void RemoveTempDir(const std::string & dir)
{
    remove((dir + "/controllers.txt").c_str());
    remove((dir + "/controllers.txt.tmp").c_str());
#ifdef _WIN32
    _rmdir(dir.c_str());
#else
    rmdir(dir.c_str());
#endif
}

static std::string ReadFile(const std::string & path)
{
    std::string text;
    if (FILE * f = fopen(path.c_str(), "r"))
    {
        char line[256];
        while (fgets(line, sizeof line, f))
        {
            text += line;
        }
        fclose(f);
    }
    return text;
}

int main()
{
    const std::string dir = MakeTempDir();
    CHECK(!dir.empty());
    const std::string path = dir + "/controllers.txt";

    d3_controller_slots state;
    d3_controller_slots_reset(&state);

    // 1. First start: two pads connect -> bound to players 1 and 2 and saved to controllers.txt.
    {
        const int occ[4] = {0, 0, 0, 0};
        const char * keys[] = {"serial:aa", "serial:bb"};
        int slots[2] = {-1, -1};
        d3_controller_slots_assign(&state, dir.c_str(), occ, keys, 2, slots);
        CHECK(slots[0] == 0);
        CHECK(slots[1] == 1);
        const std::string text = ReadFile(path);
        CHECK(text.find("1 serial:aa\n") != std::string::npos);
        CHECK(text.find("2 serial:bb\n") != std::string::npos);
    }

    // 2. Next start (fresh state): SDL enumerates pads in reversed order -> each keeps its slot.
    {
        d3_controller_slots_reset(&state);
        const int occ[4] = {0, 0, 0, 0};
        const char * keys[] = {"serial:bb", "serial:aa"};
        int slots[2] = {-1, -1};
        d3_controller_slots_assign(&state, dir.c_str(), occ, keys, 2, slots);
        CHECK(slots[0] == 1);  // serial:bb stays player 2
        CHECK(slots[1] == 0);  // serial:aa stays player 1
    }

    // 3. Solo play with player 2's pad alone -> temporarily controls player 1 (slot 0),
    //    and saved bindings in controllers.txt are NOT overwritten.
    {
        d3_controller_slots_reset(&state);
        const int occ[4] = {0, 0, 0, 0};
        const char * keys[] = {"serial:bb"};
        int slots[1] = {-1};
        d3_controller_slots_assign(&state, dir.c_str(), occ, keys, 1, slots);
        CHECK(slots[0] == 0);
        const std::string text = ReadFile(path);
        CHECK(text.find("1 serial:aa\n") != std::string::npos);
        CHECK(text.find("2 serial:bb\n") != std::string::npos);
    }

    // 4. Player 1 connected, player 2 away, brand-new 3rd pad connects -> gets player 3 (slot 2)
    //    rather than stealing player 2's slot, so player 2 gets slot 1 when hotplugged later.
    {
        d3_controller_slots_reset(&state);
        const int occ1[4] = {0, 0, 0, 0};
        const char * keys1[] = {"serial:aa", "serial:cc"};
        int slots1[2] = {-1, -1};
        d3_controller_slots_assign(&state, dir.c_str(), occ1, keys1, 2, slots1);
        CHECK(slots1[0] == 0);
        CHECK(slots1[1] == 2);

        // Hotplug player 2's pad while slots 0 and 2 are occupied -> lands in slot 1.
        const int occ2[4] = {1, 0, 1, 0};
        const char * keys2[] = {"serial:bb"};
        int slots2[1] = {-1};
        d3_controller_slots_assign(&state, dir.c_str(), occ2, keys2, 1, slots2);
        CHECK(slots2[0] == 1);
    }

    // 5. Players 2 and 3 connected without player 1 -> player 2 is promoted to slot 0 so menus
    //    can be driven, player 3 stays in slot 2, and bindings stay intact.
    {
        d3_controller_slots_reset(&state);
        const int occ[4] = {0, 0, 0, 0};
        const char * keys[] = {"serial:cc", "serial:bb"};
        int slots[2] = {-1, -1};
        d3_controller_slots_assign(&state, dir.c_str(), occ, keys, 2, slots);
        CHECK(slots[0] == 2);
        CHECK(slots[1] == 0);
        const std::string text = ReadFile(path);
        CHECK(text.find("1 serial:aa\n") != std::string::npos);
        CHECK(text.find("2 serial:bb\n") != std::string::npos);
        CHECK(text.find("3 serial:cc\n") != std::string::npos);
    }

    // 6. Two identical pads with no serial (same model: key): reset file first, both get
    //    distinct slots, and only the first binds the model key.
    {
        remove(path.c_str());
        d3_controller_slots_reset(&state);
        const int occ[4] = {0, 0, 0, 0};
        const char * keys[] = {"model:sameguid", "model:sameguid"};
        int slots[2] = {-1, -1};
        d3_controller_slots_assign(&state, dir.c_str(), occ, keys, 2, slots);
        CHECK(slots[0] == 0);
        CHECK(slots[1] == 1);
        const std::string text = ReadFile(path);
        CHECK(text.find("1 model:sameguid\n") != std::string::npos);
        CHECK(text.find("2 model:sameguid\n") == std::string::npos);
    }

    // 7. Manual edit of controllers.txt swaps players 1 and 2 on next start.
    {
        if (FILE * f = fopen(path.c_str(), "w"))
        {
            fputs("1 serial:bb\n2 serial:aa\n", f);
            fclose(f);
        }
        d3_controller_slots_reset(&state);
        const int occ[4] = {0, 0, 0, 0};
        const char * keys[] = {"serial:aa", "serial:bb"};
        int slots[2] = {-1, -1};
        d3_controller_slots_assign(&state, dir.c_str(), occ, keys, 2, slots);
        CHECK(slots[0] == 1);
        CHECK(slots[1] == 0);
    }

    // 8. Player 2's pad is found first and plays as player 1; player 1's pad, connected later in
    //    the game, takes the next free slot, not player 3's.
    {
        d3_controller_slots_reset(&state);
        const int occ1[4] = {0, 0, 0, 0};
        const char * keys1[] = {"serial:aa"};
        int slots1[1] = {-1};
        d3_controller_slots_assign(&state, dir.c_str(), occ1, keys1, 1, slots1);
        CHECK(slots1[0] == 0);
        const int occ2[4] = {1, 0, 0, 0};
        const char * keys2[] = {"serial:bb"};
        int slots2[1] = {-1};
        d3_controller_slots_assign(&state, dir.c_str(), occ2, keys2, 1, slots2);
        CHECK(slots2[0] == 1);

        // Before anyone has pressed a button, the window seats both again: each gets its own.
        const char * keys3[] = {"serial:aa", "serial:bb"};
        int slots3[2] = {-1, -1};
        d3_controller_slots_assign(&state, dir.c_str(), occ1, keys3, 2, slots3);
        CHECK(slots3[0] == 1);
        CHECK(slots3[1] == 0);
    }

    RemoveTempDir(dir);
    if (g_failures)
    {
        fprintf(stderr, "%d checks failed\n", g_failures);
        return 1;
    }
    printf("controller_slots: all checks passed\n");
    return 0;
}
