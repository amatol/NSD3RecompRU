// SPDX-License-Identifier: GPL-3.0-or-later
// Logs an effect whose position is not a number (issue #597). The game now removes such an effect
// (cmake/DecompSources.cmake); its numbers here help find where the bad position comes from.
#include <atomic>
#include <cstdio>

void D3ModLogBadPosition(int snoActor, int snoParticle, int eType)
{
    static std::atomic<int> snLogged{0};
    if (snLogged.fetch_add(1) < 20)
    {
        fprintf(stderr, "effects: removed one with an invalid position (actor %d, particle %d, type %d)\n",
                snoActor, snoParticle, eType);
    }
}
