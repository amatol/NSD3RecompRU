# User Interface

[Mods](../MODS.md) > User Interface

These rows are on **Mods > User Interface** in the game. Every mod is off until you switch it on there.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

**User Interface** has **Buff Countdown**, **Status** and **Item Labels** rows that open sub-pages, alongside the other User Interface
rows. **Buff Countdown** has **Enable**, **Countdown Color** (white or gold) and **All Timers
Inside Icons** (otherwise a first-row timer whose column has a buff icon above it moves inside
automatically). **Status** has **Enable** (location, difficulty and monster level in the top right),
**Show Time** and **Time Format** (24h `18:07` or 12h `6:07 PM`). **Item Labels** shows item names
on the ground instead of icons; its **Item Label Options** sub-page chooses which item types are
labelled (gold piles, crafting materials, gems, special items and each quality). It starts off,
with every filter on, so turning it on shows all labels at once.
**Xbox Controller Buttons** (PS4 data, Xbox button layout) shows plain Xbox button letters on the skill bar and Skills menu, and Blizzard's green A on the pickup prompt over people and things.
**PC Fonts** uses the game's Exo and Serif fonts for enemy names, floating damage numbers and pickup
text instead of the console sans-serif one. (WIP) **Monster Levels** shows a monster's level after its name on the bar at the top of
the screen, `Fallen (12)`. It is that monster's own level, for guests in a shared game too, so it goes
well with [Fixed monster levels](GAMEPLAY.md). **Anointed Item Level** shows the item's real required
level in parentheses when Anointed lowers it to 1 (`Required Level 1 (65)`). **Item Durability**
(issue #505) shows the durability line in the details of every item that can wear; the console
game shows it only once an item is badly worn (yellow) or broken (red). **Compact Inventory**
shows five shorter rows at a time in the player, follower and stash lists and the BAG category
tiles, instead of four; it applies live without a restart. The BAG Cosmetics categories keep
their stock four full-height rows, and the rift entry lists are unaffected. **Menu Wrap**
(issue #275) makes the Options, Mods and other menu lists wrap: up on the first entry goes to
the last, down on the last goes to the first. Only a new press wraps, so holding the D-pad or
stick still stops at the end. **D-pad on Maps** (issue #581) lets the D-pad move between acts on
the World map and waypoints on the Act map, as the left stick does. **Map Overlay** (issue #293) shows a see-through map centred on
your hero that stays up while you play, like the PC game's Tab map: turn on **Enable**, then
press **M** on the keyboard, or click the stick chosen as **Controller Button** (None, L3 or
R3), to show or hide it. The click only toggles the map while you play: in menus it does what
it always did (L3 Unequip and R3 Junk in the inventory), and clicking both sticks together
still opens Mods. **Transparency**, **Size** (an oval with soft edges; Whole Screen fades only
at the corners) and **Zoom** (Matches the World lines the map's walls up with the game's; the others show more of the area) apply at once.
The hero keeps moving and fighting while it is up. It is drawn from the HUD's corner minimap,
so it hides with the HUD in menus, and doesn't show with the Hide HUD mod. Menu Wrap and D-pad on Maps are on by default (settings `menu_wrap`
and `map_dpad`, build options `D3_MOD_MENU_WRAP` and `D3_MOD_MAP_DPAD`); the others are off by default;
settings `buff_countdown`, `buff_countdown_color`, `buff_countdown_inside`, `xbox_art`, `pc_fonts`, `monster_levels`,
`pcf_corner_info`, `pcf_corner_show_time`, `pcf_corner_time_format`, `anointed_item_level`, `item_durability`,
`compact_inventory`, `menu_wrap`, `map_dpad`, `item_labels`, `item_filter_gold`, `item_filter_crafting`,
`item_filter_gems`, `item_filter_special`, `item_filter_inferior`, `item_filter_normal`,
`item_filter_magic`, `item_filter_rare`, `item_filter_legendary`, `item_filter_set`,
`map_overlay`, `map_overlay_button`, `map_overlay_alpha`, `map_overlay_size`, `map_overlay_zoom`.

**Removed option, kept for reference:** Buff Countdown previously had a **Font** row (Sans-serif / Serif). To restore it, add `{"Font", "set buff_countdown_font sans=Sans-serif|serif=Serif", "Font for the countdown text."}` to `kD3ModBuffRows` in `src/mods/mod_rows.h`, and change the two countdown font assignments in `patches/X/Client/UserInterface/Console/UIConsoleHUD.cpp.patch` (`tCountdownParams.snoFont` and `tNewParams.snoFont`) from `GlobalSNOGet(GLOBALSNO_FONT_SANS_SERIF)` to `GlobalSNOGet(d3_mod_str("buff_countdown_font")[1] == 'e' ? GLOBALSNO_FONT_SERIF : GLOBALSNO_FONT_SANS_SERIF)`.
