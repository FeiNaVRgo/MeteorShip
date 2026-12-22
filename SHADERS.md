# Shaders, lights and effects

Almost everything about how the game looks is data. Drop a shader into
`assets/shaders`, name it in JSON or Lua, and press F5 in game. F5 recompiles the
shaders and re-reads `assets/effects/actions.json` and `assets/effects/look.json`.

What you can change, and where:

| what                                                           | where                                    |
|----------------------------------------------------------------|------------------------------------------|
| colours, sun, haze, background, grading, always-on post effects | `assets/effects/look.json`             |
| the sky: galaxy band, nebulae, stars                           | look.json's `"sky"`, `assets/shaders/sky/starry_sky.frag` |
| what happens on hits, deaths, shots, pickups, ...              | `assets/effects/actions.json`            |
| one enemy's, ship's or spell's own effects, light, glow        | its JSON (`"effects"`, `"light"`, `"glow"`) |
| a sprite sheet's normal map                                    | its `spritesheets_config.json`           |
| new looks                                                      | `.frag` files under `assets/shaders`     |
| anything live, or driven by game state                         | Lua (`effects`, `game.render`)           |
| the player's own preferences                                   | Settings → GRAPHICS (saved to `settings.json`) |

## How a frame is drawn

`src/engine/Graphics/RenderPipeline.h` has the details. In short:

1. Space (the sky, and black holes' lenses bending it) is drawn into the **scene**
   buffer, at full resolution. Everything else (ships, bullets, rocks, effects, health
   bars) is drawn into the **objects** buffer, on the pixel grid (below). Anything that
   glows (`glow` on a sprite: bullets, explosions, loot, hit flashes) is drawn again
   into an **emissive** buffer. Sprites that don't glow also write their **normals**
   (which way each pixel's surface faces), turned with the entity. All of this is
   batched: neighbours that share a texture go out in one draw call. An entity with its
   own shader (a material, or a shader effect such as the hit flash) keeps its place in
   the batch but is a draw call of its own, with its uniforms set just before it. F1
   shows the count under "Draw calls".
2. Every `Light` in view is drawn into a **light** buffer as a soft circle. With normal
   maps, a surface facing the light gets more of it.
3. `composite.frag` combines them. Objects are multiplied by the light (plus the ambient
   level), plus the **sun** (a soft key light from one direction) on their normals. Empty
   space keeps its colour and gets a haze in the light's colour instead. The emissive
   copy and its **bloom** go on top (no bloom is made on a frame where nothing glows),
   then a vignette and the look's **colour grading**.
4. Running **screen effects** (shockwave, chromatic, ...) are applied one after another,
   then the look's permanent ones (`post`). The last one draws straight onto the screen.
5. The UI is drawn last, untouched.

The passes' own shaders belong to the engine: they live in `src/engine/Graphics/shaders`
and are built into it (`#embed`, `src/engine/Assets/EngineFiles.cpp`), so a game doesn't
need copies. They are loaded as `engine/bloom_down`, `engine/bloom_up`, `engine/composite`,
`engine/light` and `engine/normal_encode`, so a game shader can't clash with them by name.
To replace one on purpose, put a file of that name in `assets/shaders/engine/`
(`assets/shaders/engine/composite.frag` replaces `engine/composite`; logged at start). In
a development build (`METEORSHIP_DATA_FROM_SOURCE`, the default) the engine reads them from
the source folder, so F5 picks up edits there too.

Every pass over the whole screen costs. On an integrated GPU (an Intel UHD 630 at
1920x1008) one that reads a buffer drawn earlier in the frame took 2-5 ms, against well
under a millisecond on a dedicated one, so the game merges passes where the picture
allows: that is why the grading is part of the composite rather than a screen shader.
Think twice before adding a permanent `post` effect; a timed one only costs while it runs.

F2 cycles the screen through the final image, the scene, the glow, the bloom, the
light buffer and the normals. F3 saves all of them as PNGs to the save folder's
`screenshots/`.

## The pixel grid

Pixels never turn. The objects, emissive, normal and light buffers are drawn at a
`pixel_size`-th of the window's resolution (look.json, default 1: the screen's own
pixels), and the composite reads them one grid pixel at a time, at its centre, never
blending two. A turned sprite is redrawn onto the grid each frame instead of showing
tilted squares.

- **Draw sprites at the size they should appear, and keep their scale at
  `pixel_size`.** With `pixel_size` 1, a sprite at scale 1 keeps every pixel and turns
  cleanly. A sprite scaled up (loot at 2, the dreadnought at 3, explosions up to 7)
  shows bigger pixels, and those still turn; anything at an uneven scale (the dart at
  0.75) has pixels dropped or doubled. For a bigger enemy or boss, draw a bigger sprite.
- **A coarser grid.** `pixel_size` 2 puts every art pixel on a 2x2 block, but then
  sprites need scale 2: the player's ship (scale 1) loses every other row and column.
- **RotSprite.** Every sprite texture and normal map gets a copy 8 times bigger, made
  with Scale2x three times when it loads (`AssetManager::fineTexture`), and turned
  sprites are read from that copy. Diagonal edges come out smooth and one-pixel
  outlines stay whole instead of breaking up as the sprite turns.
- **The grid stays put in the world.** It is drawn through the camera snapped to a
  whole grid pixel, and the composite slides it by what the snapping took off, so the
  camera still glides while things on the grid move in whole grid pixels.
- **Space is not on the grid.** The sky and the lenses stay full resolution, and so do
  bloom and the lights on empty space, which are soft anyway.
- `game.render.pixel_size = 2` in the console tries the coarser grid live.

## Which GPU draws

A laptop with two GPUs starts every program on the integrated one. So before its window
opens, the game asks the kernel which GPUs there are (`/sys/class/drm`), puts them in order,
fastest first (a card of its own, NVIDIA or AMD, before one built into the processor; the one
the system started on first among equals), and sends OpenGL to the fastest:

| the GPU | how |
|---|---|
| the one the system started on | nothing to change |
| another, with NVIDIA's driver | `__NV_PRIME_RENDER_OFFLOAD=1`, `__GLX_VENDOR_LIBRARY_NAME=nvidia` |
| another, with Mesa's (AMD, Intel, nouveau) | `DRI_PRIME=pci-<its PCI address>`, `__GLX_VENDOR_LIBRARY_NAME=mesa` |

If the player set any of those variables themselves, they are left as they are. `game.log`
says what was chosen (`GPU: drawing on ...`) and the GPU OpenGL draws on (`OpenGL draws on ...`).

Settings → DRAWING lists the GPUs by name, fastest first, with the fastest picked. Names come
from NVIDIA's driver for its cards and from the PCI id list (`/usr/share/hwdata/pci.ids`, as
`lspci` uses) for the rest. Picking another one saves its PCI address as `graphics.gpu` in
`settings.json` (`"fastest"`, the default, follows whatever is fastest on the machine); it
applies on the next start. On Windows the game asks the NVIDIA and AMD drivers for the faster
GPU instead (it exports `NvOptimusEnablement` and `AmdPowerXpressRequestHighPerformance`), and
the drivers' own settings decide there.

## The look (`assets/effects/look.json`)

The game's art direction. Every key is optional.

```json
{
  "background_color": [0, 0, 0],
  "ambient_color": [255, 255, 255],
  "scatter": 0.15,
  "background_light": 0.0,
  "glow_strength": 0.5,
  "light_height": 0.45,
  "pixel_size": 1,
  "sun": { "color": [255, 240, 220], "intensity": 0.35, "angle": 225, "height": 0.8 },
  "grade": { "contrast": 1.05, "saturation": 1.1, "brightness": 0, "tint": [1.0, 0.98, 1.02] },
  "post": []
}
```

- `background_color`: empty space, under the sky.
- `sky`: the shader that draws space behind the world, `{ "shader": "starry_sky", "uniforms": { ... } }`;
  see "The sky" below. Without it the game draws a few layers of plain points.
- `ambient_color`: tints everything where no light reaches.
- `scatter`: how much of each light's colour shows as haze on empty space.
- `background_light`: 0-1, how much lights also brighten empty space itself.
- `glow_strength`: how much the sharp glow copy adds on top of bloom.
- `light_height`: how high above the plane point lights sit, in radii. Lower values
  make normal-mapped edges more dramatic.
- `pixel_size`: 1-8, how many screen pixels wide one pixel of the pixel grid is (see
  "The pixel grid" above). A sprite at this scale shows each of its pixels as one grid
  pixel.
- `sun`: a soft key light that gives sprites shape even with no lights near.
  - `angle` is where it comes from, in degrees: 0 right, 90 below, 225 top-left.
  - `height`: 0 grazes the surface, higher shines from overhead.
  - It only shows with normal maps on.
- `grade`: colour grading of the finished picture, done in the composite (before any
  screen effect): `contrast` (1 unchanged), `saturation` (1 unchanged, 0 grey),
  `brightness` (added) and `tint` (`[r, g, b]`, multiplied, 1 unchanged). Lua can change
  it live: `game.render.contrast`, `.saturation`, `.brightness`, `.tint`.
- `post`: screen shaders that always run, after the timed ones. They aren't affected by
  the SCREEN FX setting. Each one is a whole extra pass over the screen.
- `scrap`: `{ "color": [255, 205, 70], "glow": 1.5 }`, the scrap diamonds.
- `loot`: `{ "glow": 1.5 }`, the spells enemies drop.

The player's choices come on top: bloom, glow, vignette, screen effects, lights,
ambient, normal maps and surface strength. They are set on Settings → GRAPHICS and
saved to `settings.json`'s `graphics` section.

## Normal maps

Lights shade a sprite by which way its surface faces. Each sprite sheet gets a normal
map:

1. the file named by a sprite's `"normal_map"` key (without `.png`), next to its JSON;
2. else `<sheet>_n.png` next to the sheet, e.g. `JetFighter-Var3-Spritesheet_n.png`;
3. else one made from the sprite's shape: rounded, bevelled edges, with bright details
   standing out a little.

`"normal_map": false` turns it off for that sheet. `"normal_depth": 1.5` makes the bumps
steeper (default 1). An authored normal map must match the sheet's size and layout and
use the usual convention (green = up, as most tools export). Sprites that glow (bullets,
explosions) are light sources and are never shaded.

## Writing a shader

A shader is a fragment shader (`name.frag`) anywhere under `assets/shaders`. It is known
by its file name, so names must be unique. A `name.vert` next to it is linked into the
same program. Start the file with `#version 120`: that lets uniforms have defaults
(`uniform float amount = 0.8;`), which is what you get when JSON or Lua doesn't set them.

Every shader gets:

| uniform    | type      | what                                                     |
|------------|-----------|----------------------------------------------------------|
| `source`   | sampler2D | the image being drawn (the sprite, or the whole screen)   |
| `time`     | float     | seconds since the game started                           |
| `progress` | float     | 0 → 1 over the effect's duration (0 for permanent ones)   |

Screen shaders also get:

| uniform      | type | what                                                            |
|--------------|------|-----------------------------------------------------------------|
| `resolution` | vec2 | the screen size in pixels                                       |
| `center`     | vec2 | where it happened, in `gl_TexCoord` space (the screen's middle if nowhere) |

Entity shaders (`shader` and `material` effects) also get their entity's state:

| uniform        | type  | what                                                       |
|----------------|-------|------------------------------------------------------------|
| `health`       | float | 0-1, current / max health (1 for things without health)    |
| `life`         | float | 0-1, a projectile's lifetime left (1 for anything else)     |
| `speed`        | float | px/s                                                       |
| `velocity`     | vec2  | px/s                                                       |
| `invulnerable` | float | 1 while it can't be hurt (the ship after a hit), else 0    |

They are set every frame, but a value the effect gives itself in JSON or Lua wins. `damage_wear` uses `health` to crack up a damaged sprite; `life` makes bullets
fade out as they age, `speed` stretches or brightens fast things.

Declare only what you need: the game asks the driver which uniforms a shader uses (and
their types and defaults) and sets only those, and only when a value changes. A uniform
you give in JSON or Lua that the shader doesn't use (a typo, or one the compiler dropped
because nothing reads it) is ignored with a warning in the log, once; so is a value of
the wrong type (a number for a `vec3`).

Every effect using a shader shares one program, but each sees only its own values: a
uniform an effect doesn't give has the shader's default (`uniform float amount = 0.85;`),
whatever another entity's effect gave it before. (`src/engine/Graphics/ShaderUniforms.h`.)

Read the pixel with `texture2D(source, gl_TexCoord[0].xy)`. For entity shaders, multiply
it by `gl_Color` so tints (the red hit tint, the player's blink) still work. Shapes
without a texture (scrap diamonds) have no `source` to sample.

### Shaders that come with the game

| name           | kind   | uniforms (defaults)                                              |
|----------------|--------|------------------------------------------------------------------|
| `hit_flash`    | entity | `color` (1,1,1), `amount` 0.85                                    |
| `dissolve`     | entity | `edgeColor` (1,0.55,0.15), `edgeWidth` 0.08, `scale` 40           |
| `pulse`        | entity (material) | `color` (0.4,0.8,1), `speed` 3, `amount` 0.35          |
| `damage_wear`  | entity (material) | `crackColor` (1,0.45,0.1), `crackSize` 30; reads `health` |
| `shockwave`    | screen | `strength` 0.03, `size` 0.3, `thickness` 0.06                     |
| `chromatic`    | screen | `strength` 0.006                                                 |
| `damage_pulse` | screen | `color` (0.85,0.08,0.08), `strength` 0.45                         |
| `grade`        | screen | `contrast` 1, `saturation` 1, `brightness` 0, `tint` (1,1,1); the look's own grading is look.json's `"grade"` |
| `black_hole`   | entity (material) | a black hole's picture, see below                         |
| `gravitational_lens` | lens | bends the stars behind a black hole, see below                  |
| `starry_sky`   | sky    | space behind the world, see below                                |

### The sky

`starry_sky` (look.json's `"sky"`, drawn by `src/game/Drawing/Starfield.h`) is deep, cold space:
a far galaxy band crossing the sky with dark dust lanes, rare wisps of nebula, now and then
another galaxy, and five layers of crisp pixel stars. Each layer sits at its own depth and
scrolls slower than the camera (the nearest at 0.6 of its speed, the band at 0.03), so flying
shows depth. Every run has its own seed, so its own part of the sky and its own angle for the band.

It comes in two parts, so it costs little even on integrated GPUs:

- The smooth light (band, dust, nebulae, galaxies) is drawn by the shader's stage 0 into a
  texture a quarter of the screen's size, one quarter of it each frame (it moves slowly), and
  added onto the scene stretched.
- The stars are points and small squares the game makes from a hash of each cell of a layer's
  grid (`Starfield::StarLayers`: depth, cell size, how many, how bright, the cross and the glow),
  kept on the GPU in tiles. The shader's stage 1 shades them: whether each one shows (the band
  packs them in, its dust hides them), its colour, its cross and how it breathes.

Every layer moves in whole pixels, so the stars stay crisp. The sky leaves the scene's alpha at
0, so the composite still lights it as empty space, and gravity lenses bend all of it. At
1920x1080 it took about 0.3 ms a frame on an RTX 3060 and 2-3 ms on an Intel UHD 630.

Its uniforms, all optional in look.json (colours are `[r, g, b]` 0-1):

| uniform | default | what |
|---|---|---|
| `brightness` | 1 | all of it |
| `bandAngle` | -1 | degrees the galaxy band crosses at; below 0, a new angle every run |
| `bandWidth`, `bandBrightness` | 1, 1 | the band's width and brightness |
| `bandCoreColor`, `bandEdgeColor` | (0.95,0.88,0.78), (0.55,0.68,1) | its pale middle and cold edges |
| `dust` | 1 | how dark its dust lanes are (0: none) |
| `nebula`, `nebulaBrightness` | 0.35, 1 | how much of the sky has nebulae (0..1), and how bright |
| `nebulaColorA`, `B`, `C` | teal, violet, dusty rose | their colours; the third is rare |
| `spaceColor` | (0.012,0.016,0.03) | the emptiest space |
| `galaxies` | 0.2 | the chance of a far galaxy in each patch of sky |
| `starDensity`, `starBrightness` | 1, 1 | how many stars, how bright |
| `twinkle` | 0.3 | how much the bright ones breathe (0: still) |

`#define DEBUG_MODE` at the top of the file shows its parts (press F5 after changing it):
1 the band's light, 2 its dust, 3 the nebulae, 4 the star layers in one colour each (grey, blue,
green, yellow, red from far to near), 5 a heat map of the smooth light's brightness.

The functions near the top of the file come from the shader-art-coding skill's GLSL library
(MIT). It is `#version 130` (the others are 120) for that library's integer hashes, which give
the same sky on every GPU.

### Black holes

A black hole (CUSTOM_ENTITIES.md, Bodies; `scripts/lua/bodies/black_holes.lua`) is drawn in two
parts. Its picture is a square under everything else (`drawable.layer = -1`), drawn through the
`black_hole` material. The square's texture coordinates count the hole's radius from its centre
(-`size`..`size`, y down), so 1.0 is always the edge of the black disk. Its kind sets `size` and a
`seed` per hole (from the body's seed), and the rest from its settings' `look`.
`black_hole.frag` follows each pixel's ray of light back past the hole (a null geodesic around a
non-rotating black hole): the rays that fall in are black, the ones that cross the accretion
disk take its light, and the rest are left clear. So a tilted disk's far side arches over and
under the black disk, as it would for a real one, and thin rings of light hug its edge.

| uniform | default | what |
|---|---|---|
| `tilt` | 0.3 | radians between the view and the disk's axis: 0 straight down on it, 1.45 nearly edge on |
| `inner`, `outer` | 1.2, 4.0 | where the disk begins and has faded out, in radii |
| `hotColor`, `coolColor` | (1,0.93,0.8), (1,0.42,0.12) | its inner edge (and whatever comes towards you), its outer parts |
| `ringColor`, `ring` | (1,0.85,0.65), 0.6 | the thin ring at the black disk's edge, and how bright it is |
| `brightness` | 1.4 | the disk's |
| `spin` | 0.8 | how fast the inner edge turns, radians a second; negative turns the other way |
| `arms`, `twist`, `armStrength` | 2, 3, 0.35 | spiral arms in the gas (0: none), how tightly they wind, how much they stand out |
| `turbulence` | 0.7 | 0 smooth gas, 1 clumpy and streaked |
| `beaming` | 3 | how much brighter the side turning towards you is |
| `halo` | 0.3 | a soft haze around the whole hole |

Its lens (a `gravity_lens` component) runs first, before anything else is drawn: the scene (only
the stars then) around the hole is copied, and a square `reach` radii around the hole is drawn
back over it through the lens shader (the component's `shader`),
which reads the copy (`scene`) bent towards the hole. Only the square and a quarter of its size
around it are copied, so a lens shader must not read further out than that. So the stars behind it are bent and the
ships flying past aren't. The game sets `scene`, `center` and `extent` (where the hole and the
square are on screen, 0..1, y from the bottom), and `einstein` and `horizon` (the lens radius
and the black disk, as shares of the square's half size). Texture coordinates run -1..1 across
the square.

## Actions

An action is an effect list played the moment something happens. Each one belongs to an
event (C++ marks it `MS_EVENT_WITH(.effects = "<action>")`), so Lua hears the same thing as
`game.event_handler:on_<event>(fn)` after the step, with the event's fields. The subject
is the entity the action happens to:

| action       | event (Lua `on_...`)     | subject / when                                         |
|--------------|--------------------------|--------------------------------------------------------|
| `spawn`      | `enemy_spawned`, `player_spawned`, `body_spawned` | it was just made (good for a `material`) |
| `hit`        | `entity_damaged`         | took damage: a shot, ramming, or Lua's `ecs:damage`    |
| `burn`       | `entity_damaged`         | took a hit of the fire it is on, in place of `hit` (`ecs:burn`) |
| `crit`       | `critical_hit`           | took a critical hit (after `hit`)                      |
| `low_health` | `low_health`             | a hit took it to 30% of its health or less (once per crossing) |
| `death`      | `entity_died`            | died (still there while its effects run)               |
| `invulnerable_end` | `invulnerability_ended` | it can be hurt again (the ship after its post-hit blink) |
| `impact`     | `projectile_impact`      | the projectile that landed                             |
| `explode`    | `projectile_exploded`    | a projectile with a `radius` that went off             |
| `launch`     | `projectile_launched`    | a projectile that was just fired                       |
| `expire`     | `projectile_expired`     | a projectile whose life or trigger timer ran out       |
| `release`    | `payload_released`       | a trigger projectile releasing its payload             |
| `fire`       | `turret_fired`           | whoever's turret fired (at the muzzle); the turret's own `fire` effects come first |
| `recharge`   | `deck_recharged`         | a turret's deck recharged (the ship's turret, or the enemy); the turret's own first |
| `ability`    | `ability_used`           | the ship used a pilot's ability                        |
| `pickup`     | `item_picked_up`         | the ship picked up a spell or turret                   |
| `pickup_scrap` | `scrap_picked_up`      | the ship picked up scrap                               |
| `pickup_expiring` | `pickup_expiring`   | a pickup with 3 s left (`blink_time`); it blinks by default |
| `throw_item` | `item_thrown`            | the item thrown out of the inventory (just spawned)    |
| `return`     | `enemy_returned`         | an enemy left far behind was brought back to the view's edge |
| `despawn`    | `enemy_despawned`        | an enemy with `"when_far": "remove"` is being removed  |
| `swallow`    | `swallowed`              | it crossed a black hole's horizon, just before it dies or is removed; the hole's own `swallow` effects come first |
| `wave_start` | `wave_started`           | a new wave began (no subject)                          |
| `shop_open`  | `shop_opened`            | a cleared wave opened the shop (no subject)            |
| `shop_buy`   | `item_bought`            | something was bought in the shop (no subject)          |
| `shop_repair`| `hull_repaired`          | the hull was repaired in the shop (the ship)           |
| `unlock`     | `unlocked`               | the save file unlocked a pilot, turret or spell (no subject) |

Every sound the game makes, except a turret's `fire_sound`, is a `sound` effect on one of
these actions in `actions.json`, so a mod can change, add or silence it there.

Lua plays any list with `effects.trigger(action, entity, x, y)`, so mods can make their own
(`dash`, `report_tick`...); listeners hear that as `on_script_action`, with `action`, `entity`
and `position`. The `events` table lists every event with its fields.

### Where the effects come from

1. If the event carries a table of its own (a turret's `fire` and `recharge`, a black
   hole's `swallow`), that list is used first.
2. Then, if the subject's definition (enemy, ship or spell JSON) has `"effects"` with that
   action, its list. `[]` means nothing happens for that entity.
3. Otherwise `assets/effects/actions.json`. For the player's ship, `player_<action>` is
   looked up first (`player_hit`, `player_death`, ...).

### Effect kinds

Each effect is an object with exactly one of these keys:

```json
{ "shader": "hit_flash", "duration": 0.12, "uniforms": { "color": [1, 0.3, 0.3] } }
{ "material": "pulse", "uniforms": { "speed": 6 } }
{ "screen": "shockwave", "duration": 0.6, "stack": true, "uniforms": { "size": 0.4 } }
{ "light": { "color": [255, 170, 90], "radius": 260, "intensity": 2.5 }, "duration": 0.45 }
{ "sprite": "Explosion", "scale": 1.5, "glow": 1 }
{ "sound": "explosion", "volume": 0.6 }
{ "lua": "my_global_function" }
{ "tint": [255, 90, 90], "duration": 0.12, "glow": 1 }
{ "blink": 0.35, "rate": 10 }
```

- `shader` runs on the subject for `duration` seconds. The newest timed shader wins
  while it runs.
- `material` stays on the subject until `effects.clear`. Put it on `spawn` to give an
  enemy a permanent look. Timed shaders draw over it.
- `screen` runs on the whole picture, centred on the subject.
  - A second copy of the same screen shader restarts the running one; `"stack": true`
    runs both (8 at most).
  - `"follow": true` keeps it centred on the subject as it moves (a distortion around
    a boss) until the subject is gone.
  - Skipped when the player turns SCREEN FX off.
- `light` is a flash at the subject's position that fades out over `duration`. Its
  `"fade"` is `quadratic` (bright, then a quick fade; the default), `linear` or `none`
  (full brightness until it ends).
- `sprite` plays a one-shot animation at the subject's position, `scale` times its size,
  blooming at `glow` (0-4, default 1). On `explode` the scale also grows with the blast
  (radius / 16, at least 1).
- `tint` draws the subject in that colour (`[r, g, b]` or `"#rrggbb"`) for `duration`
  seconds, glowing at least `glow` meanwhile. It is the red hit flash in `hit` and
  `player_hit`; a newer tint replaces a running one.
- `blink` makes the subject switch `rate` times a second (default 10) between its normal
  opacity and this much of it (0-1). Without a `duration` it blinks for as long as the
  subject can't be hurt, which is how the ship shows its `invulnerability_time` in
  `player_hit`, or for a pickup until it vanishes (`pickup_expiring`).
- `lua` calls a Lua function `(entity, x, y, action, event)` at once, where `event` is the
  event's fields as a table (what its `on_<event>` listeners get later). It is looked up in
  the effect's
  `"script"`, else in the `"script"` of the enemy, ship or spell the effects belong to, else
  in the shared globals (where `actions.json` entries without a script look, for example a
  function `main.lua` defines). A named script must define the function, or the file is
  rejected when it loads. A function that fails is switched off until F5.

  ```json
  "death": [ { "lua": "split_on_death", "script": "scripts/lua/enemies/splitter.lua" } ]
  ```

Uniform values can be a number, `[x, y]`, `[x, y, z]`, `[x, y, z, w]`, or a texture name
(any `.png` under `assets/UI`, or a sprite sheet's name).

Example: an enemy with a slow blue pulse that dissolves and makes a big blue shockwave
when it dies:

```json
"glow": 0,
"light": { "color": "#6ab4ff", "radius": 120, "intensity": 0.6 },
"effects": {
  "spawn": [ { "material": "pulse", "uniforms": { "color": [0.4, 0.7, 1.0], "speed": 2 } } ],
  "death": [
    { "shader": "dissolve", "duration": 0.5 },
    { "screen": "shockwave", "duration": 0.7, "uniforms": { "size": 0.5 } },
    { "light": { "color": "#6ab4ff", "radius": 300, "intensity": 3 }, "duration": 0.5 }
  ]
}
```

(An enemy is removed right after it dies, so a long `dissolve` on `death` is cut short.
It looks best on things that stay, or as a `hit` effect.)

## Lights

A `Light` brightens and tints everything around it, and shades normal-mapped sprites by
direction. Ships, enemies and spells can carry one:

```json
"light": { "color": [140, 190, 255], "radius": 150, "intensity": 0.7, "offset": [0, 14], "flicker": 0.15 }
```

- `color`: `[r, g, b]` (0-255) or `"#rrggbb"`.
- `intensity`: 1 doubles the brightness at the centre. Up to about 3.
- `radius`: in pixels.
- `offset`: from the entity's centre, turning with it.
- `flicker`: 0-1.

Spells get a soft light in their projectile's colour unless they set `"light"` (or
`"light": false`). Enemies and the ship can also set `"glow"` (0-4) to bloom like
bullets do.

## Lua

```lua
-- effects on demand
effects.trigger("death", entity)                        -- or any custom action name
effects.shader(entity, "hit_flash", { duration = 0.2, uniforms = { color = Color(255, 80, 80) } })
effects.material(entity, "pulse", { uniforms = { speed = 6 } })
effects.material_uniform(entity, "amount", 0.8)          -- change a material's uniform live
effects.clear(entity)
local id = effects.screen("shockwave", { x = 100, y = 200, duration = 1, uniforms = { size = 0.5 } })
effects.stop_screen(id)
effects.flash(x, y, { color = Color(120, 255, 170), radius = 200, intensity = 2, duration = 0.4, fade = "linear" })
effects.screen("shockwave", { follow = boss, duration = 2 })  -- centred on `boss` as it moves
effects.sprite("Explosion", x, y, { scale = 2, glow = 1 })   -- a one-shot animation
effects.bolt(x, y, to_x, to_y, { color = Color(255, 216, 74), width = 5, duration = 0.2 }) -- lightning, and a flash where it hits
effects.sound("explosion", 0.6)                                -- a sound from assets/sounds

-- reacting to what happens: listeners run after the step, with the event's fields
local hook = game.event_handler:on_entity_died(function(event)
    effects.flash(event.position.x, event.position.y, { color = Color(255, 60, 200), radius = 400, intensity = 3 })
end)

-- a bigger flash for a bigger hit
game.event_handler:on_entity_damaged(function(event)
    if event.critical then
        effects.flash(event.position.x, event.position.y, { radius = 60 + event.amount * 4, intensity = 2 })
    end
end)
hook:disconnect()

-- driving a shader from game state: a red edge that grows as the ship's hull drops
local warning = effects.screen("damage_pulse", { duration = 0, uniforms = { strength = 0 } })
effects.every_frame(function(dt)
    local world = game.world
    if not world then return end
    local ship = world.ecs:entities_with_player()[1]
    if not ship or not world.ecs:has_health(ship) then return end
    local hull = world.ecs:get_health(ship)
    local danger = 1 - hull.current / hull.max
    effects.screen_uniform(warning, "strength", danger * 0.5)
end)

-- a permanent light on any entity
local light = game.world.ecs:add_light(entity)
light.color = Color(255, 120, 40); light.radius = 180; light.flicker = 0.3

-- the whole look, live (the Settings page and F5 put the saved values back)
game.render.ambient = 0.7
game.render.ambient_color = Color(180, 200, 255)
game.render.sun_angle = 315; game.render.sun_intensity = 0.6
game.render.normal_strength = 1.5
game.render.background_color = Color(10, 0, 20)

effects.reload()   -- shaders, actions.json and look.json again, without rerunning scripts
```

Listeners (`game.event_handler:on_...`) and `effects.every_frame` hooks are dropped when F5
reruns the scripts, so they don't pile up. A uniform value in Lua can be a number, `{x, y}`,
`{x, y, z}`, `{x, y, z, w}`, a `Vector2f`, a `Color` (sent as 0..1 rgba) or a texture
name. A `duration = 0` screen effect runs until `effects.stop_screen`.
