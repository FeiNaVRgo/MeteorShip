# Shaders, lights and action effects

Everything here is data: drop a shader into `assets/shaders`, name it in JSON or Lua,
and press F5 in game to recompile shaders and re-read `assets/effects/actions.json`.

## How a frame is drawn

`src/Graphics/RenderPipeline.h` has the details. In short:

1. The world is drawn into a **scene** buffer. Anything that glows (`glow` on a sprite:
   bullets, explosions, loot, hit flashes) is drawn again into an **emissive** buffer.
2. Every `Light` in view is drawn into a **light** buffer as a soft circle, on top of the
   ambient level.
3. `composite.frag` combines them: objects are multiplied by the light, while empty space
   keeps its colour and gets a haze in the light's colour instead. The emissive copy and
   its **bloom** go on top, then a vignette.
4. Running **screen effects** (shockwave, chromatic, ...) are applied one after another.
5. The UI is drawn last, untouched.

F2 cycles the screen through the final image, the scene, the glow, the bloom and the
light buffer. F3 saves all of them as PNGs to the save folder's `screenshots/`.

## Writing a shader

A shader is a fragment shader (`name.frag`) anywhere under `assets/shaders`. It is
known by its file name, so names must be unique. A `name.vert` next to it is linked into
the same program. Start the file with `#version 120`: that lets uniforms have defaults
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

Read the pixel with `texture2D(source, gl_TexCoord[0].xy)`. For entity shaders, multiply
it by `gl_Color` so tints (the red hit tint, the player's blink) still work. Shapes
without a texture (scrap diamonds) have no `source` to sample.

SFML prints `Uniform "x" not found in shader` once for each built-in a shader doesn't
use. That's harmless.

### Shaders that come with the game

| name           | kind   | uniforms (defaults)                                              |
|----------------|--------|------------------------------------------------------------------|
| `hit_flash`    | entity | `color` (1,1,1), `amount` 0.85                                    |
| `dissolve`     | entity | `edgeColor` (1,0.55,0.15), `edgeWidth` 0.08, `scale` 40           |
| `pulse`        | entity (material) | `color` (0.4,0.8,1), `speed` 3, `amount` 0.35          |
| `shockwave`    | screen | `strength` 0.03, `size` 0.3, `thickness` 0.06                     |
| `chromatic`    | screen | `strength` 0.006                                                 |
| `damage_pulse` | screen | `color` (0.85,0.08,0.08), `strength` 0.45                         |

## Actions

The game triggers these actions. The subject is the entity the action happens to:

| action       | subject / when                                                  |
|--------------|-----------------------------------------------------------------|
| `hit`        | took damage from a shot, or by ramming                          |
| `crit`       | took a critical hit (after `hit`)                               |
| `impact`     | the projectile that landed                                      |
| `explode`    | a projectile with a `radius` that went off                      |
| `death`      | died (still there while its effects run)                        |
| `fire`       | its turret fired (at the muzzle)                                |
| `launch`     | a projectile that was just fired                                |
| `pickup`     | the ship picked up scrap or a spell                             |
| `wave_start` | a new wave began (no subject)                                   |

Lua can trigger any name with `effects.trigger`, so mods can make their own.

### Where the effects come from

1. If the subject's definition (enemy, ship or spell JSON) has `"effects"` with that
   action, its list is used. `[]` means nothing happens for that entity.
2. Otherwise `assets/effects/actions.json`. For the player's ship, `player_<action>` is
   looked up first (`player_hit`, `player_death`, ...).

### Effect kinds

Each effect is an object with exactly one of these keys:

```json
{ "shader": "hit_flash", "duration": 0.12, "uniforms": { "color": [1, 0.3, 0.3] } }
{ "material": "pulse", "uniforms": { "speed": 6 } }
{ "screen": "shockwave", "duration": 0.6, "stack": true, "uniforms": { "size": 0.4 } }
{ "light": { "color": [255, 170, 90], "radius": 260, "intensity": 2.5 }, "duration": 0.45 }
{ "sprite": "Explosion", "scale": 1.5 }
{ "sound": "explosion", "volume": 0.6 }
{ "lua": "my_global_function" }
```

- `shader` runs on the subject for `duration` seconds. The newest timed shader wins
  while it runs.
- `material` stays on the subject until `effects.clear` is called. Timed shaders draw
  over it.
- `screen` runs on the whole picture, centred on the subject. Normally a second copy of
  the same screen shader restarts the running one; `"stack": true` runs both (8 at most).
- `light` is a flash at the subject's position that fades out over `duration`.
- `lua` calls a global function `(entity, x, y, action)`.

Uniform values can be a number, `[x, y]`, `[x, y, z]`, `[x, y, z, w]`, or a texture
name (any `.png` under `assets/UI`, or a sprite sheet's name).

Example: an enemy that dissolves and makes a big blue shockwave when it dies:

```json
"effects": {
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

A `Light` brightens and tints everything around it. Ships, enemies and spells can carry
one:

```json
"light": { "color": [140, 190, 255], "radius": 150, "intensity": 0.7, "offset": [0, 14], "flicker": 0.15 }
```

- `color`: `[r, g, b]` (0-255) or `"#rrggbb"`.
- `intensity`: 1 doubles the brightness at the centre. Up to about 3.
- `radius`: in pixels.
- `offset`: from the entity's centre, turning with it.
- `flicker`: 0-1.

Spells get a soft light in their projectile's colour unless they set `"light"` (or
`"light": false`).

The look as a whole is set in `settings.json` (`graphics`: `lighting`, `ambient`,
`bloom`, `bloom_intensity`, `vignette`), or live from the console:

```lua
game.render.ambient = 0.7          -- darker where no light reaches
game.render.ambient_color = Color(180, 200, 255)
game.render.scatter = 0.25         -- more of the lights' colour as haze on empty space
game.render.background_light = 0.3 -- lights also brighten the background itself
game.render.lighting = false
```

## Lua

```lua
effects.trigger("death", entity)                        -- or any custom action name
effects.shader(entity, "hit_flash", { duration = 0.2, uniforms = { color = Color(255, 80, 80) } })
effects.material(entity, "pulse", { uniforms = { speed = 6 } })
effects.material_uniform(entity, "amount", 0.8)          -- change a material's uniform live
effects.clear(entity)
local id = effects.screen("shockwave", { x = 100, y = 200, duration = 1, uniforms = { size = 0.5 } })
effects.stop_screen(id)
effects.flash(x, y, { color = Color(120, 255, 170), radius = 200, intensity = 2, duration = 0.4 })

local light = game.world.ecs:add_light(entity)            -- a permanent light
light.color = Color(255, 120, 40); light.radius = 180; light.flicker = 0.3
```

A uniform value in Lua can be a number, `{x, y}`, `{x, y, z}`, `{x, y, z, w}`, a
`Vector2f`, a `Color` (sent as 0..1 rgba) or a texture name.
