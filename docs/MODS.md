# Mods

Every mod is off until you switch it on, in the game. **Mods**, directly below **Options** on
the main menu and the pause menu, opens the mod categories: **Gameplay**, **Looks**,
**World and Events**, **Classes**, **Controls**, **Keyboard and Mouse**, **Accessibility** and
**User Interface**. They are no longer tabs of **Options**. Their labels
and values are Title Cased, with small words such as "and", "on" and "for" left in lower case,
as in the game's own labels. The PC's display settings
(render size, frame cap, vsync, texture and shadow detail and the like) are on the game's own
**Options > Video** page, after its brightness and subtitles, and LAN play is on **Multiplayer**. Cheats, quests and season themes are on the
**Designer Menu** entry at the end of the pause menu (or `F8`, or both sticks pressed in). Most changes take effect at
once; the few read only at start-up say so, and **Restart now** at the end of each page
applies them.

Each in-game page has its own page here, in [`docs/mods/`](mods/), describing each mod in full,
with the build option that sets its default. Players can ignore the build options: the in-game
pages set the same things.

**Looking for something?** Common asks and where they are (all in **Mods**, except Cheats):

| You want | Row | Page |
|---|---|---|
| Pick up legendaries, or every item, by walking over them | Pick up legendaries / Pick up everything | [Loot Filter](mods/LOOT-FILTER.md) |
| A loot filter: pick up or salvage by rarity, a wishlist of legendaries with the stats you want | Loot Filter rows, the F10 menu's wishlist | [Loot Filter](mods/LOOT-FILTER.md) |
| A bigger stash, without buying tabs | Bigger stash (5 tabs free, or 13 tabs as on PC) | [Gameplay](mods/GAMEPLAY.md) |
| Every wing, pet, portrait frame and pennant | Unlock all cosmetics | [Gameplay](mods/GAMEPLAY.md) |
| Every transmog appearance | Unlock all transmog | [Gameplay](mods/GAMEPLAY.md) |
| The Switch's and PS3's own wings, Cucco pet, Triforce frame, Ganondorf transmog | Other editions' cosmetics | [Gameplay](mods/GAMEPLAY.md) |
| Pre-order, promo and collector's edition rewards, and 17 hero slots | Console bonus items | [Gameplay](mods/GAMEPLAY.md) |
| amiibo rewards (Legendary Portal Device; with PS4 data, set up with your Switch copy too) | amiibo | [Gameplay](mods/GAMEPLAY.md) |
| Nephalem Glory without picking up its globes | Nephalem Glory always on | [Gameplay](mods/GAMEPLAY.md) |
| The Templar, Scoundrel and Enchantress out together | All followers at once | [Gameplay](mods/GAMEPLAY.md) |
| A follower of any class, with its own gear and skills | AI heroes | [Experimental](mods/EXPERIMENTAL.md) |
| God mode, one-hit kills, no resource cost, faster levels, no experience | Hero takes no damage / One-hit kills / Unlimited resource / Experience | [Gameplay](mods/GAMEPLAY.md) |
| Crafted items that are always level 70, and can be ancient | Crafted items at level 70 / Ancient items | [Gameplay](mods/GAMEPLAY.md) |
| The Mystic rerolling every property, adding missing ones, or letting you pick from a list | Reworked enchanting / Choose enchants from a list | [Gameplay](mods/GAMEPLAY.md) |
| Up to three sockets on any item | Three sockets on every item | [Gameplay](mods/GAMEPLAY.md) |
| Critical Hit Chance and Damage past the game's caps | No critical hit caps | [Gameplay](mods/GAMEPLAY.md) |
| The Altar of Rites without Challenge Rifts | Bounty caches at the Altar of Rites | [Gameplay](mods/GAMEPLAY.md) |
| Run faster, see further | Run speed / Camera distance | [Gameplay](mods/GAMEPLAY.md) |
| Level 70, paragon, gold, any item, Kanai's Cube | the Cheats page | pause menu > [Designer Menu](mods/DESIGNER-MENU.md) (F8) |
| Your own rules: gold per kill, kill streaks, regeneration, anything you can write in Lua | Lua scripts | [Scripts](mods/SCRIPTS.md) |
| Season themes, seasons offline, events | Season / Season themes | [World and Events](mods/WORLD-AND-EVENTS.md) |
| The Altar of Rites or Visions of Enmity without a theme, or a theme without them | Altar of Rites / Visions of Enmity | [World and Events](mods/WORLD-AND-EVENTS.md) |
| Change controller buttons or keys | Controls / Keyboard and Mouse | [Controls](mods/CONTROLS.md), [Keyboard and Mouse](mods/KEYBOARD-AND-MOUSE.md) |
| Lifetime statistics: kills by monster, deaths, gold, rifts, damage, skills | the F10 menu's Statistics page | [Statistics](mods/STATISTICS.md) |

Not there yet: a bigger backpack (#103).

- [Showcase](#showcase)
- [The mods](#the-mods): one page for each page of the Mods menu
- [How mods and their settings work](mods/SETTINGS.md)
- [Designer Menu and developer tools](mods/DESIGNER-MENU.md)
- [Discord presence](mods/DISCORD.md)
- [Switch cheat codes](mods/SWITCH-CHEAT-CODES.md)
- [1.0 arenas](mods/ARENAS.md)
- [PS4 pack](mods/PS4-PACK.md)

## Showcase

What the [mods](#the-mods) add, captured at 2560x1440 with the scripts in
[`tools/showcase`](../tools/showcase/README.md).

![PvP, a Challenge Rift, the chase camera and the Darkening of Tristram look](images/showcase-headline.jpg)

PvP in a 1.0 arena, an offline Challenge Rift, the chase camera, and the Darkening of
Tristram's Diablo 1 look in Caldeum.

| | |
|---|---|
| ![Season 22 offline: the main menu, Season Journey, seasonal hero creation and rewards](images/showcase-offline-seasons.jpg) | ![Offline Challenge Rifts: choosing one, its start and two fights](images/showcase-challenge-rifts.jpg) |
| Seasons offline: the Season Journey, seasonal heroes and rewards ([Season](mods/WORLD-AND-EVENTS.md)) | Challenge Rifts offline, with the original runner's time to beat ([Challenge](mods/GAMEPLAY.md#challenge-rifts)) |
| ![Team deathmatch and free-for-all in a 1.0 PvP arena](images/showcase-pvp.jpg) | ![Twelve 1.0 PvP arenas running in 2.7.7](images/showcase-pvp-arenas.jpg) |
| 1.0's team deathmatch and free-for-all ([PvP](mods/GAMEPLAY.md#pvp-deckard-cain-the-cube-and-the-hideout)) | 1.0's PvP arenas, ported into 2.7.7 ([1.0 arenas](mods/ARENAS.md)) |
| ![Untextured test arenas from the 1.0 files](images/showcase-unfinished-arenas.jpg) | ![The chase camera in Westmarch and Caldeum](images/showcase-chase-camera.jpg) |
| Arenas that were still grey boxes in 1.0 | The chase camera (F4) |
| ![Normal and retro looks side by side in Caldeum and Bastion's Keep](images/showcase-darkening-anywhere.jpg) | ![The picture filters: colour looks, scanlines, pixel art and more](images/showcase-picture-filters.jpg) |
| The Darkening of Tristram look anywhere: normal, then `retro` ([Filters](mods/LOOKS.md)) | Picture filters, switched while the game runs |
| ![Pages of Fate, Malthael's test arena, the rift hub and Development Hell](images/showcase-secret-areas.jpg) | ![Whole worlds orbited by the free camera: the Hidden Camp, Bastion's Keep, the goblin realm and more](images/showcase-towns-and-worlds.jpg) |
| Hidden and unused areas: Pages of Fate, Malthael's test arena, the rift hub, Development Hell | Whole worlds from the free camera, every scene loaded |

<img src="images/showcase-act1-map.jpg" alt="A map of the whole of Act 1, taken from above with every scene loaded" width="600">

All of Act 1 in one top-down map (the free camera's map, `D3_MAP_SIZE=world`).

## The mods

**Mods**, below **Options** on the main menu and the pause menu, opens these pages. Each has a
page here with every mod on it. **B** from a page returns to
the Mods list; **B** from the Mods list returns to the menu it came from.
An on/off setting is a checkbox; a setting with several values steps with left and right.
Every row explains itself in the box below the list while it is chosen (issue #53).

| In the game | What's there |
|---|---|
| [Gameplay](mods/GAMEPLAY.md) | Run speed, experience, god mode and other cheats as switches, the camera, the mouse, the quality-of-life changes, loot rules (drops; pickup and salvage are on Loot Filter), Challenge Rifts, unlocks and rewards, PvP, Deckard Cain's gems, the cube corruption and the hideout |
| [Looks](mods/LOOKS.md) | The picture filters, the Darkening of Tristram look, hiding buff transformations |
| [World and Events](mods/WORLD-AND-EVENTS.md) | Seasons offline and their rotation, events, the world boss, season themes, rift map choices, the Mystic in story order |
| [Classes](mods/CLASSES.md) | One page per class with mods of its own: [Crusader](mods/classes/CRUSADER.md) |
| [Controls](mods/CONTROLS.md) | Controller button layout for each player, controller input in the background |
| [Keyboard and Mouse](mods/KEYBOARD-AND-MOUSE.md) | Keys and mouse buttons, hiding the mouse pointer |
| [Accessibility](mods/ACCESSIBILITY.md) | No hit flash, the colour-blind filter |
| [User Interface](mods/USER-INTERFACE.md) | Buff countdown, status, item labels, map overlay, menu wrap and the other HUD and menu rows |
| [Auto-cast Skills](mods/AUTO-CAST-SKILLS.md) | Skills that cast by themselves |
| [Loot Filter](mods/LOOT-FILTER.md) | Pick up or salvage by rarity, the wishlist, auto pickup, Auto salvage and `salvage.txt` filters |
| [Experimental](mods/EXPERIMENTAL.md) | Unfinished mods, such as the classless hero and AI heroes |
| [Scripts](mods/SCRIPTS.md) (beta) | Your own mods as Lua scripts, loaded while the game runs, with examples |
| [Statistics](mods/STATISTICS.md) (F10 menu only) | Lifetime counts for each hero: kills, deaths, gold, rifts, damage, skills |
| [Options > Video and Multiplayer](mods/VIDEO-AND-MULTIPLAYER.md) | The PC's display settings, upscaling and anti-aliasing, button prompts, text size, LAN play (the game's own Options pages) |

Not in the Mods menu:

- [How mods and their settings work](mods/SETTINGS.md): how a mod is made, restarts, safe
  start, the F10 overlay, `mods.txt` and `--set`.
- [Designer Menu and developer tools](mods/DESIGNER-MENU.md): Cheats, Quests, Season themes
  and Music on the pause menu, and build options for testing.
- [Discord presence](mods/DISCORD.md), [Switch cheat codes](mods/SWITCH-CHEAT-CODES.md),
  [1.0 arenas](mods/ARENAS.md) and the [PS4 pack](mods/PS4-PACK.md).

**Adding or changing a mod?** Describe it on the page for the in-game page its row is on, and
add a line to the table above when it gets a page of its own.

## Discord presence

Moved to [mods/DISCORD.md](mods/DISCORD.md).

## Switch cheat codes

Moved to [mods/SWITCH-CHEAT-CODES.md](mods/SWITCH-CHEAT-CODES.md).

## 1.0 arenas

Moved to [mods/ARENAS.md](mods/ARENAS.md).

## PS4 pack

Moved to [mods/PS4-PACK.md](mods/PS4-PACK.md).
