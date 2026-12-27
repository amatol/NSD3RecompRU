// SPDX-License-Identifier: GPL-3.0-or-later
// Remembers which controller belongs to which player slot (1-4) across restarts (issue #576).
// Stored in <save_dir>/controllers.txt as plain text ("<player> <controller key>") so users
// can inspect, edit, or delete it. Kept separate from profiles.txt so older builds rewriting
// profiles.txt never drop slot bindings.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum { D3_CONTROLLER_SLOT_COUNT = 4, D3_CONTROLLER_KEY_MAX = 80 };

struct d3_controller_slots {
    char bound[D3_CONTROLLER_SLOT_COUNT][D3_CONTROLLER_KEY_MAX];
    int loaded;
};

// Resets in-memory state (forces a reload from controllers.txt on the next assign).
void d3_controller_slots_reset(struct d3_controller_slots * state);

// Assigns player slots (0..3, or -1 if no slot is free) to <count> newly attached controllers
// identified by <keys>[0..count-1], given which slots are already <occupied>[0..3].
// Loads <save_dir>/controllers.txt on first use and writes it back atomically whenever a new
// binding is learned. When slot 0 (player 1) would otherwise remain empty, the lowest-slot
// newly attached controller is promoted to slot 0 for solo play without overwriting saved
// bindings.
void d3_controller_slots_assign(struct d3_controller_slots * state,
                                const char * save_dir,
                                const int occupied[D3_CONTROLLER_SLOT_COUNT],
                                const char * const * keys,
                                int count,
                                int * out_slots);

#ifdef __cplusplus
}
#endif
