# MeteorShip

A 2D space shooter on a custom engine: C++26 (GCC 16+ static reflection, `-freflection`),
SFML, an ECS, Lua via sol2, BehaviorTree.CPP, optional OpenCL collision. Dependencies come
from vcpkg (manifest mode, `vcpkg.json`). There is no commercial engine, so engine-specific
advice (Unity, Godot, Unreal, Shadertoy) has to be translated before it applies here.

## Build, test, run

- Dev build folder: `cmake-build-debug` (CLion, Ninja, Debug).
  `cmake --build cmake-build-debug` builds `MeteorShip` and `MeteorShipTests`.
- Tests: `./cmake-build-debug/MeteorShipTests` (or `ctest --test-dir cmake-build-debug`).
  The framework is `tests/TestFramework.h` (`TEST`, `CHECK`, `CHECK_THROWS`). New
  `tests/*.cpp` files are picked up automatically, but the game sources under test are listed
  one by one in `CMakeLists.txt`: add a `src/` file there when a test needs it. Engine calls
  that need a window go in `tests/EngineStubs.cpp`.
- Run: `./cmake-build-debug/MeteorShip`. With `METEORSHIP_DATA_FROM_SOURCE=ON` (the default)
  the game reads `assets/`, `scripts/` and `BTreeXML/` straight from the repo.
- Log: `~/.local/share/MeteorShip/logs/game.log`. Lua errors and broken definitions are
  logged there instead of crashing the game.
- In game: F5 reloads Lua, shaders, `actions.json` and `look.json`. JSON entity definitions
  are only re-read when a new run starts. F1 shows the debug overlay, F2 cycles the render
  buffers, F3 saves them as PNGs, and F12 opens a Lua console.

## Where things live

- `src/ECS`, `src/Components`, `src/Systems`: the engine core.
- `src/Content`: JSON definition loading (`DefinitionLoader`), `ActionTable`, `Look`.
- `src/Scripting`: `ScriptManager`, hook answers. `Bindings/LuaBinding/`: sol2 bindings.
- `src/Graphics/RenderPipeline.h`: how a frame is drawn.
- `src/Inventory`: spells and turrets. `src/SceneLogic`: waves and shop. `src/BTNodes`: behaviour tree nodes.
- Content: `assets/entities/{spells,turrets,enemies}/*.json`, `assets/ships/`, `assets/waves/`,
  `assets/effects/{actions,look}.json`, `assets/shaders/{entity,screen,post}/`,
  `scripts/lua/`, `BTreeXML/`.

## Adding content

- Read `CUSTOM_ENTITIES.md` before adding or changing spells, turrets, enemies, ships, waves,
  events or Lua hooks. Read `SHADERS.md` before touching shaders, effects, lights or
  `look.json`. When you add a field, hook, binding or action, document it there in the same change.
- Content is data first: a JSON definition, plus an optional Lua script named by its `script`
  field. Gameplay behaviour belongs in Lua hooks. Hot per-entity loops (movement, collision,
  quadtree, deck evaluation, rendering) stay in C++.
- Lua runs sandboxed: no `io`, `os`, `debug` or `package`. Share code with
  `require("folder.name")` from `scripts/lua/`. Keep per-entity values in `ecs:state(entity)`.
- Velocities are pixels per second, and the engine applies delta time to them: never multiply
  a velocity by `delta_time`.
- Give content original names. Mechanics can borrow from other games (for example Noita-style
  spells), but names, characters and art can't.

## Shaders

The game's shaders are GLSL `#version 120` fragment shaders on SFML's compatibility built-ins,
not `#version 330 core` and not Shadertoy. Follow `SHADERS.md`:

- Read the pixel with `texture2D(source, gl_TexCoord[0].xy)`. Multiply entity shaders by
  `gl_Color` so tints and blinks still work. Write `gl_FragColor`.
- A shader is known by its file name, which must be unique under `assets/shaders`. Uniforms
  can have defaults (`uniform float amount = 0.8;`). Declare only the uniforms you use.
- Built-in uniforms: `source`, `time`, `progress`; screen shaders also get `resolution` and
  `center`; entity shaders also get `health`, `life`, `speed`, `velocity`, `invulnerable`.

When porting from Shadertoy, WebGL2 or GLSL 330 code (including the output of the
`shader-art-coding` and `shader-programming` skills):

- `mainImage`/`fragCoord` become `gl_TexCoord[0].xy`, `iTime` becomes `time`,
  `iResolution` becomes `resolution`, and `texture()` becomes `texture2D()`.
- Drop `in`/`out` declarations and `#version 300 es`/`330`.
- GLSL 120 has no `uint` and no bitwise operators, so integer (PCG) hashes won't compile.
  Use a float hash instead.
