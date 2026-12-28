// The settings' rows of the Options menu (options_page.inc): its Mods pages, and the rows
// added to the game's own Video and Multiplayer pages; and how a row's command is read.
//
// A row is a label, a command and a description (shown below the Options list while the row
// is chosen). Its command names a setting (src/compat/d3_mod_settings.h):
//   "set <name> <value>|<value>|..."  one of the values; a value may carry a label after "="
//                                     ("-1=60 (console)")
//   "on <name>"                       a setting on (1) or off (0)
//   "item <name> <item>"              one item of a comma-separated list
//   "item~ <name> <item>"             the same, ticked while the list does NOT name the item (a
//                                     list of what is turned off, for things on by default)
// The command word may end in "*" for a setting that takes effect at the next start, "!"
// for one whose items are saved with heroes (turning it off asks for a second press) and "~"
// for an item row whose list names what is off.
// The setting names are also RecompLauncher's setting ids: keep them as they are.
#pragma once

#include "shadow_size.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace D3ModRows {

// A settings command, split up: its kind ("set", "on" or "item"), flags, setting and argument.
struct D3ModRow
{
    char szKind[8];
    bool bRestart, bSaved, bInverted;
    char szName[48];
    const char * szArg;
};

static inline bool sParseRow(LPCSTR szCommand, D3ModRow & tRow)
{
    memset(&tRow, 0, sizeof tRow);
    int n = 0;
    while (szCommand[n] && szCommand[n] != ' ' && szCommand[n] != '*' && szCommand[n] != '!' && szCommand[n] != '~' && n < 7)
    {
        tRow.szKind[n] = szCommand[n];
        n++;
    }
    if (strcmp(tRow.szKind, "set") != 0 && strcmp(tRow.szKind, "on") != 0 && strcmp(tRow.szKind, "item") != 0 &&
        strcmp(tRow.szKind, "page") != 0)
    {
        return false;
    }
    for (; szCommand[n] == '*' || szCommand[n] == '!' || szCommand[n] == '~'; n++)
    {
        (szCommand[n] == '*' ? tRow.bRestart : szCommand[n] == '!' ? tRow.bSaved : tRow.bInverted) = true;
    }
    while (szCommand[n] == ' ')
    {
        n++;
    }
    int i = 0;
    while (szCommand[n] && szCommand[n] != ' ' && i < (int)sizeof(tRow.szName) - 1)
    {
        tRow.szName[i++] = szCommand[n++];
    }
    tRow.szArg = szCommand[n] == ' ' ? szCommand + n + 1 : szCommand + n;
    return true;
}

// The <nIndex>th value of a set row ("value=label|..."), into szValue and szLabel; false past the end.
static inline bool sSetValue(const char * szArg, int nIndex, char * szValue, char * szLabel, size_t nSize)
{
    for (int i = 0; ; i++)
    {
        const char * szEnd = strchr(szArg, '|');
        size_t nLen = szEnd ? (size_t)(szEnd - szArg) : strlen(szArg);
        if (i == nIndex)
        {
            const char * szEq = (const char *)memchr(szArg, '=', nLen);
            size_t nValue = szEq ? (size_t)(szEq - szArg) : nLen;
            snprintf(szValue, nSize, "%.*s", (int)nValue, szArg);
            if (szEq)
            {
                snprintf(szLabel, nSize, "%.*s", (int)(nLen - nValue - 1), szEq + 1);
            }
            else
            {
                snprintf(szLabel, nSize, "%.*s", (int)nValue, szArg);
            }
            return true;
        }
        if (!szEnd)
        {
            return false;
        }
        szArg = szEnd + 1;
    }
}

static inline bool sShadowSizeChoice(const D3ModRow & tRow, const char * szCurrent)
{
    return strcmp(tRow.szName, "shadow_size") == 0 &&
           (!*szCurrent || strcmp(szCurrent, "-") == 0 || strcmp(szCurrent, "0") == 0 ||
            strcmp(szCurrent, "-1") == 0 || strcmp(szCurrent, "2048") == 0);
}

// Which of a set row's values the setting has (unset, "-" and "0" count as the same), or 0.
// An unset setting whose row offers "-1" has that: -1 is how a row names the game's own
// value (fps_cap's 60).
static inline int sSetIndex(const D3ModRow & tRow, const char * szCurrent, bool bStart = false)
{
    char szValue[64], szLabel[64];
    if (sShadowSizeChoice(tRow, szCurrent))
    {
        // The menu and launcher store -1 for 2048. Accept a literal 2048 too, and
        // show the effective default when no particular size has been selected.
        const bool bLarger = strcmp(szCurrent, "2048") == 0 || strcmp(szCurrent, "-1") == 0 ||
                             D3ModEffectiveShadowSize(bStart) == 2048;
        for (int i = 0; sSetValue(tRow.szArg, i, szValue, szLabel, sizeof szValue); i++)
        {
            const bool bMatches = bLarger ? strcmp(szValue, "-1") == 0 || strcmp(szValue, "2048") == 0
                                          : strcmp(szValue, "1024") == 0;
            if (bMatches)
            {
                return i;
            }
        }
    }
    if (!*szCurrent)
    {
        for (int i = 0; sSetValue(tRow.szArg, i, szValue, szLabel, sizeof szValue); i++)
        {
            if (strcmp(szValue, "-1") == 0)
            {
                return i;
            }
        }
    }
    for (int i = 0; sSetValue(tRow.szArg, i, szValue, szLabel, sizeof szValue); i++)
    {
        const bool bEmpty = !*szCurrent || strcmp(szCurrent, "-") == 0 || strcmp(szCurrent, "0") == 0;
        const bool bValueEmpty = !*szValue || strcmp(szValue, "-") == 0 || strcmp(szValue, "0") == 0;
        if (strcasecmp(szValue, szCurrent) == 0 || (bEmpty && bValueEmpty))
        {
            return i;
        }
    }
    return 0;
}

}  // namespace D3ModRows

// The theme setting's items are season themes (src/mods/theme.cpp): the setting may also be a
// season number or "Season", which stand for their themes' buffs, so its rows ask the theme
// code what is on and change it through it. Weak: the platform layer includes this file too
// (the overlay menu), also in builds without the game, where theme rows act as plain lists.
__attribute__((weak)) bool D3ModThemeHas(const char * szKeys);
__attribute__((weak)) void D3ModThemeSet(const char * szKeys, bool bOn);

namespace D3ModRows {

static inline bool sIsThemeRow(const D3ModRow & tRow)
{
    return strcmp(tRow.szKind, "item") == 0 && strcmp(tRow.szName, "theme") == 0 && D3ModThemeHas && D3ModThemeSet;
}

// Turns an item row's item on or off.
static inline void sSetItem(const D3ModRow & tRow, bool bOn)
{
    if (sIsThemeRow(tRow))
    {
        D3ModThemeSet(tRow.szArg, bOn);
        return;
    }
    d3_mod_set_item(tRow.szName, tRow.szArg, tRow.bInverted ? !bOn : bOn);
}

static inline bool sRowOn(const D3ModRow & tRow, bool bStart)
{
    if (sIsThemeRow(tRow))
    {
        return D3ModThemeHas(tRow.szArg);
    }
    if (strcmp(tRow.szKind, "item") == 0)
    {
        return ((bStart ? d3_mod_start_has(tRow.szName, tRow.szArg) : d3_mod_has(tRow.szName, tRow.szArg)) != 0) != tRow.bInverted;
    }
    return (bStart ? d3_mod_start_on(tRow.szName) : d3_mod_on(tRow.szName)) != 0;
}

// Video: rows added to the end of the game's own Options > Video page (issue #53), after its
// brightness and subtitles, as a PC version's display settings would be.
static const char * const kD3ModVideoRows[][3] = {
    {"Windowed", "on windowed",
     "Plays in a window you can resize instead of full screen. F11 (Cmd+F on a Mac) switches too."},
    {"Render size", "set* render_size 1600x900=1600x900 (16:9)|1920x1080=1920x1080 (16:9)|2560x1440=2560x1440 (16:9)|"
     "3840x2160=3840x2160 (16:9)|1920x1200=1920x1200 (16:10)|2560x1600=2560x1600 (16:10)|1280x960=1280x960 (4:3)|1440x1080=1440x1080 (4:3)|1920x1440=1920x1440 (4:3)|2560x1080=2560x1080 (21:9)|"
     "3440x1440=3440x1440 (21:9)|3840x1080=3840x1080 (32:9)|5120x1440=5120x1440 (32:9)",
     "Size and shape drawn. Match your screen's shape for a wider view. Bigger is slower."},
    {"Frame cap", "set fps_cap 30|40|45|-1=60 (console)|75|90|120|144|165|240|0=none",
     "Most frames a second. None goes as fast as your PC can (up to 360). Game speed stays the same."},
    {"Dynamic resolution", "on dynamic_res",
     "Draws the world smaller in busy fights to keep the frame rate, as on the Switch. HUD stays sharp."},
    {"Lowest dynamic size", "set dynamic_res_min 50=50%|60=60%|-1=70% (Switch)|85=85%",
     "How small dynamic resolution may draw the world. Lower keeps the frame rate up but blurs more."},
    {"Vsync", "on vsync",
     "Shows each frame in step with the display so the picture doesn't tear."},
    {"Frame counter", "on fps",
     "Shows frames a second and frame time in the top-left corner."},
    {"Frame pacing log", "set frame_log 0=off|1=on|2=on + snapshots",
     "Writes frame times, stutters and why they happened to d3.log. Snapshots add what the game was doing in long hitches."},
    {"Anisotropic filtering", "item* graphics Anisotropic",
     "Keeps slanted surfaces such as the ground sharp into the distance."},
    {"Sharper textures", "item* graphics TextureDetail",
     "Uses more detailed textures, so ground and walls blur less."},
    {"Shadow detail", "set* shadow_size 1024=1024 (console)|-1=2048|4096",
     "Sharper shadow edges at higher sizes. 4096 uses about 300 MB more graphics memory."},
    {"Texture cache", "set* texture_cache -1=Auto|0=Fixed",
     "How many textures stay loaded. Auto keeps more on PCs with more memory, so returning to an area hitches less. Fixed keeps 3 GB."},
    {"PS4 pack", "set ps4_pack 1=In use",
     "Better pictures and films from your PS4 copy, added by setup."},
    {"Reflections", "item* graphics Reflections",
     "Turns on the game's reflections, which consoles leave off."},
    {"Sharpen", "item graphics Sharpen",
     "A light sharpening pass over the picture. Menus and text are left alone."},
    {"MetalFX upscaling", "on filter_upscale",
     "Scales the picture up to the window with Apple's MetalFX."},
    {"FSR 1 upscaling", "on fsr",
     "AMD FSR 1 scales the picture up to the window, sharper than a plain stretch."},
    {"Temporal upscaling", "set fsr3 0=off|1=quality|2=balanced|3=performance|4=native",
     "Experimental. Draws the world smaller and rebuilds it from several frames: AMD FSR 3, or MetalFX on a Mac. Moving things may smear."},
    {"Sharpening", "set sharpen 0=off|0.25|0.5|0.75|1",
     "AMD's RCAS sharpening on the whole picture. Goes well with FSR 1."},
    {"FXAA", "on fxaa",
     "The game's own edge smoothing. Off is sharper, with jagged edges."},
    {"MSAA", "set msaa 1=off|2=2x|4=4x",
     "Smooths the edges of the world's shapes with more samples a pixel. 4x is slowest."},
    {"Ambient occlusion", "set filter_ao 0=off|0.5|1",
     "Soft shading where surfaces meet, worked out from the depth of the picture."},
    {"Bounce light", "set ssgi 0=off|0.5=subtle|1=normal|2=strong",
     "Light bounces off lit floors and walls onto what is round them, picking up their colour."},
    {"Light shadows", "set light_shadows 0=off|1=subtle|2=medium|3=strong",
     "Torches, candles and your hero's light cast short shadows. Spell effects and ground warnings stay as bright."},
    {"Spell glow", "set spell_glow 0=off|0.5=subtle|1=normal|2=strong",
     "Fire, lightning and other spell effects light up the ground, walls and monsters round them."},
    {"HDR colour", "set* hdr 0=off|1=on",
     "Draws the world in 16-bit colour: smoother dark rooms and fog, and bright fire and spells keep their colour instead of turning flat white. Takes effect at the next start."},
    {"Light fog", "set light_fog 0=off|0.5=subtle|1=normal|2=thick",
     "The air round torches, lanterns and candles glows softly in their colour, like a dusty or smoky room."},
    {"Button prompts", "set* controller_icons Auto|Switch|Xbox|PlayStation",
     "Which controller's buttons are shown. Auto follows your controller; most PC pads, such as 8BitDo's, count as Xbox."},
    {"Text size", "set* text_size 0=normal|2=larger|4=largest",
     "Draws menu and HUD text bigger. Labels with no room for it stay at their usual size."},
    {"Full effects in co-op", "item qol CoopEffects",
     "Keeps every spell effect with 2 to 4 players on one screen; the game cuts some."},
};

// Multiplayer: rows added to the end of the game's own Options > Multiplayer page.
static const char * const kD3ModMultiplayerRows[][3] = {
    {"LAN play", "on* lan",
     "Play with copies on your network or VPN: Network Settings > Local Communication."},
    {"Local co-op saves", "set coop_saves own=each pad its own|guest=guests",
     "Own: each controller plays its own heroes. Guests: players 2-4 aren't kept."},
};

// Looks: the Options menu's "Mods: Looks", effects drawn over the finished 3D picture.
static const char * const kD3ModLooksRows[][3] = {
    {"Look", "set filter_look none|vivid|gritty|noir|sepia|warm|cold|bleach",
     "A colour grade over the 3D picture. The HUD and menus keep their colours."},
    {"Look strength", "set filter_strength 1|0.75|0.5|0.25",
     "How much of the look is mixed in: 1 is all of it."},
    {"Vignette", "set filter_vignette 0=off|0.5|1",
     "Darkens the corners of the picture."},
    {"Film grain", "set filter_grain 0=off|0.5|1",
     "Adds moving film grain."},
    {"Colour fringing", "set filter_fringe 0=off|0.5|1",
     "Splits the colours slightly towards the edges, like an old lens."},
    {"Scanlines", "set filter_crt 0=off|0.5|1",
     "Dark lines across the picture, like an old CRT television."},
    {"Pixel art", "set filter_pixel 0=off|2|4|8",
     "Draws the world in big square pixels of this size."},
    {"Tilt-shift", "set filter_tiltshift 0=off|0.5|1",
     "Blurs the top and bottom of the picture, so the world looks like a miniature model."},
    {"Fog", "set filter_fog 0=off|0.5|1",
     "A haze that thickens with distance."},
    {"Outlines", "set filter_outline 0=off|0.5|1",
     "Dark lines round shapes, for a cel-shaded look."},
    {"Darkening of Tristram look", "on filter_retro",
     "Every area in the anniversary dungeon's Diablo 1 look."},
    {"Darkening of Tristram look off", "on darkening_off",
     "The anniversary dungeon itself in the normal look, and New Tristram keeps its music."},
    {"Hide buff transformations", "on hide_buff_looks",
     "Archon, Wrath, Akarat's, Epiphany and Vengeance keep heroes' own look."},
};

// The classes' own mods: the Options menu's "Mods: Classes" lists the classes that have some,
// and each opens a page of its rows.
static const char * const kD3ModCrusaderRows[][3] = {
    {"Whimsyshire Steed Charge", "on* whimsy_steed",
     "Steed Charge's horse in Whimsyshire's rainbow."},
};

// Accessibility: the Options menu's "Mods: Accessibility", for players who need the game to
// look or play differently (issue #133).
static const char * const kD3ModAccessibilityRows[][3] = {
    {"No hit flash", "item qol NoHitFlash",
     "Monsters don't flash bright when hit, for players sensitive to flashing light."},
    {"No screen shake", "on no_screen_shake",
     "Turns off the camera's shaking from blasts, quakes and big hits."},
    {"Swap sticks", "on swap_sticks",
     "The left stick does the right stick's job and the other way round, clicks too. For one-handed play."},
    {"Vibration", "set vibration normal=Normal|light=Light|strong=Strong|off=Off",
     "How strongly the controller rumbles when the game shakes it."},
    {"Rumble for every skill", "on skill_rumble",
     "Every skill and its hits rumble the controller, bigger skills harder. Vibration sets the strength."},
    {"Text size", "set* text_size 0=normal|2=larger|4=largest",
     "Draws menu and HUD text bigger (next start). Labels with no room for it stay at their usual size."},
    {"Subtitle size", "set subtitle_size normal=Normal|large=Large|huge=Huge",
     "Bigger subtitles in films."},
    {"Subtitle colour", "set subtitle_color white=White|yellow=Yellow",
     "The colour of film subtitles and quest dialogue text."},
    {"Subtitle background", "on subtitle_background",
     "Puts a dark box behind film subtitles so they stay readable over bright scenes."},
    {"Loot ping", "set loot_ping off=Off|legendary=Legendary|rare=Rare and up|magic=Magic and up",
     "Every 2 seconds the best item lying on screen plays its drop sound again from where it lies."},
    {"Objective ping", "on objective_ping",
     "A chime plays from the direction of the current objective or quest target every few seconds, faster when close."},
    {"Toggle channelled skills", "on channel_toggle",
     "Whirlwind, Strafe, Disintegrate and other held skills start with one press and stop with the next."},
    {"Sticky target lock", "on sticky_target_lock",
     "Target lock locks on with one press and lets go with the next, instead of only while held."},
    {"Pointer size", "set cursor_size normal=Normal|large=Large|huge=Huge",
     "Draws the mouse pointer twice or three times as big."},
    {"Enemy outline colour", "set outline_color default=Red|yellow=Yellow|cyan=Cyan|magenta=Magenta|white=White",
     "The colour of the outline round the targeted enemy."},
    {"Hero outline", "set hero_outline off=Off|white=White|cyan=Cyan|gold=Gold",
     "Keeps your own hero outlined all the time, so you can find them in a busy fight."},
    {"Reduce strobing", "on reduce_strobing",
     "Holds back sudden bright flashes over the whole picture (lightning, big blasts). The HUD isn't changed."},
    {"Colour-blind filter", "set filter_colorblind none=Off|protanopia=Protanopia|deuteranopia=Deuteranopia|tritanopia=Tritanopia|sim_protanopia=Sim Protan|sim_deuteranopia=Sim Deutan|sim_tritanopia=Sim Tritan",
     "The PC game's colour-blind correction. Sim modes show what a colour-blind player sees. The HUD keeps its colours."},
};

// User Interface: the Options menu's "Mods: User Interface" > "Buff Countdown" submenu.
static const char * const kD3ModBuffRows[][3] = {
    {"Enable", "on buff_countdown", "Show remaining seconds above buff icons."},
    {"Countdown Color", "set buff_countdown_color white=White|gold=Gold", "Color of the countdown text."},
    {"All Timers Inside Icons", "on buff_countdown_inside", "Center every number inside its buff icon."},
};

// User Interface: the Options menu's "Mods: User Interface" > "Status" submenu.
static const char * const kD3ModStatusRows[][3] = {
    {"Enable", "on pcf_corner_info", "Show location, difficulty and level in the top right."},
    {"Show Time", "on pcf_corner_show_time", "Include the clock on the status line."},
    {"Time Format", "set pcf_corner_time_format 24h=24h|12h=12h", "24-hour (18:07) or 12-hour (6:07 PM)."},
};

// User Interface: the Options menu's "Mods: User Interface" > "Map Overlay" submenu (issue #293).
// Mods: Experimental. Mods that work but aren't finished: expect rough edges.
static const char * const kD3ModExperimentalRows[][3] = {
    {"Classless hero", "on classless",
     "Experimental. Use every class's skills: in Skills, page past the last category. They cost your own resource."},
    {"AI heroes", "set ai_heroes 0=Off|1=1|2=2|3=3",
     "Experimental. Heroes of any class that play beside you by themselves, like followers. Each joins a few seconds into a game; the first time you make or choose its hero. They keep their own gear and level."},
    {"Play as", "set ai_hero_control 0=Your hero|1=AI hero 1|2=AI hero 2|3=AI hero 3",
     "Moves your controller to an AI hero, to change its gear and skills in the usual menus. Yours plays by itself meanwhile."},
    {"AI heroes' loot", "set ai_hero_loot 0=Leave|1=Keep legendaries|2=Filter only",
     "AI heroes pick up the gear that drops for them and salvage what the Loot Filter doesn't keep; you get the materials. Keep legendaries always keeps those too. Filter only keeps just the filter's, and ancients."},
    {"Share progress with AI heroes", "on ai_hero_share",
     "AI heroes get your hero's Kanai's Cube powers, Altar of Rites seals, story progress and waypoints, and keep them. Nothing is taken from you or from them."},
    {"Full HUD for AI heroes", "on ai_hero_full_hud",
     "Shows each AI hero's skills, resource and buffs like a co-op player's. Off, they show small, like followers. The one you play always has the full HUD."},
    {"Choose AI heroes each time", "on ai_hero_choose",
     "Asks which hero each AI hero should be when it joins, instead of the one it played last."},
};

// Mods: Scripts (issue 73, src/mods/scripts.cpp): players' own Lua scripts in <save>/scripts.
// Each script is off until it is ticked in the F10 overlay's Scripts page (setting scripts_on).
static const char * const kD3ModScriptsRows[][3] = {
    {"Lua scripts", "set scripts -1=on|0=off",
     "Runs the .lua files in the scripts folder beside your saves. A changed file loads again by itself. Guide: docs/mods/SCRIPTS.md."},
    {"Script messages on screen", "set scripts_messages -1=on|0=off",
     "Shows scripts' messages and errors over the game. They always go to d3.log."},
};

static const char * const kD3ModMapOverlayRows[][3] = {
    {"Enable", "on map_overlay",
     "M on the keyboard, or the controller button below, shows a see-through map over the screen while you play."},
    {"Controller Button", "set map_overlay_button 0=None|1=L3|2=R3",
     "Clicking this stick shows or hides the map. Clicking both sticks together still opens Mods."},
    {"Transparency", "set map_overlay_alpha 60=60%|40=40%|25=25%|80=80%|100=Solid",
     "How solid the map is drawn. Lower lets more of the game show through."},
    {"Size", "set map_overlay_size 80=Large|60=Medium|40=Small|100=Screen Height|140=Whole Screen",
     "How much of the screen the map's oval covers. Whole Screen fades only at the corners."},
    {"Zoom", "set map_overlay_zoom 24=Matches the World|16=Far|12=Farther|8=Farthest|32=Close",
     "How big the map is drawn. Matches the World lines its walls up with the game's."},
};

// User Interface: the Options menu's "Mods: User Interface" > "Item Labels" submenu.
static const char * const kD3ModItemLabelRows[][3] = {
    {"Enable", "on item_labels", "Show item names on the ground."},
    {"Item Label Options", "page Item", "Choose which item labels are shown."},
};

// User Interface: the Options menu's "Mods: User Interface" > "Item Labels" > "Item Label Options" submenu.
static const char * const kD3ModItemFilterRows[][3] = {
    {"Show Gold", "on item_filter_gold", "Gold piles with their amount."},
    {"Show Crafting Materials", "on item_filter_crafting", "Crafting materials."},
    {"Show Gems", "on item_filter_gems", "Gems and jewels."},
    {"Show Special Items", "on item_filter_special", "Special items like Wirt's Leg and Griswold's Edge."},
    {"Show Inferior Items", "on item_filter_inferior", "Inferior quality items."},
    {"Show Normal Items", "on item_filter_normal", "Normal and Superior items."},
    {"Show Magic Items", "on item_filter_magic", "Magic quality items."},
    {"Show Rare Items", "on item_filter_rare", "Rare quality items."},
    {"Show Legendary Items", "on item_filter_legendary", "Legendary items."},
    {"Show Set Items", "on item_filter_set", "Set items."},
};

// User Interface: the Options menu's "Mods: User Interface", with three rows that open sub-pages.
static const char * const kD3ModHudRows[][3] = {
    {"Buff Countdown", "page Buff", "Buff countdown settings."},
    {"Status", "page Status", "Status display settings."},
    {"Item Labels", "page Item Labels", "Show item names on the ground instead of icons."},
    {"Map Overlay", "page Map", "A see-through map that stays on screen while you play."},
    {"Xbox Controller Buttons", "on xbox_art", "Plain Xbox button letters on the skill bar and Skills menu."},
    {"PC Fonts", "on pc_fonts", "PC-style fonts for enemy names, damage and pickup text. (WIP)"},
    {"Monster Levels", "on monster_levels", "Show a monster's level after its name, on the bar at the top of the screen."},
    {"Anointed Item Level", "on anointed_item_level", "Show the real required level under Anointed."},
    {"Item Durability", "on item_durability", "Always show durability in item details, not only when an item is nearly broken."},
    {"Compact Inventory", "on compact_inventory", "Show five rows in the inventory instead of four."},
    {"Menu Wrap", "on menu_wrap", "Up on the first entry of a menu goes to the last, and down on the last to the first."},
    {"D-pad on Maps", "on map_dpad", "The D-pad moves around the World and Act maps, as the left stick does."},
};

// The F10 overlay's "Keyboard and mouse" page: the switches of the Options menu's "Mods: Keyboard
// and mouse" page (options_page.inc draws that page's rows itself, with the keys and mouse
// buttons, which the overlay doesn't show).
static const char * const kD3ModKeyboardMouseRows[][3] = {
    {"PC-style controls and HUD", "on pc_controls",
     "Plays as on PC: 1-4 skills, Q potion, T portal, I inventory, Tab map, Esc menu. Left click walks, attacks or uses; right click is Skill 6. The skill bar shows the keys."},
    {"Mouse", "on mouse",
     "The pointer picks menu entries, and the mouse's buttons play in a game. Comes with PC-style controls."},
    {"Hide mouse pointer", "on hide_cursor",
     "Hides the mouse pointer while you play with a controller. It comes back as soon as the mouse moves or clicks."},
};

// The F10 overlay's "Controller" page, after the buttons of "Mods: Controls" (src/mods/game_options.h):
// the rows that page adds at its end (options_page.inc's CONTROLS_PROMPTS and CONTROLS_BACKGROUND).
static const char * const kD3ModControllerRows[][3] = {
    {"Button prompts", "set* controller_icons Auto|Switch|Xbox|PlayStation",
     "Which controller's buttons are shown. Auto follows your controller; most PC pads, such as 8BitDo's, count as Xbox."},
    {"Background controller input", "on background_input",
     "Controllers keep working while another window is in front. The keyboard and mouse still need the game's window."},
};

// Auto-cast skills (issue #313, src/mods/autocast.inc): a skill slot casts by itself, as the
// PC's num-lock trick does. Skills are numbered as on Mods: Controls. Shared by every local player.
static const char * const kD3ModAutoCastRows[][3] = {
    {"Skill 1", "set autocast_1 off=Off|ready=When ready|buff=Before buff ends|every=Every few seconds",
     "Casts this skill by itself: whenever it's ready, when its buff is about to end, or every few seconds (for gear such as the Elusive Ring)."},
    {"Skill 2", "set autocast_2 off=Off|ready=When ready|buff=Before buff ends|every=Every few seconds",
     "Casts this skill by itself: whenever it's ready, when its buff is about to end, or every few seconds (for gear such as the Elusive Ring)."},
    {"Skill 3", "set autocast_3 off=Off|ready=When ready|buff=Before buff ends|every=Every few seconds",
     "Casts this skill by itself: whenever it's ready, when its buff is about to end, or every few seconds (for gear such as the Elusive Ring)."},
    {"Skill 4", "set autocast_4 off=Off|ready=When ready|buff=Before buff ends|every=Every few seconds",
     "Casts this skill by itself: whenever it's ready, when its buff is about to end, or every few seconds (for gear such as the Elusive Ring)."},
    {"Skill 5", "set autocast_5 off=Off|ready=When ready|buff=Before buff ends|every=Every few seconds",
     "Casts this skill by itself: whenever it's ready, when its buff is about to end, or every few seconds (for gear such as the Elusive Ring)."},
    {"Skill 6", "set autocast_6 off=Off|ready=When ready|buff=Before buff ends|every=Every few seconds",
     "Casts this skill by itself: whenever it's ready, when its buff is about to end, or every few seconds (for gear such as the Elusive Ring)."},
    {"Recast before buff ends", "set autocast_lead 0=at the end|0.5=0.5 s|-1=1 s|2=2 s|3=3 s|5=5 s",
     "With Before buff ends: how many seconds before the buff runs out to cast again, to keep stacks such as Sweeping Wind's."},
    {"Every few seconds", "set autocast_every 1=1 s|2=2 s|3=3 s|5=5 s|-1=7 s|10=10 s|15=15 s",
     "With Every few seconds: how often to cast. 7 s keeps an 8-second gear effect such as the Elusive Ring's up."},
    {"Auto-cast in town", "on autocast_town",
     "Lets auto-cast skills cast in town too. Off saves buffs and resource for fights."},
    {"Wrath Without Stopping", "on wrath_no_interrupt",
     "Wrath of the Berserker goes off during Whirlwind without stopping it, by hand or by auto-cast. Online, the host needs it on too."},
};

// Gameplay.
static const char * const kD3ModGameplayRows[][3] = {
    {"Run speed", "set run_speed 1|1.5|2|3",
     "Heroes walk and run at this multiple of the game's speed."},
    {"Experience", "set xp_multiplier 0=none|1=normal|2=x2|5=x5|10=x10|100=x100",
     "Multiplies all experience. None stops it, so the hero stays at their level and paragon level."},
    {"Monster density", "set monster_density 1=normal|2=x2|3=x3|5=x5|10=x10",
     "Packs of ordinary monsters have this many times as many monsters. Applies to parts of the map you haven't reached yet."},
    {"Fixed monster levels", "set zone_levels 0=off|campaign=campaign|all=everywhere",
     "Each zone's monsters have a set level, as in Diablo 2. Everywhere adds Adventure Mode below level 70. zone_levels.txt changes them."},
    {"One-hit kills", "on one_hit_kill",
     "Any hit from your side kills a monster. Bosses still change phase in order."},
    {"Unlimited resource", "on unlimited_resource",
     "Skills cost no Mana, Fury, Spirit, Hatred, Discipline, Wrath, Arcane Power or Essence."},
    {"Hero takes no damage", "on no_damage",
     "God mode: monsters still attack, but heroes' life never drops."},
    {"No cooldown", "on no_cooldown",
     "Skills never go on cooldown, and skills with charges get them back at once."},
    {"No critical hit caps", "on no_crit_caps",
     "Critical Hit Chance goes up to 100%, and Critical Hit Damage has no limit. Followers and pets too."},
    {"No paragon reset", "on no_paragon_reset",
     "Paragon points over a stat's cap are kept instead of the whole category being reset."},
    {"Huge pickup radius", "on huge_pickup_radius",
     "Gold, globes and other things you walk over are picked up from anywhere in the area."},
    {"Cheat codes", "set cheat_codes -1=on|0=off",
     "Switch cheat codes from cheats/codes.txt or cheats/codes/ in the save folder. See codes-status.txt."},
    {"Camera distance", "set camera_distance 1|1.25|1.5|2",
     "Moves the camera further from the hero, to see more. Zooming while playing starts from it again."},
    {"Zoom with controller", "set zoom_button -1=L3 + right stick|2=R3 + left stick|0=off",
     "While playing, hold the stick press and push the other stick up to zoom in, down to zoom out. Keys: = and -, or the mouse wheel."},
    {"Chase camera on F4", "on chase_camera",
     "F4 switches to a camera behind and above the hero, and back."},
    {"Mouse", "on mouse",
     "The pointer picks menu entries; left button walks, right button uses the primary skill. Mods: Keyboard and mouse changes the buttons."},
    {"Stick dead zone", "set stick_dead 0=off|0.05=5%|0.1=10%|0.15=15%|0.2=20%|0.3=30%",
     "How far a stick must move before it counts. Raise it if your hero drifts."},
    {"Stick sensitivity", "set stick_sens 1=normal|1.25|1.5|2|0.75|0.5",
     "Above 1 the sticks reach full speed sooner, below 1 later."},
    {"Hold to repeat dashes", "item qol HoldRepeat",
     "Holding Dashing Strike, Leap and other dash skills keeps dashing full distance. A tap fires on release."},
    {"Instant Town Portal", "item qol InstantPortal",
     "Town Portal opens at once, without its 3-second channel."},
    {"Instant identify", "item qol InstantIdentify",
     "Identifying items and reading the Book of Cain take no time."},
    {"Instant crafting", "item qol InstantCraft",
     "The blacksmith, the Mystic and Kanai's Cube skip their waits."},
    {"Instant gem upgrades", "item qol InstantGemUpgrade",
     "Each legendary gem upgrade at Urshi finishes at once, without the animation or Continue."},
    {"Rift closing time", "set rift_close 0=30 s (the game's)|10=10 s|5=5 s|2=2 s",
     "How long a Nephalem Rift stays open after Orek closes it. Applies from the next game."},
    {"Reworked enchanting", "on enchant_rework",
     "The Mystic replaces any property, again and again, primary or secondary, and adds one to items with fewer than six."},
    {"Choose enchants from a list", "on enchant_list",
     "The Mystic offers every property the item can have instead of two at random, at three times the cost."},
    {"Free Kanai's Cube recipes", "item qol FreeCube",
     "Cube recipes keep their materials and gold."},
    {"Bounty caches at the Altar of Rites", "on altar_bounty_cache",
     "The seal that costs a Challenge Rift Cache takes a Horadric Cache if you have no Challenge Rift Cache."},
    {"Gem upgrades always succeed", "item qol GemUpgrade",
     "Legendary gem upgrades at Urshi never fail."},
    {"Gem upgrades go to rank 150", "item qol GemMax",
     "One upgrade takes a legendary gem straight to rank 150."},
    {"Any gem in any socket", "item qol AnySocket",
     "Any gem fits any socket, legendary gems included."},
    {"Sockets on every item", "on sockets_everywhere",
     "Ramaladni's Gift adds a socket to any item without one, armour and off-hands too. Kept if turned off."},
    {"Three sockets on every item", "on gift_sockets",
     "Ramaladni's Gift adds a socket each time, up to three, on any item that can have one. Gems stay in. Kept if turned off."},
    {"Any armour slot", "item qol AnySlot",
     "Armour and jewellery fit any armour or jewellery slot."},
    {"Two of a unique item", "item qol NoUniqueEquip",
     "Wear two of a unique-equipped legendary, such as a ring."},
    {"No achievement banners", "item qol NoAchievementPopups",
     "Hides achievement banners. Achievements are still earned."},
    {"Quiet start", "item qol QuietStart",
     "No banners for the achievements a game's first minute catches up on. Later ones still show."},
    {"No autosave notice", "item qol NoAutosaveNotice",
     "Skips the start-up screen about autosaving."},
    {"No target health bar", "item qol NoTargetBar",
     "Hides the bar at the top with the targeted enemy's name and health."},
    {"Target marker", "set target_marker outline|marker=arrow above it|both=outline and arrow|none",
     "How the targeted enemy is shown. Outline is the game's; the arrow is local co-op's."},
    {"No HUD", "item qol NoHUD",
     "Hides the HUD while playing: globe, skills, party, map, quests. Menus still show."},
    {"Ancient items", "set ancients -=the game's|NoPrimals=no primals|None=none|Ancient=all ancient|Primal=all primal",
     "How level 70 legendary and set items roll ancient."},
    {"World drops roll at level", "set item_level 0=the area's|60|65|70",
     "World drops roll as if the area were this level."},
    {"Crafted items at level 70", "on craft_level_70",
     "The Blacksmith and Jeweler make every item at level 70, so legendary and set items can be ancient too."},
    {"Torment items on any difficulty", "item loot NoTormentGate",
     "Items marked Torment-only drop on every difficulty."},
    {"No drop restrictions", "item loot NoRestrictions",
     "Items kept for later acts, rifts, hardcore or seasons drop anywhere."},
    {"Kadala sells legendaries", "item loot KadalaLegendaries",
     "Every Kadala purchase is a legendary or set item."},
    {"Uncapped blood shards", "on uncapped_blood_shards",
     "Carry any number of blood shards, like gold. Turned off, extra shards stay but no more are picked up."},
    {"Challenge rifts", "set challenge -=off|rotate",
     "Challenge Rifts offline, from files you saved in rift_data. Rotate takes turns."},
    {"Record Greater Rifts", "on challenge_recorder",
     "Save the layout of each solo Greater Rift finished in time under challenge_snapshots in your save folder."},
    {"PlayStation exclusives", "on exclusives",
     "The Last of Us rift monsters and the Guise of the Colossi transmog."},
    {"Other editions' cosmetics", "on edition_cosmetics",
     "Switch wings, Cucco, Triforce frame, Ganondorf transmog; PS3 wings."},
    {"Console bonus items", "on bonus_items",
     "The consoles' pre-order, promo and collector's rewards, and 3 more hero slots."},
    {"amiibo", "set amiibo -=off|any=any figure|goblin=Loot Goblin",
     "Switch data: a pretend amiibo reader, and a Legendary Portal Device for heroes without one. A scan reads this figure."},
    {"Adventure Mode from the start", "on adventure_mode",
     "Every hero can pick Adventure Mode without finishing the story first."},
    {"Any class equips any item", "on any_class_gear",
     "Heroes and followers can wear other classes' weapons and gear. Some swings look odd."},
    {"Unlock all cosmetics", "on all_cosmetics",
     "Every wing, pet, portrait frame and pennant in the game. Kept if turned off."},
    {"Unlock all transmog", "on all_transmog",
     "Every transmog appearance at the Mystic. Kept if turned off."},
    {"Bigger stash", "set stash_tabs 0=the game's|5=5 tabs, free|13=13 tabs|20=20 tabs|30=30 tabs|50=50 tabs|100=100 tabs",
     "Opens the stash's tabs without buying them (70 items a tab); 13 is the PC's size. Kept if turned off."},
    {"Shared seasonal stash", "on* stash_shared",
     "Seasonal and other heroes share one stash. Seasonal items move in at the main menu, and stay if turned off."},
    {"Nephalem Glory always on", "on glory",
     "Keeps the Nephalem Glory bonus on heroes without picking up its globes."},
    {"All followers at once", "on all_followers",
     "The Templar, Scoundrel and Enchantress fight beside you together. Triggers switch them on the follower screen."},
    {"PvP matches and Griffyth", "on pvp",
     "1.0's PvP announcer and rewards, and Griffyth, its merchant, in New Tristram."},
    {"Deckard Cain's gems", "on*! vendor",
     "Cain sells custom legendary gems."},
    {"Kanai's Cube corruption", "on*! corrupt",
     "Cube recipe: a legendary gains a boss skill."},
    {"Developer keys F5 to F7 and F9", "on dev_tools",
     "F5 front camera, F6 target names, F7 stick, F9 free camera."},
};

// Loot Filter (issue 404, src/mods/salvage.cpp): what walking over loot does, by rarity, the
// wishlist (picked in the F10 overlay's Loot Filter page) and the older pickup and salvage rows.
#define D3_LOOT_ROW "0=leave|1=pick up|2=salvage"
static const char * const kD3ModLootRows[][3] = {
    {"Grey items", "set loot_grey " D3_LOOT_ROW,
     "Pick up: walking over one picks it up. Salvage: picks it up and salvages it, as the blacksmith would."},
    {"White items", "set loot_white " D3_LOOT_ROW,
     "Pick up: walking over one picks it up. Salvage: picks it up and salvages it, as the blacksmith would."},
    {"Blue items", "set loot_blue " D3_LOOT_ROW,
     "Pick up: walking over one picks it up. Salvage: picks it up and salvages it, as the blacksmith would."},
    {"Yellow items", "set loot_yellow " D3_LOOT_ROW,
     "Pick up: walking over one picks it up. Salvage: picks it up and salvages it, as the blacksmith would."},
    {"Legendary items", "set loot_legendary " D3_LOOT_ROW,
     "Legendaries that aren't ancient. Salvage turns them into Forgotten Souls. Wishlist items are always kept."},
    {"Set items", "set loot_set " D3_LOOT_ROW,
     "Set items that aren't ancient. Salvage turns them into Forgotten Souls. Wishlist items are always kept."},
    {"Ancient items", "set loot_ancient " D3_LOOT_ROW,
     "Ancient legendary and set items. Wishlist items are always kept."},
    {"Primal items", "set loot_primal " D3_LOOT_ROW,
     "Primal ancient legendary and set items. Wishlist items are always kept."},
    {"Wishlist", "set loot_wishlist -1=on|0=off",
     "Wished-for items are picked up and never salvaged. Pick them in the F10 menu's Loot Filter page."},
    {"Wishlist message", "set loot_wishlist_message -1=on|0=off",
     "Says so on screen when a wishlist item drops."},
    {"Pick up legendaries", "item qol AutoPickup",
     "Walking over a legendary or set item picks it up, like gold."},
    {"Pick up everything", "item qol AutoPickupAll",
     "Walking over any item picks it up, like gold. Items you drop stay on the ground."},
    {"Pick up what fits", "on partial_pickup",
     "When a pickup only partly fits, take what fits and leave the rest on the ground, as on PC."},
    {"Auto salvage", "set auto_salvage 0=off|1=grey and white|2=up to blue|3=up to yellow",
     "Salvages items you pick up at once, as the blacksmith would. Legendary and set items are kept."},
    {"Salvage filters", "on salvage_filters",
     "Also salvages what your filters in salvage.txt in the save folder match. See docs/mods/LOOT-FILTER.md."},
};
#undef D3_LOOT_ROW

// World and events.
static const char * const kD3ModWorldRows[][3] = {
    {"Player hideout", "on* hideout",
     "A place of your own with the town's services, on every act's waypoint map."},
    {"Hideout is home", "on hideout_home",
     "Town portals lead to your hideout instead of the town."},
    {"Season", "set* season 0=off|1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16|17|18|19|20|21|22|23|24|25|26|27|28|29|30|31|32|33|34|35|36|37|38|39|40",
     "Season Journey and seasonal heroes offline. Its theme and the Altar of Rites have their own rows below. A change ends the season."},
    {"New season every", "set* season_rotate 0=off|15=15 days|30=30 days|60=60 days|90=90 days",
     "A new season starts by itself. Themes stay as set in their own rows, unless mods.txt has theme = Season."},
    {"Convert hero", "set season_convert -=no|nonseasonal=to non-seasonal|seasonal=to seasonal",
     "Makes the main menu's hero seasonal or not, keeping its gear and levels. Chosen in a game, it happens on the main menu."},
    {"World boss", "item events WorldBoss",
     "Now and then a rift guardian waits nearby, marked on the minimap."},
    {"World boss every", "set world_boss_minutes 10=10 minutes|15=15 minutes|30=30 minutes|5=5 minutes",
     "How often a world boss comes, out of town and rifts."},
    {"Double blood shards", "item events DoubleBloodShards",
     "Twice the blood shards, as the servers' event gave."},
    {"Double rift keystones", "item events DoubleRiftKeystones",
     "Twice the Greater Rift keystones, as the servers' event gave."},
    {"Secret areas", "item events SecretAreas",
     "Opens Development Hell and the Quality Well in adventure mode."},
    {"Anniversary event", "item* events Anniversary",
     "Opens the Darkening of Tristram all year."},
    {"Cow level", "item* events CowLevel",
     "The game's not-a-cow-level easter egg."},
    {"Udder Cowlamity", "item events UdderCowlamity",
     "The March event all year, in adventure mode: go to the Immortal Throne in the Elder Sanctum."},
    {"Holiday gifts", "item events HolidayGifts",
     "The 2022 holiday event: goblins and Greater Rift Guardians drop Holiday Gifts."},
    {"Nephalem Rift Maps", "page Nephalem",
     "Choose which maps Nephalem Rifts can use."},
    {"Greater Rift Maps", "page Greater",
     "Choose which maps Greater Rifts can use, including the five the game leaves out."},
    {"Mystic in story order", "item qol MysticStoryOrder",
     "In the story the Mystic waits for Act V, where you rescue her. Adventure mode is unchanged."},
    // Season themes (issue 99): each on or off on its own, so several stack. They change at
    // once, also in a game. The numbers are the seasons that had the theme.
    {"Theme: double goblins (14)", "item theme DoubleGoblins",
     "Season themes stack: turn on as many as you like. Twice the treasure goblins."},
    {"Theme: double bounty caches (15)", "item theme DoubleBountyBags",
     "Twice the Horadric Cache bags from bounties."},
    {"Theme: Royal Grandeur (16)", "item theme RoyalGrandeur",
     "Every hero wears Royal Grandeur's set bonus: sets need one item fewer."},
    {"Theme: Legacy of Nightmares (17)", "item theme LegacyOfNightmares",
     "Every hero gets the Legacy of Nightmares set's power."},
    {"Theme: Triune's Will (18)", "item theme TriunesWill",
     "Triune's Will circles (damage, cooldown, resource) appear in rifts."},
    {"Theme: Pandemonium (19, 35)", "item theme Pandemonium",
     "Angels and demons of the Eternal Conflict appear in rifts."},
    {"Theme: Kanai's powers (20, 31, 37)", "item theme KanaiPowers",
     "Any legendary power fits any of Kanai's Cube slots."},
    {"Theme: Trials of the Tempests (21)", "item theme TrialsOfTempests",
     "Elemental bonuses cycle through the elements, as in season 21."},
    {"Theme: shadow clones (22, 33, 39)", "item theme ShadowClones,FourthKanaisCubeSlot",
     "Shadow clones fight beside you, and Kanai's Cube gets a fourth slot."},
    {"Theme: ethereal items (24, 32, 38)", "item theme EtherealItems",
     "Ethereal weapons can drop."},
    {"Theme: soul shards (25, 30, 36)", "item theme SoulShards",
     "The Prime Evils' soul shards can drop."},
    {"Theme: swarm rifts (26)", "item theme SwarmRifts",
     "Kanai's Cube can open swarm rifts."},
    {"Theme: sanctified items (27, 34, 40)", "item theme SanctifiedItems",
     "Sanctified legendaries, with an extra angelic power, become available."},
    // These two come with every theme in 2.7.7, so they have settings of their own (issue 535).
    {"Altar of Rites (28)", "set altar_of_rites -1=with any theme|1=on|0=off",
     "Its powers change at once; the altar itself appears or goes in your next game. Off keeps your broken seals for later."},
    {"Visions of Enmity (29)", "set visions_of_enmity -1=with any theme|1=on|0=off",
     "Portals to the Visions of Enmity. The game gives them with any theme or the Anniversary event."},
};

// Rift maps (issue 507, src/mods/rift_maps.cpp): the maps of the Nephalem and Greater Rift
// tables, one row for each map with its size variants. A map's key is its tileset's name
// without the X1_LR_Tileset_ part, size and "Exterior_"/"InteriorGrift_" (rift_maps.cpp's
// sMapKey). Nephalem Rifts use every map of their table (some only as a later floor), so their
// rows name what is turned off; Greater Rifts leave five maps out, which rows turn on.
static const char * const kD3ModNephalemMapRows[][3] = {
    {"Abattoir", "item~ rift_maps_off Abattoir",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Aqueducts", "item~ rift_maps_off Aqueducts",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Archives of Zoltun Kulle", "item~ rift_maps_off ZoltArchives",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Arreat Crater", "item~ rift_maps_off Crater",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Battlefields", "item~ rift_maps_off Battlefields",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Bog", "item~ rift_maps_off Bog",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Bog Caves", "item~ rift_maps_off BogCave",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Boneyards", "item~ rift_maps_off Boneyards",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Burning Westmarch", "item~ rift_maps_off WestmarchFire",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Catacombs", "item~ rift_maps_off Catacombs",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Cathedral", "item~ rift_maps_off Cath",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Cesspools", "item~ rift_maps_off Cesspools",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Church", "item~ rift_maps_off Church",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Coastal Caves", "item~ rift_maps_off Forest_Coast_Cave",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Corrupted Spire", "item~ rift_maps_off CorruptSpire",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Crater Tower 1", "item~ rift_maps_off CraterTowers1",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Crater Tower 2", "item~ rift_maps_off CraterTowers2",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Crater Tower 3", "item~ rift_maps_off CraterTowers3",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Crater Tower 4", "item~ rift_maps_off CraterTowers4",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Crater Tower 5", "item~ rift_maps_off CraterTowers5",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Crater Tower 6", "item~ rift_maps_off CraterTowers6",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Crater Tower 7", "item~ rift_maps_off CraterTowers7",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Crypts", "item~ rift_maps_off Crypt",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Damaged Ramparts 1", "item~ rift_maps_off RampartsDamaged1",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Damaged Ramparts 2", "item~ rift_maps_off RampartsDamaged2",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Damaged Ramparts 3", "item~ rift_maps_off RampartsDamaged3",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Desert", "item~ rift_maps_off Desert",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Festering Woods", "item~ rift_maps_off FesteringWoods",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Fields of Misery", "item~ rift_maps_off TristramFields",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Flooded Caves", "item~ rift_maps_off FloodedCave",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Forest", "item~ rift_maps_off Forest",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Fortress Islands", "item~ rift_maps_off FortressIslands",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Frozen Ruins", "item~ rift_maps_off Ruins_Frost",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Gardens of Hope 1", "item~ rift_maps_off GardensOfHope1",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Gardens of Hope 2", "item~ rift_maps_off GardensOfHope2",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Gardens of Hope 3", "item~ rift_maps_off GardensOfHope3",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Graveyard", "item~ rift_maps_off Graveyard",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Hell Rift A", "item~ rift_maps_off HellPortalA",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Hell Rift B", "item~ rift_maps_off HellPortalB",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Hex Maze", "item~ rift_maps_off HexMaze",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Highlands", "item~ rift_maps_off Highlands",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Ice Caves", "item~ rift_maps_off IceCave",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Keep Depths: Forge", "item~ rift_maps_off Keep_Forge",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Keep Depths: River", "item~ rift_maps_off Keep_River",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Keep Depths: War", "item~ rift_maps_off Keep_War",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Leoric's Jail Grounds", "item~ rift_maps_off LeoricsJail",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Leoric's Manor", "item~ rift_maps_off Leorics",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Moors", "item~ rift_maps_off Moors",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Oasis", "item~ rift_maps_off Oasis",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Pandemonium", "item~ rift_maps_off PandExt",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Pandemonium Fortress", "item~ rift_maps_off Fortress",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Ramparts 1", "item~ rift_maps_off Ramparts1",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Ramparts 2", "item~ rift_maps_off Ramparts2",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Ramparts 3", "item~ rift_maps_off Ramparts3",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Root Caves", "item~ rift_maps_off RootCave",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Ruins of Zoltun Kulle", "item~ rift_maps_off ZoltRuins",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Sewers", "item~ rift_maps_off Sewers",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Snowy Forest", "item~ rift_maps_off Forest_Snow",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Spider Caves", "item~ rift_maps_off SpiderCaves",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Udder Chaos (cow rift)", "item~ rift_maps_off UdderChaos",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Westmarch", "item~ rift_maps_off Westmarch",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Whimsyshire", "item~ rift_maps_off Pony",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Wilderness", "item~ rift_maps_off Wilderness",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Worm Caves", "item~ rift_maps_off WormCaves",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
    {"Wortham", "item~ rift_maps_off Breakup_Wortham",
     "Ticked maps can come up in Nephalem Rifts, from the next rift on."},
};

static const char * const kD3ModGreaterMapRows[][3] = {
    {"Aqueducts", "item grift_maps_on Aqueducts",
     "Greater Rifts never use this map, though the game still has it. Tick to add it."},
    {"Catacombs", "item grift_maps_on Catacombs",
     "Greater Rifts never use this map, though the game still has it. Tick to add it."},
    {"Ice Caves", "item grift_maps_on IceCave",
     "Greater Rifts never use this map, though the game still has it. Tick to add it."},
    {"Sewers", "item grift_maps_on Sewers",
     "Greater Rifts never use this map, though the game still has it. Tick to add it."},
    {"Spider Caves", "item grift_maps_on SpiderCaves",
     "Greater Rifts never use this map, though the game still has it. Tick to add it."},
    {"Abattoir", "item~ grift_maps_off Abattoir",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Archives of Zoltun Kulle", "item~ grift_maps_off ZoltArchives",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Arreat Crater", "item~ grift_maps_off Crater",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Bog Caves", "item~ grift_maps_off BogCave",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Boneyards", "item~ grift_maps_off Boneyards",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Burning Westmarch", "item~ grift_maps_off WestmarchFire",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Cathedral", "item~ grift_maps_off Cath",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Church", "item~ grift_maps_off Church",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Coast", "item~ grift_maps_off Forest_Coast",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Coastal Caves", "item~ grift_maps_off Forest_Coast_Cave",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Corrupted Spire", "item~ grift_maps_off CorruptSpire",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Crypts", "item~ grift_maps_off Crypt",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Desert", "item~ grift_maps_off Desert",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Festering Woods", "item~ grift_maps_off FesteringWoods",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Fields of Misery", "item~ grift_maps_off TristramFields",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Flooded Caves", "item~ grift_maps_off FloodedCave",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Graveyard", "item~ grift_maps_off Graveyard",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Hell Rift A", "item~ grift_maps_off HellPortalA",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Hell Rift B", "item~ grift_maps_off HellPortalB",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Hex Maze", "item~ grift_maps_off HexMaze",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Keep Depths: Forge", "item~ grift_maps_off Keep_Forge",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Keep Depths: River", "item~ grift_maps_off Keep_River",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Keep Depths: War", "item~ grift_maps_off Keep_War",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Leoric's Manor", "item~ grift_maps_off Leorics",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Moors", "item~ grift_maps_off Moors",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Pandemonium", "item~ grift_maps_off PandExt",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Pandemonium Fortress", "item~ grift_maps_off Fortress",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Root Caves", "item~ grift_maps_off RootCave",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Ruins of Zoltun Kulle", "item~ grift_maps_off ZoltRuins",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Snowy Forest", "item~ grift_maps_off Forest_Snow",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Westmarch", "item~ grift_maps_off Westmarch",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
    {"Worm Caves", "item~ grift_maps_off WormCaves",
     "Ticked maps can come up in Greater Rifts, from the next rift on."},
};


// Whether a row's setting does anything with this renderer, which says what it draws
// (d3_renderer_filters): 1 the picture filters (looks, ambient occlusion; both renderers),
// 2 MetalFX and Sharpen (src/gfx/metal/nvn_metal.mm), 4 FSR 1, RCAS sharpening and MSAA
// (src/gfx/vulkan/nvn_vulkan.cpp), 8 temporal upscaling (the fsr3 setting: FSR 3 on Vulkan,
// MetalFX's temporal scaler on Metal), 16 the GPU's frame time for dynamic resolution (both),
// 32 MSAA (Metal), 64 the light shadows, 128 the spell glow, 256 the light fog, 512 HDR colour and 1024 the bounce light (src/mods/light_shadows.cpp). Headless builds draw none of them.
extern "C" __attribute__((weak)) int d3_renderer_filters(void);

// The hideout is built in only with the Loose Files mod (src/mods/hideout.cpp).
extern "C" __attribute__((weak)) int d3_mod_hideout_built(void);

// The PS4 pack a Switch build reads (src/mods/loose_files.cpp): 1 textures, 2 cutscenes, 4 fonts.
extern "C" __attribute__((weak)) int d3_ps4_pack_parts(void);
extern "C" __attribute__((weak)) int d3_ps4_pack_fonts(void);   // its fonts are for the game's language

static inline bool sRowShown(const char * szCommand)
{
    const int nDrawn = d3_renderer_filters ? d3_renderer_filters() : 0;
    D3ModRow tRow;
    if (!sParseRow(szCommand, tRow))
    {
        return true;
    }
    if (strcmp(tRow.szName, "windowed") == 0)
    {
#if defined(D3_IOS) || defined(__ANDROID__)
        return false;   // the whole screen, always
#else
        return true;
#endif
    }
    if (strcmp(tRow.szName, "texture_cache") == 0)
    {
#if defined(D3_IOS) || defined(__ANDROID__)
        return false;   // the Switch's size, always (src/mods/settings_game.cpp)
#else
        return true;
#endif
    }
    if (strcmp(tRow.szName, "ps4_pack") == 0)
    {
        return d3_ps4_pack_parts && d3_ps4_pack_parts() != 0;   // says that it is read; nothing to choose
    }
    if (strncmp(tRow.szName, "hideout", 7) == 0)
    {
        return d3_mod_hideout_built != nullptr;
    }
    if (strcmp(tRow.szName, "graphics") == 0)
    {
        return strcmp(tRow.szArg, "Sharpen") != 0 || (nDrawn & 2);
    }
    if (strcmp(tRow.szName, "filter_upscale") == 0)
    {
        return (nDrawn & 2) != 0;
    }
    if (strcmp(tRow.szName, "fsr") == 0 || strcmp(tRow.szName, "sharpen") == 0)
    {
        return (nDrawn & 4) != 0;
    }
    if (strcmp(tRow.szName, "msaa") == 0)
    {
        return (nDrawn & (4 | 32)) != 0;
    }
    if (strcmp(tRow.szName, "fsr3") == 0)
    {
        return (nDrawn & 8) != 0;
    }
    if (strncmp(tRow.szName, "dynamic_res", 11) == 0)
    {
        return (nDrawn & 16) != 0;
    }
    if (strcmp(tRow.szName, "light_shadows") == 0)
    {
        return (nDrawn & 64) != 0;
    }
    if (strcmp(tRow.szName, "spell_glow") == 0)
    {
        return (nDrawn & 128) != 0;
    }
    if (strcmp(tRow.szName, "light_fog") == 0)
    {
        return (nDrawn & 256) != 0;
    }
    if (strcmp(tRow.szName, "hdr") == 0)
    {
        return (nDrawn & 512) != 0;
    }
    if (strcmp(tRow.szName, "ssgi") == 0)
    {
        return (nDrawn & 1024) != 0;
    }
    return strncmp(tRow.szName, "filter_", 7) != 0 || strcmp(tRow.szName, "filter_retro") == 0 || (nDrawn & 1);
}

}  // namespace D3ModRows
