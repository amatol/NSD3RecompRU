# Experimental

[Mods](../MODS.md) > Experimental

These rows are on **Mods > Experimental** in the game. Every mod is off until you switch it on there.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

- **Experimental**: mods that work but aren't finished yet, so expect rough edges. **Classless
  hero** was the first.
- **Classless hero** (setting `classless`, Mods > Experimental, off by default; issue #299):
  heroes can use every class's active skills. In the Skills menu, page left or right past a
  class's last skill category (the menu's elective paging, always on with this) to go
  through the other six classes' categories; the header names the class. Selecting a skill
  slot opens the class of the skill in it. The hero's class doesn't change, so gear, loot,
  paragon and passives stay its own. Other classes' skills play on the hero's own body with
  the nearest animation it has, so some look stiff and a few have none (Wave of Light, Bone
  Spear), but every kind we tried works: casts, channels, movement and melee. They cost the
  hero's own resource, scaled by the size of the two classes' pools (a 40 Arcane Power
  Meteor costs a Barbarian 40 Fury, a 150 Mana Zombie Charger about 20) and never more than
  three quarters of the pool. Skills that make another class's resource don't fill yours,
  Necromancer corpse skills need corpses only Necromancers' kills leave, and Vault leaves a
  Demon Hunter afterimage. Turned off, other classes' skills leave the skill bar the next
  time the hero loads. In co-op the host's setting decides. `classless = swap` (not in the
  menu) is the body-swap prototype: the hero takes the skill's class's body while using it.
  `src/mods/classless.cpp`.
- **AI heroes** (setting `ai_heroes`, 0 to 3, Mods > Experimental, off by default; issue #552):
  heroes of any class that play beside yours by themselves, like followers. Each one is a local
  co-op player whose controller the port plays, so its level, gear, sets, gems, skills and paragon
  all work as yours do.
  - **Joining**: a few seconds into a game each AI hero joins as player 4, then 3, then 2. The first
    time, you make its hero with your own controller; after that it brings the hero it played
    last. **Choose AI heroes each time** (`ai_hero_choose`) asks every time instead. Backing out
    leaves it out until the next game. They can't join inside a Greater Rift, a boss fight or a set
    dungeon (the game's rule for co-op), so let them in first. Set to Off, they leave.
  - **Gear and skills**: **Play as** (`ai_hero_control`) moves your controller to an AI hero, and
    its inventory, skills and paragon open as they do for you. To hand over an item, drop it and
    pick it up as the AI hero; the Loot Filter doesn't salvage what an AI hero picks up that way. Your own hero plays by itself meanwhile. The setting goes back to
    your hero when the game starts. Empty skill slots are filled with starter skills; the skills
    you choose are kept.
  - **What they do**: fight what is near you, keep their distance if they are ranged, step out of
    dangerous ground, drink potions and follow you. A fallen one gets up after ten seconds; when
    you fall and one still stands, press X (Ally) to get up beside it. When everybody is down you
    decide. They don't open chests or talk to people. The camera follows you, and one that falls off
    the screen, or is left behind in another area, is brought to you.
  - **HUD**: each AI hero shows small at the top left, like a follower: portrait, name, level and
    health. The one you play with **Play as** has the full HUD. **Full HUD for AI heroes**
    (`ai_hero_full_hud`, off by default) gives all of them a co-op player's HUD with skills,
    resource and buffs.
  - **Shared progress** (**Share progress with AI heroes**, setting `ai_hero_share`, off by
    default): AI heroes get what your own hero (player 1) has of Kanai's Cube powers, Altar of Rites
    seals, story quests, unlocked acts and waypoints, as they join and as you go on. It only adds,
    it never changes your hero, and the AI heroes keep it when you turn the setting off. They still
    get quest rewards of their own, and choose their own powers in the Cube (**Play as**).
  - **Greater Rifts**: they need no keystone and accept the prompt by themselves. Your own hero
    still needs and pays one. The game's other rules stay: every hero must be level 70.
  - **Loot** (**AI heroes' loot**, setting `ai_hero_loot`, off by default): in local co-op each drop
    is rolled for one player, for that player's class, so gear for an AI hero's class does drop.
    With this on, each AI hero gathers the weapons, armour and jewellery that dropped for it. It
    never takes yours, nor anything somebody dropped or handed over, and nothing already in its bag
    is ever salvaged. The [Loot Filter](LOOT-FILTER.md) decides (wishlist, `salvage.txt`, rarity
    rows, Auto salvage): what it keeps goes in the AI hero's bag, what it salvages turns into
    materials for you, not for the AI hero. When the filter says nothing about an item:
    - **Keep legendaries** (1): legendary, set, ancient and primal items are kept, the rest is
      salvaged.
    - **Filter only** (2): only ancient and primal items are kept, the rest is salvaged. If nothing
      says what that hero should keep (no wishlist entry, no Keep block that is on, and neither
      **Legendary items** nor **Set items** on **Pick Up**), legendary and set items are kept.
    - Either way, an item for a slot where the hero wears nothing is put on.

    To say what to keep for one hero, give a block in `salvage.txt` a `hero` line, such as
    `hero = wizard` or `hero = ai 1`. A message shows when an AI hero keeps something good, and when
    its bag is full; what it would have kept then stays on the ground, where your hero can take it.
    With the setting off, an item of theirs that you pick up goes in their bag, as in any local
    co-op game. Use **Play as** to look
    through its bag and put things on.
  - **Good to know**: this is co-op to the game, so monsters get co-op health and the Templar,
    Scoundrel and Enchantress stay home. AI heroes save in profiles of their own, apart from your
    heroes and stash. A real controller always takes its slot first. They do nothing while somebody
    from another machine is in the game. The mouse still aims from your own hero, so use a
    controller or the keyboard to play an AI hero.
  `src/mods/ai_heroes.cpp`; loot in `src/mods/salvage.cpp`; keystones through
  `X/Common/NephalemRiftCommon.cpp`; the small HUD through
  `X/Client/UserInterface/Console/UIConsoleHUD.cpp`.
