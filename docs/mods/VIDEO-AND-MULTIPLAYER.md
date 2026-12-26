# Video and Multiplayer

[Mods](../MODS.md) > Video and Multiplayer

These are on the game's own **Options > Video** and **Options > Multiplayer** pages.
How settings are saved, restarts and `mods.txt`: [How mods work](SETTINGS.md).

## Video

**Video** (the game's own page, after its rows): render size, frame cap, dynamic resolution
(the Switch's own, drawing the world smaller in busy fights to hold the frame cap), vsync, the frame
counter, the frame pacing log, anisotropic filtering, sharper textures and shadows, reflections, the game's FXAA,
ambient occlusion, light shadows, the controller's button prompts, MSAA and temporal upscaling (AMD FSR 3 on
Windows and Linux, Apple MetalFX on a Mac); on the Mac's Metal renderer Sharpen and MetalFX
upscaling; on Windows and Linux (Vulkan) FSR 1 upscaling and RCAS sharpening.

- `-DD3_MOD_RENDER_SIZE=2560x1440`: draw the game at that size instead of the
  Switch's docked 1600x900. The game's memory budget for screen-sized buffers is
  raised to match. Turn it off with `-DD3_MOD_RENDER_SIZE=`. Any shape works: an
  ultrawide size (2560x1080 or 3440x1440 for 21:9, 3840x1080 or 5120x1440 for 32:9) shows
  more to the sides instead of black bars, and a 16:10 size (1920x1200, the Steam Deck's
  shape) or a 4:3 size (1280x960, 1440x1080 or 1920x1440, for 4:3 handhelds such as the
  Retroid Pocket Nova; issue 175) shows the same width as 16:9 with more above and below. The game's own HUD stays
  in its places at the screen's edges. On a screen taller than 16:9 (4:3, 16:10) the hero beside
  Options and the Mods pages moves right while they are open, clear of their values. Choose it in
  the game under Options > Video > Render size.
- `-DD3_MOD_FPS_CAP=120`: draw up to that many frames a second instead of the Switch's 60;
  `0` ("none") goes as fast as the computer can, up to 360 (or the display's rate with vsync).
  The game's own limiter (150, which counted whole milliseconds and so held Windows at about
  133) is not run; the renderer's pacing is exact to the microsecond, so 144, 165 and 240 land
  on their numbers. Game time is measured, not counted in frames, so the game plays at the same
  speed: a scripted fight lasts the same 85 to 88 seconds at 60 and at 130. `D3_FPS_CAP=N`
  when starting the game overrides it.
- `-DD3_MOD_VSYNC=1`: show each frame in step with the display, so the picture doesn't tear.
  The frame cap still applies (60 unless `D3_MOD_FPS_CAP` asks for another); with a cap of
  `0` ("none") the display sets the frame rate (a steady 120 on a ProMotion MacBook Pro). `D3_VSYNC=0` or `1` when starting the game overrides it.
- `-DD3_MOD_FPS=1`: a frame-rate counter in the window's top-left corner: frames per
  second, the time per frame, and how much of it the game's own work (CPU) and drawing
  (GPU) took, averaged over half a second and printed every ten seconds. `D3_FPS=0` or `1`
  when starting the game hides or shows it whatever the build says, and
  `D3_SCREENSHOT_WINDOW=1` makes `D3_SCREENSHOT` save the window, counter included.
  Turn it off with `-DD3_MOD_FPS=`.
- **Frame pacing log** (setting `frame_log`, Options > Video): for bug reports about
  stutter. While on, `d3.log` gets `frames:` lines: one when it turns on (renderer, vsync,
  frame cap, the display's refresh rate, size drawn); every 10 seconds the frames a second,
  median, 99th percentile and slowest frame, the stutters, a frame's split between the game's
  work, the GPU and waiting, and the shaders, pipelines and file reads meanwhile; one line per
  stutter (a frame over twice the recent median and 8 ms over it, at most 10 every 10 seconds)
  with what was made or read during it; and every minute, when turned off and when the game
  closes, a summary with percentiles, the five slowest frames and a count of frames by length.
  It changes at once. `D3_FRAME_LOG=1` or `0` when starting the game overrides it.
  `src/host/frame_log.cpp`.
- `-DD3_MOD_GRAPHICS=Anisotropic,TextureDetail,Sharpen,Shadows`: picture improvements,
  comma-separated. `Anisotropic` turns on 16x anisotropic filtering in the Metal renderer,
  so slanted textures such as the floor stay sharp into the distance. `TextureDetail`
  makes textures use a sharper mip level (a bias of -0.5, added to the translated
  shaders as they load, since Metal samplers have no bias). `Sharpen` runs a light
  sharpening filter over the finished picture, kept within each pixel's neighbours so
  edges get no halo; the game already smooths edges with its own FXAA pass. `Shadows`
  draws the shadow map at 2048 texels a side instead of the Switch's 1024, and raises
  the graphics memory budget to fit (the `shadow_size` setting below can pick another size).
  `Reflections` turns on the game's reflection
  setting, which the Switch build hard-codes to off; it runs, but has not yet been seen
  on water. Ambient occlusion is not offered: the game can be made to draw it, but
  the Switch's material shaders never read it. The game's clutter and physics detail
  are already at their highest. Turn it off with `-DD3_MOD_GRAPHICS=`.
- Upscaling and anti-aliasing on Windows and Linux (the Vulkan renderer,
  `src/gfx/vulkan/vk_post.cpp`), from Options > Video while the game runs:
  - `fsr` (FSR 1 upscaling): AMD FidelityFX Super Resolution 1 (EASU, MIT licence) scales
    the picture up to the window when the window is bigger than the render size, keeping
    edges sharper than the plain stretch. A 1920x1080 render size on a 4K screen is the
    case it's for.
  - `fsr3` (Temporal upscaling, experimental): 1 quality, 2 balanced, 3 performance, 4 native,
    0 off. The 3D picture is drawn 1/1.5, 1/1.7, 1/2 or the full size each way, with the camera
    moved by a fraction of a pixel each frame, and AMD FidelityFX FSR 3.1 (MIT licence,
    `src/gfx/vulkan/vk_fsr3.cpp`, `src/mods/fsr3.cpp`) builds the full-size picture from it
    and the frames before; the HUD is then drawn at full size. The game keeps no motion for
    each object, so the motion vectors come from the camera and the depth, and the hero's from
    where they stand: the ground, walls and hero come out sharp and steady, while monsters and effects that move on their own lean
    on the new frame and can smear a little. The game's FXAA is skipped while it's on.
    `D3_FSR3_DEBUG=motion` or `reactive` shows the motion vectors or the reactive mask instead
    of the picture; `D3_FSR3_THRESHOLD` (0.02) and `D3_FSR3_REACTIVE` (0.8) tune how moving
    things are found. `tools/vk_fsr3_test.cpp` runs it on a made-up moving scene without the
    game; after changing a shader in `src/gfx/vulkan/fsr3/`, run `python tools/fsr3_shaders.py`.
    On a Mac (the Metal renderer) the same setting, shown as Temporal upscaling, uses Apple's
    MetalFX temporal scaler instead of FSR 3, with the same jitter, motion vectors (ported to a
    Metal compute pass in `src/gfx/metal/nvn_metal.mm`) and texture mip bias. `D3_METALFX_JITTER`
    and `D3_METALFX_MOTION` (`x,y`, default `1,1`) scale the jitter and motion vectors it is
    given, for checking their signs.
  - `sharpen` (Sharpening, 0 to 1): AMD's RCAS sharpening over the whole picture as it's
    shown, after FSR 1 or on its own.
  - `msaa` (1, 2 or 4): multisample anti-aliasing for the 3D scene. The renderer draws the
    scene's passes into multisampled images and resolves them into the game's own as each
    pass ends, so the game's later effects see the smoothed picture; see the notes in
    `src/gfx/vulkan/nvn_vulkan.cpp`. 4x costs the most GPU time and memory. The Metal renderer
    on a Mac does the same (its pipelines for multisampled passes are made ahead once it's on).
  - `shadow_size` (1024, 2048 or 4096; at the next start): the shadow map's size, texels a
    side, on every renderer (Options > Video > Shadow detail). Unset, the Graphics mod's
    `Shadows` item picks 2048, or 1024 without it. 4096 gives the sharpest shadow edges and
    takes about 300 MB more graphics memory than 1024.
  - `texture_cache` (-1, 0, or 1 to 64; at the next start): how much the textures' cache may
    hold (Options > Video > Texture cache). With the PS4's textures the Switch's 1.2 GB fills
    up, and each new texture then throws out an older one, which shows as hitches after a
    change of act. Unset or -1 (Auto) caches 3 GB on a computer with less than 24 GB of
    memory and a fifth of its memory from there, up to 6 GB (at 32 GB), never more than a
    fifth; `0` (Fixed) caches 3 GB whatever the memory; 1 to 64 caches that many GB. The cache takes memory
    only as it fills. d3.log names the amount ("textures: cache up to ..."). A game with
    only the Switch's textures (no [PS4 pack](PS4-PACK.md)), and phones and tablets, always keep the
    Switch's amount.
  - `fxaa` (on by default, every renderer): the game's own FXAA pass. Turning it off gives
    a sharper picture, which suits MSAA or a big render size.
  - `ssgi` (Bounce light, 0 to 2, off unless set; 0.5 subtle, 1 normal, 2 strong): light bounces
    off lit floors and walls onto what is round them and picks up their colour (screen-space
    global illumination). Once the solid world is drawn, before the light shadows, the renderer
    gathers at half size, for each pixel, the colour of 16 points of the picture round it (within
    about 12 world units) that face its surface (`post/gi.frag`), smooths that over pixels at about
    the same distance (`post/giblur.frag`), and brightens each surface by it in its own colour
    (`post/giapply.frag`), into the multisampled picture too. Worked out from the picture, so only
    what is on screen gives off bounce light, and only what is drawn before the see-through layers.
  - `light_shadows` (Light shadows, 0 to 3, off unless set; 1 subtle, 2 medium, 3 strong, the
    one to try first; above 1 more of each light is taken off, it fades more slowly with distance and
    shadows reach half as far again, and the hero's own wide light joins in with a reach of 40 and a
    fixed strength, so monsters round the hero throw shadows away from it; the hero's own body
    only shadows the ground right round the hero's feet, and no spot loses more than about two thirds of its light): the game's point lights, such as
    torches, candles, lanterns and the hero's own light, cast short shadows; only the sun casts
    any in the original. (Spells give off no point lights in the console data, so they cast
    none yet.) For each of the four brightest lights on screen the renderer steps through
    the depth buffer from each pixel towards the light, and where something stands in the way
    takes off about the share of light it gave that pixel (`src/mods/light_shadows.cpp`,
    `src/gfx/vulkan/post/shadows.frag`); a second pass smooths that over 5x5 pixels at about the
    same distance and multiplies it into the scene (`shadowblend.frag`), into the multisampled
    picture too when MSAA is on. It runs once the solid world is drawn and before
    anything see-through, so spell effects, ground warnings, auras and the HUD are never
    darkened. Being worked out from the picture, a shadow is short (12 world units at most)
    and only something on screen casts one. The lights within 60 of the hero are used, the
    nearest first. `D3_LIGHT_SHADOWS_LOG=1` writes the lights chosen
    to d3.log every 2 seconds; `D3_LIGHT_SHADOWS_TUNE="12 2.5"` changes the reach and how
    thick things are taken to be.
  - `spell_glow` (Spell glow, 0 to 2, off unless set; normal (1) is the one to try first): spell effects,
    fire and other glowing effects light up the ground, walls and monsters round them. Spells
    have no lights of their own in the game's data, so the light is taken from the picture: the
    renderer keeps what the see-through layers added strongly to the scene (the picture after
    them less a copy made before them; faint, wide lifts such as fog are left out), a quarter size,
    as it is and blurred wide (`post/emit.frag`, `post/blur.frag`), and next frame adds both to the
    solid world in their colour, kept to surfaces at about the distance the light came from
    (`post/glow.frag`), before those layers are drawn again. The effects
    themselves, ground warnings and the HUD are unchanged. A frame late, which a blur that wide
    hides.
  - `hdr` (HDR colour, at the next start, off unless set): the world is drawn into 16-bit float
    colour buffers instead of 8 bits a channel (`patches/X/Client/RWindow.cpp.patch`; the game's
    screen-sized buffer budget grows to fit, `src/mods/settings_game.cpp`). Dark rooms, fog and
    glows no longer band, and light that adds up past white (stacked fire, spells, the light fog
    and spell glow) is kept. Once the scene and its outlines are drawn, before FXAA, the copy to
    the screen and the HUD, a tone map (`post/tone.frag`, `CGame.cpp.patch` D3ModToneMap) leaves
    everything up to 0.8 as it was and eases brighter pixels' brightest channel towards white,
    keeping their hue, so bright effects keep their colour and detail instead of clipping.
  - `light_fog` (Light fog, 0 to 2, off unless set; 0.5 subtle, 1 normal, 2 thick): the air round
    torches, lanterns, candles and other lights near the hero glows softly in their colour, like a
    dusty or smoky room. Uses the same lights as the light shadows (the four brightest within 90
    of the hero, not the hero's own). For each pixel the renderer works out how much of the ray from
    the eye to the surface passes through each light's sphere, glowing most at the centre (falling off fast, so the halo hugs the light) and
    nothing at the edge, in closed form (`post/fog.frag`), thinner for huge lights such as portals, and
    never more than about 0.2 added; 8 steps across the picture towards the
    light find what stands in its way (a pillar, a wall's edge, a monster), which cuts the glow into
    shafts. The light is added once the see-through layers are drawn: it only adds, so nothing is
    hidden.
  `tools/vk_post_test.cpp` tries the FSR, RCAS and filter passes without the game, on Linux
  or WSL with any Vulkan 1.3 driver (Mesa's software one included). After changing a shader in
  `src/gfx/vulkan/post/`, run `python tools/post_shaders.py` to remake `post_spirv.inc`.
- `-DD3_MOD_CONTROLLER_ICONS=<Auto|Xbox|PlayStation|Switch>` (Auto by default): which
  controller the button prompts show and which button confirms. Xbox shows A, B, X, Y,
  LB, RB, LT, RT, View and Menu; PlayStation shows cross, circle, square, triangle, L1,
  R1, L2, R2, the touch pad and Options. On both the bottom button confirms and the right
  one goes back; the Switch layout confirms with the right button. Auto picks by the
  first controller attached when the game starts, and the Switch's with none.
  `D3_CONTROLLER_SCHEME=xbox|playstation|switch|auto`, or `controller.txt` in the save
  folder holding one of those words, overrides the build's choice. The Switch's data has
  only Switch button pictures, so `src/mods/controller_icons.cpp` draws the others and
  paints them over the Switch's as the game loads them; the world prompts over people and
  things change too. The Options screen's drawing of the whole controller stays the
  Switch's. Empty (`-DD3_MOD_CONTROLLER_ICONS=`) keeps the Switch's buttons and layout.
  From PS4 data alone ([docs/PS4-ONLY.md](../PS4-ONLY.md)) nothing is drawn: the prompts
  use Blizzard's own pictures from the PS4's archives, the PS4's for PlayStation and the
  Xbox One's (unused on the PS4, named in the pack's `index.txt`) for Xbox.
- Text size (setting `text_size`, on Options > Video and Mods > Accessibility, at the next
  start): `2` (larger) or `4` (largest) is added to the size of every text in the menus and
  HUD. The game's fonts come in fixed sizes, so text takes the next size up that the font has;
  text that must fit its box (the game's shrink-to-fit) still steps back down to fit, and so
  does any other one-line label that would run past its box (never below its usual size).

Items of the quality-of-life setting `qol` (build option `D3_MOD_QOL`, described on
[Gameplay](GAMEPLAY.md#quality-of-life)) that sit on this page:

- `CoopEffects`: two to four players on one screen keep every spell effect. When a
  second local player joins, the game turns on its low-effects mode, which drops the
  effects marked to go on consoles; with this it never does (PvP still uses it).

## Multiplayer

**Multiplayer** (the game's own page, after its rows): LAN play.

- `D3_MOD_LAN` (on by default): LAN play. The game's Local Communication, made for
  Switch consoles near each other, works between copies of the game on one network or a
  VPN: every player picks Network Settings > Local Communication, and the others find the
  host under View Players Nearby (R in the pause menu) and join their party, up to four
  players. Switch builds and PS4-only builds cannot play together; each lists only games
  of its own kind. Allow the game through the firewall on private networks; when broadcasts
  do not reach the host, `D3_LDN_PEERS=<address>` names it. For trusted networks only: the
  game's traffic is encrypted, finding and joining games is not. How to play, the settings,
  how it works and how its messages are checked are in [docs/LAN-COOP.md](../LAN-COOP.md).
  `src/nn/ldn/ldn.cpp`, tested by `tools/test_ldn.cpp`; the LAN play row on Options > Multiplayer
  turns it off at the next start, as does `-DD3_MOD_LAN=` (or `0`) when configuring, and
  Local Communication then reports that it is unavailable.
