# PS4 pack

[Mods](../MODS.md) > PS4 pack

The PS4 release (Reaper of Souls - Ultimate Evil Edition, CUSA00242) ships larger copies of
many textures, sharper cutscenes and fonts with glyph sets for 1080 and 2160 lines. `tools/ps4/ps4pack.py` takes them from your own copy of
it and writes them where the Loose Files mod reads them, so a build with
`-DD3_MOD_LOOSE_FILES=1` uses them in place of the Switch's. Choose any of the four parts:

| Part | What | Size |
|---|---|---|
| `--textures` | The 17,517 textures the PS4 has larger, most at twice the width and height (1024x1024 where the Switch has 512x512) | 3.4 GB |
| `--video` | The cutscenes' picture at 1920x1080, in the 82 films where the Switch's is 1280x720 or 1280x544 | 5.6 GB (one language) |
| `--sound` | The cutscenes' 5.1 sound, in the 24 films where the Switch's is stereo | the films' sound |
| `--fonts` | The PS4's glyph sets for 1080 and 2160 lines, added to the game's five fonts (English, Spanish and French) | 154 MB |

```bash
python3 tools/ps4/ps4pack.py --ps4 /path/to/PS4 --textures --video --sound --fonts
```

`--ps4` is your PS4 copy: a folder holding the base game's and the update's folders side by
side (`/path/to/PS4/base_game` and `/path/to/PS4/update`, each with its `CPKs/`), or one game
folder. The base game's archives are read first, then the update's replacements in its
`CPKs/` and its patches in `Update/CPKs/` (`Patch2_6_0` to `Patch2_7_7`, and the language's)
in version order, so with update 1.47 the pack is made from game 2.7.7, the Switch's version.
For two folders in different places, give `--ps4` twice, base game first. The counts here are
from the base game with update 1.47; the base game alone has fewer. The pack goes to `save/2.7.7/loose`, the Loose Files mod's folder;
`--out` names another (the one in `D3_SNO_DIR`, if you set it). `--locale` picks the
cutscenes' language (`enUS`, `esMX` or `frFR`). Run it again with other parts to change
your choice: the files of parts left out are deleted. `--remove` deletes everything the
pack wrote. It lists its files in `ps4pack.txt` in that folder and never touches the
others (the 1.0 arenas', say). Taking one part of a film without the other needs
`ffmpeg`; nothing else does. Nothing from either game goes into this repository.

## In a release (`NSD3Recomp.exe`, `NSD3Recomp.sh`)

This is for a game set up from a **Switch copy**; one set up from a PS4 copy already has the
PS4's textures and fonts. A release reads the pack from **`recompdata/pack`**, not from
`save/2.7.7/loose`, and the setup window has no option for it yet. Set the game up first, close
it, then run this in the release's folder (on one line), with your own two folders:

```bat
toolchain\python\python.exe src\recomp\tools\ps4\ps4pack.py --ps4 "D:\PS4" --game "D:\Switch\Diablo III 2.7.7" --out recompdata\pack --textures --video --sound
```

On Linux and macOS the program is `toolchain/python/bin/python3`, with `/` in the paths. `--ps4`
is described above, and `--game` is the folder holding `exefs` and `romfs` (the one unpacked from
a `.nup` is in `recompdata/switch-copy`). In RecompLauncher's data folder the pack goes in
`switch/pack`. There is nothing to rebuild: start the game again. If you already made the pack in
another folder, move that folder's contents into `recompdata/pack` instead.

To check that it is used, open `recompdata/logs/d3.log` after a start: `loose: files from ...`
names the folder being read. Start the game with the environment variable `D3_LOOSE_LOG=1` and the
log also lists each file taken from it. The pack stays in its own folder, so the size of the build
doesn't change.

Two things still need a build of your own with `D3_PS4_PACK` (below): the Fonts part, which
does nothing in a release's Switch build, and the larger texture memory limit, without which the
larger textures can cause short stutters on entering a new area.

## In a build of your own

`mods.py`'s page is [deprecated](SETTINGS.md) but still has this under Display as "PS4 pack": tick
the parts, give the PS4 folder (or put your copy in `game/ps4`) and build. The same as CMake options:
`-DD3_PS4_PACK=Textures,Video,Sound,Fonts` (any of the four) and `-DD3_PS4_DIR=/path/to/PS4`.
The build then runs the tool into its save folder's `loose/` whenever the choice changes,
turns the Loose Files mod on, and removes the pack when `D3_PS4_PACK` is set back to empty.
The tool needs Python's numpy (`python3 -m pip install -r requirements.txt`).

## What is in it

What the PS4 data holds, and what the pack leaves out:

- Textures: the PS4's have the same definitions as the Switch's, with a bare mip chain in
  place of the Switch's NVN package, each level in 8x8-block tiles (Morton order inside).
  The pack keeps the Switch's definition and writes the PS4's levels as an NVN package. The
  Switch's usually have one level fewer and match the PS4's below it (a mean colour
  difference of about 1/255). Each texture's 64-pixel level is compared with the Switch's
  first, and the 144 that differ are left out (baked lighting masks, mostly). Uncompressed
  textures (B,G,R,A on the PS4, in 8x8-pixel tiles) are converted too. Cube maps are left
  out (19 small lighting maps: only the first face of a PS4 cube map is a plain image), and
  one 8-bit texture whose picture differs (178 in all).
- Fonts: each font holds sets of ready-made glyphs, one per display height. The Switch's
  are for 720 and 900 lines, so the render-size mod (`D3_MOD_RENDER_SIZE`) makes the game
  use the 900-line set at any height. The PS4's are for 1080 and 2160 lines. The pack keeps
  the Switch's sets and adds the PS4's (their atlases untiled as the textures are, their
  point sizes merged in size order), and with the Fonts part chosen the build lets the game
  pick the set for its height. The fonts' localized copies share one SNO number, so the
  pack writes one per language as `Font/<locale>/<sno>.fnt`, which the Loose Files mod
  takes before `Font/<sno>.fnt`; other languages keep the Switch's fonts. The PS4's sets
  lack the Polish, Cyrillic and Japanese characters the Switch's base fonts carry, so a
  name in those letters shows them only at 900 lines and below.
- Cutscenes: both use Theora video with Vorbis sound. The PS4 has none for the
  Necromancer or the Diablo 1 event in the base game; update 1.47 adds them, so every
  Switch film has a PS4 copy. 15 are no better (the same size on both). Acts II to IV's
  first interstitials have two more sound tracks on the Switch, which no hero hears; the
  pack keeps them.
- Not in the pack: models (the same polygon counts in a sample of 146), sound effects (the
  PS4's are ATRAC9 at about half the Switch's bit rate), music (the same files), and the
  PS4's Spanish and French text and voices.

Seen in the game (macOS, 2560x1440): the larger textures load and draw (wood, plants and
ground are sharper; the difference is clearest close up with the free camera), the HUD and
the controller-button pictures are unchanged, and the Act I cinematic plays at 1080p from
the pack. With the Fonts part at 2560x1440 the title screen's text is drawn from the PS4's
1080-line set (cleanly; about as sharp as the 900-line set at that size). Not checked: text at
2160 lines, the uncompressed textures in the game, frame rate and memory with the larger textures, the Windows build,
and the sound of the remuxed films (they decode cleanly and one plays in the game).
