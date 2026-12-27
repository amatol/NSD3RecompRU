// SPDX-License-Identifier: GPL-3.0-or-later
// Persistent controller-key -> player-slot assignment (issue #576).
#include "controller_slots.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

int FindBoundSlot(const d3_controller_slots & state, const char * key)
{
    if (!key || !*key)
    {
        return -1;
    }
    for (int s = 0; s < D3_CONTROLLER_SLOT_COUNT; s++)
    {
        if (state.bound[s][0] && strcmp(state.bound[s], key) == 0)
        {
            return s;
        }
    }
    return -1;
}

void ReadSlots(d3_controller_slots & state, const char * save_dir)
{
    state.loaded = 1;
    memset(state.bound, 0, sizeof state.bound);
    if (!save_dir || !*save_dir)
    {
        return;
    }
    char path[1024];
    snprintf(path, sizeof path, "%s/controllers.txt", save_dir);
    FILE * f = fopen(path, "r");
    if (!f)
    {
        return;
    }
    char line[256];
    while (fgets(line, sizeof line, f))
    {
        int player = 0;
        char key[D3_CONTROLLER_KEY_MAX] = "";
        if (sscanf(line, " %d %79s", &player, key) != 2)
        {
            continue;
        }
        if (player < 1 || player > D3_CONTROLLER_SLOT_COUNT || strcmp(key, "-") == 0)
        {
            continue;
        }
        // Keep each key bound to at most one slot (first entry wins).
        if (FindBoundSlot(state, key) >= 0)
        {
            continue;
        }
        snprintf(state.bound[player - 1], sizeof state.bound[player - 1], "%s", key);
    }
    fclose(f);
}

void WriteSlots(const d3_controller_slots & state, const char * save_dir)
{
    if (!save_dir || !*save_dir)
    {
        return;
    }
    char path[1024], tmp[1040];
    snprintf(path, sizeof path, "%s/controllers.txt", save_dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE * f = fopen(tmp, "w");
    if (!f)
    {
        return;
    }
    fputs("# Which controller plays which player (1-4).\n"
          "# Delete this file to reset, or edit the player numbers with the game closed.\n",
          f);
    for (int s = 0; s < D3_CONTROLLER_SLOT_COUNT; s++)
    {
        if (state.bound[s][0])
        {
            fprintf(f, "%d %s\n", s + 1, state.bound[s]);
        }
    }
    if (fclose(f) != 0)
    {
        remove(tmp);
        return;
    }
#ifdef _WIN32
    if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING))
    {
        remove(tmp);
    }
#else
    if (rename(tmp, path) != 0)
    {
        remove(tmp);
    }
#endif
}

}  // namespace

void d3_controller_slots_reset(struct d3_controller_slots * state)
{
    if (!state)
    {
        return;
    }
    memset(state, 0, sizeof *state);
}

void d3_controller_slots_assign(struct d3_controller_slots * state,
                                const char * save_dir,
                                const int occupied[D3_CONTROLLER_SLOT_COUNT],
                                const char * const * keys,
                                int count,
                                int * out_slots)
{
    if (!state || !out_slots || count <= 0)
    {
        return;
    }
    if (!state->loaded)
    {
        ReadSlots(*state, save_dir);
    }

    int used[D3_CONTROLLER_SLOT_COUNT];
    for (int s = 0; s < D3_CONTROLLER_SLOT_COUNT; s++)
    {
        used[s] = occupied && occupied[s] ? 1 : 0;
    }
    for (int i = 0; i < count; i++)
    {
        out_slots[i] = -1;
    }

    // Pass 1: give each controller whose key is remembered its own slot, when free.
    for (int i = 0; i < count; i++)
    {
        const char * key = keys ? keys[i] : nullptr;
        const int slot = FindBoundSlot(*state, key);
        if (slot >= 0 && !used[slot])
        {
            out_slots[i] = slot;
            used[slot] = 1;
        }
    }

    // Pass 2: assign remaining controllers (new pads, or a second pad sharing a model key).
    // A new pad prefers a free slot that is not bound to an absent pad; else any free slot. A pad
    // whose own slot is taken only needs a seat for now, so it gets the lowest free one.
    bool dirty = false;
    for (int i = 0; i < count; i++)
    {
        if (out_slots[i] >= 0)
        {
            continue;
        }
        const char * key = keys ? keys[i] : nullptr;
        const bool displaced = FindBoundSlot(*state, key) >= 0;
        int chosen = -1;
        for (int s = 0; s < D3_CONTROLLER_SLOT_COUNT; s++)
        {
            if (!used[s] && (displaced || !state->bound[s][0]))
            {
                chosen = s;
                break;
            }
        }
        if (chosen < 0)
        {
            for (int s = 0; s < D3_CONTROLLER_SLOT_COUNT; s++)
            {
                if (!used[s])
                {
                    chosen = s;
                    break;
                }
            }
        }
        if (chosen < 0)
        {
            continue;
        }
        out_slots[i] = chosen;
        used[chosen] = 1;

        // Bind only a new key into an unbound slot (never overwrite another pad's binding, and
        // leave a duplicate model key unbound so both identical pads remain distinct).
        if (key && *key && !state->bound[chosen][0] && FindBoundSlot(*state, key) < 0)
        {
            snprintf(state->bound[chosen], sizeof state->bound[chosen], "%s", key);
            dirty = true;
        }
    }

    // Pass 3: if player 1 (slot 0) is still empty, temporarily promote the lowest-slot newly
    // attached pad into slot 0 so a player using their second pad alone can still control the
    // game. Saved bindings are left untouched so both pads return to their own slots when
    // connected together.
    if (!used[0])
    {
        int bestIdx = -1;
        int bestSlot = D3_CONTROLLER_SLOT_COUNT;
        for (int i = 0; i < count; i++)
        {
            if (out_slots[i] > 0 && out_slots[i] < bestSlot)
            {
                bestSlot = out_slots[i];
                bestIdx = i;
            }
        }
        if (bestIdx >= 0)
        {
            used[bestSlot] = 0;
            out_slots[bestIdx] = 0;
            used[0] = 1;
        }
    }

    if (dirty)
    {
        WriteSlots(*state, save_dir);
    }
}
