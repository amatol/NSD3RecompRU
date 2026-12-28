# Gameplay

[Mods](../MODS.md) > Gameplay

These rows are on **Mods > Gameplay** in the game. Every mod is off until you switch it on there.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

**Gameplay**: run speed, experience, fixed monster levels, one-hit kills, unlimited resource, hero takes no damage, Switch cheat codes, camera distance, the chase camera, the mouse, the quality-of-life
changes one by one, how ancients roll, the level world drops roll at, the loot rules,
Challenge Rifts, the PlayStation exclusives, the other editions' cosmetics, the console bonus items,
the unlocks (all cosmetics, all transmog, a bigger stash, Nephalem Glory always on), PvP, Deckard Cain's gems, Kanai's Cube
corruption and the developer keys.

## Hero

- `-DD3_MOD_RUN_SPEED=2.0`: heroes walk, run and sprint at that multiple of the
  game's speed. Turn it off again with `-DD3_MOD_RUN_SPEED=`.
- **Experience** (setting `xp_multiplier`, on the Gameplay page): every grant of
  experience, from kills, quests, bounties and rifts, at 2, 5, 10 or 100 times the game's,
  so levels and then paragon levels come that much faster. **None** (issue 502) turns
  experience off: kills, quests, bounties and rifts give none, so the hero stays at their
  level and paragon level. The game's messages for rift rewards and kill streaks still
  show the experience they would have given. It changes at once. The Cheats page's level and paragon rows
  still add exactly what they say, with any choice.
  `src/mods/cheats.cpp` (`D3ModExperience`), through `X/Server/Experience.cpp`.
- **Monster density** (setting `monster_density`, on the Gameplay page; issue 374): every
  pack of ordinary monsters the game places, in the open world, dungeons and rifts, has 2,
  3, 5 or 10 times as many monsters. Champion and rare packs, bosses and scripted fights
  stay as they are. Monsters already placed stay, so it shows in parts of the map you
  haven't reached yet, or the next game. In a shared game the host's setting counts. Ten times can be
  heavy on slower machines. `src/mods/cheats.cpp` (`D3ModMonsterDensity`), through
  `X/Server/Marker/SMarker.cpp`.
- **Fixed monster levels** (setting `zone_levels`, on the Gameplay page; issue 511): no level
  scaling. Every zone's monsters have a set level, as in Diablo 2: 1 on Old Tristram Road,
  about 20 at the end of Act I, 35 of Act II, 50 of Act III, 60 of Act IV and 70 of Act V. A
  hero who comes back later outclasses a zone, and one who goes ahead of the story is
  outclassed. Loot and experience go by the monster's level.
  - **Campaign** covers the campaign only. **Everywhere** also covers Adventure
    Mode until a hero there is level 70, when the game's own scaling comes back for bounties.
    Nephalem Rifts below level 70 go by the town they are opened in: 15, 30, 45 or 65.
  - Difficulty still makes monsters tougher and loot better, but gives no extra experience,
    which would skip whole zones. The game's menus still show its bonus.
  - A monster above your hero is worth more experience, up to five levels above, so a hero who
    has fallen behind catches up.
  - Low-level heroes in a shared game aren't raised to the highest hero's level. The host's
    setting counts; guests' corner display shows the game's level, not the zone's.
  - **Monster Levels** on the User Interface page shows each monster's own level beside its name.
  - To change levels, edit `zone_levels.txt` in the save folder. The game writes it the first
    time you play with this on, with every built-in level in it. `Fields of Misery = 14` sets
    one zone by its name in your game's language, and `Fields of Misery = 0` gives it the
    game's scaling back.
  - Monsters already placed keep their level, so a change shows in parts of the map you
    haven't reached yet, or the next game. Secret levels, set dungeons, Acts I to IV's
    bounty grounds and your own zones keep the game's scaling.

  `src/mods/zone_levels.cpp`, with the levels in `src/mods/zone_levels.h`.
- **One-hit kills** (setting `one_hit_kill`, on the Gameplay page): any hit from a hero, or
  from anything fighting on the heroes' side (pets, followers), takes all of a monster's
  life. Bosses that the game holds at a set share of their life until their next phase
  still stop there and change phase, so their fights play out in order. Other players, in
  PvP, are hurt as usual. `src/mods/cheats.cpp` (`D3ModOneHitKill`), through
  `X/Server/Powers/PowerAPI.cpp`.
- **Unlimited resource** (setting `unlimited_resource`, on the Gameplay page): skills cost
  heroes no Mana, Fury, Spirit, Hatred, Discipline, Wrath, Arcane Power or Essence, and the
  pools stay full, so Fury no longer drains out of a fight. It changes at once. Effects that
  work on resource spent (healing from it, items and passives that count it) still see the
  cost. In a game with others it applies to every hero in the host's game. Like the Switch
  cheat it replaces, it only skips the cost; life costs (the Necromancer's blood skills) are
  the game's, and cooldowns are **No cooldown**'s. `src/mods/cheats.cpp` (`D3ModUnlimitedResource`), through
  `X/Common/ActorCommonData.cpp`.
- **Hero takes no damage** (setting `no_damage`, on the Gameplay page): god mode.
  Monsters still attack, but heroes absorb all of the damage, so their life never drops and
  the screen never flashes red; life lost any other way (falls, scripted hits) is filled
  straight back up. It changes at once. In a game with others it applies to every hero in
  the host's game. The Cheats tab's Game rules row of the same name, a `HERO_NO_DAMAGE on`
  line in `<save folder>/cheats/rules.txt`, and `D3_HERO_NO_DAMAGE=1` when starting the
  game turn it on too. `src/mods/cheats.cpp` (`HeroNoDamage`).
- **No cooldown** (setting `no_cooldown`, on the Gameplay page): heroes' skills never go on
  cooldown, and skills with charges get them back at once. Passives and item effects that
  put a skill on cooldown don't either, so a "cheat death" passive saves you every time. It
  changes at once, but a cooldown already running finishes. Monsters and followers keep
  theirs. In a game with others it applies to every hero in the host's game. It zeroes the
  same four things as Jester God's Switch cheat (issue 171): the casting cooldown, both
  cooldowns that skill scripts set, and the recharge time of skills with charges.
  `src/mods/cheats.cpp` (`D3ModNoCooldown`).
- **No critical hit caps** (setting `no_crit_caps`, on the Gameplay page; issue 562): the
  game stops Critical Hit Chance and Critical Hit Damage at a cap, however much more the
  hero's items, paragon points and skills add. With this on the chance goes up to 100%, where
  every hit is critical, and the damage has no limit. It changes at once, on the character
  sheet too, and covers heroes, followers and pets; monsters keep their caps. It only lifts
  the totals: how high each item or paragon stat rolls is the game's. In a game with others
  the host's setting counts for the hits. `src/mods/cheats.cpp` (`D3ModCritCap`), through
  `X/Common/Powers/PowersCommon.cpp` and `X/Server/Powers/PowerAPI.cpp`.
- **No paragon reset** (setting `no_paragon_reset`, on the Gameplay page): the game empties a
  paragon category (Core, Offense, Defense, Utility) when its points are over a stat's cap or
  the category's cap; with this on it keeps them. Like the Switch cheat "No paragon reset
  (stat cap bypass)" (issue 172), it doesn't raise the caps in the Paragon menu: it keeps
  points past them that came from elsewhere, such as a save from another version or a cap
  that changed. Turned off again, the next paragon change resets an over-cap category.
  `src/mods/cheats.cpp` (`D3ModNoParagonReset`).
- **Huge pickup radius** (setting `huge_pickup_radius`, on the Gameplay page): the Gold
  Pickup Radius becomes 10 billion yards, so gold, health globes, Greater Rift progress orbs
  and anything else picked up by walking near it come from anywhere in the area, as with the
  Switch cheat "Pickup Radius +10 billion" (issue 173). With **Pick up everything** on too, that
  is every item on the ground. `src/mods/cheats.cpp` (`D3ModPickupRadius`).
- **Cheat codes** (setting `cheat_codes`, on the Gameplay page, on unless turned off): the
  Switch cheat codes you already have, for the effects this build knows. How to use them:
  [Switch cheat codes](SWITCH-CHEAT-CODES.md) below. `src/mods/cheat_codes.cpp`, where a new
  code is one line of its table.

## Camera and controller

- `-DD3_MOD_CAMERA_DISTANCE=1.5`: move the in-game camera to that multiple of its
  normal distance from the hero. Turn it off with `-DD3_MOD_CAMERA_DISTANCE=`.
- Camera zoom (issue #414, `src/mods/camera_zoom.cpp`): while playing, the camera moves
  closer to the hero or further away, from half to two and a half times the game's own
  distance. Keys: hold **=** (or keypad +) to zoom in and **-** (or keypad -) to zoom out;
  Mods > Keyboard and Mouse changes them. The mouse wheel zooms too. On a controller, hold
  **L3** (the left stick pressed in) and push the right stick up to zoom in, down to zoom out;
  the **Zoom with Controller** row (setting `zoom_button`) picks L3 with the right stick, R3
  with the left stick, or off. The zoom is kept for the next start (setting `camera_zoom`);
  choosing a **Camera Distance** puts it back to that distance. The chase camera follows it.
- With the camera further back than the game's own (Camera distance or the zoom), what the
  game only draws near the hero reaches the screen's edges again (issue #496,
  `src/mods/far_detail.cpp`): the sun's shadows, grass and other ground clutter, the world
  loaded around the hero (and the props the game sends for it), and the camera's far plane all
  grow with the camera's distance. From Camera distance 1.25 the shadows and clutter reach all
  the ground the camera sees, up to the top corners, where at the game's own distance they
  stop short of them. On a screen wider than 16:9 the shadows and clutter also
  grow with its width, at any camera distance. So does the range at which the game wakes
  monsters and places props such as the blacksmith's anvil (120 units from the hero at the
  game's own distance): with the camera pulled back, monsters further away wake earlier.
  Shadows spread over more ground get softer; Options > Video > Shadow detail at 2048 or
  4096 keeps them sharp. Zoomed out while standing still, the extra scenes load once the
  hero moves a few steps. In online games the host's camera decides what the server loads.
- `-DD3_MOD_CHASE_CAMERA=1`: F4 switches to a chase camera behind and above the hero (a
  third-person view) and back; `D3_CHASE_CAMERA=1` starts with it on. It swings round
  behind the hero while they walk; the left stick already works through the screen, so up
  always walks away from the camera.
- `-DD3_MOD_MOUSE=1`: a mouse or trackpad alongside the controller. The Switch's menus
  only follow the controller, so the pointer drives them the same way: pointing at a
  menu entry selects it, a left click chooses it (A), and a click on a dialog's
  Accept or Cancel presses that button. In the game, holding the left button walks
  toward the pointer (it tilts the left stick) and holding the right button holds A,
  the primary skill, which also talks, opens and picks up. Other skills stay on the
  keyboard or controller. `src/mods/mouse.cpp`; turn it off with `-DD3_MOD_MOUSE=`.
- `-DD3_MOD_TARGET_MARKER=marker` (Mods > Gameplay > Target marker, issue #55):
  how the enemy you target is shown. `outline` (the default) is the consoles' red outline,
  with local co-op's per-player arrow above each player's target; `marker` shows that
  arrow with one player too and drops the outline and its red tint; `both` shows both;
  `none` shows neither. NPCs, items and objects keep their outline. A change shows from
  the next target on.

## Quality of life

- `-DD3_MOD_QOL=InstantPortal,InstantIdentify,InstantCraft,QuietStart,NoAutosaveNotice`: quality-of-life changes for
  offline play, comma-separated:
  - `InstantPortal`: Town Portal skips its 3-second channel.
  - `InstantIdentify`: identifying an item, and reading the Book of Cain, take no time.
  - `InstantCraft`: the blacksmith, the Mystic and Kanai's Cube skip their waits.
  - `InstantGemUpgrade`: each legendary gem upgrade at the Urshi shows its result at once,
    without the upgrade animation or the Continue press, and the gem stays picked so the
    next press upgrades it again (issue #282). Off by default.
  - `FreeCube`: Cube recipes keep their materials and gold. You still need them to
    start the recipe, and the item a recipe changes is still used up.
  - `GemUpgrade`: legendary gem upgrades at the Urshi always succeed.
  - `GemMax`: one upgrade takes a legendary gem straight to rank 150.
  - `AnySocket`: any gem fits any socket, legendary gems included. A normal gem gives
    no bonus where the game's table has none for it.
  - `AnySlot`: armour and jewellery go in any armour or jewellery slot. Weapons and
    off-hands stay in the hands. A hero saved wearing items this way needs the mod
    left on to load them there.
  - `NoUniqueEquip`: wear two of a unique-equipped legendary, such as a ring.
  - `AutoPickup` (row on [Loot Filter](LOOT-FILTER.md)): walking over a legendary or set item picks it up, like gold. Items
    the hero drops stay on the ground.
  - `AutoPickupAll` (row on [Loot Filter](LOOT-FILTER.md)): walking over any item picks it up, like gold (issue #100). Items the
    hero drops stay on the ground. With a full bag, only legendary and set items (and the
    game's own gold and globes) say so; the rest stay where they are.
  - `NoAchievementPopups`: the banner the game shows for each achievement earned is not
    shown, so a new game or world starts without a row of them. Achievements are still
    earned and their rewards given.
  - `QuietStart` (on by default): when a hero joins a game, the game catches up on the
    achievements the account already qualifies for (the bonus items, cosmetics and the
    like). On a new save that is a dozen or more at once, and a banner for each fills
    the first minute of play (issue #76). With this on, achievements awarded in a
    player's first 60 seconds in a game show no banner; they are still earned and
    their rewards given. Achievements earned after that show their banner as usual.
    Every award is logged (`achievement: ...` in `d3.log`).
  - `NoAutosaveNotice`: the start-up screen about autosaving is skipped; the title
    screen comes up as soon as the game's first loading is done, about a second in.
  - `NoTargetBar`: the bar at the top of the screen with the targeted enemy's name,
    health and affixes (a boss's too) is not shown (issue #60).
  - `NoHUD`: the whole in-game HUD is hidden: health globe, resource, skills, potion,
    the party's frames, the target bar, the minimap and the quest tracker. Menus,
    the inventory and the pause menu still show. Changed in Options, it shows once
    Options is closed.
  - `HoldRepeat` (**Hold to repeat dashes**, issue #155): with a controller, the skills
    the console fires at full range when held (Monk's Dashing Strike, Barbarian's Leap and
    Furious Charge, Necromancer's Blood Rush, the golem commands and the Command Skeletons
    charge) keep dashing full distance the way the hero faces for as long as the button is
    held, instead of once. A tap still fires on release, as on the console, and letting go
    after a held dash doesn't add another. The keyboard and mouse were never limited this
    way. It changes at once.
  - Also items of `qol`, on other pages: `NoHitFlash` and the colour-blind filter on [Accessibility](ACCESSIBILITY.md), `CoopEffects` on [Video](VIDEO-AND-MULTIPLAYER.md), `MysticStoryOrder` on [World and Events](WORLD-AND-EVENTS.md).
- `-DD3_MOD_RIFT_CLOSE=5` (setting `rift_close`, Mods: Gameplay > Rift closing time):
  a Nephalem Rift closes that many seconds (1 to 30) after Orek closes it, instead of the
  game's 30 (issue #295). The adventure mode conductor's script (X1_OpenWorld) shows the
  countdown and waits it out from one number, which `src/mods/rift_close.cpp` changes as the
  script loads, so the countdown on screen and the moment heroes still inside are sent to
  town always agree. A change applies from the next game. Loot still on the ground when the
  rift closes is lost, as with 30. Greater Rifts already close at once, as do rifts with one
  paying player or left by everyone; those stay as they are. Empty or `0` keeps 30; off by
  default.
- **Auto salvage** and **Salvage filters** moved to the [Loot Filter](LOOT-FILTER.md) page,
  with **Pick up legendaries**, **Pick up everything** and **Pick up what fits**.

## Items and loot

- `-DD3_MOD_ANCIENTS=NoPrimals`: how legendary and set items roll ancient, for drops,
  Kadala, crafting and the Cube. `NoPrimals` keeps ancients but no primal ancients;
  `None` turns ancients off; `Ancient` or `Primal` makes every level-70 legendary and
  set item that. Only level-70 items can be ancient, as in the game.
- `-DD3_MOD_ITEM_LEVEL=70`: world drops (monsters, chests and so on) roll as if the area
  were this level, 1 to 70. Kadala, crafting and the Cube keep their own levels.
- **Crafted items at level 70** (setting `craft_level_70`, on the Gameplay page; issue 494):
  weapons, armor and jewelry made by the Blacksmith and the Jeweler are level 70 whatever
  level the plan is for. Legendary and set items keep their name, look and powers and get
  level 70 stats, and can then be ancient, following the **Ancient items** setting above.
  Other items become the best plain item of their type. The cost stays the plan's, and the
  recipe list shows the level 70 item. Items you made earlier don't change, and the ones made
  with this on stay level 70 when it is turned off. They need a level 70 hero to wear. In a
  game with others the host's setting counts. Off by default. `src/mods/cheats.cpp`
  (`D3ModCraftLevel70`), through `X/Server/Crafting/SItemCrafting.cpp`.
- `-DD3_MOD_LOOT=NoTormentGate`: looser drop rules, comma-separated:
  - `NoTormentGate`: items marked Torment-only drop on every difficulty.
  - `NoRestrictions`: items kept for later acts, for rifts, for hardcore heroes or for
    a season's unlocks drop anywhere.
  - `KadalaLegendaries`: every Kadala purchase is a legendary or set item.

- **Bounty caches at the Altar of Rites** (setting `altar_bounty_cache`, on the Gameplay
  page; issue 551): one of the altar's seals costs a Challenge Rift Cache. With this on, a
  hero with none in the backpack or stash pays with a Horadric Cache from bounties instead.
  A Challenge Rift Cache is still used first. Any act's cache works, and the one from the
  lowest difficulty you have goes first; the altar shows which. It changes at once. In a game
  with others, you and the host both need it on: the game's own server doesn't refuse a seal
  that isn't paid for, so with the host's off the seal opens and no cache is taken.
  `src/mods/cheats.cpp` (`D3ModAltarCache`), through `X/Common/sub_71004b72d0.cpp`.

## Challenge Rifts

- `-DD3_MOD_CHALLENGE=rotate`: Challenge Rifts offline. On the Switch the game
  downloaded each week's challenge as two files from Blizzard's servers:
  `challengerift_config.dat` (the challenge's number, times and orb multiplier) and
  `challengerift_NN.dat` (the rift, and the hero and account to play it with). Offline
  nothing arrives, so the game reads them from a folder instead: `D3_CHALLENGE_DIR`,
  else `rift_data` in the game folder. No challenge files ship with this project, as
  they hold another player's hero and account; use files you saved yourself. With
  `rotate` the distinct challenges in the folder take turns, moving on each time a reward
  is earned; a number (`-DD3_MOD_CHALLENGE=3`) always plays `challengerift_03.dat`.
  The challenge never expires, the reward cache counts offline, and its leaderboard
  stays empty. Challenge Rifts open once a hero on the account has cleared a solo
  Greater Rift; the `rifts 70` cheat below does that. `src/mods/challenge.cpp`; turn it
  off with `-DD3_MOD_CHALLENGE=`.
- `tools/challenge_rift.py`: inspect, validate, and build `challengerift_NN.dat` files
  from your own save (`check <rift_data>`, `decode <type> <file>`, `heroes <save_dir>`,
  `make --hero ...`). `check` verifies required snapshots and layout limits (at most 10
  floors and 5 pylons). In `--pylon sno:floor:x:y`, floors run from 1 through the number
  of floors in the rift. `make` defaults to `D3_CHALLENGE_DIR` (or `rift_data` in the game
  folder), picks the next free `challengerift_NN.dat` number, and never overwrites an
  existing file. Note that a generated `challengerift_NN.dat` file embeds your hero and
  account save data — review before sharing one.

### Record a Greater Rift

Turn on **Record Greater Rifts** in the Mods menu (off by default). Finish a solo
Greater Rift within the time limit. The recorder saves a new `rift_<seed>_<number>.dat`
under `challenge_snapshots` in your save folder. It skips regular Nephalem Rifts,
Challenge Rifts, co-op and runs over the time limit. Recording works with Challenge
Rifts turned off.

The snapshot holds the layout and completion time only. **The weekly file you make
from it includes your hero and account data.** Keep it private. After saving and
leaving the game, use your own profile and the snapshot path from the log:

```sh
python3 tools/challenge_rift.py make --hero <profile>/heroes/<id>.dat --snapshot <save>/challenge_snapshots/<file>.dat --out <game>/rift_data/challengerift_01.dat
python3 tools/challenge_rift.py check <game>/rift_data
```

Choose an unused number. Enable **Challenge rifts** and choose Challenge Rift in
Game Settings to play it. With several weekly files, select the file number in
the mods page to play that specific run.

## Unlocks and rewards

- `-DD3_MOD_EXCLUSIVES=1`: the two Reaper of Souls extras that were PlayStation's alone,
  which the Switch's files still hold. The Last of Us rift: the Nephalem Rift tables list
  a population of the infected (Stalkers, Clickers and Bloaters, with their spore clouds
  and weather) on many tilesets, marked PlayStation only, and the game skips it; with the
  mod it is rolled at its own weight, as on PlayStation (4 of 151 floors in a test).
  Greater Rifts never had it. Guise of the Colossi: the transmog plan
  `X1_PromoTransmogPlan_03` (Shadow of the Colossus's six pieces) is in the item table but
  no Switch reward gives it; the mod unlocks its appearances when a hero joins a game.
  `src/mods/exclusives.cpp`; turn it off with `-DD3_MOD_EXCLUSIVES=`.
- `-DD3_MOD_EDITION_COSMETICS=1`: the cosmetics other console editions kept for themselves.
  Both the PS4 and the Switch data hold all of them, but each copy's rewards give only its
  own. The mod unlocks the Switch's Echoes of the Mask wings (`P7_Cosmetic_Wings_Promo`),
  Cucco pet (`Cosmetic_Pet_Chicken`), Triforce portrait frame
  (`Cosmetic_PortraitFrame_Triforce`) and six Ganondorf pieces for transmog
  (`p7_*_promo_01`), and the PlayStation 3's blue pre-order wings (`Cosmetic_Wings_Blue`)
  and red promo wings (`Cosmetic_Wings_Red`). They are learned for the account when a hero
  joins a game, as using their items would; anything the data lacks is skipped. Turning it
  off keeps them. `D3_DUMP_COSMETICS=1` logs every cosmetic item in the data and the
  treasure classes that give it (by name hash). `src/mods/edition_cosmetics.cpp`; turn it
  off with `-DD3_MOD_EDITION_COSMETICS=`.
- `-DD3_MOD_BONUS_ITEMS=1`: the console rewards the port cannot check a licence for. The
  game pairs each console licence with a treasure class (`ConsoleLicenses.cpp`) and gives it
  once per hero when the hero joins a game. The port has no add-on content or PlayStation
  Network, so only the Switch's own bonus and the Necromancer's items arrived, even from a
  PlayStation dump. With the mod, the game also counts the licences for the pre-order items
  (Diablo III and Reaper of Souls, which also gives 3 more hero slots, 17 in all), the linked Battle.net
  account items, the Switch promo amulet, the Overwatch Collector's Edition items, the 30th
  anniversary items, the Prime Evil Collection and the Diablo II: Resurrected and Diablo IV
  pre-order items. Seasonal heroes skip the Reaper of Souls pre-order and Battle.net rewards,
  as on the consoles; a treasure class your data lacks is skipped. Turning it off takes the
  revokable add-on items back. `src/mods/bonus_items.cpp`; turn it off with
  `-DD3_MOD_BONUS_ITEMS=`.
- **amiibo** (setting `amiibo`, Mods > Gameplay, off by default; issue #168): a pretend
  amiibo reader. The Switch edition's Legendary Portal Device opens a portal
  that asks for an amiibo. With this on, a hero without the device (in the backpack or the
  stash) is given one, which must be in the backpack to scan; every controller has a reader, and about a second
  after the portal asks, the figure the row names is placed on it. **Loot Goblin** opens a
  portal to the treasure realm; **any figure** summons a champion or rare pack (not in town).
  The game's own rules still apply, its cooldown of about a day between scans included. Only
  the figure's character is pretended: no amiibo file is read or needed. `src/nn/nfp/nfp.cpp`.
  PS4 data has the device's item but not the 12 files behind it (its actor, the portal, its
  powers and the demons it summons). Setting the PS4 game up with your Switch copy too (both
  copies in RecompLauncher, or `--switch-extras` with the setup, issue #345) copies just those
  files from the Switch copy into the PS4 game's converted files; none of the PS4's are
  replaced, and your PS4 saves stay as they are. By hand:
  `python3 tools/switch/switchextras.py --switch <Switch copy> --ps4 <PS4 copy> --out <pack>`
  (`--remove` takes them out again; a hero keeps the Portal Device, without its picture and
  doing nothing, until the files are back). The Switch's wings, Cucco and Triforce frame need no
  files: PS4 data already has them (Other editions' cosmetics).
- **Sockets on every item** (setting `sockets_everywhere`; issue #437): shoulders, gloves,
  bracers, belts, boots and off-hands, which the game never gives sockets, can have one, and
  Ramaladni's Gift (which normally only goes on weapons) can be used on any item that has no
  socket yet, giving it as many as its type allows (one for these, three for a chest).
  Drops don't roll sockets on the new item types: use the gift. A gem gives the bonus the
  game's table lists for that item type, or none where the table has nothing (turn on
  `AnySocket` to fit legendary gems anywhere). Turned off, sockets already added stay.
  `ItemGetMaxNumberOfSocketsFromGBID` and `IsSocketAddable` in `cmake/DecompSources.cmake`.
- **Reworked enchanting** (setting `enchant_rework`; issue #599): the Mystic can replace every
  property of an item, not only the first one you chose, as often as you like, and a secondary
  property can become a primary one or the other way round. On an item with fewer than six
  properties, **Add a new property** at the end of her list fills an empty place. Properties
  the game never lets her touch (the fixed ones of some legendaries) stay fixed. The price
  still goes up with every enchant of the same item.
- **Choose enchants from a list** (setting `enchant_list`; issue #599): the Mystic offers every
  property the item can have there, with the value it would get, instead of two at random, for
  three times the gold and materials. Works with or without Reworked enchanting.
- **Three sockets on every item** (setting `gift_sockets`; issue #599): Ramaladni's Gift can be
  used again on an item that has sockets and adds one each time, up to three; gems stay in. On
  an item without any it gives as many as its type normally has. It goes on the same items as
  Sockets on every item, whether that is on or not.
  With all three, what you made stays when they are turned off. The game itself, or a version
  of this project without them, shows only the last enchant of an item and its normal sockets,
  and loses the rest when it saves. In a game with others, everyone needs this version and the
  host's settings count, so use the same ones. `src/mods/enchanting.cpp`.
- **Unlocks** (Mods > Gameplay; issue #100). What they give is saved with the
  account, so turning them off keeps it. They apply when a hero joins a game, and at once
  when turned on in one. `src/mods/unlocks.cpp`.
  - **Unlock all cosmetics** (setting `all_cosmetics`): every wing, pet, portrait frame and
    pennant in the data is learned, as using its item would; the cosmetics page then offers
    them all. One whose effect, pet or picture the data lacks is skipped, as are the
    developers' test items (`Art_Test_...`), which have no name in the game.
  - **Unlock all transmog** (setting `all_transmog`): every appearance the Mystic can show
    is unlocked, as picking up its item would, except items with no name in the game (the
    developers' test items). The game's limits stay (1,536 per season
    partition, 64 account-wide).
  - **Bigger stash** (setting `stash_tabs`): `5` opens the console stash's five tabs (350
    slots) without buying them; `13` gives thirteen tabs (910 slots), as on PC; `20`, `30`,
    `50` and `100` go further (issue #451), up to 7,000 slots. It can't be endless: the grid
    the stash is kept in is fixed when the game is built, and this build makes it 100 tabs
    high (the PC's is 13). The stash never shrinks. Items past tab 13 need this build or a
    later one: an older release, whose grid ends at 13 tabs, would drop them when loading.
    A game holds 11,776 things at once (items, monsters, objects), everyone's stash included:
    one full stash fits, but two players with very full ones in one game may not. Saves get
    bigger with every item stored (about 700 KB with 7,000). A LAN game with PS4s shows 13 tabs.
  - **Shared seasonal stash** (setting `stash_shared`; issue #462; takes
    effect at the next start): seasonal heroes open the non-seasonal stash (normal with
    normal, hardcore with hardcore), so both sides share one. On the main menu the seasonal
    stash's items move into its free squares, with their gems, and both sides get the larger
    of the two stash sizes. Nothing is deleted: items that don't fit stay in the seasonal
    stash and the main menu says how many; raise **Bigger stash** and they move in at the
    next visit to the main menu. Turned off, seasonal heroes see their own stash again,
    which then holds only what didn't fit; what moved stays in the non-seasonal stash.
    Solo Self-Found heroes keep their own. In online co-op each player's own setting
    decides for their stash. `src/mods/shared_stash.cpp`, and the patches of
    `ConsoleParty.cpp`, `CHero.cpp` and the main menu.
  - **Adventure Mode from the start** (setting `adventure_mode`; issue #129): Adventure
    Mode can be picked for every hero, as on a seasonal hero, without finishing the story
    once first. The account isn't changed: after turning it off, a hero already in
    Adventure Mode can continue there until you pick Campaign, and then it is locked again
    until the story is finished. `IsAdventureModeLocked` in `patches/X/Client/UserInterface/Console/OnlineActions.cpp.patch`.
  - **Uncapped blood shards** (setting `uncapped_blood_shards`; issue #357): blood shards
    have no cap, like gold and crafting materials. The game's cap is 500 plus 10 for each
    level of your best solo Greater Rift; with this on, every pickup and reward is kept, the
    inventory shows the count without "/cap", and the Greater Rift end screen no longer says
    the cap went up. Turned off, shards above the cap are kept (spend them at Kadala as usual),
    but no more are picked up until you are back under the cap. In co-op the host's setting
    decides. `ItemGetMaxStackSize` in `cmake/DecompSources.cmake`, the text in `patches/`.
  - **Pick up what fits** (setting `partial_pickup`; issue #392; on by default; row on [Loot Filter](LOOT-FILTER.md)): when a
    pickup only partly fits, the hero takes what fits and the rest stays on the ground, as on
    PC. The console refuses the whole pickup instead. Blood shards near the cap fill up to it
    and the pile left behind keeps the rest; with a full bag, gems and other stackable items
    top up a stack in the bag that has room. Walking over items (including Auto pickup and
    Pick up everything), pressing to pick up and vacuum pickups all work this way. Only items
    on the ground are split. In co-op the host's setting decides. `sHandleCurrencyPickup` and
    `sACDInventoryChooseBestSlot` in `cmake/DecompSources.cmake`.
  - **Any class equips any item** (setting `any_class_gear`; issue #274): heroes can
    equip weapons, off-hands and armour made for other classes (a Necromancer with a flail,
    a Wizard with a mojo), and followers can use any weapon or special item in their slots.
    Level, slot and dual-wield rules stay as they are, and items still drop for your class.
    The item's "<Class> only" line still shows, and its class bonuses (and passives such as
    the Necromancer's Dark Reaping, which wants a scythe) don't follow it. A class with no
    animation for a weapon type plays its nearest one, so some swings look odd. In co-op the
    host's setting decides. Skills that need a weapon type (bow skills, shield skills) still
    ask for it. Followers keep their own attacks, so a Scoundrel aims a sword like a bow.
    Turned off, worn off-class items stay in their slots but go inactive (red X, no stats,
    not drawn) as with any unmet requirement; turned back on, their stats return after
    leaving and rejoining the game.
    The equip checks in `patches/` (docs/PATCHES.md).
  - **Classless hero**: on [Experimental](EXPERIMENTAL.md).
  - **Nephalem Glory always on** (setting `glory`): the console's Nephalem Glory bonus (the
    globes elites drop) is started on every hero in the host's game that lacks it, and
    refreshed before it runs out.
- **All followers at once** (setting `all_followers`, Mods > Gameplay, off by
  default; issue #107): once your own follower is out, the other followers you have met
  (Templar, Scoundrel, Enchantress) come out beside it, each with its own gear, skills and
  level. Nothing about the save changes: the game already keeps all three. On the follower
  screen the triggers (with the ring of slots selected) switch which follower you dress and
  train; Dismiss sends them all away. The game's rules still apply: followers only when
  you play alone, and not in Greater Rifts, the Challenge Rift or PvP. Turned off, the
  extra followers go back to the stable with their gear within a second.
  `src/mods/followers.cpp`.

## PvP, Deckard Cain, the cube and the hideout

- `-DD3_MOD_PVP=1`: what 1.0's PvP arena script did, which 2.7.7 still has the data for but
  no longer ships (`GLOBALSNO_SCRIPT_PVPARENA` is empty). In a team deathmatch
  (`D3_GAME_TYPE=tdm`, below) the announcer's callout conversations play for the match's
  start, the countdown, "go", one minute left, first kill, kill streaks of 3, 5, 7 and 10
  and the result. At the end each hero is paid from the experience table's PvP rows: a
  level-1 win is 300 gold, 270 experience, 400 Renown (PvP experience) and 27 arena tokens.
  The pregame rules and the result show as the game's centre text, since the console
  client has none of the PC's PvP screens, and the round's "new round" banner gets the text
  2.7.7 lost. Griffyth the Warmaster, 1.0.7's PvP merchant, stands outside the Slaughtered
  Calf Inn in New Tristram (beside the barkeep when the town has its people, otherwise
  under the inn's sign). Talking to him with 100 tokens (the price 2.7.7's global
  definitions still hold) trades them for a roll of his own treasure class,
  `PvPVendor_TokenRedemption`, dropped at his feet. The tokens are taken only if the roll
  made something. Tokens are saved with the account and Renown with the hero, in the
  game's own save lists. `D3_PVP_TRACE=1` logs what the mod does. For tests,
  `D3_PVP_TOKENS=<n>` gives the hero n tokens, `D3_PVP_WARP=1` takes the hero to Griffyth
  and `D3_PVP_TRADE=<n>` talks to him n times. `src/mods/pvp.cpp`; turn it off with
  `-DD3_MOD_PVP=`.
- `-DD3_MOD_VENDOR=1`: Deckard Cain stands in New Tristram again, just up and to the
  left of the waypoint, in the story and in adventure mode, and trades. He can also be
  placed in the [hideout](../HIDEOUT.md) from the builder's Stations, and trades there too. He sells custom
  legendary gems at their highest rank for 1,000,000 gold each. Each one is a copy of a
  real gem, keeping its look and power, with a new name and one more power: every so
  many kills while it is socketed in something you wear, you get a pylon's buff
  (Conduit Shard: Conduit every 10 kills; Shard of Power: Power every 25; Quickening
  Shard: Speed every 10). The gems are added to the game's item table as it loads, so
  they are saved with the hero; a hero holding one needs this mod on to load. Add gems
  in the table at the top of `src/mods/vendor.cpp`. Turn it off with `-DD3_MOD_VENDOR=`.
- `-DD3_MOD_CORRUPT=1`: Kanai's Cube gains a last page, Corrupt Legendary: 1 legendary
  item, 25 Death's Breath, 5 Forgotten Souls and 1 Corrupted Angel Flesh. The item gains
  a hidden affix holding one boss skill, picked at random from 27 (Diablo, Belial,
  Azmodan, Zoltun Kulle, Izual, Maghda, the Skeleton King, Siegebreaker, Malthael,
  Urzael, the Spider Queen and Adria), and the tooltip names it with its chance and
  cooldown. While it is worn, each hit has a chance (15%, scaled by the skill's proc
  coefficient; at most once every 1.5 seconds per item) to cast that skill from the hero. Corrupting the item again rerolls
  the skill. A hero holding a corrupted item needs this mod on to load. The skills are
  listed at the top of `src/mods/corrupt.cpp`. Turn it off with `-DD3_MOD_CORRUPT=`.
- `-DD3_MOD_HIDEOUT=1` (**beta**; [guide with pictures](../HIDEOUT.md)): a place of your own, **The Nephalem's Archive**, with the
  town's services: stash, armory, blacksmith, jeweler, mystic, a merchant, Kadala, Kanai's Cube
  (once you have it), Urshi, the followers, a waypoint and the rift obelisk. The game builds it
  from your own game's scenes as it starts; needs `-DD3_MOD_LOOSE_FILES=1`, which
  the Windows, Linux and macOS releases have from a PS4 copy and a Switch one. In Options it is
  "Player hideout", under Mods > World and Events, and starts off.
  - **Getting there**: its waypoint is on the map of every act (in the story, once you can use
    another one). The Mods menu (F8) has "Go to your
    hideout" under Cheats (needs `-DD3_MOD_CHEATS=1`), and the cheats command is `hideout`. With
    `-DD3_MOD_HIDEOUT_HOME=1` ("Hideout is home" in Options), town portals lead to the hideout
    instead of the town, and the portal there leads back. A town portal opened in the hideout leads
    to the town.
  - **The builder**: use the machine in the middle of the first hall ("Hideout Builder"), or
    "Hideout builder" in the Mods menu. Pick an act, a tileset, a shape and a tile, all read from
    your own game, and the tile is shown at the cursor until you keep it. The right stick moves the
    cursor, L and R zoom, and the panel names the other buttons; with the Mouse mod, click the list
    or the ground. Tiles come as the game has them, without rotation, and without their monsters,
    chests or lamps; the builder hangs lanterns over their floor instead. You cannot change the tile
    you stand on, and tiles with services on them can be swapped, not removed.
  - **Joins**: a tile from another tileset slides along the edge, and up or down, to where its way
    in meets the neighbour's. Lines show the result: green where you can walk through, orange where
    one side's floor ends at the other's wall.
  - **Stations**: the list's first row. Pick one, move the circle (it is green where there is
    floor), turn it with the d-pad and put it down, or take it away. One placed far from your hero
    brings the hero along.
  - **Bounties**: Tyrael stands in the first layout, and gives the reward for any act's five
    bounties. In a layout of your own, place him from Stations.
  - **Playing with others**: the hideout is the host's. Heroes on the host's machine can go there;
    guests over the network are told they cannot, and their own hideouts stay at home.
  - **The layout file**: what you keep is saved in `hideout/layout.txt` in the save folder; delete
    it for the first layout. To change it by hand, copy `hideout/layout-default.txt` to `layout.txt`
    beside it and edit that: it is a list of scene and actor names with positions (a scene may have
    a height after its position, and `lit` for the lanterns). The cheats command `where` prints the
    spot the hero stands on and `at <x> <y>` moves it there. `hideout/files` holds game data: do not
    share it.

  - **Your own zones** ([guide](../ZONES.md)): "Zone builder" in the Mods menu, under Cheats. Start a new one with an act
    and a tileset: it opens with one tile and no monsters. Indoor tilesets can also start with a
    random layout of 8, 16 or 30 tiles, with a boss at the far end. Add tiles as in the hideout, then say
    where you arrive, and if you like put down a waypoint, a boss (one of the rift guardians) and up
    to four ways out, to the hideout, the town or another zone. Choose whose monsters live there
    ("Monsters of": their elites, chests and shrines come too), how many, a name, and the spot on the
    act's map. **Finish** makes it a zone at once, with its pin on that act's map. The list of zones
    also takes you to one, or opens it to change. One you leave unfinished is kept. When its boss
    dies, the screen says that the zone is cleared.
  - **Act VI**: choose it as a new zone's act and the zone goes on a map page of its own, which has
    only your zones and the hideout. Open it from the world map, where Act VI appears with its first
    zone. It is in adventure mode only, as the world map is; in the story, the list of zones takes
    you there. For everything but the map, such a zone is in the act of its monsters: that is the
    town its way out leads to.
  - **Zone files**: `zones/<name>.txt` in the save folder, with names and positions only, so you can
    share them; `zones/drafts` has the unfinished ones, and `<name>.before` is a zone as it was
    before the last change. A comment in `src/mods/hideout.cpp` says what the lines mean. A file that
    cannot be used is left out, and the log says why.
  - **Zones' limits**: tiles bring the doors they have in the game, and such a door leads where it does
    there. With the fewest monsters chosen, some that lie in wait in a tile are still there. Where the
    game puts one of several small pieces into an outdoor tile, the builder picks one by where the
    tile is put; the zone's file names it (`piece`), so it can be changed there.

  In the source: `src/mods/hideout.cpp` and `src/mods/hideout_builder.cpp` (the builder's screen);
  turn it off with `-DD3_MOD_HIDEOUT=`.
