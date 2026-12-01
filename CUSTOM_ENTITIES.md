# Custom entities

Custom definitions are loaded at startup from `assets/entities/{spells,turrets,enemies}/*.json`.
Paths in definitions (scripts, behavior trees) are relative to the game folder, the one that
holds `assets/` and `scripts/`, and must stay inside it.

## Lua scripts

Each script runs once, in an environment of its own: the functions and globals it defines
belong to that script, so two mods can both define `on_update` without clashing. A definition
finds its functions in the script named by its `script` field. Without one, the function is
looked up in the shared globals. Scripts can still read the shared globals (`game`, `sf`,
`log`, `math`...).

Scripts get Lua's `math`, `string`, `table` and `utf8` libraries, plus `print`, which writes to
the log. `io`, `os`, `debug`, `package`, `dofile` and `loadfile` are not available, and `load`
only accepts source text. To share code, put it in a module under `scripts/lua/` and load it
with `require("folder.name")`, which runs `scripts/lua/folder/name.lua` once and returns what
it returns:

```lua
-- scripts/lua/common/steering.lua
local steering = {}
function steering.towards(from, to, speed)
    local direction = to - from
    if direction:length() == 0 then return sf.Vector2f(0, 0) end
    return direction:normalized() * speed
end
return steering

-- in another script
local steering = require("common.steering")
```

F5 reloads every script. Each one runs again into a fresh environment, event handlers it
registered are replaced, and spells, turrets and behavior nodes pick up the new functions. If a
script fails to reload, the error is logged and its old version stays active. F5 reloads Lua
only; JSON definitions are read again when a new run starts.

## Spells

Each spell has an `id`, `name`, `type` (`projectile`, `static_projectile`, `modifier`,
`material`, `multicast`, `utility`, or `other`), a `stats` object, and
optional `icon` and `projectile_sprite` asset names. Supported stats are `damage`, `speed`,
`life_time`, `mana_drain`, `cast_delay`, `recharge_time`, `spread_modification`, `radius`,
`crit_chance_bonus`, `uses`, `friendly_fire`, `piercing`, `penetrating`, `trigger` (`none`,
`collision`, `timer`, or `expiration`), and `timer_life_time`.

- `glow` (default `3.5`, up to `4`) is how brightly its projectiles glow and bloom. `1` is
  the sprite's own brightness, `0` turns the glow off. Small bullets need about 3 to show a
  halo; a big projectile looks better nearer 1.
- `uses` limits how many times a spell can be cast. Each cast spends one, the count shows in
  the corner of its inventory slot, and at 0 the turret skips it. Leave it out for unlimited.
  Restart gives the starting spells their uses back.
- `crit_chance_bonus` is the percent chance (0 to 100) that a hit is critical and does double
  damage. The old spelling `crit_change_bonus` is still read.
- `radius` makes a hit explode: everything with health within that many pixels that the shot
  is allowed to hit takes the spell's damage too.
- `spread_modification` adds degrees to the turret's `spread` (it can be negative).

Modifier spells can provide a `script` and a `behavior` object with any of `on_init`,
`on_update`, `on_collision`, and `on_death` set to Lua function names from that script. Each function
receives a `ModifierContext` (`world`, `projectile_entity`, `target_entity`, `hit_normal`,
`delta_time`); `target_entity` is `nil` except in `on_collision`. Projectile and static-projectile spells can also use those hooks. A multicast
spell accepts `draw` and optional `formation` (`spread`, `bi_directional`, `tri_directional`,
`above_and_below`, `hexagonal`, `behind`, or `none`), plus `spread_angle_degrees`.

A utility spell makes no projectile. It names a Lua `function` (from its `script`) that runs
each time the spell is cast. The function receives a `CastContext` with `world`, `owner` (the
ship or enemy that cast it), `origin` (where the cast left from) and `aim_angle` (radians).
The spell costs its draw, mana, uses and cast delay like any other. Spread doesn't move its
aim, and a cast that is only utility spells doesn't play the turret's `fire_sound` or trigger
`fire`, so the function makes its own effects. As the payload of a trigger spell it runs where
the projectile goes off, with that projectile's owner.

```json
{ "id": "blink", "name": "Blink", "type": "utility", "script": "scripts/lua/spells/blink.lua",
  "function": "blink_cast", "stats": { "mana_drain": 30 } }
```

```lua
-- scripts/lua/spells/blink.lua: jump the caster 120 px along the aim
function blink_cast(context)
    local ecs = context.world.ecs
    if not ecs:has_transform(context.owner) then return end
    local transform = ecs:get_transform(context.owner)
    local step = sf.Vector2f(math.cos(context.aim_angle), math.sin(context.aim_angle)) * 120
    transform.position = transform.position + step
    effects.trigger("blink", context.owner)
end
```

## Turrets

Turrets have `id`, `name`, optional `icon`, `spell_slots`, `target_mode` (`automatic` or
`manual`), `stats`, optional `spells` (an
ordered array of spell IDs), and optional `script` / `on_fire`. Turret stats are
`shuffle`, `spells_per_cast`, `cast_delay`, `recharge_time`, `mana_max`,
`mana_charge_speed`, `capacity`, `spread`, and `speed_multiplier`. `spread` is in degrees:
each shot leaves at a random angle up to that far either side of the aim. The `on_fire` Lua function
receives `(world, owner_entity, origin, aim_angle_radians)` before the turret fires its deck.
Returning `false` skips the built-in deck shot; return `true` to allow it.

## Enemies and Lua behavior trees

Enemies have `id`, `name`, a `sprite` asset name, a `behavior_tree` path to a
BehaviorTree.CPP XML file, and an optional `health` (default 30). Projectile hits subtract the
spell's `damage` from it, once per projectile per target, and the enemy is removed when it
reaches zero. The player ship's health is the `health` field in `assets/ships/player_ship.json`
(default 100).

To hurt something from Lua, use `ecs:damage(target, amount [, source [, damage_type]])`. It
works exactly like a projectile hit: the target flashes, plays its hit sound and triggers
`hit`, and `source` is credited with the kill (`last_attacker`, then the `killer` of the
`EntityDied` event). A projectile as the source counts as whoever fired it, so a spell hook
can pass `context.projectile_entity`. It returns `true` when the damage landed and `false`
when the target has no health, is already dead or invulnerable, or `amount` isn't above 0.
`damage_type` is a `ComponentDamageType` (reserved, see below).

```lua
-- in a spell's on_collision: 5 extra damage, credited to the shooter
context.world.ecs:damage(context.target_entity, 5, context.projectile_entity)
```

`ecs:get_health(entity)` reads and changes the numbers directly: `current`, `max`,
`last_attacker`, `heal(amount)`, `is_depleted()`, and `apply_damage(amount)`, which only
lowers `current` (no flash, no effects, nobody credited).

Enemies also take `contact_damage` (default 10), dealt to the player when they touch, and
`score` (default 10), the points the kill is worth. After a hit the player ignores damage for
`invulnerability_time` seconds (0.75 in `player_ship.json`) and is pushed away from the enemy.

An enemy can shoot: list turret ids in `turrets` (for example `["scout_blaster"]`) and set
`fire_range` in pixels (default 320). It fires each turret, loaded with that turret's
`spells`, at the player whenever it is on screen and within range. Shots never hurt the
shooter's own side, even after the shooter dies. Spells and turrets marked
`"enemy_only": true` are kept out of the player's inventory and mounts.

An enemy's outline for bumping into things is `collision_shape`, a list of `[x, y]` points in
order around its edge, and what projectiles hit is `hitboxes`, a list of
`{ "x", "y", "w", "h" }` rectangles (`x`, `y` is the top-left corner). Both are in pixels from
the centre of the sprite before it turns, with the nose at negative `y`. The outline must not
cross itself. Leave either out and the sprite's rectangle is used. The player ship reads the
same two keys from `player_ship.json`, and F1 draws them.

Enemies can drop spells: `drop_chance` (0 to 1) is rolled on each kill, and on a hit one spell
id from `loot` is dropped where the enemy died. Flying over it adds the spell to the
inventory (if there is room). Drops blink and vanish after 15 seconds.

Every kill also drops `scrap` (default 5), a gold diamond that drifts to the ship when it
comes close. Scrap is spent in the shop that opens after each cleared wave: it offers three
random spells and turrets (bought turrets come with their usual `spells`), a hull repair and
a reroll, and the next wave waits until **NEXT WAVE** is pressed. A spell or turret costs its
`price` in scrap (default 25 for spells, 80 for turrets); `"price": -1` keeps it out of the
shop. Bought items and pickups only last for the run: Restart puts the starting inventory back.

## Lights and effects

Enemies, the player's ship (`assets/ships/player_ship.json`) and spells can each have:

- `"light"`: a light they carry.
- `"glow"`: 0-4, how much they bloom (enemies and the ship).
- `"effects"`: shaders, screen effects, light flashes, sprites, sounds or Lua calls to run
  on actions like `spawn`, `hit`, `death`, `fire` or `impact`. Their lists replace the
  defaults in `assets/effects/actions.json` for that entity.
- `"script"`: a Lua script whose functions their `{ "lua": "name" }` effects call, unless an
  effect names its own `"script"`. Spells already use it for their hooks; enemies and the
  ship read it for their effects.

Spells get a soft light in their projectile's colour unless they set `"light"` (or
`"light": false`). Sprite sheets get normal maps for lighting automatically; a sprite
entry can name its own with `"normal_map"`, turn it off with `"normal_map": false`, or
set `"normal_depth"`. The overall look (colours, sun, post effects) is in
`assets/effects/look.json`. See [SHADERS.md](SHADERS.md) for all of it and for writing
your own shaders.

## Sounds

Every `.wav`, `.ogg` or `.flac` file in `assets/sounds` is loaded at startup and named after
its file, without the extension. Turrets play `fire_sound` (default `shoot`) at `fire_volume`
(default 0.4) when they fire. Enemies play `death_sound` (default `explosion`) when they die.
Add your own file and put its name in the JSON. The game also uses `hit`, `player_hit`,
`wave` and `pickup`. The master volume is the slider in Settings.

## Waves

`assets/waves/default.json` decides which enemies appear and when. It holds a list of
`waves`. Each wave has a `pause` (seconds of calm before it starts) and a list of `entries`:

```json
{ "enemy": "scout", "count": 6, "delay": 0, "interval": 0.4, "spawn": "edge" }
```

`enemy` is an enemy `id`, `delay` is the seconds after the wave starts, and `interval` is the
time between two spawns. `spawn` is `ring` (random points just outside the screen), `edge`
(along one side) or `formation` (a block just outside one side, all at once). Enemies never
appear inside the view. The next wave starts once every enemy of this one is dead or has drifted
too far away. After the last wave the list starts again, with health multiplied by
`loop_health_scale` and counts by `loop_count_scale` each round. The file is read again on
every Restart, so you can tune waves without restarting the game.

Author the tree in Groot2 as usual. Register `LuaAction` or
`LuaCondition` in the tree; each takes a `script` path, a Lua `function` name, optional
`parameters`, and the `bt_context` blackboard input. This keeps tree structure and node
placement in Groot2's XML while letting Lua implement the actual behavior.

An action Lua function receives `(context, parameters)` and returns `"SUCCESS"`, `"FAILURE"`,
or `"RUNNING"`. A condition returns a boolean. The context contains the current `world`,
`entity`, optional `player_entity`, and simulation `delta_time`. `parameters` is a JSON object
encoded as `json:{...}` in the XML attribute (for example
`parameters="json:{&quot;speed&quot;:45}"`). The `scout.json`, `normal_enemy.xml`, and
`scout.lua` files show a complete Groot2-authored tree using Lua nodes.

To move an enemy, steer it: `ecs:steer(entity, velocity)` (or `body:steer(velocity)` on its
rigidbody) makes it head for that velocity at its `max_acceleration`, so knockback still
shows and fades. Writing `velocity` directly cancels knockback every tick.
`ecs:stop_steering(entity)` hands it back to plain physics. The built-in C++ nodes
`MoveForward`, `MoveTowards` and `RotateTowards` steer the same way.

## Units and errors

Velocity is in pixels per second and the engine applies delta time when it moves things, so
never multiply a velocity by `delta_time`. Use `delta_time` only when you change a position or
a timer yourself.

A Lua error never closes the game. It is written once to `logs/game.log` in the save folder
(`%LOCALAPPDATA%\MeteorShip` on Windows): a failing behavior node returns `FAILURE`, a failing
spell hook, utility spell, turret hook or `lua` action effect is switched off after its first
error (F5 switches it back on), and a definition file whose JSON, script or Lua function is
broken is skipped at load time.

## Component references

`ecs:get_<component>(entity)` and `ecs:add_<component>(entity)` return a reference that looks
the component up again on every access, so it is always safe to use. If the entity has died or
lost the component, using the reference raises a Lua error; `ref:is_valid()` checks first.
Fields that are small values (`sf.Vector2f`, rectangles, angles) are returned as copies:
`body.velocity = v` works, but `body.velocity.x = 5` only changes the copy. Entity IDs are
opaque handles; never do arithmetic on them. `ecs:destroy_entity(e)` queues the removal, which
happens after the current step, and `for_each_<component>` may add or destroy entities safely.

## Debugging

F1 shows hitbox outlines and a panel with frame, step and AI (behavior tree) times, entity, enemy, projectile and
quadtree node counts, and the number of logged errors. F2 cycles what the screen shows: the
final image, the scene without post-processing, the glow buffer, and the bloom alone. F12 opens a console with the latest
log lines. Lua typed into it runs in the shared globals (not inside a script's environment),
so you can inspect or change things live, for example `game.world.ecs:alive_count()`. Up and Down recall earlier
commands, and Escape or F12 closes it.

Every run writes `Run seed N` to game.log. Spawns, drops, the shop, turret shuffles, spread, crits and
`math.random` in scripts all draw from that seed, so putting N into `gameplay.seed` in
settings.json makes the following runs roll the same way (0 means a new seed each run).
`math.randomseed(n)` in a script reseeds the same generator.

## Reserved

These are read or listed but do nothing yet: the damage types in `ComponentDamageType`
(every hit does full damage until resistances exist) and the `language` setting. In
settings.json, `window.fullscreen: true` opens the game fullscreen at the desktop resolution
on the next start, and `audio.master_volume` is the Settings slider.
