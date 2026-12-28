#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Source-only mod tests on macOS/Linux. Do not use a game/decomp build or
# anything under the player's data directory. Run via the tool-tests workflow.
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "${TMPDIR:-/tmp}/d3-mod-cpp.XXXXXX")
trap 'rm -rf "$out"' EXIT
cxx=${CXX:-c++}
command -v "$cxx" >/dev/null

printf 'Testing Shadow detail settings\n'
: > "$out/mod_defaults.inc"  # Synthetic defaults: deliberately no build-generated settings.
"$cxx" -std=c++17 -I src -I "$out" tools/test_shadow_size.cpp src/mods/settings_game.cpp \
    src/host/mod_settings.cpp -pthread -o "$out/shadows"
"$out/shadows"

printf 'Testing UI localization\n'
"$cxx" -std=c++17 -I src tools/test_localization.cpp src/mods/localization.cpp -o "$out/localization"
"$out/localization"

printf 'Testing the settings file\n'
"$cxx" -std=c++17 -I src -I "$out" tools/test_mods_file.cpp src/host/mod_settings.cpp -pthread -o "$out/modsfile"
mkdir "$out/mods"
"$out/modsfile" "$out/mods" 2>/dev/null

printf 'Testing hideout save replacement\n'
"$cxx" -std=c++17 -I src tools/test_hideout_save.cpp -o "$out/hideout"
"$out/hideout"

printf 'Testing unlock setting dispatch\n'
"$cxx" -std=c++11 -I src tools/test_unlock_settings.cpp -o "$out/unlocks"
"$out/unlocks"

printf 'Testing fixed monster levels\n'
"$cxx" -std=c++17 tools/test_zone_levels.cpp -o "$out/zones"
"$out/zones"

printf 'Testing reading ahead\n'
"$cxx" -std=c++17 -I src '-DD3_DEFAULT_GAME_DIR=""' '-DD3_DEFAULT_SAVE_DIR=""' tools/test_read_ahead.cpp \
    src/nn/fs/fs.cpp src/host/pack.cpp src/host/zar.cpp -pthread -o "$out/ahead"
"$out/ahead"

printf 'Testing co-op profiles\n'
"$cxx" -std=c++17 -I src tools/test_profiles_write.cpp -o "$out/profiles"
"$out/profiles" 2>/dev/null
"$cxx" -std=c++17 -I src -I src/compat tools/test_profiles.cpp src/nn/account/account.cpp -pthread -o "$out/pads"
"$out/pads" 2>/dev/null

printf 'Testing remembered controller slots\n'
"$cxx" -std=c++17 -I src/host tools/test_controller_slots.cpp src/host/controller_slots.cpp -o "$out/slots"
"$out/slots"

printf 'Testing the saved pipeline list\n'
"$cxx" -std=c++17 -I src tools/test_record_list.cpp -o "$out/records"
"$out/records"

printf 'Testing sound effects\n'
"$cxx" -std=c++17 -O2 -fsanitize=address -I src tools/test_sound_effects.cpp src/audio/sound_effects.cpp -o "$out/effects"
"$out/effects" >/dev/null

printf 'Testing damaged pack archives\n'
"$cxx" -std=c++17 -I src tools/test_pack_index.cpp src/host/pack.cpp -o "$out/pack"
"$out/pack"

printf 'Testing game socket numbers\n'
"$cxx" -std=c++17 -I src tools/test_socket_ids.cpp -o "$out/sockets"
"$out/sockets"

# LAN and online play's messages, on loopback only. Linux alone: the test needs 127.0.0.2 to
# 127.0.0.4, which macOS does not have unless they are added by hand.
if [ "$(uname)" = Linux ]
then
    printf 'Testing LAN play messages\n'
    "${CC:-cc}" -O2 -c src/nn/ldn/monocypher/monocypher.c -o "$out/monocypher.o"
    "$cxx" -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -I src tools/test_ldn.cpp \
        src/nn/ldn/secure.cpp src/nn/ldn/upnp.cpp "$out/monocypher.o" -pthread -o "$out/ldn"
    mkdir "$out/save"
    D3_TEST_SAVE_DIR="$out/save" "$out/ldn" 20000
fi
