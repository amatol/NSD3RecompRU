# Build targets for the decomp's sources, compiled for the host.
#
# This mirrors the per-library settings of the decomp's own CMakeLists.txt, keeping
# what changes behaviour (whether `char` is signed, language level, feature macros,
# include paths) and dropping what only exists to reproduce the original bytes
# (optimisation level per file, the Switch target, compiler plugins).
#
# The decomp's top-level include/ directory is deliberately not on the include
# path: its stdio.h, errno.h and setjmp.h rebind names to Switch libc symbols.

set(_src "${D3_DECOMP_ROOT}/src")

# True when the decomp has 2.7.7's own screen for using one item on another (add sockets, raise a soul
# shard's rank, sanctify). The patches that stand in for it are then left out.
if(EXISTS "${_src}/X/Client/UserInterface/Console/UIConsoleInventoryTargetedUse.cpp")
    set(D3_DECOMP_TARGETED_USE TRUE)
else()
    set(D3_DECOMP_TARGETED_USE FALSE)
endif()

# True when the decomp's server takes 2.7.7's fourth Kanai's Cube slot by itself (its slot test allows 0-3).
# ServerMessageReceive.cpp.patch's own fix is then left out.
file(STRINGS "${_src}/X/Server/Network/ServerMessageReceive.cpp" _old_cube_slot_test
    REGEX "if \\(\\(uint32\\)ptMessage->nSlot > 2\\)")
if(_old_cube_slot_test)
    set(D3_DECOMP_FOURTH_CUBE_SLOT FALSE)
else()
    set(D3_DECOMP_FOURTH_CUBE_SLOT TRUE)
endif()
set(_contrib "${_src}/Contrib/Contrib")
# The same two folders made safe for file(GLOB) (cmake/Glob.cmake).
d3_glob_escape(_src_glob "${_src}")
set(_contrib_glob "${_src_glob}/Contrib/Contrib")

file(GLOB_RECURSE D3_GAME_SOURCES CONFIGURE_DEPENDS "${_src_glob}/X/*.cpp" "${_src_glob}/X/*.cc")
file(GLOB_RECURSE D3_MIDDLEWARE_SOURCES CONFIGURE_DEPENDS "${_src_glob}/*.cpp" "${_src_glob}/*.cc" "${_src_glob}/*.c")
if(WIN32 OR ANDROID)
    # curl is configured for the Switch's libc and network headers, which clash with
    # Windows' own (and bionic's). The port plays offline, so there curl is left out and the few
    # functions the online code calls are stand-ins (src/replace/curl_offline.c).
    list(FILTER D3_MIDDLEWARE_SOURCES EXCLUDE REGEX "/Externals/curl/")
endif()
list(FILTER D3_MIDDLEWARE_SOURCES EXCLUDE REGEX "/src/X/")
# Fragments that aes.c and sha256.c #include; not compile units.
list(FILTER D3_MIDDLEWARE_SOURCES EXCLUDE REGEX "/external/libtomcrypt/src/(ciphers/aes/aes_tab|hashes/sha2/sha224)\\.c$")

add_library(d3_decomp_flags INTERFACE)
target_include_directories(d3_decomp_flags INTERFACE "${PROJECT_SOURCE_DIR}/src/compat" "${_src}"
    "${_contrib}/OggVorbis/libogg/include")
if(WIN32)
    # POSIX headers MinGW lacks (src/compat/win32/).
    target_include_directories(d3_decomp_flags INTERFACE "${PROJECT_SOURCE_DIR}/src/compat/win32")
endif()
# _FORTIFY_SOURCE=0: macOS otherwise turns memcpy and friends into macros, and
# middleware uses those names in declarations.
target_compile_definitions(d3_decomp_flags INTERFACE NDEBUG NON_MATCHING _FORTIFY_SOURCE=0)
if(D3_NO_SWITCH)
    target_compile_definitions(d3_decomp_flags INTERFACE D3_NO_SWITCH=1)
endif()
# `char` is signed in the game's own code. Libraries that differ are set below.
target_compile_options(d3_decomp_flags INTERFACE -fsigned-char -fno-strict-aliasing
    $<$<COMPILE_LANGUAGE:CXX>:-std=c++11 -fno-exceptions -fno-rtti>
    $<$<COMPILE_LANGUAGE:C>:-std=gnu11>
    -include "${PROJECT_SOURCE_DIR}/src/compat/d3_host_prefix.h"
    -Wno-everything)
# Keep stores the game makes to an object as it is destroyed. The game's code uses some
# objects after their destructor has run, relying on the destructor having emptied them:
# ACDDelete clears a dead item's soul shard affix map (unk_2c0) after ElementDeleteByID,
# sSSceneDelete empties a dead scene's player list. Newer clang (23) drops those stores as
# dead (lifetime DSE), so the late clear walks and frees the map's freed nodes again: the
# crash on Leave Game in issue 440. Compilers without the flag don't do that optimisation.
# (Not in script mode: tools/patch_check runs this file with cmake -P, without a compiler.)
if(NOT CMAKE_SCRIPT_MODE_FILE)
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag(-fno-lifetime-dse D3_HAS_NO_LIFETIME_DSE)
    if(D3_HAS_NO_LIFETIME_DSE)
        target_compile_options(d3_decomp_flags INTERFACE $<$<COMPILE_LANGUAGE:CXX>:-fno-lifetime-dse>)
    endif()
endif()

# One target for game and middleware, with the sources in the original link order:
# the game's static initialisers depend on it (tools/link_order.py).
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(_all ${D3_GAME_SOURCES} ${D3_MIDDLEWARE_SOURCES})
file(WRITE "${CMAKE_BINARY_DIR}/decomp_sources.txt" "${_all}")
# Both ways in UTF-8 whatever the code page: the decomp may be in a folder with an accent in its name.
execute_process(COMMAND ${Python3_EXECUTABLE} -X utf8 "${PROJECT_SOURCE_DIR}/tools/link_order.py" "${D3_DECOMP_ROOT}"
    INPUT_FILE "${CMAKE_BINARY_DIR}/decomp_sources.txt"
    OUTPUT_VARIABLE D3_DECOMP_SOURCES RESULT_VARIABLE _status ENCODING UTF-8)
if(NOT _status EQUAL 0)
    message(FATAL_ERROR "tools/link_order.py failed")
endif()
# ---- mods: deliberate changes to the game, off by default ----
# The decomp itself is never edited. A mod compiles a patched copy of one source
# file, written to the build directory by tools/patch_source.py, in place of the
# original (same position in the link order). Several mods may patch the same file:
# d3_patch_source collects each file's replacements, applied in the order the mods
# ask for them, and d3_apply_patches makes one patched copy per file.
function(d3_patch_source relative)
    set(_original "${D3_DECOMP_ROOT}/src/${relative}")
    list(FIND D3_DECOMP_SOURCES "${_original}" _at)
    if(_at EQUAL -1)
        message(FATAL_ERROR "mod: ${relative} is not among the decomp's sources")
    endif()
    string(MAKE_C_IDENTIFIER "${relative}" _key)
    get_property(_files GLOBAL PROPERTY D3_PATCH_FILES)
    if(NOT relative IN_LIST _files)
        set_property(GLOBAL APPEND PROPERTY D3_PATCH_FILES "${relative}")
    endif()
    foreach(_text IN LISTS ARGN)
        set_property(GLOBAL APPEND PROPERTY "D3_PATCH_${_key}" "${_text}")
    endforeach()
endfunction()

# Encode literal source text before storing it in a CMake list or Ninja command.
function(d3_patch_encode out text)
    string(REPLACE ";" "$<SEMICOLON>" _encoded "${text}")
    string(REPLACE "\n" "@D3_PATCH_NEWLINE@" _encoded "${_encoded}")
    set(${out} "${_encoded}" PARENT_SCOPE)
endfunction()

function(d3_patch_source_lines relative old new)
    d3_patch_encode(_old "${old}")
    d3_patch_encode(_new "${new}")
    d3_patch_source("${relative}" --replace "${_old}" "${_new}")
endfunction()

function(d3_apply_patches)
    get_property(_files GLOBAL PROPERTY D3_PATCH_FILES)
    foreach(relative IN LISTS _files)
        set(_original "${D3_DECOMP_ROOT}/src/${relative}")
        set(_patched "${CMAKE_BINARY_DIR}/generated/mods/${relative}")
        string(MAKE_C_IDENTIFIER "${relative}" _key)
        get_property(_replacements GLOBAL PROPERTY "D3_PATCH_${_key}")
        # The replacements go to patch_source.py in a file, one argument a line, not on the
        # command line: Windows' cmd.exe cannot quote source text with quotes and brackets
        # in it, and long patches would pass its command-line limit.
        set(_args "${_patched}.args")
        set(_lines "")
        foreach(_arg IN LISTS _replacements)
            string(REPLACE "\n" "@D3_PATCH_NEWLINE@" _arg "${_arg}")
            string(APPEND _lines "${_arg}\n")
        endforeach()
        file(GENERATE OUTPUT "${_args}" CONTENT "${_lines}")
        add_custom_command(OUTPUT "${_patched}"
            COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tools/patch_source.py" "${_original}" "${_patched}" --args-file "${_args}"
            DEPENDS "${_original}" "${PROJECT_SOURCE_DIR}/tools/patch_source.py" "${_args}"
            COMMENT "Mod: patching a copy of ${relative}" VERBATIM)
        list(FIND D3_DECOMP_SOURCES "${_original}" _at)
        list(REMOVE_AT D3_DECOMP_SOURCES ${_at})
        list(INSERT D3_DECOMP_SOURCES ${_at} "${_patched}")
        # The copy still finds the headers that the original includes by relative path.
        get_filename_component(_dir "${_original}" DIRECTORY)
        set_property(GLOBAL APPEND PROPERTY D3_PATCHED_SOURCES "${_patched}|${_dir}")
    endforeach()
    set(D3_DECOMP_SOURCES "${D3_DECOMP_SOURCES}" PARENT_SCOPE)
endfunction()

# The headless LAN host (D3_HEADLESS_HOST): nobody presses anything, so the start screen
# signs in by itself and the main menu switches to Local Communication, then continues into
# the game once local wireless is up. Guests join it through the normal LAN play menus.
if(D3_HEADLESS_HOST)
    # Kind: port.
    d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp" [=[    UpdateQuestPrefetch();
]=] [=[    UpdateQuestPrefetch();
    {
        // Headless host: Local Communication first, then Continue once it is running.
        static int s_nHostStep = 0;
        static int s_nHostWait = 0;
        if (!::Console::Screens::IsModalDialogVisible() && !::Console::Screens::IsScreenTransitioning())
        {
            if (s_nHostStep == 0)
            {
                fputs("server: switching to Local Communication\n", stderr);
                ::Console::Online::PartySwitchOnlineState((::Console::Online::PartyOnlineState)1);
                s_nHostStep = 1;
            }
            else if (s_nHostStep == 1 && ::Console::Online::GetNetworkMode() == ::Console::Online::NET_ADHOC &&
                     ++s_nHostWait > 120)
            {
                fputs("server: entering the game\n", stderr);
                s_nHostStep = 2;
                OnStartOrContinue(FALSE, FALSE);
            }
        }
    }
]=])
endif()

# Host adaptations for the PS4-backed desktop profile. Keep the console decomp
# unchanged; its original auth, achievement and save paths still build normally.
if(D3_NO_SWITCH)
    set(_desktop_auth_dir "Contrib/Contrib/DemonWare/bdLobby/bdAuth")
    set(_desktop_auth_header "${_desktop_auth_dir}/bdAuthSwitch.h")
    set(_desktop_auth_source "${_desktop_auth_dir}/bdAuthSwitch.cpp")
    set(_desktop_header_root "${CMAKE_BINARY_DIR}/generated/mods")
    set(_desktop_header "${_desktop_header_root}/${_desktop_auth_header}")
    d3_patch_encode(_issuer_init [=[// DWARF bdAuthSwitch.h:32; original _ZL23BD_DEFAULT_ISS_ENV_JSON data, including final NUL.
#line 32
static const bdNChar8 BD_DEFAULT_ISS_ENV_JSON[406] =
#include "../../../../../X/Common/generated-game-data/issuer_mapping.inc"
;]=])
    add_custom_command(OUTPUT "${_desktop_header}"
        COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tools/patch_source.py"
            "${_src}/${_desktop_auth_header}" "${_desktop_header}" --replace "${_issuer_init}" ""
        DEPENDS "${_src}/${_desktop_auth_header}" "${PROJECT_SOURCE_DIR}/tools/patch_source.py"
        COMMENT "Desktop: omitting the Switch issuer initializer" VERBATIM)

    # Both users must select the same patched header, rather than their original
    # quote-relative path. Its own relative imports resolve against the source dir.
    # Kind: port.
    d3_patch_source("${_desktop_auth_source}"
        --replace [=[#include "bdAuthSwitch.h"]=] "#include \"${_desktop_header}\"")
    # Kind: port.
    d3_patch_source("X/Client/Console/LobbyService.cpp"
        --replace [=[#include "../../../Contrib/Contrib/DemonWare/bdLobby/bdAuth/bdAuthSwitch.h"]=]
                  "#include \"${_desktop_header}\"")
    # The desktop profile never starts console token authentication.
    # Kind: port.
    d3_patch_source_lines("X/Client/Console/LobbyService.cpp" [=[    case CONNSTATE_AUTH_START:
    {]=] [=[    case CONNSTATE_AUTH_START:
    {
        Disconnect();
        SetReconnectDelay();
#if 0]=])
    # Kind: port.
    d3_patch_source_lines("X/Client/Console/LobbyService.cpp" [=[            m_eConnectionState = CONNSTATE_AUTH_PENDING;
        }
        break;]=] [=[            m_eConnectionState = CONNSTATE_AUTH_PENDING;
        }
#endif
        break;]=])
    # Kind: port.
    d3_patch_source_lines("X/Client/Console/LobbyService.cpp" [=[void LobbyServiceInternal::RunTokenAuthentication_Internal()
{]=] [=[void LobbyServiceInternal::RunTokenAuthentication_Internal()
{
#if 0]=])
    # Kind: port.
    d3_patch_source_lines("X/Client/Console/LobbyService.cpp" [=[        m_bRunningTokenAuthentication = TRUE;
    }
}]=] [=[        m_bRunningTokenAuthentication = TRUE;
    }
#endif
}]=])

    # Grab-to-bite summons an intermediate actor before copying the victim's
    # appearance. A missing actor, invalid spawn point or stale target must
    # not dereference an invalid ACD or leave a victim hidden/immobilized.
    # Kind: port.
    d3_patch_source_lines("X/Server/Powers/SpellEffect.cpp"
        [=[        SNO snoActor = GlobalSNOGet(GLOBALSNO_MONSTER_WIZARD_MIRROR_IMAGE);
        ActorCommonData & tACDTarget = ACDGet(idACDTargetSwungAt);]=]
        [=[        SNO snoActor = GlobalSNOGet(GLOBALSNO_MONSTER_WIZARD_MIRROR_IMAGE);
        ActorCommonData * ptACDTarget = ACDTryToGet(idACDTargetSwungAt);
        if (snoActor == SNO_NONE || !ptACDTarget)
            return;
        ActorCommonData & tACDTarget = *ptACDTarget;]=])
    # Kind: port.
    d3_patch_source_lines("X/Server/Powers/SpellEffect.cpp"
        [=[        WeaponClass eWeaponClass = tACDTarget.GetWeaponClassForAnim(NULL);
        ActorCommonData & tACDClone = ACDGet(idACDClone);
        tACDClone.ChangeActor(tACDTarget.GetActorSNO());]=]
        [=[        ActorCommonData * ptACDClone = ACDTryToGet(idACDClone);
        if (!ptACDClone)
            return;
        ActorCommonData & tACDClone = *ptACDClone;
        WeaponClass eWeaponClass = tACDTarget.GetWeaponClassForAnim(NULL);
        tACDClone.ChangeActor(tACDTarget.GetActorSNO());]=])

    # The Switch-only neutral effect is not in the PS4 pack, so every scheme
    # shows the PS4's Cross effect. Its picture is repainted as the scheme's
    # own button for Xbox and Switch (src/mods/controller_icons.cpp, issue
    # #120); before, those schemes showed no prompt at all.
    # Kind: port.
    d3_patch_source("X/Client/UserInterface/Interface/UIGame.cpp"
        --replace "BOOL InputPlatformAcceptButtonIsSwapped()$<SEMICOLON>"
                  "#include \"${PROJECT_SOURCE_DIR}/src/host/window.h\"")
    # Kind: port.
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIGame.cpp" [=[                if (!InputPlatformAcceptButtonIsSwapped()) {


                    idEffectGroup = EffectGroupCreateTracked(GlobalSNOGet(GLOBALSNO_EFFECT_GROUP_INTERACT_ICON), tUIRActor.GetRActor(), RACTORID_INVALID, 0, FALSE);



                } else {


                    idEffectGroup = EffectGroupCreateTracked(GlobalSNOGet(GLOBALSNO_EFFECT_GROUP_INTERACT_ICON_NEUTRAL), tUIRActor.GetRActor(), RACTORID_INVALID, 0, FALSE);
                }]=]
        [=[                {
                    const SNO snoPrompt = GlobalSNOGet(GLOBALSNO_EFFECT_GROUP_INTERACT_ICON);
                    if (snoPrompt != SNO_NONE)
                        idEffectGroup = EffectGroupCreateTracked(snoPrompt, tUIRActor.GetRActor(), RACTORID_INVALID, 0, FALSE);
                }]=])

endif()

# Every mod below is built in. Its D3_MOD_* option is only where its setting starts: the
# game's Mods menu (F8, or Mods on the main menu) changes the settings while the game runs,
# keeping them in <save>/mods.txt (src/host/mod_settings.cpp). A patched line asks for its
# setting each time it runs, with d3_mod_on/d3_mod_has/d3_mod_float (src/compat/d3_mod_settings.h),
# or, for what the game sets up only as it starts, the d3_mod_start_* value.

# D3_MOD_RUN_SPEED=2 makes heroes walk, run and sprint at twice the game's speed (setting
# run_speed; a hero takes it on entering a game).
set(D3_MOD_RUN_SPEED "" CACHE STRING "Mod: multiply the heroes' movement speed by this number (empty: unchanged)")
if(D3_MOD_RUN_SPEED AND NOT D3_MOD_RUN_SPEED MATCHES "^[0-9]+(\\.[0-9]+)?$")
    message(FATAL_ERROR "D3_MOD_RUN_SPEED must be a number, got '${D3_MOD_RUN_SPEED}'")
endif()

# Unlimited resource (setting unlimited_resource): skills cost heroes nothing from their
# resource pools (src/mods/cheats.cpp, D3ModUnlimitedResource; issue 69). The spend is still
# healed from and counted, so effects on resource spent keep working.
# Kind: mod.
d3_patch_source("X/Common/ActorCommonData.cpp"
    --replace "    if (flAmountToSpend > flOldValue)"
              "    bool D3ModUnlimitedResource(void)$<SEMICOLON> const bool bD3Free = bIsPlayer && D3ModUnlimitedResource()$<SEMICOLON>@D3_PATCH_NEWLINE@    if (!bD3Free && flAmountToSpend > flOldValue)"
    --replace "    ResourceAttributeSetFloat(ATTRIBUTE_RESOURCE_CUR, flOldValue - flAmountToSpend, eType)$<SEMICOLON>"
              "    if (!bD3Free) ResourceAttributeSetFloat(ATTRIBUTE_RESOURCE_CUR, flOldValue - flAmountToSpend, eType)$<SEMICOLON>")

# Huge pickup radius (setting huge_pickup_radius, issue 173): the Gold Pickup Radius reads 10
# billion yards where the game picks things up (src/mods/cheats.cpp, D3ModPickupRadius).
# Kind: mod.
d3_patch_source_lines("X/Common/ActorCommonData.cpp"
    [=[    const WorldDistance wdPickupRadius = pdefGlobal->ptServerData->flBaseGoldPickupRadius + AttributesGetFloat(FastAttribKey(ATTRIBUTE_GOLD_PICKUP_RADIUS));]=]
    [=[    float D3ModPickupRadius(float flRadius);
    const WorldDistance wdPickupRadius = pdefGlobal->ptServerData->flBaseGoldPickupRadius + D3ModPickupRadius(AttributesGetFloat(FastAttribKey(ATTRIBUTE_GOLD_PICKUP_RADIUS)));]=])

# D3_MOD_RENDER_SIZE=2560x1440 draws the game at that size instead of the Switch's docked
# 1600x900 (setting render_size, at the next start). The window shows whatever size is
# drawn, scaled to fit. The game gives its screen-sized buffers a fixed budget, sized for
# 1600x900; src/mods/settings_game.cpp raises it in proportion to the pixels (and for the
# Shadows option below).
set(_default_render_size "")
if(D3_NO_SWITCH AND D3_MOD_LOOSE_FILES)
    # The PS4-only font pack supplies a 1080-line set, not the Switch's 900-line set.
    set(_default_render_size "1920x1080")
endif()
set(D3_MOD_RENDER_SIZE "${_default_render_size}" CACHE STRING "Mod: the size the game draws at, as WIDTHxHEIGHT (empty: 1600x900)")
if(D3_MOD_RENDER_SIZE AND NOT D3_MOD_RENDER_SIZE MATCHES "^([0-9]+)x([0-9]+)$")
    message(FATAL_ERROR "D3_MOD_RENDER_SIZE must look like 2560x1440")
endif()
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/settings_game.cpp")
# Text is drawn from ready-made font sets, one per display height. The Switch's data holds
# the 900-line set (and a 720-line one) but none for 1080 or 2160 lines, so at another size
# no text would appear: keep the 900-line set. The PS4 pack's fonts (d3_ps4_pack_fonts,
# src/mods/loose_files.cpp) have the PS4's 1080- and 2160-line sets for some languages, so
# in those the game picks its own.
if(NOT (D3_NO_SWITCH AND D3_MOD_LOOSE_FILES))
    set(_switch_fonts "*d3_mod_start_str(\"render_size\")")
    if(D3_MOD_LOOSE_FILES OR D3_PS4_PACK)
        string(APPEND _switch_fonts " && !d3_ps4_pack_fonts()")
        # Kind: mod.
        d3_patch_source_lines("X/Client/Definitions/FontDefinition.cpp"
            "static uint32 sFontConsoleGetResolutionFlags() {"
            "extern \"C\" int d3_ps4_pack_fonts(void);\nstatic uint32 sFontConsoleGetResolutionFlags() {")
    endif()
    # Kind: mod.
    d3_patch_source("X/Client/Definitions/FontDefinition.cpp"
        --replace "dwResolutionFlags = 1 << FCR_2160P_BIT;" "dwResolutionFlags = 1 << (${_switch_fonts} ? FCR_900P_BIT : FCR_2160P_BIT);"
        --replace "dwResolutionFlags = 1 << FCR_1080P_BIT;" "dwResolutionFlags = 1 << (${_switch_fonts} ? FCR_900P_BIT : FCR_1080P_BIT);")
endif()

# Pipelines made ahead (Metal only): each shader pass is told to the renderer as it is loaded
# (src/mods/shader_passes.cpp, docs/SHADERS.md).
if(APPLE AND NOT D3_MAC_VULKAN AND NOT D3_DEDICATED_PROBE AND NOT D3_HEADLESS_HOST)
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/shader_passes.cpp")
endif()

# D3_MOD_GRAPHICS (setting graphics): picture improvements, comma-separated. Anisotropic,
# TextureDetail and Sharpen are the renderer's (src/gfx/metal/nvn_metal.mm); these change
# the game, at the next start:
#   Shadows      the shadow map is 2048 texels a side instead of the Switch's 1024, so
#                shadows have sharper edges (the shader's size constant keeps its ratio,
#                twice the map's). The shadow_size setting (Video page's Shadow detail)
#                picks 1024, 2048 or 4096 over it (D3ModShadowSize, settings_game.cpp);
#                4096 takes 320 MB: the Switch's shadows use two 16-bit colour targets;
#   Reflections  the game's reflection setting, which the Switch build hard-codes to off,
#                is on, as on PC (water reflecting the scene). Not yet seen on water.
# Ambient occlusion (SSAO) is not offered: the game can be made to draw it, but the
# Switch's material shaders were built without reading it, so nothing changes.
set(D3_MOD_GRAPHICS "" CACHE STRING "Mod: picture improvements (Anisotropic, TextureDetail, Sharpen, Shadows, Reflections; comma-separated); empty for off")
string(REPLACE "," ";" _gfx_options "${D3_MOD_GRAPHICS}")
# Kind: mod.
d3_patch_source("X/Client/Definitions/PreferencesDefinition.cpp"
    --replace "    case SHADOWPREF_HIGH_SOFT:" "    case SHADOWPREF_HIGH_SOFT: { int D3ModShadowSize()$<SEMICOLON> return D3ModShadowSize() * 2$<SEMICOLON> }"
    --replace "int32 VideoPrefs::GetReflectionQuality() const {"
              "int32 VideoPrefs::GetReflectionQuality() const { if (d3_mod_start_has(\"graphics\", \"Reflections\")) return REFLECTION_QUALITY_MAX$<SEMICOLON>")

# D3_MOD_FILTERS: picture filters (colour looks, vignette, grain, colour fringing, scanlines,
# pixel art, tilt-shift, ambient occlusion, fog, outlines, the Darkening of Tristram's retro
# look, MetalFX upscaling), chosen in the Mods menu (the filter_* settings). src/mods/filters.cpp
# is called once the 3D picture is in the swap chain and before the HUD is drawn, and the
# Metal renderer draws the filters.
set(D3_MOD_FILTERS "" CACHE STRING "Mod: picture filters (unused: they are chosen in the game's Mods menu)")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/filters.cpp")

# light_shadows (setting): lights such as spell effects and torches cast short shadows, drawn by the
# renderer from the depth buffer before the see-through effects (src/mods/light_shadows.cpp).
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/light_shadows.cpp")

# D3_MOD_FXAA (setting fxaa, on unless set empty or 0): the game's own anti-aliasing, the
# console FXAA pass PostFXFSAA runs over the 3D picture every frame. Off, the picture goes to
# the window texture as drawn: sharper, with jagged edges, as with MSAA (setting msaa, which
# the Vulkan renderer draws, src/gfx/vulkan/nvn_vulkan.cpp) or a big render size it needs
# no smoothing after.
set(D3_MOD_FXAA "1" CACHE STRING "Mod: the game's FXAA; 1 for on (the default), empty or 0 for off")
# Kind: mod.
d3_patch_source("X/Client/PostFX.cpp"
    --replace "    snoFXAASource = tRWindow.GetDefaultColorTarget()$<SEMICOLON>"
              "    snoFXAASource = tRWindow.GetDefaultColorTarget()$<SEMICOLON> { bool D3ModFsr3Active()$<SEMICOLON> if (!d3_mod_on(\"fxaa\") || D3ModFsr3Active()) return snoFXAASource$<SEMICOLON> }")

list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/fsr3.cpp")

list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/dynamic_res.cpp")

# D3_MOD_CAMERA_DISTANCE=1.5 (setting camera_distance) pulls the in-game camera back to that
# multiple of its normal distance from the hero, along the same line of sight. Only the
# view is moved: the camera position the game keeps for its own follow logic is unchanged.
set(D3_MOD_CAMERA_DISTANCE "" CACHE STRING "Mod: multiply the camera's distance from the hero by this number (empty: unchanged)")
# Zooming in and out while playing (issue #414: keys, wheel, a stick click held with the other
# stick) multiplies it again; src/mods/camera_zoom.cpp.
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/camera_zoom.cpp")
# Shadows, clutter, scene loading and the far plane reach the screen's edges with the camera
# pulled back (issue #496); src/mods/far_detail.cpp.
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/far_detail.cpp")

# D3_MOD_TARGET_MARKER (setting target_marker, issue #55): how the targeted enemy is shown:
# outline (the game's own, also when unset), marker (the local co-op arrow above the target,
# also with one player, and no outline), both, or none. src/mods/target_marker.cpp reads it.
set(D3_MOD_TARGET_MARKER "" CACHE STRING "Mod: how the targeted enemy is shown: outline, marker, both or none (empty: outline)")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/target_marker.cpp")
# The red selection light on a highlighted hostile actor goes with the outline.
# Kind: mod.
d3_patch_source_lines("X/Client/RActors/RActors.cpp"
    "        tRActor.snoIrradianceTexHighlight = GlobalSNOGet(fIsHostile ? GLOBALSNO_SELECTION_HOSTILE_IRRADIANCE_TEXTURE : GLOBALSNO_SELECTION_IRRADIANCE_TEXTURE);"
    "        int D3ModTargetMarker();
        if (!fIsHostile || (D3ModTargetMarker() & 1))
        tRActor.snoIrradianceTexHighlight = GlobalSNOGet(fIsHostile ? GLOBALSNO_SELECTION_HOSTILE_IRRADIANCE_TEXTURE : GLOBALSNO_SELECTION_IRRADIANCE_TEXTURE);")

# D3_MOD_CHASE_CAMERA=1 (setting chase_camera): F4 switches to a camera behind and above the
# hero (a third-person chase view) and back. src/mods/chase_camera.cpp replaces the console
# camera's view once ConsoleViewController has made it; the game's own camera state is left alone.
set(D3_MOD_CHASE_CAMERA "" CACHE STRING "Mod: a chase camera behind the hero on F4; 1 to turn on, empty for off")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/chase_camera.cpp")

# D3_MOD_SEASON=<n> (setting season, at the next start) makes a season active without the
# online service. Normally the season's number and state arrive from the servers; here they
# start out as "season <number>, active", the game is told the season data has arrived, and
# the check made with the server when a seasonal hero is created answers yes.
# Seasonal content repeats every 12 seasons in this version's data (the season cycle
# length in the achievements file); 14 to 40 also pick that season's theme (D3_MOD_THEME=Season).
set(D3_MOD_SEASON "" CACHE STRING "Mod: make this season number active offline (empty: no season)")
if(D3_MOD_SEASON AND NOT D3_MOD_SEASON MATCHES "^[0-9]+$")
    message(FATAL_ERROR "D3_MOD_SEASON must be a season number")
endif()
# D3_MOD_SEASON_ROTATE=<days> (setting season_rotate: 15, 30, 60 or 90) starts a new season
# by itself every so many days, at a start of the game: src/host/mod_settings.cpp moves the
# season setting on before the game reads it (the calendar is in src/host/season_rotation.h).
set(D3_MOD_SEASON_ROTATE "" CACHE STRING "Mod: start a new offline season every this many days (empty: off)")
if(D3_MOD_SEASON_ROTATE AND NOT D3_MOD_SEASON_ROTATE MATCHES "^[0-9]+$")
    message(FATAL_ERROR "D3_MOD_SEASON_ROTATE must be a number of days")
endif()
set(_season "d3_mod_start_int(\"season\", 0)")
# Kind: port.
d3_patch_source("X/Common/OnlineService/OnlineService.cpp"
    --replace "DEFAULT_SEASON_NUM = 1$<SEMICOLON>" "DEFAULT_SEASON_NUM = ${_season} > 0 ? ${_season} : 1$<SEMICOLON>"
    --replace "DEFAULT_SEASON_STATE = 0$<SEMICOLON>" "DEFAULT_SEASON_STATE = ${_season} > 0 ? 1 : 0$<SEMICOLON>")
# Kind: port.
d3_patch_source("X/Client/Console/LobbyService.cpp"
    --replace "blz::atomic_bool sbSeasonsInitialized(false)$<SEMICOLON>" "blz::atomic_bool sbSeasonsInitialized(${_season} > 0)$<SEMICOLON>"
    --replace "::execute>(pfnCallback, FALSE))$<SEMICOLON>" "::execute>(pfnCallback, ${_season} > 0 ? TRUE : FALSE))$<SEMICOLON>")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/season_cache.cpp")
# Convert a hero between seasonal and non-seasonal (setting season_convert, issue #463): the
# main menu acts on the request for the hero it shows (src/mods/season_convert.inc). With one
# stash for both sides (setting stash_shared, issue #462) the main menu also moves seasonal
# stash items into the non-seasonal stash (src/mods/shared_stash.cpp); out of a game, so no
# hero has the stash loaded. It also turns the chosen season themes on, so that it lists them
# before the first game (src/mods/theme.cpp, issue #537).
# Kind: mod.
d3_patch_source("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp"
    --replace "} }@D3_PATCH_NEWLINE@namespace UIMainMenu { namespace Console {@D3_PATCH_NEWLINE@"
              "} }@D3_PATCH_NEWLINE@#include \"${PROJECT_SOURCE_DIR}/src/mods/season_convert.inc\"@D3_PATCH_NEWLINE@void D3ModSharedStashMerge()$<SEMICOLON>@D3_PATCH_NEWLINE@void D3ModThemeMenu()$<SEMICOLON>@D3_PATCH_NEWLINE@namespace UIMainMenu { namespace Console {@D3_PATCH_NEWLINE@"
    --replace "    UpdateLogoText()$<SEMICOLON>@D3_PATCH_NEWLINE@"
              "    UpdateLogoText()$<SEMICOLON> ::D3ModThemeMenu()$<SEMICOLON> ::D3ModSeasonConvertUpdate()$<SEMICOLON> if (!::Console::Screens::IsModalDialogVisible() && !::Console::Screens::IsScreenTransitioning()) ::D3ModSharedStashMerge()$<SEMICOLON>@D3_PATCH_NEWLINE@")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/shared_stash.cpp")
# The conversion carries the hero's Kanai's Cube powers to its new side of the account.
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/season_convert.cpp")
# Starting a seasonal game warns that players not signed in online miss the leaderboards;
# offline there are none, so the check is skipped.
# Kind: port.
d3_patch_source("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp"
    --replace "                !sVerifyAllLocalPlayersSignedInOnline(nProfileUserIdx))"
              "                ${_season} <= 0 && !sVerifyAllLocalPlayersSignedInOnline(nProfileUserIdx))")
set(_d3_leaderboards_open [=[(::Console::GamerProfile::IsSignedInOnline(::Console::GamerProfile::GetPrimaryProfileUserIndex()) || (::Console::Online::IsSeasonsInitialized() && OnlineService::GetSeasonState() == OnlineService::SEASON_STATE_ACTIVE))]=])
# Kind: port.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp" [=[    case OPTION_LEADERBOARDS:
        if (eMenuLevel == MenuLevel::MORE)
        {
            if (::Console::GamerProfile::IsSignedInOnline(::Console::GamerProfile::GetPrimaryProfileUserIndex()))]=] "    case OPTION_LEADERBOARDS:
        if (eMenuLevel == MenuLevel::MORE)
        {
            if ${_d3_leaderboards_open}")
# Kind: port.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp" [=[        case OPTION_LEADERBOARDS:
        {
            if (::Console::GamerProfile::IsSignedInOnline(::Console::GamerProfile::GetPrimaryProfileUserIndex()))]=] "        case OPTION_LEADERBOARDS:
        {
            if ${_d3_leaderboards_open}")
set(_d3_lb_offline "if (!GamerProfile::IsSignedInOnline(nUserIndex)) { ProcessLeaderboardResults(nUserIndex, pfnCallback, LeaderboardResult::FAILED_NOT_CONNECTED, blz::vector<LeaderboardStatsInfo>())$<SEMICOLON> return$<SEMICOLON> }")
foreach(_read ReadStatsByEntityId ReadStatsByPivot ReadStatsByRank ReadMetadata)
    # Kind: port.
    d3_patch_source("X/Client/Console/LobbyService.cpp"
        --replace "    ScopedNetworkThreadLock tLock$<SEMICOLON>@D3_PATCH_NEWLINE@    LobbyService::Get(nUserIndex)->Leaderboard${_read}("
                  "    ${_d3_lb_offline}@D3_PATCH_NEWLINE@    ScopedNetworkThreadLock tLock$<SEMICOLON>@D3_PATCH_NEWLINE@    LobbyService::Get(nUserIndex)->Leaderboard${_read}(")
endforeach()
# Kind: port.
d3_patch_source("X/Client/Console/LobbyService.cpp"
    --replace "    BatchResults * ptBatcher = new BatchResults(nUserIndex, pfnCallback)$<SEMICOLON>"
              "    ${_d3_lb_offline}@D3_PATCH_NEWLINE@    BatchResults * ptBatcher = new BatchResults(nUserIndex, pfnCallback)$<SEMICOLON>")

# D3_MOD_EXIT_GAME (on unless set OFF) adds Exit Game to the bottom of the main menu, so
# the game can be left from full screen. The Switch build has an unused entry for this,
# "Quit Demo" for store demo units, already with an "Are you sure you want to quit?" box:
# the patch shows it on the main menu, labels it with the PC's "Exit Game" text, and makes
# OK send the exit request that closing the window sends (src/nn/oe/oe.cpp), so the hero
# is saved before the game ends.
option(D3_MOD_EXIT_GAME "Mod: an Exit Game entry on the main menu" ON)
if(D3_MOD_EXIT_GAME)
    message(STATUS "Mod: Exit Game on the main menu")
    # Kind: mod.
    d3_patch_source("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp"
        --replace "        return nItem == OPTION_CONTINUE$<SEMICOLON>"
                  "        return nItem == OPTION_CONTINUE$<SEMICOLON> } if (nItem == OPTION_QUIT_DEMO) { return eMenuLevel == MenuLevel::MAIN$<SEMICOLON>"
        --replace "case OPTION_QUIT_DEMO: return StringListFetch(\"ConsoleDemo:QuitDemo\")$<SEMICOLON>"
                  "case OPTION_QUIT_DEMO: return StringListFetch(\"H2OLayout:ExitGame\")$<SEMICOLON>"
        --replace "void sOnQuitDemoWarningAccepted(int32 nControllerIndex, const UIID &)"
                  "extern \"C\" void D3ModRequestExit()$<SEMICOLON> void sOnQuitDemoWarningAccepted(int32 nControllerIndex, const UIID &)"
        --replace "    ::Console::Screens::OpenToScreen(29, FALSE, nControllerIndex, FALSE)$<SEMICOLON>"
                  "    D3ModRequestExit()$<SEMICOLON>")
endif()

# "Mods" on the main menu, below Options, opens the mod categories (Options' Mods pages). The
# dev menu (src/mods/designer_menu.inc) keeps its old slot above Exit Game, now called
# "Designer Menu": the unused Help entry (OPTION_HELP), with Install (OPTION_INSTALL) for Mods.
# F8 opens the dev menu too, in a game.
# Kind: mod.
d3_patch_source("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp"
    --replace "    case OPTION_HELP: return StringListFetch(\"Console:Help\")$<SEMICOLON>"
              "    case OPTION_HELP: return D3UiLocalize(\"Designer Menu\")$<SEMICOLON> case OPTION_INSTALL: return D3UiLocalize(\"Mods\")$<SEMICOLON>"
    --replace "    case OPTION_QUIT_DEMO:@D3_PATCH_NEWLINE@    case OPTION_HELP:@D3_PATCH_NEWLINE@"
              "    case OPTION_QUIT_DEMO:@D3_PATCH_NEWLINE@"
    --replace "    case OPTION_UNLOCK_FULL_GAME:@D3_PATCH_NEWLINE@    case OPTION_IMPORT_SAVE:"
              "    case OPTION_HELP: return eMenuLevel == MenuLevel::MAIN && d3_mod_menu_ready()$<SEMICOLON>@D3_PATCH_NEWLINE@    case OPTION_INSTALL: return eMenuLevel == MenuLevel::MAIN$<SEMICOLON>@D3_PATCH_NEWLINE@    case OPTION_UNLOCK_FULL_GAME:@D3_PATCH_NEWLINE@    case OPTION_IMPORT_SAVE:"
    --replace "        if (ItemShouldBeVisible(eMenuLevel, nItem))"
              "        if (nItem == OPTION_QUIT_DEMO && ItemShouldBeVisible(eMenuLevel, OPTION_HELP)) m_menuItems.push_back((int)OPTION_HELP)$<SEMICOLON> if (nItem != OPTION_HELP && nItem != OPTION_INSTALL && ItemShouldBeVisible(eMenuLevel, nItem))"
    --replace "            m_menuItems.push_back((int)nItem)$<SEMICOLON>"
              "            m_menuItems.push_back((int)nItem)$<SEMICOLON> if (nItem == OPTION_OPTIONS && ItemShouldBeVisible(eMenuLevel, OPTION_INSTALL)) m_menuItems.push_back((int)OPTION_INSTALL)$<SEMICOLON>"
    # Reuse the original Help and Install cases: Help is the Designer Menu (dev menu),
    # Install is Mods.
    --replace "        case OPTION_HELP:@D3_PATCH_NEWLINE@        case OPTION_INSTALL:@D3_PATCH_NEWLINE@            break$<SEMICOLON>"
              "        case OPTION_HELP: { d3_mod_open_menu(nControllerIndex)$<SEMICOLON> break$<SEMICOLON> }@D3_PATCH_NEWLINE@        case OPTION_INSTALL: { D3ModOpenModsMenu(nControllerIndex, 0)$<SEMICOLON> break$<SEMICOLON> }@D3_PATCH_NEWLINE@"
    --replace "    case OPTION_INSTALL: return StringListFetch(\"Console:Install\")$<SEMICOLON>"
              "    // OPTION_INSTALL is the Mods entry on the main menu."
    --replace "    case OPTION_QUIT_DEMO:@D3_PATCH_NEWLINE@    case OPTION_INSTALL:@D3_PATCH_NEWLINE@        break$<SEMICOLON>"
              "    case OPTION_QUIT_DEMO:@D3_PATCH_NEWLINE@        break$<SEMICOLON>")

# The mods' settings use the game's own Options menu widgets (#10): its lists, checkboxes and
# left/right selectors. The pages are opened from the main/pause menu's Mods entry, not from
# Options' first list (src/mods/options_page.inc, which is appended).
set(_options "X/Client/UserInterface/Console/UIConsoleOptionsDataSource.cpp")
# B on a class's page ("Mods: Classes", then Crusader) goes back to the classes, not to the
# first list.
set(_options_screen "X/Client/UserInterface/Console/UIConsoleOptions.cpp")

# D3_MOD_HIDE_ONLINE_ENTRIES (on unless set OFF): the main menu leaves out the entries that need
# Nintendo's store or Blizzard's servers, which this build has neither of: "Pre-order Diablo IV"
# (OPTION_UNK_11, which opens the store) and "Connect to Diablo servers" (OPTION_CONNECT_DEMONWARE).
# The in-game pause menu leaves out its own "Connect to Diablo servers" (CONNECT_DEMONWARE) too.
# Network Options, which chooses Local Communication for LAN play, stays.
option(D3_MOD_HIDE_ONLINE_ENTRIES "Mod: hide the main and pause menus' store and server entries" ON)
if(D3_MOD_HIDE_ONLINE_ENTRIES)
    message(STATUS "Mod: no store or server entries on the main or pause menu")
    # Kind: mod.
    d3_patch_source("X/Client/UserInterface/Console/UIConsoleMainMenu.cpp"
        # Before the switch, so it builds whether or not the decomp's switch has this case.
        --replace "    MenuLevel eMenuLevel,@D3_PATCH_NEWLINE@    int32 nItem)@D3_PATCH_NEWLINE@{"
                  "    MenuLevel eMenuLevel,@D3_PATCH_NEWLINE@    int32 nItem)@D3_PATCH_NEWLINE@{ if (nItem == OPTION_UNK_11) return FALSE$<SEMICOLON>"
        --replace "::Console::Online::LobbyService::ShouldShowReconnectOption(nProfileUserIdx))"
                  "FALSE)")
endif()

# D3_MOD_NO_SAFE_ZONE (on unless set OFF): the UI uses the whole window. Safe Zone (how much of
# a TV's picture the UI keeps inside, 3% each side by default) is for TVs that overscan;
# a monitor shows every pixel. The margins read as none, Video options no longer lists the
# setting, and the first start goes straight to brightness, without the Safe Zone step.
option(D3_MOD_NO_SAFE_ZONE "Mod: the UI uses the whole window, with no Safe Zone setting" ON)
if(D3_MOD_NO_SAFE_ZONE)
    message(STATUS "Mod: no Safe Zone")
    # Kind: mod.
    d3_patch_source("X/Client/UserInterface/UI.cpp"
        --replace "    return Rect2D(tVideoPrefs.flSafeZoneLeft, tVideoPrefs.flSafeZoneTop, 1.0f - tVideoPrefs.flSafeZoneRight, 1.0f - tVideoPrefs.flSafeZoneBottom)$<SEMICOLON>"
                  "    return Rect2D(0.0f, 0.0f, 0.0f, 0.0f)$<SEMICOLON>")
endif()

# D3_MOD_NAME_ENTRY (on unless set OFF): hero names are typed in the game, as on the PC,
# in place of the Switch's on-screen keyboard (src/mods/name_entry.cpp). The game's request
# for text opens its own OK/Cancel dialog with the PC's text field added, holding the
# suggested name; the keyboard types into it. The answer goes back through the keyboard's
# own queued callback. Off, the name is D3_HERO_NAME or "Hero" (src/nn/swkbd/).
option(D3_MOD_NAME_ENTRY "Mod: type hero names in the game" ON)
if(D3_MOD_NAME_ENTRY)
    message(STATUS "Mod: hero names typed in the game")
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/name_entry.cpp")
endif()

# D3_MOD_ONLINE_MENU (on unless set OFF; needs D3_MOD_NAME_ENTRY): Network Settings lists
# the online servers this copy knows, "Add online server", "Remove an online server" and
# Local Communication, in place of Blizzard's Online (src/mods/online_menu.cpp,
# docs/ONLINE.md). Adding asks for the address and the passcode; the game checks them with
# the server, keeps them in servers.txt in the save folder, and switches to Local
# Communication, which then lists that server's game.
option(D3_MOD_ONLINE_MENU "Mod: pick online servers in Network Settings" ON)
if(D3_MOD_ONLINE_MENU AND NOT D3_MOD_NAME_ENTRY)
    message(STATUS "Mod: online servers menu is off (it needs D3_MOD_NAME_ENTRY)")
elseif(D3_MOD_ONLINE_MENU)
    message(STATUS "Mod: online servers in Network Settings")
    # Kind: mod.
    d3_patch_source("X/Client/UserInterface/Console/UIConsoleNetworkOptionsNX64.cpp"
        --replace "namespace UINetworkOptions {"
                  "void D3OnlineMenuOpen()$<SEMICOLON> int D3OnlineMenuItemCount()$<SEMICOLON> int D3OnlineMenuIconKind(int)$<SEMICOLON> void D3OnlineMenuLabel(int, CRefString &)$<SEMICOLON> int D3OnlineMenuSelectedIndex(int)$<SEMICOLON> int D3OnlineMenuState(int)$<SEMICOLON> bool D3OnlineMenuAccept(int32, int)$<SEMICOLON> void D3OnlineMenuStart()$<SEMICOLON> namespace Console { namespace Online { void RefreshAdHocList()$<SEMICOLON> } }@D3_PATCH_NEWLINE@namespace UINetworkOptions {"
        --replace "        return NetworkState_Num$<SEMICOLON>"
                  "        return D3OnlineMenuItemCount()$<SEMICOLON>"
        --replace "        switch ( nIndex )"
                  "        switch ( D3OnlineMenuIconKind( nIndex ) )"
        --replace "        CRefString sLabel( CRefString().Format( \"%s %s\", sIcon.str(), sText.str() ) )$<SEMICOLON>"
                  "        D3OnlineMenuLabel( nIndex, sText )$<SEMICOLON> CRefString sLabel( CRefString().Format( \"%s %s\", sIcon.str(), sText.str() ) )$<SEMICOLON>"
        --replace "    sgtNetworkOptionsData.nOpeningControllerIndex = nControllerIndex$<SEMICOLON>"
                  "    D3OnlineMenuOpen()$<SEMICOLON> sgtNetworkOptionsData.nOpeningControllerIndex = nControllerIndex$<SEMICOLON>"
        --replace "    tListBox.SetSelectedIndex( nSelectedIndex )$<SEMICOLON>"
                  "    tListBox.SetSelectedIndex( D3OnlineMenuSelectedIndex( eState == ::Console::Online::PARTY_ADHOC ) )$<SEMICOLON>"
        --replace "    if ( tListBox.GetSelectedIndex() != -1 && ::Console::Online::PartyIsInParty() )"
                  "    if ( D3OnlineMenuAccept( nControllerIndex, tListBox.GetSelectedIndex() ) ) { SoundManager::PlaySound( GlobalSNOGet( GLOBALSNO_SOUND_SELECT_GENERIC ), cgtPSODefaults )$<SEMICOLON> CloseNetworkOptions()$<SEMICOLON> D3OnlineMenuStart()$<SEMICOLON> return$<SEMICOLON> }@D3_PATCH_NEWLINE@    if ( tListBox.GetSelectedIndex() != -1 && ::Console::Online::PartyIsInParty() )"
        --replace "        const ::Console::Online::PartyOnlineState eNewState = tListBox.GetSelectedIndex()"
                  "        const ::Console::Online::PartyOnlineState eNewState = D3OnlineMenuState( tListBox.GetSelectedIndex() )"
        --replace "        if ( ( eNewState == ::Console::Online::PARTY_ADHOC ) == bWasLocal )"
                  "        if ( ( eNewState == ::Console::Online::PARTY_ADHOC ) == bWasLocal && ( ::Console::Online::RefreshAdHocList(), TRUE ) )"
        --replace "}  // namespace UINetworkOptions"
                  "}  // namespace UINetworkOptions@D3_PATCH_NEWLINE@// Local Communication, which now asks the server chosen (src/mods/online_menu.cpp).@D3_PATCH_NEWLINE@void D3OnlineUseLocalCommunication() { if ( ::Console::Online::PartyGetOnlineState() == ::Console::Online::PARTY_ADHOC ) { ::Console::Online::RefreshAdHocList()$<SEMICOLON> } else { ::Console::Online::PartySwitchOnlineState( ::Console::Online::PARTY_ADHOC )$<SEMICOLON> } if ( GameIsStartUp() ) { UIMainMenu::Console::RefreshMainMenu( FALSE )$<SEMICOLON> } UIPartyDisplay::Console::RefreshPartyDisplay()$<SEMICOLON> UIPartyDisplay::Console::RefreshFriendsDisplay()$<SEMICOLON> }")
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/online_menu.cpp")
endif()

# D3_MOD_PS4_LAN (on in builds with Switch data unless set OFF; needs the online servers
# menu): "LAN Play (PS4)" in Network Settings, off at every start until it is chosen there
# (D3_PS4_LAN=1 chooses it for tests). The game has the PS4's LAN play, which the Switch
# version switches off; chosen, it is on again with the PS4's title number, discovery port,
# online states and messages, over real sockets that only reach the LAN
# (src/nn/socket/ps4_lan.cpp). Not chosen, every change below does what the game did.
# PS4-only builds have it when set up with the console's own formats (D3_CONSOLE_FORMATS,
# cmake/Decomp.cmake); with the desktop v1 formats they would send heroes and accounts the PS4
# cannot read, so they do not.
include(CMakeDependentOption)
cmake_dependent_option(D3_MOD_PS4_LAN "Mod: LAN play with a PS4" ON
    "D3_MOD_ONLINE_MENU;D3_MOD_NAME_ENTRY;NOT D3_NO_SWITCH OR D3_CONSOLE_FORMATS" OFF)
if(D3_MOD_PS4_LAN)
    message(STATUS "Mod: LAN play with a PS4")
    target_compile_definitions(d3_decomp_flags INTERFACE D3_MOD_PS4_LAN=1)
    set_source_files_properties("${PROJECT_SOURCE_DIR}/src/nn/socket/ps4_lan.cpp" PROPERTIES COMPILE_DEFINITIONS D3_MOD_PS4_LAN=1)
    set(_online "X/Client/Console/Online.cpp")
    set(_party "X/Client/Console/ConsoleParty.cpp")
    foreach(_file "${_party}" "X/Client/Network/Client.cpp")
        # Kind: mod.
        d3_patch_source_lines("${_file}" [=[#include "../../Common/WorldPlace.h"]=] [=[#include "../../Common/WorldPlace.h"
#include <stdio.h>
extern "C" int d3_ps4_lan_active(void);]=])
    endforeach()
    set(_codec "X/Common/Networking/ByteswapMessage.cpp")
    set(_messages "X/Client/Console/ConsolePartyMessages.cpp")
    # Kind: mod.
    d3_patch_source("X/Client/UserInterface/Console/UIConsoleNetworkOptionsNX64.cpp"
        --append "// LAN Play (PS4) was chosen (src/mods/online_menu.cpp)."
        --append "void D3OnlineUsePs4Lan() { ::Console::Online::PartySwitchOnlineState( ::Console::Online::PARTY_LAN )$<SEMICOLON> if ( GameIsStartUp() ) { UIMainMenu::Console::RefreshMainMenu( FALSE )$<SEMICOLON> } UIPartyDisplay::Console::RefreshPartyDisplay()$<SEMICOLON> UIPartyDisplay::Console::RefreshFriendsDisplay()$<SEMICOLON> }")
endif()

# D3_MOD_CONTROLLER_ICONS=<Auto|Xbox|PlayStation|Switch> (setting controller_icons, at the
# next start; Auto unless set empty) picks the controller scheme and shows Xbox or
# PlayStation buttons in the game's prompts for those. Auto follows the first pad attached
# at start; D3_CONTROLLER_SCHEME or controller.txt in the save folder (switch, xbox,
# playstation, auto) overrides it when the game starts. The Xbox and PlayStation schemes
# confirm with the bottom button (src/host/window.cpp). The game's sheet of button pictures
# has only the Switch's; as it loads, src/mods/controller_icons.cpp paints the buttons over
# them: the texture loader says which texture is loading, and the GPU copy hands the mod the
# texels before they are flushed. From the PS4's data (D3_NO_SWITCH) it draws nothing: the
# PS4's archives have Blizzard's own PS4 and Xbox One sheets, and the image look-up points
# the prompts at the scheme's. Empty leaves the Switch's buttons and layout.
set(D3_MOD_CONTROLLER_ICONS "Auto" CACHE STRING "Mod: controller buttons (Auto, Xbox, PlayStation or Switch); empty for the Switch's only")
if(D3_MOD_CONTROLLER_ICONS AND NOT D3_MOD_CONTROLLER_ICONS MATCHES "^(Auto|Xbox|PlayStation|Switch)$")
    message(FATAL_ERROR "D3_MOD_CONTROLLER_ICONS must be Auto, Xbox, PlayStation or Switch")
endif()
# The skill bar's and skills screen's button under each skill: the Switch's button map names
# the Switch's own pictures, which the formatted text then swaps again as if Xbox-named, so
# the bottom and right buttons came out the wrong way round there (issue #28). The mod gives
# the text the Xbox names instead, as every other prompt is written (src/mods/controller_icons.cpp).
# Kind: mod.
d3_patch_source("X/Client/Definitions/ControllerSchemeDefinition.cpp"
    --replace "    CRefString result = InputButtonFindActionIconName(eButton, fLabelVersion, ptPlayer)$<SEMICOLON>"
              "    CRefString result = InputButtonFindActionIconName(eButton, fLabelVersion, ptPlayer)$<SEMICOLON> { const char * D3ModIconsActionName(const char *)$<SEMICOLON> if (const char * szXbox = D3ModIconsActionName(result.str())) result = szXbox$<SEMICOLON> }")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/controller_icons.cpp")
# Controller button remapping (issue #39; settings controls, controls_p2..4, from the Options
# menu's "Mods: Controls"): the control scheme's defaults for the potion, target lock, Town
# Portal and skill slots come from src/mods/controls.cpp, per player, so the game's prompts
# follow. The menus' own buttons (arBindings) are left alone. The skill bar's button under
# each skill is asked for by the skill's slot, not by the button the slot started on.
set(_scheme "X/Client/Definitions/ControllerSchemeDefinition.cpp")
# Kind: mod.
d3_patch_source_lines("${_scheme}" [=[static const InputButton cgtDefaultSkillBindings[6] = { 0, 7, 2, 3, 1, 6 };]=]
                      [=[static const InputButton cgtDefaultSkillBindings[6] = { 0, 7, 2, 3, 1, 6 }; int D3ModControlsButton(int, int, int);  // src/mods/controls.cpp
static inline int sD3ModController(const Player * ptPlayer) { return ptPlayer ? ptPlayer->nControllerIndex : -1; }]=])
# Kind: mod.
d3_patch_source_lines("${_scheme}" [=[    InputButton eBinding = cgtPotionQuickUseDefault;
    if (ptPlayer && ptPlayer->snoControllerBinding != SNO_NONE)]=] [=[    InputButton eBinding = D3ModControlsButton(sD3ModController(ptPlayer), 0, cgtPotionQuickUseDefault);
    if (ptPlayer && ptPlayer->snoControllerBinding != SNO_NONE)]=])
foreach(_binding "cgtPotionQuickUseDefault|0" "cgtTownPortalDefault|2" "cgtTargetLockDefault|1")
    string(REPLACE "|" ";" _binding "${_binding}")
    list(GET _binding 0 _default)
    list(GET _binding 1 _what)
    # Kind: mod.
    d3_patch_source_lines("${_scheme}" "        InputButton eBinding = ${_default};
        Player * ptControllingPlayer = PlayerGetByControllerIndex(tInput.tBufControllerData.nControllerIndex);"
        "        Player * ptControllingPlayer = PlayerGetByControllerIndex(tInput.tBufControllerData.nControllerIndex);
        InputButton eBinding = D3ModControlsButton(ptControllingPlayer ? ptControllingPlayer->nControllerIndex : tInput.tBufControllerData.nControllerIndex, ${_what}, ${_default});")
endforeach()
# Kind: mod.
d3_patch_source_lines("${_scheme}" [=[            if (cgtDefaultSkillBindings[i] == eInputButton)]=]
                      [=[            if (D3ModControlsButton(sD3ModController(ptPlayer), 10 + i, cgtDefaultSkillBindings[i]) == eInputButton)]=])
# Kind: mod.
d3_patch_source_lines("${_scheme}" [=[    return cgtDefaultSkillBindings[nSlot];]=]
                      [=[    return D3ModControlsButton(sD3ModController(ptPlayer), 10 + nSlot, cgtDefaultSkillBindings[nSlot]);]=])

list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/controls.cpp")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/switch_pages.cpp")
# The Whimsyshire steed (setting whimsy_steed, at the next start) recolours the Crusader's
# Steed Charge textures through the same hook (src/mods/steed.cpp).
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/steed.cpp")
# Hide buff transformations (setting hide_buff_looks, issue #360): Wrath of the Berserker,
# Akarat's Champion, Vengeance, Epiphany and Archon don't change how heroes look. Their look
# switch is not added to a hero's actor (src/mods/buff_looks.cpp says which looks are theirs).
# Kind: mod.
d3_patch_source_lines("X/Client/RActors/RActors.cpp"
    [=[    int32 nLookOverrideCount;
    // bump the reference count for this look]=]
    [=[    int D3ModHideBuffLook(unsigned int nLookHash, int bPlayer); if (D3ModHideBuffLook(nLookHash, ACDIsPlayer(ptRActor->idACD))) return; int32 nLookOverrideCount;
    // bump the reference count for this look]=])
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/buff_looks.cpp")

# From the PS4's data, Options > Controller opens the PS4's own controller screen: the
# Switch's screen is there too, but not its controller pictures
# (src/mods/controller_layout.cpp).
if(D3_NO_SWITCH)
    foreach(_line 1984 2288)
        # Kind: mod.
        d3_patch_source_lines("X/Client/UserInterface/UI.cpp"
            "#line ${_line}\n                { SNOFileLookupGUID(UI_SNO, \"ConsoleControllerLayout_NX64\"), FALSE, FALSE },"
            "#line ${_line}\n                { [] { SNO D3ModControllerLayoutSNO(); return D3ModControllerLayoutSNO(); }(), FALSE, FALSE },")
    endforeach()
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/controller_layout.cpp")
endif()

# D3_MOD_CHEATS=1 (setting cheats) puts F1 (the hero to the level cap) and F2 (100 paragon
# levels) on the keyboard. The Mods menu's Cheats page works either way (src/mods/cheats.cpp).
# The server's update calls it once per update, right after the game's own Lua scripts, so
# it runs on the server's thread like a quest script.
set(D3_MOD_CHEATS "" CACHE STRING "Mod: the cheat keys F1 (level cap) and F2 (+100 paragon); 1 to turn on, empty for off")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/language_packs.cpp")
# The settings and overlay menus' strings in the game's text language (src/mods/localization.h).
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/localization.cpp")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/cheats.cpp")
# Fixed monster levels per zone (setting zone_levels, issue 511).
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/zone_levels.cpp")
# Mod scripts (issue 73): players' Lua scripts in <save>/scripts, run from the cheats' server
# update (src/mods/scripts.cpp, docs/mods/SCRIPTS.md). The examples in docs/scripts/ are built
# in as text, written to <save>/scripts/examples/ the first time the folder is made.
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/scripts.cpp")
# Statistics (issue 442): lifetime counts per hero for the F10 overlay's Statistics page, fed by
# patches to SGameStats.cpp, SPlayer.cpp and the Lua script files, updated from the cheats'
# server update (src/mods/stats.cpp, docs/mods/STATISTICS.md).
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/stats.cpp")
file(GLOB _script_examples CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/docs/scripts/*.lua")
list(SORT _script_examples)
set(_script_examples_inc "// Made by cmake/DecompSources.cmake from docs/scripts/*.lua.\n")
foreach(_example IN LISTS _script_examples)
    get_filename_component(_example_name "${_example}" NAME)
    file(READ "${_example}" _example_text)
    string(APPEND _script_examples_inc "{\"${_example_name}\", R\"D3LUA(${_example_text})D3LUA\"},\n")
endforeach()
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/generated/scripts")
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/scripts/script_examples.inc" CONTENT "${_script_examples_inc}" @ONLY)
# Switch cheat codes the player supplies, matched to the mods above (issue 69).
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/cheat_codes.cpp")

# Developer starts (src/mods/dev.cpp), which the release still has the code for, at the
# next start: D3_MOD_LOAD_WORLD=<world name> (setting load_world) skips the menus and starts a
# local game in that world with a developer account, as Blizzard's developer builds could;
# D3_MOD_BLIZZCON=1 (setting blizzcon) starts the BlizzCon demo (level-70 demo heroes,
# straight into a Greater Rift), as -blizzcon does. The demo's title screen loads fewer UI
# files than 2.7.7's game screens need, so it is given the usual set.
set(D3_MOD_LOAD_WORLD "" CACHE STRING "Mod: start straight into this world (an SNO name); empty for the menus")
set(D3_MOD_BLIZZCON "" CACHE STRING "Mod: the BlizzCon demo; 1 to turn on, empty for off")
# D3_MOD_DEV_TOOLS=1 (setting dev_tools): F5 the screenshot camera, F6 the target's internal
# name, F7 the controller view, developer views the game still draws once switched on; F9 a
# free camera. F8 opens the Mods menu either way.
set(D3_MOD_DEV_TOOLS "" CACHE STRING "Mod: developer views on F5-F7 and a free camera on F9; 1 to turn on, empty for off")
# D3_PS4_PACK: parts of the PS4 pack (Textures, Video, Sound, Fonts, comma-separated), which the
# build makes with tools/ps4/ps4pack.py from your own copy of the PS4 release in D3_PS4_DIR
# (the folder holding its CPKs/, or one holding the base game's and the update's folders;
# game/ps4 when empty). The Loose Files mod reads the pack, so
# it is turned on. The pack itself is made in CMakeLists.txt, once the save folder is known.
set(D3_PS4_PACK "" CACHE STRING "Mod: the PS4 pack's parts (Textures, Video, Sound, Fonts; comma-separated), from your own PS4 copy; empty for none")
set(D3_PS4_DIR "" CACHE PATH "Your PS4 copy for D3_PS4_PACK: the folder holding CPKs/, or one holding the base game and update folders; empty for game/ps4")
if(D3_PS4_PACK AND NOT D3_MOD_LOOSE_FILES)
    message(STATUS "Mod: the PS4 pack turns on loose game data files")
    set(D3_MOD_LOOSE_FILES 1 CACHE STRING "Mod: read game data files from <save folder>/loose before the archives; 1 to turn on, empty for off" FORCE)
endif()
if(TRUE)
    # Kind: mod.
    d3_patch_source("X/Client/UserInterface/UI.cpp"
        --replace "        if (CmdLineGetParams()->tBitArray.Test(CMDLINE_BLIZZCON_BIT))"
                  "        if (!d3_mod_start_on(\"blizzcon\") && CmdLineGetParams()->tBitArray.Test(CMDLINE_BLIZZCON_BIT))")
    # Photo mode's pictures are stitched from tiles, so the colour-correction pass, whose
    # saturation texture darkens the edges of the screen, is skipped while one is taken,
    # as Blizzard's own tiled screenshots skipped it (APP_DRAW_HIGH_RES_SCREENSHOT_BIT).
    # Kind: mod.
    d3_patch_source("X/Client/PostFX.cpp"
        --replace "enum { POSTFX_ENABLE_HDR_BIT = 0, POSTFX_ENABLE_COLOR_CORRECTION_BIT = 1 }$<SEMICOLON>"
                  "enum { POSTFX_ENABLE_HDR_BIT = 0, POSTFX_ENABLE_COLOR_CORRECTION_BIT = 1 }$<SEMICOLON> bool D3ModPhotoPlainColor()$<SEMICOLON>"
        # sFXPassEnabled's test, anchored on the line end and the brace below it so that it
        # matches both the decomp's one-line form and its split form (decomp PR 119).
        --replace "!AppDrawFlagIsSet(APP_DRAW_HIGH_RES_SCREENSHOT_BIT))@D3_PATCH_NEWLINE@                {"
                  "!AppDrawFlagIsSet(APP_DRAW_HIGH_RES_SCREENSHOT_BIT) && !D3ModPhotoPlainColor())@D3_PATCH_NEWLINE@                {"
        --replace "    if ((ptFXGlobals->dwFlags & (1 << POSTFX_ENABLE_COLOR_CORRECTION_BIT)) && !AppDrawFlagIsSet(APP_DRAW_HIGH_RES_SCREENSHOT_BIT))"
                  "    if ((ptFXGlobals->dwFlags & (1 << POSTFX_ENABLE_COLOR_CORRECTION_BIT)) && !AppDrawFlagIsSet(APP_DRAW_HIGH_RES_SCREENSHOT_BIT) && !D3ModPhotoPlainColor())")
    # The red outline around the monster the hero targets (PostFXHighlight, issue #55): the
    # highlighted shapes are blurred across, then down (3 bilinear taps, the middle one and one
    # 1.2 texels each side), and the blur is drawn where the shapes are not.
    #  - The PS4's shader files for those blurs ("PostFX Highlight Horizontal/Vertical
    #    Blur_con_ppc") pair a vertex program that adds the first tap's offset to the texture
    #    coordinate it hands on (as the Switch's does, whose pixel program samples the three
    #    coordinates it is given) with a pixel program that adds all three offsets to that
    #    coordinate again (as the PS4's bloom blur, whose vertex program adds none). With PS4
    #    shaders every sample was 1.2 texels left, then up, so the blur sat 1.2 px right of and
    #    below the shapes: the outline was thick on their bottom and right edges and all but gone
    #    on the top and left. The first tap is now the middle one, with no offset: the PS4's
    #    pair and the Switch's then read the same three places with the same weights (the
    #    pixel programs weigh tap 0 by w.x, tap 1 by w.y and tap 2 by w.z the same way).
    #  - The taps are 1.2 texels whatever the render size, so at 2160 lines the outline was half
    #    as thick on screen as at 1080. They are scaled by the render height over 1080 (never
    #    below 1): the same blur as at 1080p, at the finer resolution.
    foreach(_axis IN ITEMS X Y)
        if(_axis STREQUAL "X")
            set(_uv "flU")
            set(_other "flV")
            set(_old [=[        tFilter.uvSample[0].flU = -(1.0f + flBlurKernelX[0] / flWeight01);
        tFilter.uvSample[0].flV = 0.0f;
        tFilter.uvSample[1].flU = 0.0f;
        tFilter.uvSample[1].flV = 0.0f;
        tFilter.uvSample[2].flU = 1.0f + flBlurKernelX[4] / flWeight34;
        tFilter.uvSample[2].flV = 0.0f;

]=])
        else()
            set(_uv "flV")
            set(_other "flU")
            set(_old [=[        tFilter.uvSample[0].flU = 0.0f;
        tFilter.uvSample[0].flV = -(1.0f + flBlurKernelY[0] / flWeight01);
        tFilter.uvSample[1].flU = 0.0f;
        tFilter.uvSample[1].flV = 0.0f;
        tFilter.uvSample[2].flU = 0.0f;
        tFilter.uvSample[2].flV = 1.0f + flBlurKernelY[4] / flWeight34;

]=])
        endif()
        # (With the blank line after them: sPostFXBlurGaussian5x5 has the same lines, with no
        # blank line after.)
        string(CONFIGURE [=[        // Mod (cmake/DecompSources.cmake, issue #55): tap 0 the middle one, taps 1 and 2 the
        // sides, scaled with the render height. Weights: tap 1 its side's, tap 0 and tap 2
        // theirs over what tap 1 leaves (the pixel program mixes them as (w.x t0 + w.z t2)
        // (1 - w.y) + w.y t1).
        {
            const float flScale = (float)(rectViewport.bottom - rectViewport.top) > 1080.0f ? (float)(rectViewport.bottom - rectViewport.top) / 1080.0f : 1.0f;
            flBlurWeights[0] = flBlurKernel@_axis@[2] / (1.0f - flWeight01);
            flBlurWeights[1] = flWeight01;
            flBlurWeights[2] = flWeight34 / (1.0f - flWeight01);
            tFilter.uvSample[0].@_uv@ = 0.0f;
            tFilter.uvSample[1].@_uv@ = -(1.0f + flBlurKernel@_axis@[0] / flWeight01) * flScale;
            tFilter.uvSample[2].@_uv@ = (1.0f + flBlurKernel@_axis@[4] / flWeight34) * flScale;
            tFilter.uvSample[0].@_other@ = 0.0f;
            tFilter.uvSample[1].@_other@ = 0.0f;
            tFilter.uvSample[2].@_other@ = 0.0f;
        }

]=] _new @ONLY)
        # Kind: port.
        d3_patch_source_lines("X/Client/PostFX.cpp" "${_old}" "${_new}")
    endforeach()
    # 2.7.7's UI has no PvP health bar (game_dialog_main.HPBar_PVP), which a PvP game type
    # builds its bars from; the usual bar is used instead.
    # Kind: port.
    d3_patch_source("X/Client/UserInterface/Interface/UIGame.cpp"
        --replace "GameTypeIsPvP() ? \"Game:game_dialog_main.HPBar_PVP\" : \"Game:game_dialog_main.HPBar\""
                  "\"Game:game_dialog_main.HPBar\"")
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/dev.cpp")
endif()

# Discord presence (setting discord; src/mods/presence.cpp, src/host/discord.cpp): the hero's
# level and class on the player's Discord profile, through the Discord program on their
# computer. D3ModDevToolsUpdate calls the mod once per input update. It needs a Discord
# application's id (D3_MOD_DISCORD_APP, setting discord_app); D3_MOD_DISCORD_IMAGE names an
# image uploaded to that application, shown beside the text.
set(D3_MOD_DISCORD 1 CACHE STRING "Mod: Discord presence through the Discord program; 1 for on, empty for off")
set(D3_MOD_DISCORD_APP "" CACHE STRING "Mod: the Discord application id the presence shows under (empty: no presence)")
set(D3_MOD_DISCORD_IMAGE "" CACHE STRING "Mod: the name of an image uploaded to that Discord application, shown beside the presence")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/presence.cpp")

# D3_MOD_LOOSE_FILES=1 reads game data files from <save folder>/loose (or D3_SNO_DIR) before
# the archives (src/mods/loose_files.cpp): a file there replaces the game's copy, and new ones
# named in its index.txt are added to the game's file list. tools/port10 makes such files from
# the 1.0 PC release's PvP arenas. Each file the game opens is first looked for in the folder.
set(D3_MOD_LOOSE_FILES "" CACHE STRING "Mod: read game data files from <save folder>/loose before the archives; 1 to turn on, empty for off")
if(D3_MOD_LOOSE_FILES)
    message(STATUS "Mod: loose game data files")
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/loose_files.cpp")
endif()

# D3_MOD_MOUSE=1 (setting mouse) lets the mouse play alongside the controller
# (src/mods/mouse.cpp): it selects and presses menu entries and dialog buttons, and walks the
# hero toward the pointer. Each input update first hands the window's mouse events to the mod,
# after the Options page's "Mods: Keyboard and mouse" checks whether a key was chosen
# (src/mods/options_page.inc).
set(D3_MOD_MOUSE "" CACHE STRING "Mod: mouse input alongside the controller; 1 to turn on, empty for off")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/mouse.cpp")
# PC-style controls and HUD (setting pc_controls, issue #116, src/mods/pc_controls.cpp): the PC
# game's keys and mouse buttons, and their names on the skill bar. Called next to the Mouse mod.
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/pc_controls.cpp")

# Mods that use the shared hooks (src/mods/hooks.cpp) add their name to this list.
set(D3_SHARED_HOOKS VENDOR CORRUPT THEME EVENTS WORLDBOSS PVP)
if(D3_MOD_LOOSE_FILES)
    list(APPEND D3_SHARED_HOOKS LOOSE)  # strings: the ported arenas' names
endif()

# D3_MOD_HIDEOUT=1 (setting hideout, at the next start) builds a place of the player's own with a
# town's services from the player's own data (src/mods/hideout.cpp). It is built in wherever the
# Loose Files mod is, whose hooks open the files it makes. A scene it copies shows the map
# picture of the scene it was made from, which the game finds by name, and needs the same files
# loaded (the game keeps a list for each of its own), or its ground is not drawn. The waypoint maps
# get a place for it. D3_MOD_HIDEOUT_HOME=1 (setting hideout_home) has town portals lead there.
set(D3_MOD_HIDEOUT "" CACHE STRING "Mod: a hideout with a town's services; 1 to turn on, empty for off")
set(D3_MOD_HIDEOUT_HOME "" CACHE STRING "Mod: town portals lead to the hideout; 1 to turn on, empty for off")
if(D3_MOD_LOOSE_FILES)
    list(APPEND D3_SHARED_HOOKS HIDEOUT)  # strings: the area's name
    # Kind: mod.
    d3_patch_source("X/Client/RActors/RActors.cpp"
        --replace "    return ActGetWaypointByLevelArea(snoLevelArea, FALSE)$<SEMICOLON>"
                  "    int32 D3ModHideoutWaypoint(SNO, int32)$<SEMICOLON> return D3ModHideoutWaypoint(snoLevelArea, ActGetWaypointByLevelArea(snoLevelArea, FALSE))$<SEMICOLON>")
    # What is in Act VI, where another act has its bounties.
    # Kind: mod.
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
        [=[CRefString UIWaypointMap::GetBountyTooltipTextForAct( Act eAct )
{


    CRefString usTip;
]=]
        [=[CRefString D3ModZoneList();
CRefString UIWaypointMap::GetBountyTooltipTextForAct( Act eAct )
{
    if ( (int32)eAct == 500 )
    {
        return D3ModZoneList();
    }

    CRefString usTip;
]=])
    # Kind: port.
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
        [=[    tOverlayWindow.SetTextureFrame( CRefString().Format( szTextureBase, eAct / 100 + 1 ) );]=]
        [=[    tOverlayWindow.SetTextureFrame( CRefString().Format( szTextureBase, (int32)eAct == 500 ? 0 : eAct / 100 + 1 ) );  // Act VI's: the world's]=])
    # Kind: port.
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
        [=[    CRefString sTitle;
    if ( GameIsOpenWorld() )
    {
        sTitle = StringListFetch( CRefString()]=]
        [=[    CRefString sTitle;
    if ( (int32)eAct == 500 )
    {
        sTitle = D3UiLocalize("Act VI");
    }
    else if ( GameIsOpenWorld() )
    {
        sTitle = StringListFetch( CRefString()]=])
    # Kind: mod.
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
        [=[void UIWaypointMap::SetupWorldControls(
    Player * ptPlayerViewing)
{]=]
        [=[int D3ModZoneMapActs();

// The world map's place for Act VI, which is made when it is first wanted.
static void sD3ModActSix()
{
    const UIID idSix = UIIDCreateFromParent( UIWND_WAYPOINTMAP_WORLDMAP, ".Act6Open" );
    const bool bWanted = D3ModZoneMapActs() > 5;
    if ( !bWanted )
    {
        if ( UI_TestID( idSix ) )
        {
            UI_DeleteControl( idSix, TRUE );
        }
        return;
    }
    if ( UI_TestID( idSix ) )
    {
        return;
    }
    UIControlSourceKey tSource( SNOName( UI_SNO, "ConsoleWaypointMap_Act" ).snoHandle, "WaypointMap_Act_main" );
    UIWindow * ptSix = (UIWindow *)UI_CreateControlFromTemplate( tSource, DynamicControlCreationParams( "Act6Open", UIWND_WAYPOINTMAP_WORLDMAP ), NULL );
    if ( !ptSix )
    {
        return;
    }
    Vector2D vecTL, vecDim;
    UI_GetWindowFromID( UIIDCreateFromParent( UIWND_WAYPOINTMAP_WORLDMAP, ".Act1Open" ) ).GetRelativePosition( vecTL, vecDim );
    vecTL.x = 470;
    vecTL.y = 440;
    ptSix->SetRelativePosition( vecTL, vecDim );
    // An act's picture has its number, so this has a town's: in a button of its own, as it is
    // wider, with its ribbon where the others' is.
    UIButton & tName = UI_GetButtonFromID( UIIDCreateFromParent( ptSix->GetID(), ".LayoutRoot.Name" ) );
    tName.SetText( D3UiLocalize("Act VI"), FALSE );
    tName.SetAllTextureFrames( ImageTextureFrame() );
    UIButton & tTown = UI_GetButtonFromID( UIIDCreateFromParent( ptSix->GetID(), ".LayoutRoot.Town" ) );
    tTown.SetText( "", FALSE );
    tTown.SetTextureFrame( BS_NORMAL, "UI:Console_WaypointMap_ButtonTownUp" );
    tTown.SetTextureFrame( BS_MOUSEOVER, "UI:Console_WaypointMap_ButtonTownDown" );
    tTown.GetRelativePosition( vecTL, vecDim );
    vecTL.x -= vecDim.x * 0.3f;
    vecTL.y += vecDim.y * 0.35f;
    vecDim.x *= 1.6f;
    vecDim.y *= 1.04f;
    tTown.SetRelativePosition( vecTL, vecDim );
    tTown.SetActive( TRUE );
}

void UIWaypointMap::SetupWorldControls(
    Player * ptPlayerViewing)
{
    sD3ModActSix();]=])
    foreach(_window "CRefString().Format( \".Act%dOpen\", i + 1 )" "CRefString().Format( \"Act%dOpen\", i + 1 )")
        # Kind: mod.
        d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
            "    for ( int32 i = 0; i < 5; i++ )
    {
        Act eAct = ActEnumFromActIndex( i );
        CRefString sActWindow = ${_window};"
            "    for ( int32 i = 0; i < D3ModZoneMapActs(); i++ )
    {
        Act eAct = i == 5 ? (Act)500 : ActEnumFromActIndex( i );
        CRefString sActWindow = ${_window};")
    endforeach()
    # Kind: port.
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
        [=[    tBountyRewardWindow.SetActive( GameIsOpenWorld() );

    if ( GameIsOpenWorld() )]=]
        [=[    tBountyRewardWindow.SetActive( GameIsOpenWorld() && (int32)eAct != 500 );

    if ( GameIsOpenWorld() && (int32)eAct != 500 )]=])
    # Kind: port.
    d3_patch_source_lines("X/Client/UserInterface/Interface/UIWaypointMapCommon.cpp"
        [=[void UIWaypointMap::UpdateBountyOverlay( Player * ptPlayerViewing, Act eAct, BOOL bHighlightBountyRewards )
{]=]
        [=[void UIWaypointMap::UpdateBountyOverlay( Player * ptPlayerViewing, Act eAct, BOOL bHighlightBountyRewards )
{
    if ( (int32)eAct == 500 )
    {
        return;
    }]=])
    # Kind: mod.
    d3_patch_source_lines("X/Server/Powers/SpellEffect.cpp"
        [=[    if (snoHub == SNO_NONE)]=]
        [=[    SNO D3ModHideoutHome(SNO, const ActorCommonData &);
    snoHub = D3ModHideoutHome(snoHub, *ptACDOwner);
    if (snoHub == SNO_NONE)]=])
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/hideout.cpp" "${PROJECT_SOURCE_DIR}/src/mods/hideout_builder.cpp")
endif()

# D3_MOD_VENDOR=1 (setting vendor, at the next start) puts Deckard Cain back in New Tristram
# as a vendor of custom legendary gems, each with an extra power that fires every so many
# kills (src/mods/vendor.cpp). Heroes holding those gems need the mod on to load.
set(D3_MOD_VENDOR "" CACHE STRING "Mod: Deckard Cain sells custom gems in New Tristram; 1 to turn on, empty for off")
# Kind: mod.
d3_patch_source("X/Common/ActorInventory.cpp"
    --replace "    if (bNPC && bMerchant)"
              "    BOOL D3ModVendorIsMerchantActor(const ActorCommonData &)$<SEMICOLON> if ((bNPC && bMerchant) || D3ModVendorIsMerchantActor(tACD))")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/vendor.cpp")
# 2.7.7's jewel upgrade takes the item's owner as well; 2.6.2's does not.
file(READ "${_src}/X/Server/SItems.cpp" _sitems)
string(FIND "${_sitems}" "SItemUpgradeJewel(ActorCommonData & tACDItem, int32 nUpgradeRanks, ActorCommonData & tACDOwner)" _owner)
if(_owner GREATER -1)
    set_source_files_properties("${PROJECT_SOURCE_DIR}/src/mods/vendor.cpp" PROPERTIES COMPILE_DEFINITIONS D3_VENDOR_UPGRADE_HAS_OWNER=1)
endif()

# D3_MOD_EXCLUSIVES=1 (setting exclusives) turns on the two PlayStation-only Reaper of Souls
# extras the Switch data still holds (src/mods/exclusives.cpp): the Last of Us rift population
# joins the Nephalem Rift roll, and Guise of the Colossi is unlocked for transmog.
set(D3_MOD_EXCLUSIVES "" CACHE STRING "Mod: PlayStation exclusives (the Last of Us rift, Guise of the Colossi); 1 to turn on, empty for off")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/exclusives.cpp")

# Rift maps (issue 507, settings rift_maps_off, grift_maps_off and grift_maps_on, chosen on the
# Mods menu): which maps Nephalem and Greater Rifts can use, set on the rift tables' weights
# before a rift is made (src/mods/rift_maps.cpp, patch in DungeonFinderDefinition.cpp.patch).
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/rift_maps.cpp")

# D3_MOD_EDITION_COSMETICS=1 (setting edition_cosmetics) learns the wings, pets and portrait
# frames the other console editions kept for themselves, when a hero joins a game (the call is in
# the SHero.cpp patch above; src/mods/edition_cosmetics.cpp).
set(D3_MOD_EDITION_COSMETICS "" CACHE STRING "Mod: other editions' wings, pets and portrait frames; 1 to turn on, empty for off")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/edition_cosmetics.cpp")

# Kind: mod.
d3_patch_source_lines("X/Common/ActorInventory.cpp" [=[int32 ACDInventoryGetNumUnlockedStashTabs(ActorCommonData & tACDPlayer)
{
    return MAX_STASH_TABS_CONSOLE;]=] [=[int32 ACDInventoryGetNumUnlockedStashTabs(ActorCommonData & tACDPlayer)
{
    { const int nD3ModTabs = d3_mod_int("stash_tabs", 0); if (nD3ModTabs > MAX_STASH_TABS_CONSOLE) return nD3ModTabs < 100 ? nD3ModTabs : 100; }
    return MAX_STASH_TABS_CONSOLE;]=])
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/unlocks.cpp")
# Bigger stash past the PC's 13 tabs (issue #451): the stash's grid, which every player's
# inventory is made with, is 100 tabs (7,000 squares) high instead of 13, whatever the setting:
# it must not change while a game runs, and a smaller grid would delete saved items past its
# end. The width stays 7, so saved positions keep their meaning. How much of it a hero can use
# is still ATTRIBUTE_SHARED_STASH_SLOTS (the stash_tabs setting raises it, src/mods/unlocks.cpp).
# Kind: mod.
d3_patch_source("X/Common/ActorInventory.cpp"
    --replace "    case SLOT_PLAYER_SHARED_STASH: tSize.Set(7, 10 * MAX_STASH_TABS)$<SEMICOLON> break$<SEMICOLON>"
              "    case SLOT_PLAYER_SHARED_STASH: tSize.Set(7, 10 * 100)$<SEMICOLON> break$<SEMICOLON>")

# Kind: mod.
d3_patch_source_lines("X/Common/ActorInventory.cpp"
    [=[        ACDID idACDHireling = PlayerGetHireling(tPlayer.idPlayerACD);
        ActorCommonData * ptACDHireling = ACDTryToGet(idACDHireling);
        if (ptACDHireling)
        {
            if (ptACDHireling->dwFlags & (1 << ACD_QUEUE_INVENTORY_EQUIPMENT_OR_SKILL_CHANGED_BIT))
            {
                sACDInventoryHandleEquipmentOrSkillChanges(*ptACDHireling);
            }


            if (ptACDHireling->dwFlags & (1 << ACD_QUEUE_SKILL_CHANGED_BIT))
            {
                sACDInventoryHandleSkillChanges(*ptACDHireling);
            }
        }]=]
    [=[        int arnD3Followers[8];
        const int nD3Followers = D3ModFollowersList((int)(tPlayer.idPlayerACD), arnD3Followers, 8);
        for (int iD3Follower = 0; iD3Follower < nD3Followers; iD3Follower++)
        {
        ACDID idACDHireling = (ACDID)arnD3Followers[iD3Follower];
        ActorCommonData * ptACDHireling = ACDTryToGet(idACDHireling);
        if (ptACDHireling)
        {
            if (ptACDHireling->dwFlags & (1 << ACD_QUEUE_INVENTORY_EQUIPMENT_OR_SKILL_CHANGED_BIT))
            {
                sACDInventoryHandleEquipmentOrSkillChanges(*ptACDHireling);
            }


            if (ptACDHireling->dwFlags & (1 << ACD_QUEUE_SKILL_CHANGED_BIT))
            {
                sACDInventoryHandleSkillChanges(*ptACDHireling);
            }
        }
        }]=])
# When several followers leave at once, a game script fades some of them out (FadeOut), which tells the
# client to keep the body and let it fade. The client never fades a follower, so the body stayed
# standing there for good. A follower's body goes away with it.
# Kind: port.
d3_patch_source_lines("X/Client/RActors/RActors.cpp"
    [=[        if (tACD.AttributesGetInt(FastAttribKey(ATTRIBUTE_DELETED_ON_SERVER)) == 1)]=]
    [=[        if (tACD.AttributesGetInt(FastAttribKey(ATTRIBUTE_DELETED_ON_SERVER)) == 1 && !ACDIsHireling(tACD))]=])
# An effect whose position is not a number (NaN): the game removes objects placed absurdly far away
# (RActorInternalSetPosition), but NaN passes that check, and the ground lookups then crashed (issue
# #597, see also Scene.cpp.patch). Remove the effect the same way, and log which one it was, as where
# the bad position comes from isn't known. src/mods/bad_positions.cpp writes the log.
# Kind: fix.
d3_patch_source_lines("X/Client/RActors/RActors.cpp"
    [=[            RActorSnapToPosition(ptRActor, wpActor, SSCENEID_INVALID, ptDefActor, ptACD);]=]
    [=[            if (wpActor.x != wpActor.x || wpActor.y != wpActor.y || wpActor.z != wpActor.z) { void D3ModLogBadPosition(int, int, int); ParticleSystem * ptBad = ParticleSystemTryToGet(ptRActor->ptParticleParams->idParticleSystem); D3ModLogBadPosition((int)ptRActor->snoActor, ptBad ? (int)ptBad->snoParticle : -1, (int)ptRActor->ptParticleParams->eType); RActorFlagForDeletion(ptRActor); } else RActorSnapToPosition(ptRActor, wpActor, SSCENEID_INVALID, ptDefActor, ptACD);]=])
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/bad_positions.cpp")
# Follower screen: in the ring of slots, the triggers switch which follower it shows (and dresses).
# Kind: mod.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleFollower.cpp"
    [=[void PlayerFollowerScreen::HandleButtonInput(const int32 nControllerIndex, const InputButton eInputButton)]=]
    [=[// The handler runs on every frame a trigger is held (it also scrolls text): one switch a press.
// Cleared in OnUpdate once the trigger is up.
static BOOL s_bD3LEFTTriggerUsed;
static BOOL s_bD3RIGHTTriggerUsed;

static void sD3ModFollowerSpecialIcon(ACDID idACDFollower)
{
    LPCSTR szTextureName = GetFollowerSpecialTextureName(idACDFollower);
    ImageTextureFrame tTexFrame(CRefString().Format("UI:%s", szTextureName));
    ImageTextureFrame tTexFrameSelected(CRefString().Format("UI:%sSelected", szTextureName));
    UIButton & tButton = UI_GetButtonFromID(UIIDCreateFromParent(UIBTN_FOLLOWER_CONSOLE_INVENTORY_SLOT_5, ".LayoutRoot.Button"));
    tButton.SetAllTextureFrames(tTexFrame);
    tButton.SetTextureFrameDisabled(tTexFrame);
    tButton.SetTextureFrame(BS_MOUSEOVER, tTexFrameSelected);
}

void PlayerFollowerScreen::HandleButtonInput(const int32 nControllerIndex, const InputButton eInputButton)]=])
foreach(_d3_trigger LEFT RIGHT)
    if(_d3_trigger STREQUAL "LEFT")
        set(_d3_step -1)
    else()
        set(_d3_step 1)
    endif()
    # Kind: mod.
    d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleFollower.cpp"
        "    case BUTTON_${_d3_trigger}_TRIGGER:"
        "    case BUTTON_${_d3_trigger}_TRIGGER:
        if (m_eState == SELECTING_RING && D3ModFollowersNext((int)GetPlayer()->idPlayerACD, ${_d3_step}) != 0)
        {
            if (s_bD3${_d3_trigger}TriggerUsed)
                break;
            s_bD3${_d3_trigger}TriggerUsed = TRUE;
            D3ModFollowersCycle((int)GetPlayer()->idPlayerACD, ${_d3_step});
            ::Console::UIRActorManager::ForceRActorRecreate();
            SoundManager::PlaySound(GlobalSNOGet(GLOBALSNO_SOUND_SELECT_GENERIC), cgtPSODefaults);
            OnOpen();
            UpdateRingIcons();
            sD3ModFollowerSpecialIcon(PlayerGetHireling(GetPlayer()->idPlayerACD));
            OnRequestedUpdate();
            Refresh();
            break;
        }")
endforeach()
# Kind: port.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleFollower.cpp"
    [=[void PlayerFollowerScreen::OnUpdate()
{]=]
    [=[void PlayerFollowerScreen::OnUpdate()
{
    if (!::Console::ControllerUtils::IsButtonDown(GetControllerIndex(), BUTTON_LEFT_TRIGGER))
        s_bD3LEFTTriggerUsed = FALSE;
    if (!::Console::ControllerUtils::IsButtonDown(GetControllerIndex(), BUTTON_RIGHT_TRIGGER))
        s_bD3RIGHTTriggerUsed = FALSE;]=])
# Kind: mod.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleFollower.cpp"
    [=[            tActionManager.SetAction(::Console::CONTROLLER_INPUT_BUTTON_4, ACTION_DISMISS, StringListFetch("Pets:PetDismiss").str());
        return;]=]
    [=[            tActionManager.SetAction(::Console::CONTROLLER_INPUT_BUTTON_4, ACTION_DISMISS, StringListFetch("Pets:PetDismiss").str());
        const int nD3Previous = D3ModFollowersNext((int)GetPlayer()->idPlayerACD, -1);
        const int nD3Next = D3ModFollowersNext((int)GetPlayer()->idPlayerACD, 1);
        if (nD3Previous != 0 && nD3Next != 0)
        {
            CRefString sD3Previous = UIHireling::GetNameForHirelingClass((HirelingClass)nD3Previous, FALSE);
            CRefString sD3Next = UIHireling::GetNameForHirelingClass((HirelingClass)nD3Next, FALSE);
            tActionManager.SetAction(::Console::CONTROLLER_INPUT_LEFT_TRIGGER, ACTION_SCROLL_LIST, sD3Previous);
            tActionManager.SetAction(::Console::CONTROLLER_INPUT_RIGHT_TRIGGER, ACTION_SCROLL_LIST, sD3Next);
        }
        return;]=])
# Follower screen, issue #235 (a bug in the original game): the first equip lands on row 0 of the
# Equipped list, where the empty placeholder row already sat, so the list sees no selection change
# and the pane keeps showing "No Items". Redraw the pane after both SelectItem calls. Each anchor is
# the SelectItem line alone, so this also builds against a decomp that still carries the old fix.
# Kind: fix.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleFollower.cpp"
    [=[        m_tEquippedView.SelectItem(idEquippedItem);]=]
    [=[        m_tEquippedView.SelectItem(idEquippedItem); m_tEquippedView.ForceUpdate(UIInventory::Console::KEEP_ITEM_SELECTED);]=])
# Kind: fix.
d3_patch_source_lines("X/Client/UserInterface/Console/UIConsoleFollower.cpp"
    [=[    m_tEquippedView.SelectItem(UIInventory::Console::GetEquippedItem(GetPlayer(), GetFilter(), FALSE));]=]
    [=[    m_tEquippedView.SelectItem(UIInventory::Console::GetEquippedItem(GetPlayer(), GetFilter(), FALSE)); m_tEquippedView.ForceUpdate(UIInventory::Console::KEEP_ITEM_SELECTED);]=])
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/followers.cpp")

# Classless hero (always built; setting classless, Mods: Experimental; issue #299). Its patches are
# in patches/ (SkillKitDefinition.cpp, UISkillsConsole.cpp, Powers.cpp, CPlayerInput.cpp).
# Kind: mod.
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/classless.cpp")

# AI heroes (always built; setting ai_heroes, Mods: Experimental; issue #552). Its patches are in
# patches/ (InputNX64.cpp, CPlayerInput.cpp, LocalPlayerClamping.cpp).
# Kind: mod.
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/ai_heroes.cpp")

# Autonomous closed-loop playtest bot (D3_PLAYTEST; issue #574). Off by default, no Mods menu
# entry. Its hook is in patches/X/Client/Input/InputNX64.cpp.patch.
# Kind: mod.
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/playtest.cpp")

# Uncapped blood shards (setting uncapped_blood_shards; issue #357): blood shards have no cap,
# like gold and crafting materials. The game's cap (500 + 10 per solo Greater Rift level, the
# item's stack size) comes from ItemGetMaxStackSize, which every pickup, reward, loot stack and
# the inventory's "shards/cap" text ask; with the setting on it answers 2 billion for blood
# shards (not 0, which some callers read as "doesn't stack"). Turned off, shards above the cap
# are kept, but new ones aren't picked up until the count is back under it. Co-op: the host's
# setting decides what is picked up. The inventory text and the rift end screen are in
# patches/X/Client/UserInterface/Console/.
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    "    uint64 uFinalStackSize = Math::Max(nStackSize, 0);"
    "    if (d3_mod_on(\"uncapped_blood_shards\") && ItemHasLabel(hgbItem.gbid, ITL_BLOODSHARD)) return 2000000000ull; uint64 uFinalStackSize = Math::Max(nStackSize, 0);")

# Partial pickup (setting partial_pickup; issue #392; on unless set empty or 0): when a pickup
# only partly fits, the hero takes what fits and the rest stays on the ground, as on PC. The
# console refuses the whole pickup instead:
#  - Currency with a cap (blood shards: 500 + 10 per solo Greater Rift level): sHandleCurrencyPickup
#    refused any pile that would go over the cap. Now only a hero already at the cap is refused;
#    otherwise sPlayerCurrencyPickup adds up to the cap (it already worked out the remainder, which
#    the console then threw away with the item) and the pile on the ground keeps the remainder.
#  - Stackable items (gems and the like) with a full bag: a stack in the bag with room left is
#    topped up (sStackItems already moves only what fits) and the rest stays on the ground. A free
#    bag square still takes the whole pile first, as before.
# Only items lying on the ground are split; rewards, stash moves and vendor stock behave as before.
# Every way of picking up goes through here: walking over (gold, shards, Auto pickup / Pick up
# everything), pressing to pick up, and the vacuum pickup. Co-op: the host's setting decides.
set(D3_MOD_PARTIAL_PICKUP "1" CACHE STRING "Mod: take what fits of a pickup and leave the rest, as on PC; 1 for on (the default), empty or 0 for off")
# Kind: mod.
d3_patch_source_lines("X/Common/ActorInventory.cpp"
    [=[            if (nCurrencyCap > 0 &&
                nCurrentAmount + nAmountFromItem > nCurrencyCap)]=]
    [=[            if (nCurrencyCap > 0 &&
                nCurrentAmount + nAmountFromItem > nCurrencyCap && !(d3_mod_on("partial_pickup") && tACDItem.IsInWorld() && nCurrentAmount < nCurrencyCap))]=])
# Kind: mod.
d3_patch_source_lines("X/Common/ActorInventory.cpp"
    [=[            nRemainder = sPlayerCurrencyPickup(tACDItem, tACDPlayerPickee, ptPlayer, eCurrencyType, nAmountFromItem, nPersonalCurrencyCap, bPlayEffects, bPickedUpViaCompanion);]=]
    [=[            { int64 nLeft = sPlayerCurrencyPickup(tACDItem, tACDPlayerPickee, ptPlayer, eCurrencyType, nAmountFromItem, nPersonalCurrencyCap, bPlayEffects, bPickedUpViaCompanion); if (ptPlayer->idPlayerACD == tACDPickee.id) nRemainder = nLeft; }]=])
# Kind: mod.
d3_patch_source_lines("X/Common/ActorInventory.cpp"
    [=[    {
        ActorID idActorItem = (ActorID)ACDGetOwner(tACDItem.id);

        ActorDelete(idActorItem);
    }]=]
    [=[    {
        ActorID idActorItem = (ActorID)ACDGetOwner(tACDItem.id); if (nRemainder > 0 && d3_mod_on("partial_pickup") && tACDItem.IsInWorld()) { if (nRemainder >= nAmountFromItem) return PICKUP_RESPONSE_NO_SUITABLE_SLOT_FOUND; tACDItem.SetStackCount((uint64)nRemainder); if (tACDItem.AttributesGetInt(ATTRIBUTE_GOLD) > 0) tACDItem.AttributesSetInt(ATTRIBUTE_GOLD, (int32)nRemainder); return PICKUP_RESPONSE_OK; }

        ActorDelete(idActorItem);
    }]=])
# Kind: mod.
d3_patch_source_lines("X/Common/ActorInventory.cpp"
    [=[    tResult.tNewLocation.pt = cgptNull;
    tResult.tNewLocation.eSlot = SLOT_NONE;
}]=]
    [=[    if (d3_mod_on("partial_pickup") && eInvType == INVENTORY_PLAYER && !bTryStashOnly && tACDItem.IsInWorld() && ItemGetMaxStackSize(tACDItem.hGB, NULL, NULL) > 1 && !ItemIsUnidentified(tACDItem) && ItemGetBindingLevel(tACDItem) != IBL_BOUND_TO_GAME) { IVector2D tSize; ACDInventorySlotGetSize(SLOT_PLAYER_BACKPACK, tSize); IVector2D tPoint; for (tPoint.y = 0; tPoint.y < tSize.y; tPoint.y++) { for (tPoint.x = 0; tPoint.x < tSize.x; tPoint.x++) { const ActorCommonData * ptACDSquare = ACDTryToGet(ACDInventoryGetSquareItem(tACDContainer, SLOT_PLAYER_BACKPACK, tPoint)); if (ptACDSquare && ptACDSquare->hGB.gbid == tACDItem.hGB.gbid && !ItemIsUnidentified(*ptACDSquare) && ItemGetBindingLevel(*ptACDSquare) != IBL_BOUND_TO_GAME && Math::Max<uint64>(1, ptACDSquare->GetStackCount()) < ItemGetMaxStackSize(ptACDSquare->hGB, &tACDContainer, NULL)) { tResult.tNewLocation.eSlot = SLOT_PLAYER_BACKPACK; tResult.tNewLocation.pt = tPoint; tResult.ePickupAction = PICKUP_ACTION_STACK; return; } } } } tResult.tNewLocation.pt = cgptNull;
    tResult.tNewLocation.eSlot = SLOT_NONE;
}]=])

# Any class equips any item (setting any_class_gear; issue #274): every item type carries a
# "usable by" bit per class and per follower. With the setting on, the equip checks skip them so
# a Necromancer can hold a flail and a Templar a bow; level, slot and dual-wield rules stay.
# Only the equip/use checks are patched: ItemMeetsOwnerClassRestrictions itself still drives
# smart loot, class affixes and the "<Class> only" tooltip line. ItemOwnerMeetsRequirements is
# the player's equip check (server, inventory filters, fast equip, mail); ACDInventoryCanUseItem
# the use check; ACDInventoryItemAllowedInSlot the follower one; the armory skips gear it thinks
# the class can't wear when it puts a loadout on. A class with no animation for a weapon type
# plays its nearest one, so some swings look odd. In co-op the host's setting rules.
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp" [=[    PlayerClass ePlayerClass = PlayerGetPlayerClass(tACDOwner.id);
    if (!ItemMeetsOwnerClassRestrictions(tACDItem.hGB.gbid, ePlayerClass, FALSE))
    {
        if (pOutError)
            *pOutError = GAMEERROR_IARESULT_PLAYER_IS_WRONG_CLASS_FOR_ITEM;]=] [=[    PlayerClass ePlayerClass = PlayerGetPlayerClass(tACDOwner.id);
    if (!d3_mod_on("any_class_gear") && !ItemMeetsOwnerClassRestrictions(tACDItem.hGB.gbid, ePlayerClass, FALSE))
    {
        if (pOutError)
            *pOutError = GAMEERROR_IARESULT_PLAYER_IS_WRONG_CLASS_FOR_ITEM;]=])
# Kind: mod.
d3_patch_source_lines("X/Common/ActorInventory.cpp" [=[    PlayerClass ePlayerClass = PlayerGetPlayerClass(tACDUser.id);
    if (!ItemMeetsOwnerClassRestrictions(gbidItem, ePlayerClass, FALSE))
        return FALSE;]=] [=[    PlayerClass ePlayerClass = PlayerGetPlayerClass(tACDUser.id);
    if (!d3_mod_on("any_class_gear") && !ItemMeetsOwnerClassRestrictions(gbidItem, ePlayerClass, FALSE))
        return FALSE;]=])
# Kind: mod.
d3_patch_source_lines("X/Common/ActorInventory.cpp" [=[    if (!ItemUsableByHireling(tACDItem.hGB.gbid, eHireling))
    {
        BOOL fSpecialItem]=] [=[    if (!ItemUsableByHireling(tACDItem.hGB.gbid, eHireling) && !d3_mod_on("any_class_gear"))
    {
        BOOL fSpecialItem]=])

# D3_MOD_BONUS_ITEMS=1 (setting bonus_items) reports the console licences the port cannot check
# (pre-orders, linked Battle.net, Overwatch CE, the 30th anniversary, the Prime Evil Collection,
# the Diablo II: Resurrected and Diablo IV pre-orders), so the game gives their bonus items when a
# hero joins (src/mods/bonus_items.cpp).
set(D3_MOD_BONUS_ITEMS "" CACHE STRING "Mod: console bonus items (pre-order, promotion and add-on rewards); 1 to turn on, empty for off")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/bonus_items.cpp")

# D3_MOD_PVP=1 (setting pvp) stands in for the arena script 2.7.7 no longer ships
# (src/mods/pvp.cpp): the announcer's callouts and the rewards of a PvP game type's match, and
# Griffyth the Warmaster in New Tristram's inn, who trades 100 arena tokens for his treasure class.
set(D3_MOD_PVP "" CACHE STRING "Mod: PvP match announcer, rewards and Griffyth's token trade; 1 to turn on, empty for off")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/pvp.cpp")

# D3_MOD_CORRUPT=1 (setting corrupt, at the next start) adds a "Corrupt" recipe to Kanai's
# Cube (src/mods/corrupt.cpp): a legendary item comes out carrying a random boss's skill,
# which it casts now and then when the hero hits something. The corruption is saved as an
# affix, so heroes holding corrupted items need the mod on to load.
set(D3_MOD_CORRUPT "" CACHE STRING "Mod: Kanai's Cube corrupts items with boss skills; 1 to turn on, empty for off")
# The new recipe's action (40; the game's run to 18) is handled before the switch.
# Kind: mod.
d3_patch_source("X/Server/Crafting/SItemCrafting.cpp"
    --replace "    eFailureError = GAMEERROR_NONE$<SEMICOLON>"
              "    eFailureError = GAMEERROR_NONE$<SEMICOLON> if (eAction == 40) { BOOL D3ModCorruptItem(Player &, const ACDID *, int32, ACDID &, ACDID &, GameError &)$<SEMICOLON> ACDID idKeep = ACDID_INVALID, idNew = ACDID_INVALID$<SEMICOLON> if (!D3ModCorruptItem(tPlayer, aridACDItems.data(), nItemsCount, idKeep, idNew, eFailureError)) return FALSE$<SEMICOLON> tResultsMessage.annItem = ANNFromACD(idNew)$<SEMICOLON> sTransmuteConsumeItems(tPlayer, tTransmuteInventoryFinal, idKeep)$<SEMICOLON> return TRUE$<SEMICOLON> }")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/corrupt.cpp")

# D3_MOD_EVENTS (setting events) turns on events Blizzard's servers ran, comma-separated
# (src/mods/events.cpp): Anniversary (the Darkening of Tristram and the anniversary buff) and
# CowLevel at the next start (they change the defaults of the cvars the lobby would have
# set), the DoubleBloodShards and DoubleRiftKeystones community buffs (through the season
# theme mod), SecretAreas (Development Hell and the Quality Well, two developer joke areas the
# data never spawns), HolidayGifts (the 2022 holiday event's gifts from treasure goblins and
# Greater Rift Guardians, src/mods/holiday_gifts.inc), UdderCowlamity (Kanai's Stomping Grounds
# and the Mysterious Chest all year instead of in March, issue #536), and WorldBoss, our own event (src/mods/worldboss.cpp): every
# D3_MOD_WORLD_BOSS_MINUTES (setting world_boss_minutes) a rift guardian is announced and its
# spot in the hero's area marked on the minimap; it appears when the hero gets there.
set(D3_MOD_EVENTS "" CACHE STRING "Mod: events (Anniversary, CowLevel, DoubleBloodShards, DoubleRiftKeystones, HolidayGifts, SecretAreas, UdderCowlamity, WorldBoss; comma-separated); empty for off")
set(D3_MOD_WORLD_BOSS_MINUTES "10" CACHE STRING "Mod: minutes between world bosses (with D3_MOD_EVENTS=WorldBoss)")
string(REPLACE "," ";" _events "${D3_MOD_EVENTS}")
foreach(_event IN LISTS _events)
    if(NOT _event MATCHES "^(Anniversary|CowLevel|DoubleBloodShards|DoubleRiftKeystones|HolidayGifts|SecretAreas|UdderCowlamity|WorldBoss)$")
        message(FATAL_ERROR "D3_MOD_EVENTS: unknown event '${_event}' (Anniversary, CowLevel, DoubleBloodShards, DoubleRiftKeystones, HolidayGifts, SecretAreas, UdderCowlamity, WorldBoss)")
    endif()
endforeach()
if(D3_MOD_WORLD_BOSS_MINUTES AND NOT D3_MOD_WORLD_BOSS_MINUTES MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR "D3_MOD_WORLD_BOSS_MINUTES must be a whole number of minutes, got '${D3_MOD_WORLD_BOSS_MINUTES}'")
endif()
# Kind: mod.
d3_patch_source("X/Common/OnlineService/OnlineService.cpp"
    --replace "DEFAULT_ANNIVERSARY_EVENT_STATUS = -1$<SEMICOLON>"
              "DEFAULT_ANNIVERSARY_EVENT_STATUS = d3_mod_start_has(\"events\", \"Anniversary\") ? 1 : -1$<SEMICOLON>")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/events.cpp" "${PROJECT_SOURCE_DIR}/src/mods/worldboss.cpp")

# D3_MOD_RIFT_CLOSE=5 (setting rift_close) shortens the 30-second countdown after a Nephalem
# Rift is closed to that many seconds (1 to 30; empty or 0 keeps the game's 30). The adventure
# mode conductor's script both shows the countdown and waits it out from one number, which
# src/mods/rift_close.cpp changes as the script loads, so it applies from the next game.
set(D3_MOD_RIFT_CLOSE "" CACHE STRING "Mod: seconds a closed Nephalem Rift stays open, 1 to 30 (empty: the game's 30)")
if(D3_MOD_RIFT_CLOSE AND (NOT D3_MOD_RIFT_CLOSE MATCHES "^[0-9]+$" OR D3_MOD_RIFT_CLOSE GREATER 30))
    message(FATAL_ERROR "D3_MOD_RIFT_CLOSE must be a number of seconds from 0 to 30, got '${D3_MOD_RIFT_CLOSE}'")
endif()
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/rift_close.cpp")

# D3_MOD_THEME (setting theme) turns on a season theme offline (src/mods/theme.cpp). 2.7.7's
# themes are community buffs that Blizzard's lobby switched on from its Config.txt; the value
# is the list of buff names it would have sent (CommunityBuff<Name> "1"), comma-separated, e.g.
# "SoulShards" or "ShadowClones,FourthKanaisCubeSlot". "Season" stands for the theme of the
# season D3_MOD_SEASON makes active (a table in theme.cpp); "Pick" starts with none. The
# buffs apply to every hero. The Mods menu switches it while the game runs, to any season's.
set(D3_MOD_THEME "" CACHE STRING "Mod: season theme (community buff names, comma-separated, Season, or Pick); empty for off")
if(D3_MOD_THEME AND NOT D3_MOD_THEME MATCHES "^[A-Za-z0-9]+(,[A-Za-z0-9]+)*$")
    message(FATAL_ERROR "D3_MOD_THEME must be buff names separated by commas, got '${D3_MOD_THEME}'")
endif()
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/theme.cpp")

# D3_MOD_CHALLENGE (setting challenge) turns on challenge rifts offline (src/mods/challenge.cpp).
# The game fetched each week's challenge from Blizzard's storage as two files; this reads them
# from a folder instead: $D3_CHALLENGE_DIR, else <game folder>/rift_data. The value is "rotate"
# (each challenge in the folder in turn, moving on when one is completed) or the number of
# one challengerift_NN.dat to always play. Rewards earned offline are tagged with the
# season, as they are online, so seasonal heroes find the reward chest.
set(D3_MOD_CHALLENGE "" CACHE STRING "Mod: challenge rifts offline from files: rotate, or a file number; empty for off")
if(D3_MOD_CHALLENGE AND NOT D3_MOD_CHALLENGE MATCHES "^(rotate|[0-9]+)$")
    message(FATAL_ERROR "D3_MOD_CHALLENGE must be rotate or a file number, got '${D3_MOD_CHALLENGE}'")
endif()
# Kind: mod.
d3_patch_source("X/Client/Console/LobbyService.cpp"
    --replace "    GetChallengeRiftConfig(nUserIndex,"
              "    if (d3_mod_on(\"challenge\")) { void D3ModChallengeGetData(int32, OnlineService::Callback<void (StorageResult, const D3::ChallengeRifts::ChallengeData &, const D3::Leaderboard::WeeklyChallengeData &)>)$<SEMICOLON> D3ModChallengeGetData(nUserIndex, pfnCallback)$<SEMICOLON> return$<SEMICOLON> } GetChallengeRiftConfig(nUserIndex,")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/challenge.cpp")
set_source_files_properties("${PROJECT_SOURCE_DIR}/src/mods/challenge.cpp" PROPERTIES COMPILE_DEFINITIONS
    "D3_MOD_CHALLENGE_DIR=\"${D3_GAME_DIR}/rift_data\"")

# Record completed Greater Rifts independently of the offline Challenge Rifts setting.
set(D3_MOD_CHALLENGE_RECORDER "" CACHE STRING "Mod: record successful solo Greater Rifts (1 to enable)")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/challenge_recorder.cpp")

# D3_MOD_QOL (setting qol): quality-of-life tweaks for offline play, comma-separated:
#   InstantPortal  Town Portal skips its 3-second channel;
#   InstantIdentify  identifying an item, and the Book of Cain, take no time;
#   InstantCraft   the blacksmith, the Mystic and Kanai's Cube skip their wait;
#   InstantGemUpgrade  each legendary gem upgrade at the Urshi shows its result at once,
#                  without the animation or the Continue press, and the gem stays picked for
#                  the next upgrade (issue #282);
#   FreeCube       Kanai's Cube recipes keep their materials and gold (you still need
#                  them to start; the item being changed is still used up);
#   GemUpgrade     legendary gem upgrades at the Urshi always succeed;
#   GemMax         one Urshi upgrade takes a legendary gem straight to rank 150;
#   AnySocket      any gem fits any socket, legendary gems included;
#   AnySlot        armour and jewellery go in any armour or jewellery slot;
#   NoUniqueEquip  wear two of a unique-equipped legendary, such as a ring;
#   AutoPickup     walking over a legendary or set item picks it up;
#   AutoPickupAll  walking over any item picks it up (issue #100); a full bag only says so
#                  for the items the game or AutoPickup would pick up;
#   NoAchievementPopups  achievements are still earned (and their rewards given), but the
#                  banner the game shows for each is not, so a new game or world starts
#                  without a row of them;
#   QuietStart     the achievements a player's first moments in a game catch up on (bonus
#                  items, cosmetics and the like, a dozen or more on a new save) show no
#                  banner; achievements earned later still do (issue #76);
#   NoAutosaveNotice  the start-up notice about autosaving is not shown; the game goes on
#                  as soon as the loading it covered is done, instead of after 10 seconds.
#   NoTargetBar    the bar at the top of the screen with the targeted enemy's name, health
#                  and affixes (bosses' too) is not shown (issue #60);
#   NoHUD          the whole in-game HUD is hidden: health globe, skills, potion, the party,
#                  the target bar, the minimap and the quest tracker. Menus still show.
#   NoHitFlash     actors that are hit don't flash bright for a moment (photosensitivity,
#                  issue #133); the hit's jitter still plays.
#   HoldRepeat     with a controller, holding a skill the console fires at full range when
#                  held (Dashing Strike, Leap, Furious Charge, Blood Rush, the golem and
#                  skeleton commands) keeps firing it at full range for as long as it is
#                  held; a tap still fires on release (issue #155).
#   CoopEffects    local co-op keeps every effect: the game turns on its low-effects mode
#                  (the effects marked to drop on consoles) when a second player joins on
#                  the same screen, and with this it never does. PvP still uses it.
#   MysticStoryOrder  in the story (not adventure mode) the Mystic stays away until Act V,
#                  where she joins after her rescue, as before 2.x made her account-wide
#                  and put her in every act's town from Act I.
set(D3_MOD_QOL "" CACHE STRING "Mod: quality-of-life tweaks (InstantPortal, InstantIdentify, InstantCraft, InstantGemUpgrade, FreeCube, GemUpgrade, GemMax, AnySocket, AnySlot, NoUniqueEquip, AutoPickup, AutoPickupAll, NoAchievementPopups, QuietStart, NoAutosaveNotice, NoTargetBar, NoHUD, NoHitFlash, HoldRepeat, CoopEffects, MysticStoryOrder; comma-separated); empty for off")
string(REPLACE "," ";" _options "${D3_MOD_QOL}")
foreach(_option IN LISTS _options)
    if(NOT _option MATCHES "^(InstantPortal|InstantIdentify|InstantCraft|InstantGemUpgrade|FreeCube|GemUpgrade|GemMax|AnySocket|AnySlot|NoUniqueEquip|AutoPickup|AutoPickupAll|NoAchievementPopups|QuietStart|NoAutosaveNotice|NoTargetBar|NoHUD|NoHitFlash|HoldRepeat|CoopEffects|MysticStoryOrder)$")
        message(FATAL_ERROR "D3_MOD_QOL: unknown option '${_option}' (InstantPortal, InstantIdentify, InstantCraft, InstantGemUpgrade, FreeCube, GemUpgrade, GemMax, AnySocket, AnySlot, NoUniqueEquip, AutoPickup, AutoPickupAll, NoAchievementPopups, QuietStart, NoAutosaveNotice, NoTargetBar, NoHUD, NoHitFlash, HoldRepeat, CoopEffects, MysticStoryOrder)")
    endif()
endforeach()
set(_ui "X/Client/UserInterface/Console")
set(_crafting "X/Server/Crafting/SItemCrafting.cpp")
# Each tweak's test, as patched-in C++.
foreach(_option InstantPortal InstantIdentify InstantCraft InstantGemUpgrade FreeCube GemUpgrade GemMax AnySocket AnySlot NoUniqueEquip AutoPickup AutoPickupAll NoAchievementPopups QuietStart NoAutosaveNotice NoTargetBar NoHUD NoHitFlash HoldRepeat CoopEffects MysticStoryOrder)
    set(_qol_${_option} "d3_mod_has(\"qol\", \"${_option}\")")
endforeach()
# InstantPortal: the Town Portal button starts the Stone of Recall power. Its start effect
# (SPELL_RECALL_START) runs at once and its recall (SPELL_RECALL, which opens the portal and
# takes everyone local along) runs at the channel animation's contact frame: the channel is
# the animation, not a timer (issue #237; the old Hearth power's timer is unused). With the
# mod the recall runs on the next update and the power stops, so the animation can't run it
# a second time.
# Kind: port.
d3_patch_source("X/Server/Powers/SpellEffect.cpp"
    --replace "static void sSpellEffect_RecallStart(PowerID idPower, void * pData)"
              "static void sSpellEffect_Recall(PowerID idPower, void *)$<SEMICOLON>@D3_PATCH_NEWLINE@static void sSpellEffect_RecallStart(PowerID idPower, void * pData)"
    --replace "        ScriptEventOnPlayerTownPortal(ptACDOwner->id)$<SEMICOLON>@D3_PATCH_NEWLINE@    }@D3_PATCH_NEWLINE@    STrickleTriggerUpdate()$<SEMICOLON>"
              "        ScriptEventOnPlayerTownPortal(ptACDOwner->id)$<SEMICOLON>@D3_PATCH_NEWLINE@    }@D3_PATCH_NEWLINE@    STrickleTriggerUpdate()$<SEMICOLON> if (${_qol_InstantPortal} && ptPower->snoPower == GlobalSNOGet(GLOBALSNO_POWERS_USE_STONE_OF_RECALL)) { PowerTriggerAddTimerTrigger(idPower, 0, [](const PowerID id, void *) { sSpellEffect_Recall(id, NULL)$<SEMICOLON> PowerForceStop(id, TRUE)$<SEMICOLON> }, NULL)$<SEMICOLON> }"
    # InstantIdentify, the Book of Cain: identify at once, then stop the power on the next update.
    --replace "    PowerSetStoredInt(ptPower, \"idRopeLeft\", -1)$<SEMICOLON>"
              "    PowerSetStoredInt(ptPower, \"idRopeLeft\", -1)$<SEMICOLON> if (${_qol_InstantIdentify}) { sSpellEffect_IdentifyAll(idPower, NULL)$<SEMICOLON> PowerTriggerAddTimerTrigger(idPower, 0, [](const PowerID id, void *) { PowerForceStop(id, TRUE)$<SEMICOLON> }, NULL)$<SEMICOLON> }")
# InstantIdentify, single items: the client's progress bar (1, not 0: it divides by it). The
# durations are constants, so each becomes a macro asking the setting (after the constant's
# own definition, which the class still declares).
# Kind: port.
d3_patch_source("${_ui}/UIConsoleInventoryView.cpp"
    --replace "const uint32 UIInventoryView::IDENTIFYING_DURATION = 150$<SEMICOLON>"
              "const uint32 UIInventoryView::IDENTIFYING_DURATION = 150$<SEMICOLON>@D3_PATCH_NEWLINE@#define IDENTIFYING_DURATION (${_qol_InstantIdentify} ? 1u : 150u)")
# Kind: port.
d3_patch_source("${_ui}/UIConsoleJewelUpgrade.cpp"
    --replace "static const uint32 IDENTIFYING_DURATION = 150$<SEMICOLON>"
              "#define IDENTIFYING_DURATION (${_qol_InstantIdentify} ? 1u : 150u)")
# InstantGemUpgrade (issue #282): the Urshi's upgrade animation (a storyboard) plays until
# its end shows the result, then the rank reveal plays and the player presses Continue. With
# the mod the server's answer skips both storyboards to their end (their end callbacks still
# show the result, its sound and its effect) and the gem stays picked, so the next press
# upgrades again. If no answer comes (the server refused), the animation runs as usual. The
# screen's update goes back to the list once no upgrades are left or the gem is at its top
# rank (read there, after the server's attributes have arrived, not with the answer).
# Kind: port.
d3_patch_source("${_ui}/UIConsoleJewelUpgrade.cpp"
    --replace "    sgptJewelUpgradeGlobals->eState = bUpgraded ? JewelUpgradeState::UPGRADE_SUCCEEDED : JewelUpgradeState::UPGRADE_FAILED$<SEMICOLON>"
              "    sgptJewelUpgradeGlobals->eState = bUpgraded ? JewelUpgradeState::UPGRADE_SUCCEEDED : JewelUpgradeState::UPGRADE_FAILED$<SEMICOLON> if (${_qol_InstantGemUpgrade}) { UI_GetStoryboardFromID(UISTORYBOARD_JEWEL_UPGRADE_ONUPGRADE).SkipToEnd()$<SEMICOLON> }"
    --replace "    tRankRevealStoryboard.SetOnEndCallback(sOnRankRevealStoryboardEnded)$<SEMICOLON>"
              "    tRankRevealStoryboard.SetOnEndCallback(sOnRankRevealStoryboardEnded)$<SEMICOLON> if (${_qol_InstantGemUpgrade}) { tRankRevealStoryboard.SkipToEnd()$<SEMICOLON> }"
    --replace "    sgptJewelUpgradeGlobals->eState = JewelUpgradeState::WAITING_TO_CONTINUE$<SEMICOLON>"
              "    sgptJewelUpgradeGlobals->eState = ${_qol_InstantGemUpgrade} ? JewelUpgradeState::CONFIRMING_GEM : JewelUpgradeState::WAITING_TO_CONTINUE$<SEMICOLON>"
    --replace "    UI_GetWindowFromID(UIWND_JEWEL_UPGRADE_FOCUS_HIGHLIGHT).SetActive(bShowHighlight)$<SEMICOLON>"
              "    UI_GetWindowFromID(UIWND_JEWEL_UPGRADE_FOCUS_HIGHLIGHT).SetActive(bShowHighlight)$<SEMICOLON> if (${_qol_InstantGemUpgrade} && sgptJewelUpgradeGlobals->eState == JewelUpgradeState::CONFIRMING_GEM) { ActorCommonData * ptACDGem = ACDTryToGet(sGetSelectedItem())$<SEMICOLON> if (!ptACDGem || UIJewelUpgrade::IsJewelMaxRank(*ptACDGem) || UIJewelUpgrade::GetNumUpgradesLeftForPlayer(ptPlayer) <= 0) { sGoBack()$<SEMICOLON> } }")
# InstantCraft: all client-side waits; the server crafts as soon as it is asked.
# The blacksmith asks the server for the recipe of the crafting view's selected item, but
# CraftItem only requests that view's update (applied on its next Update). With no wait the
# ask comes first, finds no recipe and is never sent, so the screen stays on the item with
# no prompts (issue #292). With the mod on, ask for the recipe CraftItem stored instead.
# Kind: port.
d3_patch_source("${_ui}/UIConsoleBlacksmith.cpp"
    --replace "const uint32 PlayerBlacksmithScreen::CRAFTING_DURATION = 150$<SEMICOLON>"
              "const uint32 PlayerBlacksmithScreen::CRAFTING_DURATION = 150$<SEMICOLON>@D3_PATCH_NEWLINE@#define CRAFTING_DURATION (${_qol_InstantCraft} ? 0u : 150u)"
    --replace "            int32 nIndex = m_tRecipeItemsProvider.GetIndexOfItem(idSelectedItem)$<SEMICOLON>"
              "            int32 nIndex = m_tRecipeItemsProvider.GetIndexOfItem(idSelectedItem)$<SEMICOLON> if (${_qol_InstantCraft} && m_tCrafingItemProvider.GetRecipe() != GBID_NONE) { GBIDDataMessage tInstantMessage$<SEMICOLON> tInstantMessage.gbidData = m_tCrafingItemProvider.GetRecipe()$<SEMICOLON> MessageSendToServer(CMSG_TRY_CRAFT_ITEM, &tInstantMessage, sizeof(tInstantMessage), GetPlayer())$<SEMICOLON> nIndex = -1$<SEMICOLON> }")
# Kind: port.
d3_patch_source("${_ui}/UIConsoleEnchantView.cpp"
    --replace "static const uint32 REPLACEMENT_LIST_REVEAL_DURATION = 120$<SEMICOLON>"
              "#define REPLACEMENT_LIST_REVEAL_DURATION (${_qol_InstantCraft} ? 1u : 120u)")
# Kind: port.
d3_patch_source("${_ui}/UIConsoleTransmute.cpp"
    --replace "static const uint32 FX_DURATION = 120$<SEMICOLON>" "#define FX_DURATION (${_qol_InstantCraft} ? 2u : 120u)"
    --replace "static const uint32 FX_UBER_DURATION = 240$<SEMICOLON>" "#define FX_UBER_DURATION (${_qol_InstantCraft} ? 2u : 240u)"
    --replace "static const uint32 FX_COVERAGE_TIME = 60$<SEMICOLON>" "#define FX_COVERAGE_TIME (${_qol_InstantCraft} ? 1u : 60u)"
    --replace "static const uint32 FX_UBER_COVERAGE_TIME = 180$<SEMICOLON>" "#define FX_UBER_COVERAGE_TIME (${_qol_InstantCraft} ? 1u : 180u)")
# FreeCube: 2.7.7's materials (and gold) are currencies; items given to a recipe are still
# removed, or the cube would copy the item it changes.
# GemUpgrade, GemMax: SItemUpgradeJewel adds each rank's stats and unlocks rank 25's effect.
# Kind: port.
d3_patch_source("${_crafting}"
    --replace "                ptACDPlayer->ModifyCurrencyAmount(-nDeleteCount, eCurrency, GMR_CUBE_RECIPE, FALSE)$<SEMICOLON>"
              "                if (!${_qol_FreeCube}) ptACDPlayer->ModifyCurrencyAmount(-nDeleteCount, eCurrency, GMR_CUBE_RECIPE, FALSE)$<SEMICOLON>"
    --replace "            nUpgradeRanks = (flRandChance <= flUpgradeChance) ? 1 : 0$<SEMICOLON>"
              "            nUpgradeRanks = ${_qol_GemMax} ? Math::Max(150 - tACDItem.AttributesGetInt(ATTRIBUTE_JEWEL_RANK), 0) : (${_qol_GemUpgrade} || flRandChance <= flUpgradeChance) ? 1 : 0$<SEMICOLON>")
# GemUpgrade: the Urshi shows 100%, from the same function the server uses.
# Kind: port.
d3_patch_source("X/Common/Crafting/ItemCrafting.cpp"
    --replace "    if (nRiftLevel < 0 || nJewelRank >= 150)"
              "    if (${_qol_GemUpgrade} && nRiftLevel >= 0 && nJewelRank < 150) { return 1.0f$<SEMICOLON> } else if (nRiftLevel < 0 || nJewelRank >= 150)")
# MysticStoryOrder (issue #391, src/mods/mystic_story.cpp): while the story has not reached
# the Mystic she counts as a crafter locked for the player's content, like the Jeweler before
# Reaper of Souls (level 0: empty stall, no menu), and the Act I script's unlock (with its
# notice and achievement) waits. SNPC.cpp's patch hides her by the same rule.
# Kind: mod.
d3_patch_source("X/Common/Crafting/ItemCrafting.cpp"
    --replace "BOOL sCrafterIsLockedForPlayerContentLevel(const CrafterType eType, const Player & tPlayer)@D3_PATCH_NEWLINE@{"
              "BOOL D3ModMysticStoryLocked()$<SEMICOLON> BOOL sCrafterIsLockedForPlayerContentLevel(const CrafterType eType, const Player & tPlayer)@D3_PATCH_NEWLINE@{ if (eType == CRAFTER_TYPE_MYSTIC && D3ModMysticStoryLocked()) return TRUE$<SEMICOLON>")
# Kind: mod.
d3_patch_source("${_crafting}"
    --replace "void SCrafterUnlock(Player & tPlayer, const CrafterType eType)@D3_PATCH_NEWLINE@{"
              "BOOL D3ModMysticStoryLocked()$<SEMICOLON> void SCrafterUnlock(Player & tPlayer, const CrafterType eType)@D3_PATCH_NEWLINE@{ if (eType == CRAFTER_TYPE_MYSTIC && D3ModMysticStoryLocked()) return$<SEMICOLON>")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/mystic_story.cpp")
# AnySocket: any gem in any socket. A normal gem whose effects table has no row for the item
# gives no bonus there, instead of stopping the game (kept whatever the setting, for gems
# socketed while it was on).
# Kind: mod.
d3_patch_source("X/Common/Items.cpp"
    --replace "    if (ItemIsJewel(tACDItemToSocket))"
              "    if (${_qol_AnySocket}) fFound = TRUE$<SEMICOLON> if (ItemIsJewel(tACDItemToSocket))"
    --replace "BOOL ItemRemoveSocketedItemAttributes(ActorCommonData & tACDItemToSocket, const ActorCommonData & tACDItemSocketedInto)"
              "static BOOL sD3ModGemHasEffect(GBID gbidGem, GBHandle hgbInto) { GBHandleList lstEffects(GBGetHandlePool())$<SEMICOLON> GBEnumerate(GB_SOCKETED_EFFECTS, lstEffects)$<SEMICOLON> BOOL bFound = FALSE$<SEMICOLON> POS pos = lstEffects.GetHeadPosition()$<SEMICOLON> while (pos && !bFound) { const GBHandle & hGB = lstEffects.GetNext(pos)$<SEMICOLON> const GameBalanceDefinition * pdefGB$<SEMICOLON> SocketedEffectsTableEntry * ptEffectDef = (SocketedEffectsTableEntry *)GBLockR(hGB, pdefGB, TRUE)$<SEMICOLON> bFound = ptEffectDef->gbidItemBeingSocketed == gbidGem && (ptEffectDef->gbidItemTypeSocketedInto == StringToGBID(\"All\") || ItemIsOfType(hgbInto, ptEffectDef->gbidItemTypeSocketedInto))$<SEMICOLON> GBUnlockR(pdefGB)$<SEMICOLON> } return bFound$<SEMICOLON> } static BOOL sD3ModRemoveSocketed(ActorCommonData &, const ActorCommonData &)$<SEMICOLON> BOOL ItemRemoveSocketedItemAttributes(ActorCommonData & a, const ActorCommonData & b) { if (ItemIsGem(a.hGB.gbid) && !ItemIsJewel(a.hGB.gbid) && !sD3ModGemHasEffect(a.hGB.gbid, b.hGB)) { return TRUE$<SEMICOLON> } return sD3ModRemoveSocketed(a, b)$<SEMICOLON> } static BOOL sD3ModRemoveSocketed(ActorCommonData & tACDItemToSocket, const ActorCommonData & tACDItemSocketedInto)"
    --replace "BOOL ItemAddSocketedItemAttributes(ActorCommonData & tACDItemToSocket, const ActorCommonData & tACDItemSocketedInto)"
              "static BOOL sD3ModAddSocketed(ActorCommonData &, const ActorCommonData &)$<SEMICOLON> BOOL ItemAddSocketedItemAttributes(ActorCommonData & a, const ActorCommonData & b) { if (ItemIsGem(a.hGB.gbid) && !ItemIsJewel(a.hGB.gbid) && !sD3ModGemHasEffect(a.hGB.gbid, b.hGB)) { return TRUE$<SEMICOLON> } return sD3ModAddSocketed(a, b)$<SEMICOLON> } static BOOL sD3ModAddSocketed(ActorCommonData & tACDItemToSocket, const ActorCommonData & tACDItemSocketedInto)")
# Sockets on every item (setting sockets_everywhere, issue #437): shoulders, gloves, bracers,
# belts, boots and off-hands, whose item types allow no socket, allow one, and Ramaladni's
# Gift, which only goes on weapons, goes on any item that can have a socket and has none
# (IsSocketAddable's weapon case, which the server and the console's item list both ask). The
# gift gives an item its type's most sockets, so these get one; chests, legs and helms get
# theirs as before. Drops don't roll sockets on the new types: the gift is the way to add one.
# A gem in one of the new slots gives the effect its table lists for the slot's item type, or
# none (the AnySocket wrappers above keep that from stopping the game). Turned off, a socket
# already added stays: an item keeps only the mark that a gift was used, and its sockets are
# counted from the type's most again each time it loads, so that number is one whatever the
# setting, and only the gift asks for the setting.
# Kind: mod.
d3_patch_source("X/Common/Items.cpp"
    --replace "            return ptItemTypeDef->nMaxSockets$<SEMICOLON>"
              "            { int32 nD3ModMax = ptItemTypeDef->nMaxSockets$<SEMICOLON> if (nD3ModMax == 0 && (ACDInventoryItemAllowedInThisSlotType(gbidItem, SLOT_PLAYER_SHOULDERS) || ACDInventoryItemAllowedInThisSlotType(gbidItem, SLOT_PLAYER_HANDS) || ACDInventoryItemAllowedInThisSlotType(gbidItem, SLOT_PLAYER_BRACERS) || ACDInventoryItemAllowedInThisSlotType(gbidItem, SLOT_PLAYER_WAIST) || ACDInventoryItemAllowedInThisSlotType(gbidItem, SLOT_PLAYER_FEET) || ACDInventoryItemAllowedInThisSlotType(gbidItem, SLOT_PLAYER_RIGHT_HAND))) nD3ModMax = 1$<SEMICOLON> return nD3ModMax$<SEMICOLON> }"
    --replace "        if (!ACDInventoryItemAllowedInThisSlotType(tACDItemTarget.hGB.gbid, SLOT_PLAYER_LEFT_HAND))"
              "        if (!ACDInventoryItemAllowedInThisSlotType(tACDItemTarget.hGB.gbid, SLOT_PLAYER_LEFT_HAND) && !d3_mod_on(\"sockets_everywhere\"))")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/quiet_start.cpp")
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/achievement_repair.cpp")
# NoTargetBar: the console HUD's target bar (hp_bar_normal, _minion, _special and the rest),
# which the game already hides while a menu is open; it is hidden the same way.
# Kind: port.
d3_patch_source("X/Client/UserInterface/Interface/UIGame.cpp"
    --replace "        fDisplay = !Console::Screens::IsScreenSetOpen()$<SEMICOLON>"
              "        fDisplay = !Console::Screens::IsScreenSetOpen() && !${_qol_NoTargetBar}$<SEMICOLON>")
# NoHUD: the game hides its HUD, minimap and quest tracker while a menu is open and shows them
# again when it closes (sShowGameUI); with the setting on they stay hidden. A change made in
# Options shows when Options closes.
# Kind: mod.
d3_patch_source("${_ui}/ConsoleScreenManager.cpp"
    --replace "    UI_GetWindowFromID( UIWND_CONSOLE_HUD ).SetActive( bShow )$<SEMICOLON>"
              "    const BOOL bD3ModShowHUD = bShow && !${_qol_NoHUD}$<SEMICOLON> UI_GetWindowFromID( UIWND_CONSOLE_HUD ).SetActive( bD3ModShowHUD )$<SEMICOLON>"
    --replace "    UI_GetWindowFromID( UIDLG_MINIMAP_ROOT ).SetActive( bShow )$<SEMICOLON>"
              "    UI_GetWindowFromID( UIDLG_MINIMAP_ROOT ).SetActive( bD3ModShowHUD )$<SEMICOLON>"
    --replace "    UI_GetWindowFromID( UISTACK_OBJHUD_MAINQUEST_REGION ).SetActive( bShow )$<SEMICOLON>"
              "    UI_GetWindowFromID( UISTACK_OBJHUD_MAINQUEST_REGION ).SetActive( bD3ModShowHUD )$<SEMICOLON>"
    --replace "    UI_GetWindowFromID( UISTACK_OBJHUD_SIDEQUEST_REGION ).SetActive( bShow )$<SEMICOLON>"
              "    UI_GetWindowFromID( UISTACK_OBJHUD_SIDEQUEST_REGION ).SetActive( bD3ModShowHUD )$<SEMICOLON>")
# A game that starts or loads shows the HUD from its layout without sShowGameUI, and the map
# turns the quest tracker back on, so with NoHUD the console HUD's per-frame update hides
# whichever of them is showing.
# Kind: port.
d3_patch_source_lines("${_ui}/UIConsoleHUD.cpp"
    [=[extern UIID UIWND_CONSOLE_HUD; BOOL PowerBuffIconDisplayDuration(]=]
    [=[extern UIID UIDLG_MINIMAP_ROOT, UISTACK_OBJHUD_MAINQUEST_REGION, UISTACK_OBJHUD_SIDEQUEST_REGION; extern UIID UIWND_CONSOLE_HUD; BOOL PowerBuffIconDisplayDuration(]=])
# Kind: port.
d3_patch_source_lines("${_ui}/UIConsoleHUD.cpp"
    [=[    uint32 dwFrameCount = sgtAppGlobals.dwFrameCounter;]=]
    "    uint32 dwFrameCount = sgtAppGlobals.dwFrameCounter;
    if (${_qol_NoHUD}) {
        for (const UIID * pid : { &UIWND_CONSOLE_HUD, &UIDLG_MINIMAP_ROOT, &UISTACK_OBJHUD_MAINQUEST_REGION, &UISTACK_OBJHUD_SIDEQUEST_REGION }) {
            if (UI_GetWindowFromID(*pid).IsActive()) {
                UI_GetWindowFromID(*pid).SetActive(FALSE);
            }
        }
    }")
# NoHitFlash (issue #133): no bright flash on actors that are hit, for photosensitive
# players. Every hit flash starts in RActorPlayHitFlash, from the attachments' HITFLASH trigger
# events; with no time left on either colour, RActorGfx.cpp draws the actor's normal colours.
# The hit's jitter, below in the same function, still plays.
# Kind: port.
d3_patch_source_lines("X/Client/RActors/RActors.cpp"
    "    ptRActor->flHitFlashAddDuration = flDurationAdd;"
    "    if (${_qol_NoHitFlash}) { flDurationAdd = 0.0f; flDurationMul = 0.0f; }
    ptRActor->flHitFlashAddDuration = flDurationAdd;")
# CoopEffects: the low-effects mode is only ever turned on for a second local player
# (CPlayer.cpp's PlayersAddLocalPlayer), so its getter answers no while the tweak is on.
# Kind: port.
d3_patch_source("X/Client/Definitions/PreferencesDefinition.cpp"
    --replace "    return bLowFX$<SEMICOLON>"
              "    return bLowFX && !${_qol_CoopEffects}$<SEMICOLON>")

# NoAutosaveNotice: the last start-up screen drops its 600-tick (10-second) minimum: it closes
# as soon as the priority loading it covers is done (about half a second). Its window must
# still open, as its update is what moves the start-up on, but its contents (the text and
# the spinning save icon) are hidden.
# Kind: port.
d3_patch_source("${_ui}/UIConsoleStartupFlow.cpp"
    --replace "    tText.SetText(StringListFetch(\"ConsoleUI:AutosaveWarningScreenText_Switch\"), FALSE)$<SEMICOLON>"
              "    if (${_qol_NoAutosaveNotice}) UI_GetWindowFromID(UIIDCreate(\"Root.NormalLayer.Console_AutosaveWarning.LayoutRoot\")).SetActive(FALSE)$<SEMICOLON> else tText.SetText(StringListFetch(\"ConsoleUI:AutosaveWarningScreenText_Switch\"), FALSE)$<SEMICOLON>"
    --replace "    ::Console::UISaveIcon::ForceDraw(&vecIconCenter)$<SEMICOLON>"
              "    if (!${_qol_NoAutosaveNotice}) ::Console::UISaveIcon::ForceDraw(&vecIconCenter)$<SEMICOLON>"
    --replace "    if (CGameGetRealTicks() - sgtStartupFlowData.dwStartupScreenStartTicks > dwDelay &&"
              "    if (${_qol_NoAutosaveNotice} && sgtStartupFlowData.eStartupFlowScreen == AUTOSAVEWARNING_SCREEN) { dwDelay = 0$<SEMICOLON> } if (CGameGetRealTicks() - sgtStartupFlowData.dwStartupScreenStartTicks > dwDelay &&")
# AnySlot: armour and jewellery in any armour or jewellery slot (not the hands).
# NoUniqueEquip: wear more than one of a unique-equipped legendary, such as two of a ring.
# AutoPickup: walking over legendary and set items picks them up, like gold; AutoPickupAll: any
# item. Items the hero drops are marked so they stay on the ground, and while there are AI heroes
# (issue 552) all of them are, so that those know what somebody dropped.
# Kind: port.
d3_patch_source("X/Common/ActorInventory.cpp"
    --replace "    if (!ItemIsAllowedInSlot(tInvLoc.eSlot, pItemTypeDef))"
              "    if (!ItemIsAllowedInSlot(tInvLoc.eSlot, pItemTypeDef) && !(${_qol_AnySlot} && tInvLoc.eSlot >= SLOT_PLAYER_BODYSLOT_START && tInvLoc.eSlot < SLOT_PLAYER_BODYSLOT_END && tInvLoc.eSlot != SLOT_PLAYER_RIGHT_HAND && tInvLoc.eSlot != SLOT_PLAYER_LEFT_HAND && pItemTypeDef->eBodySlot1 >= SLOT_PLAYER_BODYSLOT_START && pItemTypeDef->eBodySlot1 < SLOT_PLAYER_BODYSLOT_END && pItemTypeDef->eBodySlot1 != SLOT_PLAYER_RIGHT_HAND && pItemTypeDef->eBodySlot1 != SLOT_PLAYER_LEFT_HAND))"
    --replace "    if (ItemIsUniqueEquipped(tACDItem))"
              "    if (!${_qol_NoUniqueEquip} && ItemIsUniqueEquipped(tACDItem))"
    --replace "        if (ItemIsUniqueEquipped(gbidItem))"
              "        if (!${_qol_NoUniqueEquip} && ItemIsUniqueEquipped(gbidItem))"
    --replace "                (gbidLinkedPowerOutter != GBID_NONE || gbidLinkedPowerInner != GBID_NONE))"
              "                !${_qol_NoUniqueEquip} && (gbidLinkedPowerOutter != GBID_NONE || gbidLinkedPowerInner != GBID_NONE))"
    --replace "        if (ItemIsAutoPickup(tACDItem))"
              "        if (ItemIsAutoPickup(tACDItem) || ${_qol_AutoPickupAll} || (${_qol_AutoPickup} && (ItemIsLegendary(tACDItem.hGB.gbid) || ItemIsSetItem(tACDItem.hGB.gbid))) || [&]() { bool D3ModLootAutoPickup(const ActorCommonData &, const ActorCommonData &)$<SEMICOLON> return D3ModLootAutoPickup(tACDWantingToDrop, tACDItem)$<SEMICOLON> }() || []() { bool D3ModAiHeroesDropMark()$<SEMICOLON> return D3ModAiHeroesDropMark()$<SEMICOLON> }())")
# Kind: port.
d3_patch_source("${_ui}/UIConsoleInventoryFilters.cpp"
    --replace "    if (!ACDInventoryItemAllowedInThisSlotType(ptACDItem->hGB.gbid, eSlot)) return FALSE$<SEMICOLON>"
              "    if (!ACDInventoryItemAllowedInThisSlotType(ptACDItem->hGB.gbid, eSlot) && !(${_qol_AnySlot} && eSlot >= SLOT_PLAYER_BODYSLOT_START && eSlot < SLOT_PLAYER_BODYSLOT_END && eSlot != SLOT_PLAYER_RIGHT_HAND && eSlot != SLOT_PLAYER_LEFT_HAND && [&]() { for (int32 s = SLOT_PLAYER_BODYSLOT_START$<SEMICOLON> s < SLOT_PLAYER_BODYSLOT_END$<SEMICOLON> s++) { if (s != SLOT_PLAYER_RIGHT_HAND && s != SLOT_PLAYER_LEFT_HAND && ACDInventoryItemAllowedInThisSlotType(ptACDItem->hGB.gbid, (InventorySlotType)s)) { return true$<SEMICOLON> } } return false$<SEMICOLON> }())) return FALSE$<SEMICOLON>")
# Kind: port.
d3_patch_source("X/Common/ActorCommonData.cpp"
    --replace "            ItemIsAutoPickup(*ptACDItem) &&"
              "            (ItemIsAutoPickup(*ptACDItem) || (!ptACDItem->AttributesGetInt(ATTRIBUTE_NO_AUTO_PICKUP) && ![&]() { bool D3ModAiHeroLeaves(const ActorCommonData &, const ActorCommonData &)$<SEMICOLON> return D3ModAiHeroLeaves(*this, *ptACDItem)$<SEMICOLON> }() && (${_qol_AutoPickupAll} || (${_qol_AutoPickup} && (ItemIsLegendary(ptACDItem->hGB.gbid) || ItemIsSetItem(ptACDItem->hGB.gbid))) || [&]() { bool D3ModLootAutoPickup(const ActorCommonData &, const ActorCommonData &)$<SEMICOLON> return !IsPet() && D3ModLootAutoPickup(*this, *ptACDItem)$<SEMICOLON> }()))) &&"
    # AutoPickupAll: standing on common items with a full bag says nothing; legendary, set and
    # the game's own auto-pickup items (gold, globes) still say the bag is full.
    --replace "                if (eResponse != PICKUP_RESPONSE_OK && eResponse != PICKUP_RESPONSE_OWNED_BY_OTHER)"
              "                if (eResponse != PICKUP_RESPONSE_OK && eResponse != PICKUP_RESPONSE_OWNED_BY_OTHER && (ItemIsAutoPickup(*ptACDItem) || ItemIsLegendary(ptACDItem->hGB.gbid) || ItemIsSetItem(ptACDItem->hGB.gbid)))")

# Auto salvage (settings auto_salvage and salvage_filters, issue 378): each item a hero walks
# over and picks up is queued; src/mods/salvage.cpp salvages the ones the player chose at the next
# server update. Clicked pickups are queued in X/Server/SGizmo.cpp's patch.
# When the bag has no room (issue 392), an item auto salvage would salvage is salvaged where it
# lies (D3ModAutoSalvageGround), from here and from SGizmo.cpp's patch.
# Kind: mod.
d3_patch_source_lines("X/Common/ActorCommonData.cpp"
    [=[    return SACDInventoryPickup(ACDGetControllingActor(id), tACDItem.id, ePickupEffect, TRUE, FALSE, NULL, TRUE, FALSE, IsPet(), TRUE);]=]
    [=[    void D3ModAutoSalvageQueue(ACDID, ACDID); PickupResponse eD3Response = SACDInventoryPickup(ACDGetControllingActor(id), tACDItem.id, ePickupEffect, TRUE, FALSE, NULL, TRUE, FALSE, IsPet(), TRUE); if (eD3Response == PICKUP_RESPONSE_OK) D3ModAutoSalvageQueue(ACDGetControllingActor(id), tACDItem.id); else if (eD3Response == PICKUP_RESPONSE_NO_SUITABLE_SLOT_FOUND) { bool D3ModAutoSalvageGround(ACDID, ACDID); if (D3ModAutoSalvageGround(ACDGetControllingActor(id), tACDItem.id)) eD3Response = PICKUP_RESPONSE_OK; } return eD3Response;]=])
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/salvage.cpp")
# Loot filter wishlist (issue 404): a message when a wished-for item drops for a player
# (D3ModLootDropped, src/mods/salvage.cpp).
# Kind: mod.
d3_patch_source_lines("X/Server/Flippies.cpp"
    [=[                    PowerAPI_BuffApplyOnLootDropEffect(ptAssignedPlayer->idPlayerACD, *ptACDItem, eLootContext);]=]
    [=[                    PowerAPI_BuffApplyOnLootDropEffect(ptAssignedPlayer->idPlayerACD, *ptACDItem, eLootContext); void D3ModLootDropped(ACDID, const ActorCommonData &); D3ModLootDropped(ptAssignedPlayer->idPlayerACD, *ptACDItem);]=])

# D3_MOD_ANCIENTS (setting ancients) changes how legendary and set items roll ancient. All of
# the game's rolls (drops, Kadala, crafting, the cube) go through LootRollForAncientLegendary:
#   NoPrimals  ancients as normal, never primal ancient;
#   None       no ancients (so no primals either);
#   Ancient    every level-70 legendary and set item is ancient;
#   Primal     every level-70 legendary and set item is primal ancient.
set(D3_MOD_ANCIENTS "" CACHE STRING "Mod: ancient rolls (NoPrimals, None, Ancient, Primal); empty: the game's own")
if(D3_MOD_ANCIENTS AND NOT D3_MOD_ANCIENTS MATCHES "^(NoPrimals|None|Ancient|Primal)$")
    message(FATAL_ERROR "D3_MOD_ANCIENTS must be NoPrimals, None, Ancient or Primal, got '${D3_MOD_ANCIENTS}'")
endif()
# D3_MOD_ITEM_LEVEL=70 (setting item_level) makes monsters, chests and other world drops roll
# as if the area were that level (1 to 70): which items can drop, their stats and their level.
# Kadala, crafting and the cube keep their own levels.
set(D3_MOD_ITEM_LEVEL "" CACHE STRING "Mod: the level world drops roll at, 1 to 70 (empty: the area's level)")
if(D3_MOD_ITEM_LEVEL AND (NOT D3_MOD_ITEM_LEVEL MATCHES "^[0-9]+$" OR D3_MOD_ITEM_LEVEL LESS 1 OR D3_MOD_ITEM_LEVEL GREATER 70))
    message(FATAL_ERROR "D3_MOD_ITEM_LEVEL must be a level from 1 to 70, got '${D3_MOD_ITEM_LEVEL}'")
endif()
# D3_MOD_LOOT (setting loot) loosens the drop rules, comma-separated:
#   NoTormentGate      items marked Torment-only drop on every difficulty;
#   NoRestrictions     items kept for later acts, rifts, hardcore heroes or season unlocks
#                      drop anywhere;
#   KadalaLegendaries  every Kadala purchase is a legendary or set item.
set(D3_MOD_LOOT "" CACHE STRING "Mod: drop rules (NoTormentGate, NoRestrictions, KadalaLegendaries; comma-separated); empty for off")
string(REPLACE "," ";" _options "${D3_MOD_LOOT}")
foreach(_option IN LISTS _options)
    if(NOT _option MATCHES "^(NoTormentGate|NoRestrictions|KadalaLegendaries)$")
        message(FATAL_ERROR "D3_MOD_LOOT: unknown option '${_option}' (NoTormentGate, NoRestrictions, KadalaLegendaries)")
    endif()
endforeach()
set(_item_level "d3_mod_int(\"item_level\", 0)")
set(_no_restrictions "d3_mod_has(\"loot\", \"NoRestrictions\")")
set(_kadala "d3_mod_has(\"loot\", \"KadalaLegendaries\")")
# Kind: mod.
d3_patch_source("X/Server/Loot/Loot.cpp"
    # Ancients. Ancient and Primal: after the level-70 and legendary checks, before the
    # ethereal and chance rolls.
    --replace "        if (idACDLooter != ACDID_INVALID && !tSpecifier.tLooteeParams.bDisablePrimalAncientDrops)"
              "        if (!d3_mod_has(\"ancients\", \"NoPrimals\") && idACDLooter != ACDID_INVALID && !tSpecifier.tLooteeParams.bDisablePrimalAncientDrops)"
    --replace "    if (GameIsSeasonal() && tSpecifier.tLooteeParams.nTieredLootRunLevel > 0 && NephalemRiftManager::RiftPlayerCount() == 1)"
              "    if (!d3_mod_has(\"ancients\", \"NoPrimals\") && GameIsSeasonal() && tSpecifier.tLooteeParams.nTieredLootRunLevel > 0 && NephalemRiftManager::RiftPlayerCount() == 1)"
    --replace "    if (tSpecifier.tLooteeParams.bDisableAncientDrops)"
              "    if (d3_mod_has(\"ancients\", \"None\") || tSpecifier.tLooteeParams.bDisableAncientDrops)"
    --replace "    if (sub_710050e910(tSpecifier.hGBItem.gbid))"
              "    if ((d3_mod_has(\"ancients\", \"Ancient\") || d3_mod_has(\"ancients\", \"Primal\")) && (ItemIsEquippableByPlayerOrHireling(tSpecifier.hGBItem.gbid) || sub_710050e910(tSpecifier.hGBItem.gbid))) { tSpecifier.eAncientRank = d3_mod_has(\"ancients\", \"Primal\") ? ANCIENT_RANK_PRIMAL_ANCIENT : ANCIENT_RANK_ANCIENT$<SEMICOLON> return$<SEMICOLON> } if (sub_710050e910(tSpecifier.hGBItem.gbid))"
    # Item level. The game raises legendaries rolled at 61 to 63 to 64; a chosen level stays.
    --replace "    if (tLooteeParams.nLevel <= 0)"
              "    if (${_item_level} > 0) tLooteeParams.nLevel = ${_item_level}$<SEMICOLON> if (tLooteeParams.nLevel <= 0)"
    --replace "            if (tLootee.tLooteeParams.nLevel >= 61 && tLootee.tLooteeParams.nLevel <= 63)"
              "            if (${_item_level} <= 0 && tLootee.tLooteeParams.nLevel >= 61 && tLootee.tLooteeParams.nLevel <= 63)"
    --replace "        if (tLooteeParams.nLevel >= 61 && tLooteeParams.nLevel <= 63)"
              "        if (${_item_level} <= 0 && tLooteeParams.nLevel >= 61 && tLooteeParams.nLevel <= 63)"
    # Crafted items at level 70 (below): the affixes roll at the crafted legendary's level too.
    --replace "        tSpecifier.nAffixLevel = sItemGetCraftedLevel(hGBItem)$<SEMICOLON>"
              "        tSpecifier.nAffixLevel = tSpecifier.nLegendaryItemLevel > 0 ? tSpecifier.nLegendaryItemLevel : sItemGetCraftedLevel(hGBItem)$<SEMICOLON>"
    # Loot rules.
    --replace "    if (!bDisableTormentCheck && (tItem.dwFlags & (1 << ITEM_TORMENT_ONLY_BIT)))"
              "    if (!d3_mod_has(\"loot\", \"NoTormentGate\") && !bDisableTormentCheck && (tItem.dwFlags & (1 << ITEM_TORMENT_ONLY_BIT)))"
    --replace "    if (tItem.eMinAct != ACT_INVALID && eCurrentAct != ACT_INVALID && tItem.eMinAct > eCurrentAct)"
              "    if (!${_no_restrictions} && tItem.eMinAct != ACT_INVALID && eCurrentAct != ACT_INVALID && tItem.eMinAct > eCurrentAct)"
    --replace "    if (tItem.dwFlags & (1 << ITEM_TIERED_LOOT_RUN_ONLY_BIT))"
              "    if (!${_no_restrictions} && (tItem.dwFlags & (1 << ITEM_TIERED_LOOT_RUN_ONLY_BIT)))"
    --replace "    if (!bIgnoreSeason && !sub_7100897970(tItem.gbid, ACDTryToGet(idACDLooter)))"
              "    if (!${_no_restrictions} && !bIgnoreSeason && !sub_7100897970(tItem.gbid, ACDTryToGet(idACDLooter)))"
    --replace "    BOOL bHardcore = FALSE$<SEMICOLON>" "    BOOL bHardcore = ${_no_restrictions} ? TRUE : FALSE$<SEMICOLON>"
    # KadalaLegendaries: only Kadala's purchases set bIgnoreClassLegendaryDropWeight. Her
    # treasure classes may pick one entry or roll each; both rolls are covered.
    --replace "                            float flChance = flNaturalChance$<SEMICOLON>"
              "                            float flChance = (${_kadala} && tLootee.tLooteeParams.bIgnoreClassLegendaryDropWeight) ? 1.0f : flNaturalChance$<SEMICOLON>"
    --replace "    BOOL bIsLegendary = sLootModifierIsLegendary(tLootDropModifier)$<SEMICOLON>"
              "    BOOL bIsLegendary = sLootModifierIsLegendary(tLootDropModifier)$<SEMICOLON> if (bIsLegendary && ${_kadala} && tLootee.tLooteeParams.bIgnoreClassLegendaryDropWeight) { flChance = 1.0f$<SEMICOLON> }"
    # Holiday Gifts (events HolidayGifts, issue 366): treasure goblins and Greater Rift
    # Guardians may add a Holiday Gift to each looting hero's drop (src/mods/holiday_gifts.inc).
    --replace "    BOOL fResult = LootGetLootSpecifiers(tLootee, idACDLooter, arLootSpecifiersToSpawn, NULL, bIgnoreQuestItems, nLocalEligiblePlayers, ptSharedLoot)$<SEMICOLON>"
              "    BOOL fResult = LootGetLootSpecifiers(tLootee, idACDLooter, arLootSpecifiersToSpawn, NULL, bIgnoreQuestItems, nLocalEligiblePlayers, ptSharedLoot)$<SEMICOLON> if (fResult) { void D3ModHolidayGifts(const LooteeInfo &, const ActorCommonData &, const ACDID, LootSpecifierArray &, int32)$<SEMICOLON> D3ModHolidayGifts(tLootee, tACDLootee, idACDLooter, arLootSpecifiersToSpawn, nLocalEligiblePlayers)$<SEMICOLON> }"
    --append "#include \"${PROJECT_SOURCE_DIR}/src/mods/holiday_gifts.inc\"")

# Crafted items at level 70 (setting craft_level_70, issue 494): items the Blacksmith and the
# Jeweler make are level 70 (src/mods/cheats.cpp, D3ModCraftLevel70). Only for an artisan's
# crafting: quests can hand out a recipe's item through the same function, and those stay as
# they are. The level then opens LootRollForAncientLegendary, with the ancients setting above.
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[namespace ItemCrafting_BackEnd {
ACDID CraftItem(]=]
    [=[extern thread_local bool gbD3ModArtisanCrafting; bool D3ModCraftLevel70(ItemSpecifierData &, GBID &); namespace ItemCrafting_BackEnd {
ACDID CraftItem(]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    ACDID idACDItem = SItemCrafting_GenerateItemFromRecipe(gbidRecipe, &tPlayer);]=]
    [=[    gbD3ModArtisanCrafting = true; ACDID idACDItem = SItemCrafting_GenerateItemFromRecipe(gbidRecipe, &tPlayer); gbD3ModArtisanCrafting = false;]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    LootSpecifier tSpecifier;
    if (!SItemCrafting_GenerateItemLootSpecifierFromRecipe(]=]
    [=[    GBID gbidD3Base = GBID_NONE; LootSpecifier tSpecifier; if (gbD3ModArtisanCrafting && D3ModCraftLevel70(tSpecificItem, gbidD3Base)) tSpecifier.nLegendaryItemLevel = 70;
    if (!SItemCrafting_GenerateItemLootSpecifierFromRecipe(]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    tLooteeParams.nLevel = pdefItem->nCrafterRequiredLevel ?]=]
    [=[    tLooteeParams.nLevel = tSpecifier.nLegendaryItemLevel > 0 ? tSpecifier.nLegendaryItemLevel : pdefItem->nCrafterRequiredLevel ?]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    SItemCrafting_GenerateItemGeneratorFromRecipe(tGenerator, tSpecifier, tSpecificItem);]=]
    [=[    SItemCrafting_GenerateItemGeneratorFromRecipe(tGenerator, tSpecifier, tSpecificItem); if (gbidD3Base != GBID_NONE) tGenerator.set_legendary_base_item_gbid(gbidD3Base);]=])
# The game leaves a crafted item's legendary level out when it saves the item or sends it to
# the client, as its own crafted items have none. Whatever the setting, keep it for the ones
# this mod made (only they also have a base item), or they would drop to the recipe's level.
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[    if (nLegendaryItemLevel != 0 && !ItemIsCrafted(tACDItem))]=]
    [=[    if (nLegendaryItemLevel != 0 && (!ItemIsCrafted(tACDItem) || tACDItem.AttributesGetInt(ATTRIBUTE_ITEM_LEGENDARY_ITEM_BASE_ITEM) != GBID_NONE))]=])

# Reworked enchanting, enchants from a list, and Ramaladni's Gift on items with sockets
# (settings enchant_rework, enchant_list and gift_sockets; issue 599). src/mods/enchanting.cpp
# says how an item keeps more than the game's one enchant. What an item already has stays
# whatever the settings, so these patches to how items are made and shown always act:
#  - ItemGenerateCommon reads the item's other enchants and extra sockets, leaves out the
#    properties they replace (their dice are still thrown, as the game does for its own enchant)
#    and adds the new ones, then the sockets; ItemSocketCountFromGenerator counts the same;
#  - the item's description marks them as enchanted and shows the new properties' ranges.
set(_enchanting_h "#include \"${PROJECT_SOURCE_DIR}/src/mods/enchanting.h\"")
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[// RareItemName is declared in Items.h.]=]
    "${_enchanting_h}")
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[        BOOL bSimulateOnly = !bIsReplacementAffix && gbidAffix == gbidRerolledAffix && dwEnchantedAffixSeed != 0;]=]
    [=[        BOOL bSimulateOnly = !bIsReplacementAffix && ((gbidAffix == gbidRerolledAffix && dwEnchantedAffixSeed != 0) || D3ModEnchantReplaced(tACD, tACD.listIdentifiedAffixGBIDs.Count()));]=])
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[    for (int32 i = 0; i < nAffixesCount; i++)
    {
        if (tGenerator.base_affixes(i) != GBID_NONE)]=]
    [=[    D3ModEnchantLoad(tACD, tGenerator); for (int32 i = 0; i < nAffixesCount; i++)
    {
        if (tGenerator.base_affixes(i) != GBID_NONE)]=])
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[    GBID gbidEnchantReplacementAffix = ItemGetEnchantedAffixNew(tACD);]=]
    [=[    for (int32 nD3Slot = 0; dwAddAffixFlag && nD3Slot < D3_ENCHANT_MAX_PROPERTIES; nD3Slot++) { GBID gbidD3New; uint32 dwD3Seed; if (D3ModEnchantReplaced(tACD, nD3Slot, &gbidD3New, &dwD3Seed)) { RNG tD3RNG = tItemRNG; RandSetSeed_Internal(tItemRNG, dwD3Seed); ItemsAddItemAffixGBID(tACD, gbidD3New, dwAddAffixFlag, eIQL, TRUE, arAffixSpecificAttributes); tItemRNG = tD3RNG; } } GBID gbidEnchantReplacementAffix = ItemGetEnchantedAffixNew(tACD);]=])
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[    if (tGenerator.cube_enchanted_gem_rank() >= 0 &&]=]
    [=[    { const int32 nD3Sockets = tACD.AttributesGetInt(ATTRIBUTE_SOCKETS); if (D3ModEnchantSocketTotal(tACD, nD3Sockets) != nD3Sockets) sSetItemAttribute(tACD, ATTRIBUTE_SOCKETS, D3ModEnchantSocketTotal(tACD, nD3Sockets)); } if (tGenerator.cube_enchanted_gem_rank() >= 0 &&]=])
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[        return ItemGetMaxNumberOfSocketsFromGBID(tGenerator.gb_handle().gbid());]=]
    [=[        return D3ModEnchantSocketTotal(tGenerator, ItemGetMaxNumberOfSocketsFromGBID(tGenerator.gb_handle().gbid()));]=])
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[    for (int32 i = 0; i < nAffixesCount; i++)
    {
        if (tGenerator.base_affixes(i) == GBID_NONE)
            continue;]=]
    [=[    for (int32 i = 0, nD3Slot = 0; i < nAffixesCount; i++)
    {
        if (tGenerator.base_affixes(i) == GBID_NONE || D3ModEnchantReplaced(tGenerator, nD3Slot++))
            continue;]=])
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[        uSocketCount += ItemAffixGetNumSockets(tGenerator.gb_handle().gbid(), tGenerator.enchanted_affix_new());
    return uSocketCount;]=]
    [=[        uSocketCount += ItemAffixGetNumSockets(tGenerator.gb_handle().gbid(), tGenerator.enchanted_affix_new());
    return D3ModEnchantSocketTotal(tGenerator, uSocketCount);]=])
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[            if (tInfo.bLinkedToCubePower)
            {]=]
    [=[            for (int32 k = 0; k < 3 && !bIsEnchanted; k++) bIsEnchanted = tInfo.arKey[k] != FastAttribKey(ATTRIBUTE_NONE) && D3ModEnchantIsExtraKey(tACD, tInfo.arKey[k].nValue); if (tInfo.bLinkedToCubePower)
            {]=])
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[            CRefString usPrefix = sLinePrefix;

            if (gbidEnchantedAffix != GBID_NONE)]=]
    [=[            CRefString usPrefix = sLinePrefix; if (ptACDItem && D3ModEnchantIsExtraKey(*ptACDItem, tKey.nValue)) usPrefix = "{icon:enchanted} ";

            if (gbidEnchantedAffix != GBID_NONE)]=])
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[            GBID gbidAffix = tACD.listIdentifiedAffixGBIDs.GetNext(pos);
            if (gbidAffix == gbidEnchantedAffixOld)
            {
                continue;
            }
]=]
    [=[            GBID gbidAffix = tACD.listIdentifiedAffixGBIDs.GetNext(pos);
            if (gbidAffix == gbidEnchantedAffixOld)
            {
                continue;
            } gbidAffix = D3ModEnchantEffective(tACD, gbidAffix);
]=])
# Ramaladni's Gift (gift_sockets): on an item with sockets it adds one, up to three, and the gems
# stay in. On one without it does what the game does. It goes on every item type that can have a
# socket, as with sockets_everywhere above, whose text this patch finds.
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[SLOT_PLAYER_LEFT_HAND) && !d3_mod_on("sockets_everywhere"))]=]
    [=[SLOT_PLAYER_LEFT_HAND) && !d3_mod_on("sockets_everywhere") && !D3ModGiftSockets())]=])
# Kind: mod.
d3_patch_source_lines("X/Common/Items.cpp"
    [=[    if (ItemHasSockets(tACDItemTarget))
        return GAMEERROR_IARESULT_ALREADY_SOCKETED;]=]
    [=[    if (ItemHasSockets(tACDItemTarget) && !D3ModGiftCanAddTo(tACDItemTarget))
        return GAMEERROR_IARESULT_ALREADY_SOCKETED;]=])
# The bag's own screen for the gift asks once more, by itself, whether the item has no sockets.
# Kind: mod.
if(D3_DECOMP_TARGETED_USE)
    d3_patch_source_lines("X/Common/Items.cpp"
        [=[tACDItem.hGB.eType == GB_ITEMS && tACDItem.AttributesGetInt(ATTRIBUTE_SOCKETS) == 0;]=]
        [=[tACDItem.hGB.eType == GB_ITEMS && (tACDItem.AttributesGetInt(ATTRIBUTE_SOCKETS) == 0 || D3ModGiftCanAddTo(tACDItem));]=])
endif()
# The server's half of the Mystic: D3_ENCHANT_ADD stands for a property to add, the others the
# item has are what it really has now, and the offers may be many (enchanting_server.inc).
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    "GBID ItemGetEnchantedAffixOld(const ActorCommonData & tACDItem);  // X/Common/Items.cpp:5289

"
    "GBID ItemGetEnchantedAffixOld(const ActorCommonData & tACDItem);  // X/Common/Items.cpp:5289
${_enchanting_h}
int32 D3EnchantOffer(Player &, const LootSpecifier &, const GBHandleList &, int32); void D3EnchantSend(Player &, const PlayerList &, EnchantAffixChooseMessage &); const EnchantAffixChoice & D3EnchantChoice(const Player &, int32); GBID D3EnchantPlaceholder(const Player &, const ActorCommonData &, GBID);")
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    if (ItemIsAffixInherent(*ptACDItem, gbidAffixToReroll, TRUE))]=]
    [=[    const bool bD3Add = gbidAffixToReroll == D3_ENCHANT_ADD; if (bD3Add ? !D3ModEnchantCanAdd(*ptACDItem) : ItemIsAffixInherent(*ptACDItem, gbidAffixToReroll, TRUE))]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    if (ItemHasEnchantedAffix(*ptACDItem) && ItemGetEnchantedAffixOld(*ptACDItem) != gbidAffixToReroll)]=]
    [=[    if (!D3ModEnchantRework() && ItemHasEnchantedAffix(*ptACDItem) && ItemGetEnchantedAffixOld(*ptACDItem) != gbidAffixToReroll)]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[            tLootSpecifier.AddAffix(gbidAffix);]=]
    [=[            tLootSpecifier.AddAffix(D3ModEnchantEffective(*ptACDItem, gbidAffix));]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    if (!bAffixValid)]=]
    [=[    if (!bAffixValid && !bD3Add)]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    ScopedItemAffixLockR pdefAffix(gbidAffixToReroll);]=]
    [=[    ScopedItemAffixLockR pdefAffix(bD3Add ? ptACDItem->listIdentifiedAffixGBIDs.GetHead() : gbidAffixToReroll);  // to add: any one, unused]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[            if (gbidLegendaryAffixFamily != GBID_NONE &&
                pdefItem->bUseLegendaryAllowedTypes[i] &&]=]
    [=[            if (!bD3Add && gbidLegendaryAffixFamily != GBID_NONE &&
                pdefItem->bUseLegendaryAllowedTypes[i] &&]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    if (pdefAffix->eAffixGroup == AFFIXGROUP_MAJOR)]=]
    [=[    if (D3ModEnchantRework()) {} else if (pdefAffix->eAffixGroup == AFFIXGROUP_MAJOR)]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    int32 nOriginalAffixFrequencyWeight = LootGetAffixFrequencyWeight(pdefAffix, &tLootSpecifier);]=]
    [=[    int32 nOriginalAffixFrequencyWeight = bD3Add ? 0 : LootGetAffixFrequencyWeight(pdefAffix, &tLootSpecifier);]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    ConsoleScopedOverrideRNG overrideRNG(ptACDItem->AttributesGetInt(ATTRIBUTE_ENCHANTED_AFFIX_COUNT) +]=]
    [=[    ConsoleScopedOverrideRNG overrideRNG((bD3Add ? (int32)RandGetDWord(SGameGlobalsGet().rng) : 0) + ptACDItem->AttributesGetInt(ATTRIBUTE_ENCHANTED_AFFIX_COUNT) +]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    while (nCount < 3)]=]
    [=[    while (!D3ModEnchantList() && nCount < 3)]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    if (nCount < 2)]=]
    [=[    if (D3EnchantOffer(tPlayer, tLootSpecifier, lstReplacementAffixes, nCount) < 2)]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    if (!ItemHasEnchantedAffix(*ptACDItem))
    {
        ptACDItem->AttributesSetInt(ATTRIBUTE_ENCHANTED_AFFIX_OLD, gbidAffixToReroll);]=]
    [=[    if (bD3Add && !ItemHasEnchantedAffix(*ptACDItem)) {} else if (!ItemHasEnchantedAffix(*ptACDItem))
    {
        ptACDItem->AttributesSetInt(ATTRIBUTE_ENCHANTED_AFFIX_OLD, gbidAffixToReroll);]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    MessageSendToClient(listDestPlayers, SMSG_CHOOSE_ENCHANT_AFFIX, &tMessage, sizeof(tMessage));]=]
    [=[    D3EnchantSend(tPlayer, listDestPlayers, tMessage);]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    if (!bValidReplacedAffix)]=]
    [=[    if (!bValidReplacedAffix && !(gbidRemovedBaseAffix == D3_ENCHANT_ADD && D3ModEnchantCanAdd(*ptACDItem)))]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[    GBID gbidAffixChoice = tPlayer.tVendorData.tEnchantAffixChoices[nAffixChoice].gbidAffix;
    uint32 dwAffixSeed = tPlayer.tVendorData.tEnchantAffixChoices[nAffixChoice].dwSeed;]=]
    [=[    GBID gbidAffixChoice = D3EnchantChoice(tPlayer, nAffixChoice).gbidAffix;
    uint32 dwAffixSeed = D3EnchantChoice(tPlayer, nAffixChoice).dwSeed;]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[            int32 nSocketsDelta = ItemAffixGetNumSockets(ptACDItem->hGB.gbid, gbidAffixChoice) -
                                  ItemAffixGetNumSockets(ptACDItem->hGB.gbid, gbidAffixToBeReplaced);]=]
    [=[            gbidAffixToBeReplaced = D3ModEnchantEffective(*ptACDItem, gbidRemovedBaseAffix); int32 nSocketsDelta = ItemAffixGetNumSockets(ptACDItem->hGB.gbid, gbidAffixChoice) -
                                  (gbidAffixToBeReplaced == GBID_NONE ? 0 : ItemAffixGetNumSockets(ptACDItem->hGB.gbid, gbidAffixToBeReplaced));]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[        tGenerator.set_enchanted_affix_old(gbidRemovedBaseAffix);]=]
    [=[        { const GBID gbidD3Place = D3EnchantPlaceholder(tPlayer, *ptACDItem, gbidAffixChoice); if (gbidD3Place == GBID_NONE && gbidRemovedBaseAffix == D3_ENCHANT_ADD) return; D3ModEnchantPrepare(tGenerator, gbidRemovedBaseAffix, gbidD3Place); } tGenerator.set_enchanted_affix_old(gbidRemovedBaseAffix);]=])
# Kind: mod.
d3_patch_source_lines("X/Server/Crafting/SItemCrafting.cpp"
    [=[        tGenerator.set_enchanted_affix_count(ptACDItem->AttributesGetInt(ATTRIBUTE_ENCHANTED_AFFIX_COUNT));]=]
    [=[        tGenerator.set_enchanted_affix_count(Math::Max(ptACDItem->AttributesGetInt(ATTRIBUTE_ENCHANTED_AFFIX_COUNT), 1));]=])
# Kind: mod.
d3_patch_source("X/Server/Crafting/SItemCrafting.cpp" --append "#include \"${PROJECT_SOURCE_DIR}/src/mods/enchanting_server.inc\"")
# The price from a list, for the server and the Mystic's screen alike.
# Kind: mod.
d3_patch_source_lines("X/Common/Crafting/ItemCrafting.cpp"
    [=[    return flCostMultiplier;
}

int32 ItemCrafting_GetEnchantAffixCost(
    ActorCommonData & tACDItem)]=]
    "    return flCostMultiplier;
}
${_enchanting_h}
int32 ItemCrafting_GetEnchantAffixCost(
    ActorCommonData & tACDItem)")
# Kind: mod.
d3_patch_source_lines("X/Common/Crafting/ItemCrafting.cpp"
    [=[    nCost = (int32)((float)nCost * flItemLevelCostMultiplier * flUseCountCostMultiplier * flCraftedCostMultiplier);]=]
    [=[    nCost = (int32)((float)nCost * flItemLevelCostMultiplier * flUseCountCostMultiplier * flCraftedCostMultiplier) * D3ModEnchantPrice();]=])
# Kind: mod.
d3_patch_source_lines("X/Common/Crafting/ItemCrafting.cpp"
    [=[    // Inferred clamp: the original returns max(nMaxIngredients, 0) (bic w19, w22, w22, asr #31 on line 1788).]=]
    [=[    for (int32 i = 0; i < nMaxIngredients; ++i) arOutIngredients[i].nQuantity *= D3ModEnchantPrice();]=])
# The Mystic's screen: with every property open to a change, an enchanted item shows the same list
# as any other, and the offers are whatever has arrived. Its lists: UIEnchantCommon.cpp.patch.
# Kind: mod.
d3_patch_source_lines("${_ui}/UIConsoleEnchantView.cpp"
    [=[// line 27
static inline void sUpdateAffixListItemUI(]=]
    "${_enchanting_h}
static inline void sUpdateAffixListItemUI(")
# Kind: mod.
d3_patch_source_lines("${_ui}/UIConsoleEnchantView.cpp"
    [=[    if (m_eState == STATE_WAITING_FOR_ENCHANT_RESPONSE)]=]
    [=[    if (m_eState == STATE_WAITING_FOR_ENCHANT_RESPONSE && D3ModEnchantCollect(ptMessage->tEnchantAffixChoices, ptMessage->nEnchantAffixChoicesCount))]=])
# Kind: mod.
d3_patch_source_lines("${_ui}/UIConsoleEnchantView.cpp"
    [=[            ptMessage->tEnchantAffixChoices,
            ptMessage->nEnchantAffixChoicesCount);]=]
    [=[            D3ModEnchantOffers(),
            D3ModEnchantOfferCount());]=])
# Kind: mod.
d3_patch_source_lines("${_ui}/UIConsoleEnchantView.cpp"
    [=[    return ptACDItem != NULL && ItemHasEnchantedAffix(*ptACDItem);]=]
    [=[    return ptACDItem != NULL && ItemHasEnchantedAffix(*ptACDItem) && !D3ModEnchantRework();]=])
list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/enchanting.cpp")

# Shared hooks: decomp files that more than one mod needs are patched once here, to
# call src/mods/hooks.cpp, which calls each mod in D3_SHARED_HOOKS.
if(D3_SHARED_HOOKS)
    set(_hook_defs)
    foreach(_mod IN LISTS D3_SHARED_HOOKS)
        list(APPEND _hook_defs "D3_HOOK_${_mod}=1")
    endforeach()
    list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/hooks.cpp")
    set_source_files_properties("${PROJECT_SOURCE_DIR}/src/mods/hooks.cpp" PROPERTIES COMPILE_DEFINITIONS "${_hook_defs}")
endif()

# Enemy nameplates: the PC version uses Blizzard's Exo (ExocetLight) font. Optional switch.
# Kind: mod.
d3_patch_source_lines("X/Client/UserInterface/Interface/UIGame.cpp"
    [=[    tTextMonsterHPBar.SetText(usName, FALSE);]=]
    [=[    tTextMonsterHPBar.SetText(usName, FALSE);
    {
        // Remember the layout's own fonts, so turning PC Fonts off puts them back.
        static SNO s_snoNameFont = SNO_NONE, s_snoAffixFont = SNO_NONE;
        const SNO snoExo = GlobalSNOGet(GLOBALSNO_FONT_EXOCETLIGHT);
        if (s_snoNameFont == SNO_NONE && tTextMonsterHPBar.GetFont() != snoExo) s_snoNameFont = tTextMonsterHPBar.GetFont();
        if (s_snoAffixFont == SNO_NONE && tTextMonsterAffixes.GetFont() != snoExo) s_snoAffixFont = tTextMonsterAffixes.GetFont();
        if (d3_mod_on("pc_fonts")) {
            tTextMonsterHPBar.SetFont(snoExo);
            tTextMonsterAffixes.SetFont(snoExo);
        } else {
            if (s_snoNameFont != SNO_NONE) tTextMonsterHPBar.SetFont(s_snoNameFont);
            if (s_snoAffixFont != SNO_NONE) tTextMonsterAffixes.SetFont(s_snoAffixFont);
        }
    }]=])

list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/hud_corner.cpp")

# PC Fonts: the on-floor item name is an RActorTag whose font is reset every update.
# Kind: mod.
d3_patch_source_lines("X/Client/UserInterface/Interface/UIGame.cpp"
    [=[    tTag.SetFont(GlobalSNOGet(CWorldIsRetro() ? cgeDefaultFontForRetroText : cgeDefaultFontForInGameText));]=]
    [=[    tTag.SetFont(GlobalSNOGet(CWorldIsRetro() ? cgeDefaultFontForRetroText : (d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : cgeDefaultFontForInGameText)));]=])

# PC Fonts: all in-world nameplates/prompts (NPC names, items, containers, shrine tags).
# Same-string SetText early-outs without re-layout, so a nameplate laid out in the old
# font keeps its old rect after a live PC Fonts toggle and wider serif glyphs clip at
# both edges; clear the text once when the font actually changes so the following
# SetText re-measures with the new font.
# Kind: mod.
d3_patch_source_lines("X/Client/UserInterface/Interface/UIGame.cpp"
    [=[            tText.SetFont(GlobalSNOGet(CWorldIsRetro() ? cgeDefaultFontForRetroText : cgeDefaultFontForInGameText));]=]
    [=[            const SNO snoPrevNameplateFont = tText.GetFont();
            tText.SetFont(GlobalSNOGet(CWorldIsRetro() ? cgeDefaultFontForRetroText : (d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : cgeDefaultFontForInGameText)));
            if (tText.GetFont() != snoPrevNameplateFont) tText.SetText("", FALSE);]=])
# Kind: mod.
d3_patch_source_lines("X/Client/UserInterface/Interface/UIGame.cpp"
    [=[            TextRenderProperties tProps(GlobalSNOGet(cgeDefaultFontForInGameText), FONT_DEFAULT_SIZE, 1.0f, 1.0f);]=]
    [=[            TextRenderProperties tProps(GlobalSNOGet(d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : cgeDefaultFontForInGameText), FONT_DEFAULT_SIZE, 1.0f, 1.0f);]=])
# PC Fonts: Serif's size 16 maps to a much larger glyph set than SansSerif's 16 in the
# primary world-label path; use a smaller size so labels keep their original scale.
# Kind: mod.
d3_patch_source_lines("X/Client/UserInterface/Interface/UIGame.cpp"
    [=[    tTag.SetFont(GlobalSNOGet(CWorldIsRetro() ? cgeDefaultFontForRetroText : (d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : cgeDefaultFontForInGameText)));]=]
    [=[    tTag.SetFont(GlobalSNOGet(CWorldIsRetro() ? cgeDefaultFontForRetroText : (d3_mod_on("pc_fonts") ? GLOBALSNO_FONT_SERIF : cgeDefaultFontForInGameText)));
    if (d3_mod_on("pc_fonts") && !CWorldIsRetro()) tTag.SetFontSize(12);]=])

list(APPEND D3_DECOMP_SOURCES "${PROJECT_SOURCE_DIR}/src/mods/map_overlay.cpp")

# D3_MOD_MENU_WRAP (setting menu_wrap, issue #275; on unless set empty or 0): in a vertical
# console list (Options, the Mods pages, the main menu, inventory and stash lists), pressing
# up on the first entry goes to the last and down on the last goes to the first. Only a new
# press wraps: holding the D-pad or stick still stops at the end, so a held scroll doesn't
# loop. Lists that hand the edge to another list (the party screen's lists set an
# OnScrolledOff function) keep doing that. Disabled entries are skipped as the game does.
set(D3_MOD_MENU_WRAP "1" CACHE STRING "Mod: menu lists wrap from the top to the bottom and back; 1 for on (the default), empty or 0 for off")

# D3_MOD_MAP_DPAD (setting map_dpad, issue #581; on unless set empty or 0): the d-pad moves
# between acts on the World map and waypoints on the Act map, as the left stick does
# (patches/X/Client/UserInterface/Console/UIConsoleWaypointMap.cpp.patch).
set(D3_MOD_MAP_DPAD "1" CACHE STRING "Mod: the d-pad moves around the World and Act maps too; 1 for on (the default), empty or 0 for off")

# The patches in patches/, one file per decomp file (docs/PATCHES.md). Patches made from
# settings or loops stay above, in CMake. A decomp file's patches all live in one place.
execute_process(COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tools/patch_files.py" cmake
        "${PROJECT_SOURCE_DIR}/patches" "${CMAKE_BINARY_DIR}/generated/patches.cmake"
    RESULT_VARIABLE _status)
if(NOT _status EQUAL 0)
    message(FATAL_ERROR "tools/patch_files.py failed: a file in patches/ could not be read")
endif()
include("${CMAKE_BINARY_DIR}/generated/patches.cmake")
d3_apply_patches()
add_library(d3_decomp OBJECT EXCLUDE_FROM_ALL ${D3_DECOMP_SOURCES})
set_property(SOURCE "${PROJECT_SOURCE_DIR}/src/mods/scripts.cpp" TARGET_DIRECTORY d3_decomp APPEND PROPERTY
    INCLUDE_DIRECTORIES "${CMAKE_BINARY_DIR}/generated/scripts")
get_property(_patched_sources GLOBAL PROPERTY D3_PATCHED_SOURCES)
foreach(_entry IN LISTS _patched_sources)
    string(REPLACE "|" ";" _pair "${_entry}")
    list(GET _pair 0 _file)
    list(GET _pair 1 _dir)
    set_source_files_properties("${_file}" TARGET_DIRECTORY d3_decomp PROPERTIES INCLUDE_DIRECTORIES "${_dir}")
endforeach()
target_link_libraries(d3_decomp PRIVATE d3_decomp_flags)
if(D3_NO_SWITCH)
    target_sources(d3_decomp PRIVATE "${_desktop_header}")
    set_property(SOURCE "${_desktop_header_root}/${_desktop_auth_source}"
                        "${_desktop_header_root}/X/Client/Console/LobbyService.cpp"
        TARGET_DIRECTORY d3_decomp APPEND PROPERTY INCLUDE_DIRECTORIES "${_src}/${_desktop_auth_dir}")
endif()

# Libraries the original built with `char` unsigned (recorded in its debug info).
file(GLOB_RECURSE _unsigned_char CONFIGURE_DEPENDS
    "${_contrib_glob}/BlizzardProtoBuf/*.cc" "${_contrib_glob}/DemonWare/*.cpp" "${_contrib_glob}/lua/src/*.c"
    "${_src_glob}/Externals/curl/*.c")
if(D3_NO_SWITCH)
    list(APPEND _unsigned_char "${_desktop_header_root}/${_desktop_auth_source}")
endif()
set_property(SOURCE ${_unsigned_char} TARGET_DIRECTORY d3_decomp APPEND PROPERTY COMPILE_OPTIONS -funsigned-char)

# curl 7.55.1 (decomp 2.7.7) is upstream source configured by its own lib/curl_config.h, with
# the socket headers Nintendo's SDK gives it in siglo/include. The older decomp curl needs none
# of this, so it is only added when that config file is there.
if(NOT (WIN32 OR ANDROID) AND EXISTS "${_src}/Externals/curl/lib/curl_config.h")
    file(GLOB_RECURSE _curl_sources CONFIGURE_DEPENDS "${_src_glob}/Externals/curl/*.c")
    set_property(SOURCE ${_curl_sources} TARGET_DIRECTORY d3_decomp APPEND PROPERTY
        COMPILE_DEFINITIONS HAVE_CONFIG_H BUILDING_LIBCURL CURL_STATICLIB)
    set_property(SOURCE ${_curl_sources} TARGET_DIRECTORY d3_decomp APPEND PROPERTY
        INCLUDE_DIRECTORIES "${_src}/Externals/curl/siglo/include" "${_src}/Externals/curl/lib"
        "${_src}/Externals/curl" "${_src}/Programs/Eris/Outputs/Include" "${_contrib}/Zlib")
endif()

file(GLOB _pcre CONFIGURE_DEPENDS "${_contrib_glob}/PCRE/*.c")
set_source_files_properties(${_pcre} TARGET_DIRECTORY d3_decomp PROPERTIES
    COMPILE_DEFINITIONS HAVE_CONFIG_H
    INCLUDE_DIRECTORIES "${_contrib}/PCRE")

set(_ogg "${_contrib}/OggVorbis")
file(GLOB_RECURSE _ogg_sources CONFIGURE_DEPENDS "${_contrib_glob}/OggVorbis/*.c")
set_source_files_properties(${_ogg_sources} TARGET_DIRECTORY d3_decomp PROPERTIES
    COMPILE_OPTIONS "-std=gnu89;-funsigned-char;-ffast-math"
    INCLUDE_DIRECTORIES "${_ogg}/libogg/include;${_ogg}/libvorbis/include;${_ogg}/libvorbis/lib;${_ogg}/libtheora/include")

# LibTomCrypt 1.10 / LibTomMath 0.38, configured as in the decomp.
set(_tom "${_contrib}/DemonWare/external")
file(GLOB_RECURSE _tom_sources CONFIGURE_DEPENDS "${_contrib_glob}/DemonWare/external/libtomcrypt/src/*.c" "${_contrib_glob}/DemonWare/external/libtommath/*.c")
if(D3_NO_SWITCH)
    set(_desktop_link_data "${PROJECT_SOURCE_DIR}/src/desktop/link_data.c")
    target_sources(d3_decomp PRIVATE "${_desktop_link_data}")
    list(APPEND _tom_sources "${_desktop_link_data}")
endif()
set_source_files_properties(${_tom_sources} TARGET_DIRECTORY d3_decomp PROPERTIES
    COMPILE_DEFINITIONS "LTC_SOURCE;ARGTYPE=3;LTC_NO_TEST;LTM_DESC;LTC_NO_CIPHERS;DES;RIJNDAEL;LTC_NO_HASHES;SHA512;SHA384;SHA256;SHA224;SHA1;MD5;TIGER;LTC_NO_PRNGS;YARROW;FORTUNA;YARROW_AES=3;FORTUNA_POOLS=32;FORTUNA_WD=10;XMALLOC=libTomCryptMalloc;XREALLOC=libTomCryptRealloc;XCALLOC=libTomCryptCalloc;XFREE=libTomCryptFree;XQSORT=libTomCryptQsort"
    INCLUDE_DIRECTORIES "${_tom}/libtomcrypt/upstream-headers;${_tom}/libtommath")

# Sources that embed the Switch libc's 32-byte pthread mutex (see the header).
file(GLOB_RECURSE _nnmusl_mutex CONFIGURE_DEPENDS "${_contrib_glob}/Domino/*.cpp" "${_contrib_glob}/blz/src/linux/mutex_linux.cpp")
set_property(SOURCE ${_nnmusl_mutex} TARGET_DIRECTORY d3_decomp APPEND PROPERTY
    COMPILE_OPTIONS "--include=${PROJECT_SOURCE_DIR}/src/compat/d3_nnmusl_mutex_rename.h")
set_property(SOURCE "${_contrib}/BlizzardProtoBuf/2.6.0/src/src/google/protobuf/stubs/common.cc"
    TARGET_DIRECTORY d3_decomp APPEND PROPERTY
    COMPILE_OPTIONS "--include=${PROJECT_SOURCE_DIR}/src/compat/d3_nnmusl_mutex_protobuf.h")
