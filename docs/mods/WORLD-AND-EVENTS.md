# World and Events

[Mods](../MODS.md) > World and Events

These rows are on **Mods > World and Events** in the game. Every mod is off until you switch it on there.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

**World and Events**: the season, the events and the world boss.

- `-DD3_MOD_SEASON=1`: make that season number active without the online service,
  so the Season Journey and seasonal heroes are available. In the game, the Season row does not
  turn on that season's theme or the Altar of Rites: they have their own rows further down the
  page, "Theme: ..." and "Altar of Rites (28)" (issue #609), or `theme = Season` in
  `mods.txt` makes the theme follow the season. The game's data holds 12 sets
  of seasonal content that repeat, so 1 to 12 already cover every Season Journey; 14 to 40
  also give that season's theme with `-DD3_MOD_THEME=Season`. The Mods menu offers 1 to 40,
  and `season = <n>` in `mods.txt` (or `--set season=<n>`) takes any number. Any change of
  number, up or down, rolls the save over as a new season did online (the game alone only
  does that for a higher number); going back to a number played before makes that season's
  old heroes seasonal again. Seasonal heroes belong to the season they were made in, so changing the number
  turns them into normal heroes, as when a season ended online. Leaderboards open (pause
  menu, or More on the main menu) for the season's Conquests and their details; the score
  lists stay empty, as they come from Blizzard's servers. Turn it off with `-DD3_MOD_SEASON=`.
- `-DD3_MOD_SEASON_ROTATE=30` (Mods > World and Events > New season every): a
  new season starts by itself every 15, 30, 60 or 90 days, at the first start of the game on
  or after its day. The game then rolls the ended season's heroes, stash and Paragon levels
  into the normal ones, as at the end of a season online, and the next theme comes on with
  `-DD3_MOD_THEME=Season`. The game only moves a save into a season with a higher number, so
  after 37 the numbers go on (38, 39 and so on) and an ended season never comes back; 38 to
  40 have their own themes, past 40 the themes go round again (41 has 14's, 42 has 15's), and the Season Journey follows
  the game's own 12-season cycle. Everyone on the same length is on the same season on the
  same day: the calendar started on 1 December 2026 at 00:00 UTC with season 38, so friends
  playing seasonal heroes together online stay in step (seasonal heroes can only join a
  game of their own season). A save already past the calendar, after a switch to a longer
  length for example, keeps counting from its own season until the calendar catches up.
  The Season row shows the season the rotation is on, and the rows' descriptions say how
  many days are left in it. Turning the rotation off keeps that season. `mods.txt` keeps
  the season's start as `season_started = <season>:<day>`.
- **Convert hero** (setting `season_convert`; issue #463): makes the hero shown on the main
  menu seasonal (`seasonal`) or non-seasonal (`nonseasonal`), keeping everything on the hero:
  level, gear, skills and story progress. Whether a hero is seasonal is only the season it was
  made in, so the conversion changes that number. To seasonal needs a season running (the
  Season row). Paragon levels, the stash, gold, blood shards and the crafters belong to each
  side of the account, so a converted hero sees the other side's. Kanai's Cube is the
  exception: the powers extracted on the hero's old side are added to its new side, and the
  cube is unlocked there if it was on the old side, so the cube keeps them (only added, never removed; the old side keeps its list too). A hero converted before
  this, whose cube looks empty, gets its powers back by choosing its current side again
  (for example "to seasonal" on a seasonal hero). The setting is a one-time
  request: the main menu acts on it for the hero it shows, says what it did, and sets the row
  back to "no". Choose another hero first (Switch Hero) to convert that one. Chosen in a game,
  it waits until you leave to the main menu, since a game's save has to stay on its own side.
  `src/mods/season_convert.inc`.
- `-DD3_MOD_EVENTS=Anniversary`: events Blizzard's servers ran, comma-separated.
  `Anniversary` opens the Darkening of Tristram (its portal is in New Tristram) and gives
  the anniversary buff; without it the dungeon still opens every January, from the game's
  own dates. `CowLevel` is the game's not-a-cow-level easter egg. `SecretAreas` opens
  Development Hell (a crypt under the Act 1 graveyard whose Unburied are named after the
  developers, Jay Wilson among them) and the Quality Well (an Act 1 cave): the game ships
  both, but their entrance scripts keep the entrance at a chance of 0.0. The mod makes the
  chance certain as each script loads; the entrances still appear in adventure mode only.
  `DoubleBloodShards` and
  `DoubleRiftKeystones` double those rewards. The first two change the defaults of the
  settings the servers would have sent; the doubles are community buffs, given as the
  theme mod gives its own. `src/mods/events.cpp`; turn it off with `-DD3_MOD_EVENTS=`.
  `HolidayGifts` brings back Blizzard's 2022 holiday event (Season 27 on PC): treasure goblins
  drop a Holiday Gift about one time in 15 and Greater Rift Guardians about one time in 2, for
  each hero who loots them. Use the gift from the inventory: it gives crafting and bounty
  materials and one prize from the game's own table (a transmog, one of 20 pets, wings, blood
  shards, a novelty orb or the Sword of Mediocrity; pets and wings you already have are
  skipped). The gift and its table are still in the PS4 and Switch data; only the drop, which
  the servers switched on, is added (`src/mods/holiday_gifts.inc`).
  `UdderCowlamity` (issue #536) opens Blizzard's March event all year, in adventure mode. Walk up to
  the Immortal Throne in the Elder Sanctum (Act III, past the Ruins of Sescheron): Kanai wakes and
  opens a red portal to Kanai's Stomping Grounds, and the Mysterious Chest, which the game shows
  only from March 24 to 31, stands near the throne. The braziers on the way to the throne light
  up as you walk in, as they did in March (in October on PS4 data, which has another month for
  them). Two scripts ask for the date, the throne's and the braziers'; the mod makes those checks
  pass in those scripts only, as they load, so the PC's clock doesn't matter.
  It isn't the same as `CowLevel`, which the throne doesn't look at. A change applies from the next game.
  `WorldBoss` is our own event (`src/mods/worldboss.cpp`): every
  `D3_MOD_WORLD_BOSS_MINUTES` minutes (10 by default), while a hero is out of town and not
  in a rift, the game announces on screen and in chat that a world boss, one of the rift
  guardians, waits in an area it names, and marks a random walkable spot elsewhere in the
  hero's area on the minimap. Nothing is loaded or spawned then: the boss appears when the
  hero gets near the spot, once the game has loaded that part of the map. It then shows on
  the minimap as a quest monster, and its death is announced. The timer starts again once
  it dies or the hero leaves its area. For testing, when starting the game:
  `D3_WORLD_BOSS_SECONDS` overrides the time, `D3_WORLD_BOSS_TEST=1` lets a boss come in
  town, `D3_WORLD_BOSS_NEAR=1` puts the spot close by, `D3_WORLD_BOSS_SPOT=x,y` picks it,
  and `D3_WORLD_BOSS_TRACE=1` logs more.
- `-DD3_MOD_THEME=Season`: turn on a season theme. In 2.7.7 the themes are
  "community buffs" that Blizzard's servers switched on for a season, so offline none
  start. `Season` takes the theme of the season `D3_MOD_SEASON` makes active, from a table
  of seasons 14 to 40 in `src/mods/theme.cpp` (following
  [d3hack](https://github.com/god-jester/d3hack)'s season map to 37 and Blizzard's announcements for 38 to 40; season 23's theme is built
  into 2.7.7). Otherwise the value is the buff names, comma-separated: `DoubleGoblins` (season 14),
  `DoubleBountyBags` (15), `RoyalGrandeur` (16), `LegacyOfNightmares` (17),
  `TriunesWill` (18), `Pandemonium` (19), `KanaiPowers` (20, 31, 37), `TrialsOfTempests`
  (21), `ShadowClones,FourthKanaisCubeSlot` (22, 33, 39), `EtherealItems` (24, 32, 38), `SoulShards`
  (25, 30, 36), `SwarmRifts` (26), `SanctifiedItems` (27, 34, 40), `DarkAlchemy` (28) and
  `NestingPortals` (29); the game also reads `DoubleBloodShards`, `DoubleRiftKeystones` and
  `ParagonCap`.
  The theme applies to every hero. With any theme on, the Altar of Rites and Visions of
  Enmity are on too, as in 2.7.7, unless their own rows say otherwise (below). Turn it off with
  `-DD3_MOD_THEME=`.

  **Altar of Rites and Visions of Enmity on their own** (settings `altar_of_rites` and
  `visions_of_enmity`, issue #535). In 2.7.7 both come with any theme or the Anniversary event.
  Each has a row with three choices: *with any theme* (`-1`, the default) keeps that, *on* (`1`)
  has it with no theme or event at all, and *off* (`0`) keeps it off whatever else is on. They
  change at once, also in a game, except the altar in town: it appears or goes in the next game
  you start. With the Altar off, the seals a hero has broken stay broken
  but give no powers until it is on again.
  That includes the bonuses the game itself gives for broken seals even with no event on, such
  as items without a level requirement, so a hero below an item's level can't use it then.

  **Stacking themes** (issue 99). The value may hold several themes at once: buff names,
  season numbers and `Season` mix in one list, e.g. `22,SoulShards,DoubleGoblins` or
  `Season,EtherealItems`, and each buff is given once. Every buff has its own switch in
  2.7.7's code (its own cvar, and its own attribute or power on the hero), so any set works
  together: the item themes (ethereal, soul shards, sanctified) each unlock their own items,
  Kanai's powers (any power in any cube slot) and the fourth cube slot add up, and swarm
  rifts (a Cube recipe) and nesting portals (a power) don't touch each other.

  **Switching themes while you play.** With the mod on (`Pick` builds it with no theme at
  the start), any season's theme can be turned on or off at any time, on every hero in the
  game: from the Mods menu's Season themes page (one row per theme, plus "all off", "the
  build's" and "only the season's") or the theme rows at the end of Mods > World and Events.
  Choosing one there adds it to the themes already on. The game takes
  the old theme's powers off and puts the new ones on within a second, through the
  server's own perk code. The choice is kept as the `theme` setting in `<save>/mods.txt`;
  "The build's theme" goes back to the `D3_MOD_THEME` value. Buffs from `D3_MOD_EVENTS` stay on whatever the theme.

Items of the quality-of-life setting `qol` (build option `D3_MOD_QOL`, described on
[Gameplay](GAMEPLAY.md#quality-of-life)) that sit on this page:

- `MysticStoryOrder`: in the story (not adventure mode) the Mystic stays out of the
  towns of Acts I to IV, with her stall empty, and she is not met (no "new artisan"
  notice, no "Acquire the Mystic" achievement) until Act V, where she joins after you
  rescue her. Without it the game meets her once Cain is rescued in Act I and she
  stands in every town from then on, as since 2.x. An account that already has her
  keeps her levels. On the World and Events page.

## Rift maps

Mods > World and Events > **Nephalem Rift Maps** and **Greater Rift Maps** (issue #507,
`src/mods/rift_maps.cpp`) list every map the game's rift tables have, one row per map with
its small and large variants. Untick a map to keep rifts out of it; the change applies to the
next rift opened. Both lists are also in the F10 overlay.

- Nephalem Rifts (table `X1_DungeonFinderEngine`) already use all 65 of their maps. Five
  (Pandemonium Fortress, Fortress Islands, Battlefields, Festering Woods, Desert) only come up
  as a later floor. A developers' test map, `X1_LR_Tileset_Monster_Prototypes`, is in the table
  but never reached and has no row.
- Greater Rifts (table `X1_DungeonFinderEngine_GreaterRift`) use 32 of their 37 maps. The
  other five, **Aqueducts, Catacombs, Ice Caves, Sewers and Spider Caves**, weigh nothing in
  the table, so the game never picks them. They sit at the top of the list, unticked; tick one
  to bring it back. It gets the table's middle weight, as a first floor and as a later floor.
- A turned-off map is skipped as the first floor and as every later floor. If only maps the
  game uses as a later floor are left ticked (Desert, say), they can be the first floor too. If
  every map of a list is off, rifts use the game's own list, so a rift can always open.
- The settings in `<save>/mods.txt` are comma-separated map keys (the tileset's name without
  `X1_LR_Tileset_`, its size and `Exterior_`): `rift_maps_off` and `grift_maps_off` name maps
  turned off, `grift_maps_on` the left-out Greater Rift maps turned on. For example
  `grift_maps_on = Aqueducts,Sewers`.
- Map names in the menu are ours, read from the tileset names; the game shows rift floors as
  "Rift Level N" and has no names for them.
