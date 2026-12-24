# Custom entities

Custom definitions are loaded at startup from `assets/entities/{spells,turrets,relics,enemies}/*.json`.
Bodies (rocks, black holes...) are defined in Lua instead, in `scripts/lua/bodies/*.lua` (see Bodies).
Paths in definitions (scripts, behavior trees) are relative to the game folder, the one that
holds `assets/` and `scripts/`, and must stay inside it.

To make something new, start with **Adding an item** (a spell, a turret or a relic; no C++) or
**Adding a kind of item** (something that is none of those), below. What the shapes on the
relics' board do is in `assets/reactor` (see Shape powers).

## Lua scripts

Each script runs once, in an environment of its own: the functions and globals it defines
belong to that script, so two mods can both define `on_update` without clashing. A definition
finds its functions in the script named by its `script` field. Without one, the function is
looked up in the shared globals. Scripts can still read the shared globals (`game`, `sf`,
`log`, `math`...).

Scripts get Lua's `math`, `string`, `table` and `utf8` libraries, plus `math.round(x)` (the
nearest whole number, halves up) and `print`, which writes to the log. `io`, `os`, `debug`,
`package`, `dofile` and `loadfile` are not available, and `load` only accepts source text. To
share code, put it in a module under `scripts/lua/` and load it with `require("folder.name")`,
which runs `scripts/lua/folder/name.lua` once and returns what it returns:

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

Scripts can draw sprites too. `sf.Image(width, height)` is a transparent picture with
`width`, `height`, `get_pixel(x, y)` and `set_pixel(x, y, color)`; pixels outside it read as
transparent and writes to them are left out. `game.asset_manager:add_sprite(name, image)` makes
it a one-frame sprite named `name`, lit with a normal map made from its shape (pass `false` as
a third argument for none). Anything that looks a sprite up by name after that finds it. A
definition's `icon` or `sprite` is looked up when the definition loads, at game start, so add
the sprite from that definition's own `script`, which runs first. A name already used by a
sprite or texture from a file is an error; adding the same name again replaces the earlier
drawing.

F5 reloads every script. Each one runs again into a fresh environment, event handlers it
registered are replaced, and spells, turrets and behavior nodes pick up the new functions. If a
script fails to reload, the error is logged and its old version stays active. F5 reads Lua
only. Of the JSON files, ships and waves are read again when a run starts; items, enemies, loot
tables and pictures only when the game does.

## Spells

Each spell has an `id`, `name`, `type` (`projectile`, `static_projectile`, `modifier`,
`material`, `multicast`, `utility`, or `other`), a `stats` object, and
optional `icon` and `projectile_sprite` asset names. An optional `description` is the line
shown on the spell's card when it is hovered in the inventory (without one, the card says what
the spell's kind does). Supported stats are `damage`, `speed`,
`life_time`, `mana_drain`, `cast_delay`, `recharge_time`, `spread_modification`, `radius`,
`crit_chance_bonus`, `uses`, `friendly_fire`, `piercing`, `penetrating`, `trigger` (`none`,
`collision`, `timer`, or `expiration`), `timer_life_time`, `damage_type`, and `damage_every`.

- `adds_trigger` (next to `stats`, on an `other` spell: `collision`, `timer` or `expiration`)
  makes it work like Noita's [Add Trigger](https://noita.wiki.gg/wiki/Add_Trigger) family.
  Example: `add_trigger.json`. It fires the next projectile left in the deck as a trigger
  spell that carries the spell after that one. Modifiers between them are copied into the
  cast for free, and multicasts and other `other` spells between them are skipped. The
  target's mana, cast delay, recharge, spread, crit and own trigger are ignored. It fails,
  leaving the deck as it was, when no projectile follows or the next castable spell is a
  utility. With nothing left to carry, the target is cast normally for free. `timer` needs
  a `timer_life_time` stat.
- `glow` (default `3.5`, up to `4`) is how brightly its projectiles glow and bloom. `1` is
  the sprite's own brightness, `0` turns the glow off. Small bullets need about 3 to show a
  halo; a big projectile looks better nearer 1.
- `uses` limits how many times a spell can be cast. Each cast spends one, the count shows in
  the corner of its inventory slot, and at 0 the turret skips it. Leave it out for unlimited.
  Restart gives the starting spells their uses back.
- `crit_chance_bonus` is the percent chance (0 to 100) that a hit is critical and does double
  damage. The old spelling `crit_change_bonus` is still read.
- `speed` is 500 when a projectile spell leaves it out, and speed modifiers add to that.
- `hitbox` (next to `stats`, as `[width, height]` in px) sets the projectile's hitbox; without
  it the sprite's size is used (8 by 8 without a sprite).
- `radius` makes a hit explode: everything with health within that many pixels that the shot
  is allowed to hit takes the spell's damage too.
- `damage_type` is what its hits deal: `projectile` (the default), `fire`, `frost`,
  `electric`, `poison`, `explosion`, `melee`, `drill`, `slice`, `healing`, `radioactive`,
  `curse`, `holy` or `bite`. A modifier with a `damage_type` changes it for the spells
  after it (a "fire modifier"). Enemies and the ship can resist types, see Enemies.
- `spread_modification` adds degrees to the turret's `spread` (it can be negative).

Piercing and triggers work as in Noita ([Piercing Shot](https://noita.wiki.gg/wiki/Piercing_Shot),
[Trigger](https://noita.wiki.gg/wiki/Trigger), [Timer](https://noita.wiki.gg/wiki/Timer),
[Expiration Trigger](https://noita.wiki.gg/wiki/Expiration_Trigger)):

- A `piercing` shot flies on through what it hits. Every step it is inside a target it hurts it
  again and a `collision` or `timer` trigger releases its payload again. `damage_every` (seconds)
  slows the damage down; without it, it lands every step. The blast (`radius`) and
  `on_collision` happen once, on the first step of each contact.
- From its 5th step on, a piercing shot hurts everyone, whatever its team, its shooter too.
- A `penetrating` shot (not piercing) also flies on, but hits each target only once.
- A `collision` trigger releases its payload when the shot hits something. A `timer` trigger
  releases it when the timer runs out, or when it hits something before then.
- An `expiration` trigger releases it when the shot ends: its life runs out, or a hit
  destroys it. A piercing shot isn't destroyed by hits, so it releases only at the end. A shot
  that leaves the play area is removed without releasing anything.

Modifier spells can provide a `script` and a `behavior` object with any of these set to Lua
function names from that script; projectile and static-projectile spells can use them too:

| hook           | runs                                        | may return                                  |
|----------------|---------------------------------------------|---------------------------------------------|
| `on_init`      | once, when the projectile is made            |                                             |
| `on_update`    | every step                                   |                                             |
| `can_hit`      | before it hits something, or catches it in its blast | `true` / `false`: may it?           |
| `on_damage`    | before its damage lands on a target          | a number: the damage to deal instead        |
| `on_collision` | after it hit something                       | `"keep"` / `"destroy"`, see below           |
| `on_explode`   | when its blast (`radius`) goes off           | `false`: deal the blast damage yourself     |
| `on_release`   | when a trigger releases its payload          | an angle (radians) to release it around     |
| `on_death`     | when it ends                                 |                                             |

Each gets a `ModifierContext`: `world`, `projectile_entity`, `target_entity` (nil when
there is no target), `hit_normal`, `delta_time`, and for the hooks that ask something, the
answer so far: `allowed` (can_hit: what the team rules say), `amount`, `damage_type` and
`critical` (on_damage), `radius` (on_explode), `release_angle` (on_release: the heading it
would use), `survives` (on_collision). Returning nothing
leaves that answer as it is; with several hooks on one projectile they run in deck order and
the last one that answers decides.

```lua
-- can_hit: a shot that passes through anything with more than half its health left
function finisher_can_hit(context)
    local ecs = context.world.ecs
    local health = ecs:has_health(context.target_entity) and ecs:get_health(context.target_entity)
    if health and health.current > health.max / 2 then return false end
end

-- on_damage: double damage against anything moving slowly
function ambush_on_damage(context)
    local ecs = context.world.ecs
    if ecs:has_rigidbody(context.target_entity)
        and ecs:get_rigidbody(context.target_entity).velocity:length() < 20 then
        return context.amount * 2
    end
end

-- on_explode: a blast that hurts less the further away it lands
function falloff_on_explode(context)
    local ecs = context.world.ecs
    local centre = ecs:get_transform(context.projectile_entity).position
    for _, e in ipairs(context.world.spatial:query_radius(context.radius, centre)) do
        if ecs:has_enemy(e) and ecs:has_transform(e) then
            local distance = (ecs:get_transform(e).position - centre):length()
            local share = math.max(0, 1 - distance / context.radius)
            ecs:damage(e, 20 * share, context.projectile_entity, DamageType.Explosion)
        end
    end
    return false -- the built-in blast deals nothing; its effects still play
end
```

`on_collision` decides whether the projectile survives the hit: return `"keep"` and it flies
on, `"destroy"` and it ends there (running `on_death`), or nothing to leave it to the spell's
`piercing` / `penetrating` stats. With several hooks on one projectile (a spell plus its
modifiers), they run in deck order and the last one that answers decides; `context.survives`
says what has been decided so far. `hit_normal` points from the target's centre towards the
projectile, which is enough for a bounce. Each target takes a projectile's damage only once
(a piercing one: every step it is inside, see above), so a projectile that comes back for
another hit calls `projectile:clear_damaged_entities()`.

`can_hit` is asked on every step the projectile overlaps a target it may not hit yet, so a hit
happens on the first step it says yes. A piercing shot asks it again on each step it stays
inside a target.

```lua
-- a bounce modifier: up to 3 bounces off whatever it hits, then it ends
function bounce_on_collision(context)
    local ecs = context.world.ecs
    local shot = context.projectile_entity
    local state = ecs:state(shot) -- this projectile's own table
    local left = state.bounces_left or 3
    if left == 0 or (context.hit_normal.x == 0 and context.hit_normal.y == 0) then return "destroy" end
    state.bounces_left = left - 1
    local body = ecs:get_rigidbody(shot)
    local v, n = body.velocity, context.hit_normal
    local along = v.x * n.x + v.y * n.y
    if along < 0 then body.velocity = v - n * (2 * along) end -- reflect off the target
    return "keep"
end
```

A multicast spell accepts `draw` and optional `formation` (`spread`, `bi_directional`,
`tri_directional`, `above_and_below`, `hexagonal`, `behind`, or `none`), plus
`spread_angle_degrees`. Any other `formation` names a Lua function from the spell's
`script` that lays the shots out itself: it gets `(count, base_angle)` (radians) and returns
a list of `count` angles. A wrong answer is logged once and those shots go straight.

```lua
-- "formation": "fan_wide": the shots in a 90 degree fan, wider the more there are
function fan_wide(count, base)
    local angles = {}
    for i = 1, count do
        angles[i] = base + (i - (count + 1) / 2) * math.rad(90) / math.max(count - 1, 1)
    end
    return angles
end
```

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

Turrets have `id`, `name`, optional `icon`, optional `description` (for its card),
`target_mode` (`automatic` or `manual`), `stats`, optional `spells` (an
ordered array of spell IDs), and optional `script` / `on_fire`. Turret stats are
`shuffle`, `spells_per_cast`, `cast_delay`, `recharge_time`, `mana_max`,
`mana_charge_speed`, `capacity` (how many spell slots it has), `spread`, and `speed_multiplier`. `spread` is in degrees:
each shot leaves at a random angle up to that far either side of the aim. The `on_fire` Lua function
receives `(world, owner_entity, origin, aim_angle_radians)` before the turret fires its deck.
Returning `false` skips the built-in deck shot; return `true` to allow it.

A turret's `icon` is also the sprite drawn on the ship's mount. A turret without an `icon`
gets one drawn from its stats when the game starts, the way Noita's wands show theirs, by
`draw_turret(id, stats)` in `scripts/lua/turrets/look.lua`. It is added as the sprite
`Turret-<id>`, and changes to the script show after a restart. Barrel count is
`spells_per_cast`, barrel length is `capacity`, barrel thickness is `cast_delay`, and a gem in
the housing means no shuffle (a dice face means shuffle). A flared muzzle means spread (a sight
bead means none), cooling fins mean a slow `recharge_time`, the mana cell's length and colour
show `mana_max` and `mana_charge_speed`, and copper rails mean a `speed_multiplier` above 1. The
housing's shape and material and the gem's colour come from the turret's id. Give a turret an
`icon` to use a hand-drawn sprite instead.

A turret's `spread` throws each shot a random angle either side. To shape it instead, name
a `spread_function` from its `script`. It runs for every shot with a `SpreadContext`:
`aim_angle` (radians, where the shot is aimed), `spread` (degrees, the turret's plus the
spell's `spread_modification`), `index` and `count` (its place in the cast), `shot_number` (how
many shots the turret has fired before, for patterns that move over time), `owner` and
`world`. It returns the angle to fire at; if it fails, the random spread is used.

```lua
-- "spread_function": "sweep": shots sweep from one side of the spread to the other
function sweep(context)
    local phase = (context.shot_number % 8) / 7          -- 0 .. 1 over 8 shots
    return context.aim_angle + math.rad(context.spread) * (phase * 2 - 1)
end
```

A turret can have `"effects"` of its own (see [SHADERS.md](SHADERS.md)) for `fire` (at its
muzzle: a flash, a sound) and `recharge` (its deck is ready again). They are looked up
before the ship's or the enemy's own and the defaults, so each turret can look different.

An automatic turret aims at the nearest enemy on screen. To choose differently, name a
`target` function from its `script`. It runs every step with a `TargetContext` (`world`,
`owner`: the ship, `origin`: where the turret sits) and returns what to aim at: an enemy,
a point (`sf.Vector2f`), or nil to hold fire. Manual turrets still aim at the mouse.
`world:nearest_enemy(position [, on_screen_only])` is the built-in pick, for functions that
start from it. `scripts/lua/turrets/targeting.lua` has `target_weakest` (the enemy on screen
with the least health) and `target_leading` (the nearest enemy, aimed where it will be).
A turret that already has a script of its own can borrow them:

```lua
target_weakest = require("turrets.targeting").target_weakest
```

If the function fails it is switched off until F5, and the turret aims at the nearest enemy
meanwhile. Anything other than an enemy, a point or nil is logged once and treated the same
way.

## Relics

A relic works just by being on the ship, for the rest of the run. It goes in no slot and can't
be thrown out: the loadout lists the ones the ship has, and it takes only one of each. One file
each in `assets/entities/relics`:

```json
{
  "id": "coolant_loop",
  "name": "Coolant Loop",
  "description": "Runs the guns cold and fast.",
  "origin": "water",
  "quality": "common",
  "icon": "Relic-Coolant-Loop",
  "stats": { "fire_rate": 1.15, "hull": 0.9 }
}
```

Every relic says both of these:

- **`origin`** is what it is made of, and its colour everywhere: `fire`, `water`, `storm`, `holy`,
  `cosmic` or `machine`.
- **`quality`** is how good it is, and with that what it costs and how often it turns up:

| quality     | price | turns up                                                                    |
|-------------|-------|-----------------------------------------------------------------------------|
| `common`    | 60    | from the start, and less as the tiers go up                                 |
| `uncommon`  | 85    | from the start, and more later                                              |
| `rare`      | 120   | hardly at first, nearly as often as an uncommon one by the end              |
| `epic`      | 160   | from tier 1 (wave 3) on                                                     |
| `legendary` | 220   | from tier 2 (wave 5) on                                                     |
| `mythic`    | 300   | from tier 3 (wave 7) on, and always the least often                         |

A `price` or a `spawn` in its file goes before its quality's. The numbers are in
`src/game/Items/Relic/RelicType.cpp`. They are one relic's odds against another's, so a quality
with more relics in it turns up more.

What it does is any of these; a relic with none of them is refused:

- **`stats`** multiply the ship's, with a pilot's names for them (see Pilots). They add to the
  pilot's and the other relics' by multiplying: 1.2 and 1.5 make 1.8.
- **`behavior`** names functions in the relic's `script` for its hooks. They are a pilot's
  (`on_kill`, `on_wave_started`, `on_update`, `on_deal_damage`, `on_damage`, `on_<event>` for any
  game event; see Pilots, Hooks)
  except for `on_start`: a relic's `on_gain` runs once, when the ship gets it (not when a saved
  run is carried on). They run after the pilot's, in the order the ship got the relics.
- **`abilities`** are a pilot's too, naming functions: `{ "name": "Phase Shell", "cooldown": 20,
  "duration": 1.5, "use": "slip_out" }`, with an `on_end` and a `key` if it needs them. Without a
  `key` it goes on the first ABILITY control that is free; with none left it can't be used
  (logged). An ability the ship already has one of by that name is left out.

```lua
-- scripts/lua/relics/salvage_heart.lua, with "behavior": { "on_kill": "count_kill" }
function count_kill(context)
    local state = context.trait.state -- saved with the run
    state.kills = (state.kills or 0) + 1
    if state.kills % 10 == 0 then
        context.ecs:get_health(context.ship):heal(5 * context.trait.strength)
    end
end
```

`context.trait.strength` is how much of the good in the relic counts: 1, and 1.5 while it is linked
on the reactor board (below). Its stats and its abilities' `duration` follow it by themselves, but
never what they make worse; a script multiplies by it what should grow with it. In a
`description`, a number in `{}` is shown as big as it is now: `"repairs the hull by {5}."` says 7.5
on a linked relic's card. One with a slash gets smaller instead: `"is back {/20} seconds after"`
says 10 at a strength of 2.

A relic can **grow** during the run: `context:grow(growth)` has its stats give that much more from
then on, and its card shows it. 0 is as its file says, and 1 twice as much; what they make worse
stays. `context.trait.growth` is what it is now, and a saved run keeps it:

```lua
-- scripts/lua/relics/cinder_seed.lua, with "stats": { "damage": 1.05 }: 0.1% more for each kill
function feed(context)
    context:grow(math.min(context.trait.growth + 0.1 / 5, 40 / 5))
end
```

Icons are 14x14 pixels, which doubled fills a slot. They are in `assets/sprites/Sheets/Relics`, and
listed in the `spritesheets_config.json` there.

**The reactor** (REACTOR in the loadout) is the board the relics are on: ten sockets, a middle one
and three arms. A relic the ship gets goes in a free one, next to one of its origin if it can; those
there is no room for are in the hold, and work all the same. Relics can be moved at any time.

- A **link** between two neighbouring sockets makes both their relics 50% stronger, if they are of
  one origin. Being linked to more than one makes a relic no stronger still.
- Links and more **sockets** are bought on the board while the shop is open, each dearer than the
  last. A socket goes anywhere that touches the board, up to three spots from the middle. What
  isn't where it should be can be taken back and placed again for nothing.
- Links that close a loop around an area make a **shape** of it, by its corners: a triangle, a
  square, a hexagon. A link across a square makes two triangles of it. What a shape does is up to
  the origin of its relics.

The rules and the prices are in `src/game/Run/Reactor.h`, and a saved run keeps the board.

### Shape powers

What a closed shape does is a file in `assets/reactor`, one for an origin and a number of corners.
The board's screen lists them by themselves:

```json
{
  "id": "fire_triangle",
  "origin": "fire",
  "corners": 3,
  "name": "Combustion",
  "description": "Enemies you kill explode for {10} damage.",
  "script": "scripts/lua/reactor/fire.lua",
  "behavior": { "on_kill": "combustion" }
}
```

It does what a relic can: `stats`, `behavior` and `abilities`, and numbers in `{}` grow with its
strength. The ship has it, as the trait `shape:fire_triangle`, for as long as such a shape is closed.
Links can be moved at any time, so a power that goes and comes back goes on where it was, with the
same `context.trait.state`: a shield that was used up is no sooner back.

- A shape has the powers of its origin for **as many corners as it has or fewer**: a fire square
  the triangle's and the square's.
- Another shape that gives a power makes it **50% stronger**, and so does every corner past the
  biggest power there is for the shape: a pentagon has the square's at 1.5. (`run::powersOf`)
- A script asks for another trait's strength with `context:strength_of("shape:fire_square")`, in any
  hook: 0 when the ship hasn't got it. So a power can be all in another's script, as Wildfire is in what
  Combustion's blasts do, and its file then says no more than its name and its description.

| Fire's shape | power      | what it does                                                            |
|--------------|------------|-------------------------------------------------------------------------|
| triangle     | Combustion | an enemy the ship kills explodes; what that blast kills doesn't         |
| square       | Wildfire   | the blasts set enemies on fire                                          |
| hexagon      | Firestorm  | whatever dies burning explodes, in a blast or not, so one sets off the next |

| Water's shape | power       | what it does                                                          |
|---------------|-------------|-----------------------------------------------------------------------|
| triangle      | Undertow    | enemies near the ship are slower                                      |
| square        | Breaker     | a hit on the ship throws those near it back                           |
| hexagon       | Deep Freeze | every 12 seconds enemies and their shots on screen freeze for a moment |

| Storm's shape | power           | what it does                                                      |
|---------------|-----------------|-------------------------------------------------------------------|
| triangle      | Arc             | every 8th hit of the ship's shots jumps to 2 more enemies         |
| square        | Chain Lightning | it jumps to 5, and hurts more                                     |
| hexagon       | Thunderstorm    | every 2 seconds lightning strikes an enemy on screen by itself    |

| Holy's shape | power      | what it does                                                             |
|--------------|------------|--------------------------------------------------------------------------|
| triangle     | Aegis      | a shield blocks a hit, and is back 20 seconds after                      |
| square       | Grace      | what the shield blocks repairs the hull                                  |
| hexagon      | Last Light | once a wave a hit that would destroy the ship leaves it 1 hull, and safe |

(A black hole goes through all three.)

| Cosmic's shape | power         | what it does                                                        |
|----------------|---------------|---------------------------------------------------------------------|
| triangle       | Tractor Field | scrap flies to the ship from across the screen (the `magnet` stat)  |
| square         | Bent Space    | enemy shots that come near the ship bend away                       |
| hexagon        | Rift          | every 15 seconds a small black hole opens where the most enemies are |

The rift is a body (`rift`, in `scripts/lua/bodies/black_holes.lua`) whose gravity has
`enemies_only`: it pulls nothing but enemies, and has no horizon.

| Machine's shape | power       | what it does                                             |
|-----------------|-------------|----------------------------------------------------------|
| triangle        | Scavenger   | more scrap                                               |
| square          | Guard Drone | a drone flies with the ship and shoots by itself         |
| hexagon         | Swarm       | two more                                                 |

**Drones** fly with whoever has them, share the circle around it, and can't be hurt. A script that has
one keeps it, every step in its `on_update`: `world:keep_drone(owner, name, sprite)` gives the drone
of that name, making it when there is none, and one that isn't asked for any more leaves half a second
later. What it does is up to the script (`scripts/lua/reactor/machine.lua`,
`scripts/lua/relics/mender.lua`).

**A shot without a turret** is `world:cast(spell, owner, from, towards)`: the shot that spell makes by
itself, the owner's, from that point towards the other, or nil when there is no such spell or it
makes none (a modifier). It costs nothing, and takes `enemy_only` spells too: a drone's is
`drone_bolt`, which nobody else can have.

A shield is drawn around whatever has a bubble: `ecs:add_bubble(entity)`, whose `time_left`, `color`
and `radius` (0: as big as it is) a script sets, again and again for as long as it is there. What it
blocks is for the script's `on_damage` to say.

Lightning is in `scripts/lua/common/lightning.lua`, for any script to use with
`require("common.lightning")`: `strike(context, enemy, from, damage)` from a point,
`from_above(context, enemy, damage)`, and `jump(context, enemy, times, damage)` from one enemy to the
nearest, and on to the next. Its damage is `DamageType.Electric`, which goes through a warden's
shield. `effects.bolt` draws it (SHADERS.md).

## Adding an item

A new spell, turret or relic is one JSON file, and a script and a picture if it needs them. No
C++, and nothing to register: the shop, loot, the collection, cards and saves find it by itself.
The example is a relic the game has, which hurts whoever hurts the ship.

**1. Its file**, `assets/entities/relics/spite_coil.json` (`spells/` and `turrets/` for the
others), named after its `id`:

```json
{
  "id": "spite_coil",
  "name": "Spite Coil",
  "description": "Whoever hits the ship takes {50}% of it back.",
  "origin": "storm",
  "quality": "rare",
  "icon": "Relic-Spite-Coil",
  "script": "scripts/lua/relics/spite_coil.lua",
  "behavior": { "on_damage": "hit_back" }
}
```

What every item's file may say:

| field         | what it is                                                                  |
|---------------|-----------------------------------------------------------------------------|
| `id`          | needed, and only one item of its kind may have it. Saves know it by this: a run with an item whose id changed loses it |
| `name`        | needed: what the player reads                                               |
| `description` | the line on its card                                                        |
| `icon`        | a sprite's name (step 3)                                                    |
| `script`      | the Lua file its functions are in (step 2)                                  |
| `price`       | scrap in the shop; without one the kind's usual price, or a relic's quality's. `-1` keeps it out of the shop |
| `spawn`       | at which loot tiers it turns up, and how often (step 4). A relic's quality says it already |
| `locked`      | how it is unlocked (step 5)                                                 |
| `starting`    | `true`: in the kit of a pilot that has no `loadout` (Rook)                  |
| `enemy_only`  | `true`: only enemies have it                                                |

The rest is its kind's own: see Spells, Turrets and Relics.

**2. Its script**, if it does something its file can't say, `scripts/lua/relics/spite_coil.lua`:

```lua
-- on_damage: before a hit lands on the ship; it returns nothing, so the hit stays as it is
function hit_back(context)
    local ecs = context.world.ecs
    if context.source and ecs:is_entity_alive(context.source) then
        ecs:damage(context.source, context.amount / 2 * context.trait.strength, context.entity, DamageType.Electric)
    end
end
```

(The game's own does the same through `scripts/lua/common/lightning.lua`, which draws the lightning
too.)

**3. Its icon.** Any sprite's name will do, one of a projectile for instance. To draw one, save it
as a PNG next to the others of its kind and add it to the `spritesheets_config.json` there. For a
relic that is `assets/sprites/Sheets/Relics/Relic-Spite-Coil.png`, 14x14 pixels, and this line:

```json
{"name": "Relic-Spite-Coil", "texture": "Relic-Spite-Coil", "width": 14, "height": 14, "number_of_sprites": 1, "normal_map": false}
```

A sheet can also go in a new folder under `assets/sprites/Sheets` with a config of its own; every
one is read. A turret without an icon gets one drawn from its stats.

**4. Where it turns up.** The shop, dreadnoughts and gunships give any relic, and most things that
drop something any spell, so it is in play already. `"spawn": { "tiers": [2, 3, 4] }` says at which
loot tiers: 0 is the first two waves, 1 the next two (see Loot tables). Without one a spell or
turret turns up at all of them, and a relic as its quality says. To put it somewhere in particular, name it in
that loot table, `{ "relic": "spite_coil", "weight": 1 }`, or in a pilot's `loadout`,
`relics = { "spite_coil" }`.

**5. Locking it**, if it should be earned: the hint goes in its file, `"locked": "Clear wave 10"`,
and the rule in `scripts/lua/unlocks/unlocks.lua`. A hint without a rule stays locked, unless a
script unlocks it.

```lua
unlocks.rule("relic", "spite_coil", function(save) return save.best_wave >= 10 end)
```

**6. Trying it.** Give its file `"starting": true` for now, start the game and fly Rook: it is in
the kit. Item files, shape powers, loot tables and pictures are read when the game starts, so a change there
needs a restart; F5 reads the scripts again while you play. If it isn't there, `logs/game.log` in
the save folder says why, in a line that starts with `Skipping` and the file.

**7. The tests** (`MeteorShipTests`) load every shipped item and name one that can't be. An item
that does something unusual can have a test of its own, as the relics do in
`tests/RelicTests.cpp`.

## Adding a kind of item

For something that is no spell, turret or relic. This one is C++, but only in a folder of its own
and three lists; everything else asks the kind's descriptor. `src/game/Items/Relic` is the
smallest one there is and the one to copy. The example here is a **charm**: a little trinket the
ship can have any number of.

Decide first:

- **Slots or a list?** With `slots` above 0 the player moves its items between that many slots,
  and full means full. With 0 they are a list that only grows. **A list shows in the loadout by
  itself; slots don't:** the loadout has places for the backpack and the mounts, and a new kind's
  need theirs in `RunViews::writeLoadout`, `slotOf` in `lua_run_bindings.cpp` and
  `assets/screens/loadout.xml`.
- **One of each?** `oneOfEach` has the ship refuse a second, and loot and the shop leave out what
  it has.
- **Does it work by being held?** Then what it does is a trait, which its file says as a relic's
  does: `content::readTrait` reads it, and `traitOf` hands it out. Otherwise something in the game
  has to use it, as `TurretSystem` does turrets.

**1. The folder**, `src/game/Items/Charm`. Relic's three files, with every `Relic`, `relic` and
`RELIC` in them renamed, are a start that works (they bring an origin and a quality; take those
out if yours has neither):

- `Charm.h`: `class Charm` in `ms::inventory`, with `getId`, `setId`, `getName` and `getIcon`
  (nullptr without one). It is one item, copied around by value; what copies share goes behind a
  `shared_ptr`.
- `CharmType.h` and `CharmType.cpp`: its descriptor, `items::ItemType<inventory::Charm>`, with
  what its file says (`read`), its card (`describe`), what a saved run keeps of one (`save`,
  `restore`) and the plain facts (`info`). The top of `src/game/Items/ItemType.h` lists it all,
  and the parts only some kinds need.

**2. The three lists.** The name is the class's everywhere, and spells the rest: `"charm"` in
files, Lua and saves, `charms` for its folder and in a `loadout`.

- `src/game/Inventory/ItemKind.h`: `enum class ItemKind { Spell, Turret, Relic, Charm };`. At the
  end: saved shops hold the number.
- `src/game/Inventory/Item.h`: `TypeList<Spell, Turret, Relic, Charm>`, in the same order, and
  the `#include` of `Charm.h`.
- `src/game/Items/ItemTypes.h`: the `#include` of `CharmType.h`.

**3. The data:**

- its two colours in `assets/screens/look.json`, `"charm"` (the line) and `"charm-fill"` (behind
  it), or two for each of the `looks` its `info` lists;
- at least one item in `assets/entities/charms` (see Adding an item);
- a line in `assets/loot/shop.json`, `{ "any": "charm", "weight": 1 }`, and in the other tables
  that should drop them.

**4. Build it and run `MeteorShipTests`.** Whatever is missing is named:

| what is missing                          | what says so                                                       |
|------------------------------------------|--------------------------------------------------------------------|
| the enumerator, the class in `ItemTypes`, or the same order in both | the build: "ItemTypes must list a class for every ItemKind, of the same name and in the same order" |
| the `#include` in `ItemTypes.h`          | the build: "this item class has no ItemType: include its header in game/Items/ItemTypes.h" |
| a part of its descriptor                 | the build, with the part: "its ItemType needs: static inventory::ItemInfo describe(const T&)" |
| what the player reads about its slots    | the build: "its KindInfo has slots, so it needs noRoom (with {} for the item), noRoomButton and wrongSlot" |
| its colours                              | a test: `charm: ...theme().find(info.look)...`                      |
| its line in `shop.json`                  | a test: `charm: offered.contains(...)...`                           |
| its files                                | a test: `charm: !files.empty()`                                     |
| something in one of its files            | a test: `lucky_bolt wasn't loaded`; the `Skipping` line above it says why |

What the tests can't tell: whether it reads well. Look at its card, its row in the loadout and its
tab in the collection in the game, and say what its files hold here, in a section of its own.

## Enemies and Lua behavior trees

Enemies have `id`, `name`, a `sprite` asset name, a `behavior_tree` path to a
BehaviorTree.CPP XML file, and an optional `health` (default 30). Projectile hits subtract the
spell's `damage` from it, once per projectile per target, and the enemy is removed when it
reaches zero. The player ship's health is the `health` field in `assets/ships/player_ship.json`
(default 100). `"scale"` sizes an enemy (its sprite, outline and hitboxes together; 3 makes a
boss) and `"color": [r, g, b]` tints its sprite, so the same ship art can be several enemies.

How an enemy moves comes from its tree and three fields. `"parameters"` is an object handed
to every Lua node in its behavior tree as the `parameters` table (a node's own `parameters`
attribute in the XML is merged on top and wins), so one tree serves several enemies:
`scout.json`, `dart.json` and `splitter.json` all run `normal_enemy.xml`, each with its own
`speed` and `sight_range`. Only the Lua nodes read it. `"max_acceleration"` (px/s per second,
default 0) is how quickly steering turns its velocity towards the one the tree asks for; at 0
it jumps straight there, which also cancels knockback at once. `"drag"` (per second, default
0) bleeds speed away (velocity × e^(−drag × seconds)) so knockback fades: at 1.5 a pushed
enemy keeps about a fifth of its speed after a second.

To hurt something from Lua, use `ecs:damage(target, amount [, source [, damage_type]])`. It
works exactly like a projectile hit: the target flashes, plays its hit sound and triggers
`hit`, and `source` is credited with the kill (`last_attacker`, then the `killer` of the
`EntityDied` event). A projectile as the source counts as whoever fired it, so a spell hook
can pass `context.projectile_entity`. It returns `true` when the damage landed and `false`
when the target has no health, is already dead or invulnerable, or `amount` isn't above 0.
`damage_type` is a `DamageType` (reserved, see below).

```lua
-- in a spell's on_collision: 5 extra damage, credited to the shooter
context.world.ecs:damage(context.target_entity, 5, context.projectile_entity)
```

To set something on fire, use `ecs:burn(target, damage_per_second, seconds [, source])`: it takes a
hit of `DamageType.Fire` every half second until the fire is out. The hits are `ecs:damage`'s, but
show the `burn` effects instead of `hit`. Fires don't add up: what burns already burns on at the
higher damage, for the longer time. `ecs:has_burning(target)` says whether something is on fire, and
still does in an `on_kill` for what burnt to death.

To slow something down, use `ecs:slow(target, amount, seconds)`: 0.4 makes it 40% slower, and 1
freezes it. Everything it does goes at that pace: it moves, turns, thinks and reloads slower, and
frozen it does nothing at all; a shot flies slower and lives longer. What pushes a frozen enemy
shows once it can move again. Slows don't add up: the strongest there is counts, and when it ends
the next one. Anything that moves can be slowed, as far as its `"slow"` resistance lets it (below).
`ecs:has_slowed(target)` says whether something is, and `ecs:get_slowed(target).amount` by how much.

`ecs:get_health(entity)` reads and changes the numbers directly: `current`, `max`,
`last_attacker`, `heal(amount)`, `is_depleted()`, and `apply_damage(amount)`, which only
lowers `current` (no flash, no effects, nobody credited).

Enemies also take `contact_damage` (default 10), dealt to the player when they touch, and
`score` (default 10), the points the kill is worth. After a hit the player ignores damage for
`invulnerability_time` seconds (0.75 in `player_ship.json`) and is pushed away from the enemy.

An enemy can run Lua at three moments. Name the functions in a `behavior` object, from the
enemy's `script`:

```json
"script": "scripts/lua/enemies/behaviors.lua",
"behavior": { "on_spawn": "vary_health", "on_death": "split_on_death", "on_contact": "explode_on_contact" }
```

- `on_spawn` runs once it has been made, before its `spawn` effects: vary its stats, give it
  a material, spawn escorts.
- `on_death` runs when its health runs out, before its score, drops and `death` effects;
  `context.killer` is who killed it (nil when unknown).
- `on_contact` runs once when it starts touching the ship (`context.ship`). The usual
  `contact_damage` still applies every step of the touch; set it to 0 to leave that to the
  hook.
- `on_damage` runs before any damage lands on it, from any source. It gets a
  `DamageContext`: `amount` (after its resistances), `damage_type`, `critical`, `source`,
  and `health` (what it has left before this hit). Return a number to take that much
  instead: armour, a shield that soaks the first hits, a weak spot.

The ship takes an `on_damage` too, in `player_ship.json`'s own `behavior` (from its
`script`). That is the way to cheat death: return less than `context.health`.

```lua
-- one second life per run: the hit that would destroy the ship leaves it at 1 instead
function second_life(context)
    local state = context.world.ecs:state(context.entity)
    if context.amount >= context.health and not state.used_second_life then
        state.used_second_life = true
        effects.trigger("second_life", context.entity)
        return context.health - 1
    end
end
```

`ecs:set_on_damage(entity, function(context) ... end)` gives any entity one from Lua (a
shield spell, a boss phase), replacing the one it had; `nil` removes it. What the ship's pilot has
as its `on_damage` still runs after it.

Enemies and the ship (`player_ship.json`) can also resist damage types:
`"resistances": { "fire": 0.5, "explosion": 0 }` multiplies fire damage by 0.5 and makes it
immune to explosions; 2 would double it. Types not listed do full damage. Resistances apply
first, then `on_damage`.
`"slow"` in it says how much of what slows it does (`ecs:slow`): at 0.4 a freeze only makes it 40%
slower, as with the dreadnought, and at 0 nothing slows it.

An enemy's health bar shows over it once it is damaged. `"health_bar": false` hides it;
an object changes it: `{ "width": 80, "height": 6, "above": 48, "always": true,
"color": [220, 60, 60], "low_color": [255, 200, 0], "low_below": 0.5 }` (a boss bar, shown
even at full health). From Lua, `ecs:add_health_bar(entity)` gives any entity with health a
bar (`ecs:get_health_bar(entity)` then has the same fields: `visible`, `always`, `width`,
`height`, `above`, `low_below`, `color`, `low_color`, `background`).

An enemy that falls more than `far_distance` screens behind the camera (default 5, per axis)
comes back to just outside the view on the side it was on, so it keeps chasing and the wave
still needs it killed. `"when_far": "remove"` removes it instead, for enemies that may be
left behind.

The other three get an `EnemyContext` with `world` and `entity` too. `world:spawn_enemy(id, position)`
makes another enemy (at full health, facing the ship) and returns it, or nil for an unknown
id. Enemies spawned that way count for the wave like any other. `scripts/lua/enemies/behaviors.lua`
has three to use or copy: `vary_health`, `explode_on_contact` (a kamikaze) and
`split_on_death`. A hook that fails is switched off until F5; a `behavior` naming a function
the script doesn't define skips the enemy file at load, with the reason in the log.

An enemy can shoot: list turret ids in `turrets` (for example `["scout_blaster"]`) and set
`fire_range` in pixels (default 320). It fires each turret, loaded with that turret's
`spells`, at the player whenever it is on screen and within range. Shots never hurt the
shooter's own side, even after the shooter dies. Spells and turrets marked
`"enemy_only": true` are kept out of the player's inventory, mounts and shop.

A run starts with only the pilot's kit: its `loadout` (see Pilots), or for a pilot without
one, the spells and turrets marked `"starting": true` (the starter kit: `pulse_bolt`,
`knockback_modifier`, `pulse_turret`). Everything else is found as loot or bought in the
shop, and both pick by loot tier (see Loot tables): a new spell or turret shows up in play
through its `spawn` tiers (or a loot table naming it) and its `price`.

An enemy's behavior tree or Lua can also decide when and where it shoots. Set
`"auto_fire": false` to stop the automatic firing above and leave all of it to the
scripts (leave it on to add scripted shots on top). `ecs:get_enemy_weapons(entity)` gives
its turrets, numbered from 1:

- `turret_count()`, and `is_ready(i)`: off cooldown and not already asked to fire.
- `fire(i, angle)` asks turret `i` to fire at `angle` (radians, `math.atan(dy, dx)`) and
  returns whether it will. `fire_all(angle)` asks every ready turret and returns how
  many will. The shots leave later in the same step, from the enemy's position.
- `range` and `auto_fire` can be read and changed.

Scripted shots fire from off screen too; `context.world:is_on_screen(position [, margin])`
checks. `scripts/lua/enemies/weapons.lua` has a ready-made `fire_at_player` action that
does what auto fire does, plus `lead_speed` (aim where the player is going) and
`fire_range` / `on_screen_only` parameters. It returns `FAILURE` when it didn't fire, so
put it last in a `Sequence` or inside `ForceSuccess`:

```xml
<ForceSuccess>
  <LuaAction script="scripts/lua/enemies/weapons.lua" function="fire_at_player"
             parameters="json:{&quot;lead_speed&quot;:500}"
             bt_parameters="{bt_parameters}" bt_context="{bt_context}"/>
</ForceSuccess>
```

Your own function can do bursts, spirals or holding fire until it is behind the player:

```lua
-- fire turret 1 in a slow spin; each enemy keeps its own angle
function spin_fire(context, parameters)
    local ecs = context.world.ecs
    local state = ecs:state(context.entity)
    state.spin = ((state.spin or 0) + context.delta_time * 3) % (2 * math.pi)
    ecs:get_enemy_weapons(context.entity):fire(1, state.spin)
    return "SUCCESS"
end
```

An enemy's outline for bumping into things is `collision_shape`, a list of `[x, y]` points in
order around its edge, and what projectiles hit is `hitboxes`, a list of
`{ "x", "y", "w", "h" }` rectangles (`x`, `y` is the top-left corner). Both are in pixels from
the centre of the sprite before it turns, with the nose at negative `y`. The outline must not
cross itself. Leave either out and the sprite's rectangle is used. Enemies that look alike can
share both: `"shape": "jet_fighter"` takes them from `assets/shapes/jet_fighter.json`, a file
with just those two keys, and a key the enemy's own file gives replaces the shape's. Ship files
(`assets/ships`) read the same three keys, and F1 draws the result.

Enemies drop what their `loot` gives: the id of a loot table (see Loot tables), rolled on
each kill where the enemy died, with the enemy's `drop_chance` (0 to 1) in place of the
table's `chance` when it has one. The older form, a list of spell and turret ids, still
works: on a `drop_chance` roll one of them, picked evenly, is dropped. Drops blink and vanish
after 15 seconds; the enemy's `scrap` drops on every kill whatever its loot.

Spells, turrets and relics lying in space are picked up with **E**: when the ship is within
`interact_radius` of one, a "Press E to pick up ..." prompt and the item's card show next to
it (the closest one wins). A full inventory leaves it where it is.

In the inventory, hovering a slot shows the item's card with every stat it sets (and a
turret's spells). Items are moved by dragging: drop one on another slot to move it there
(swapping with what is there), or a spell on a turret to put it in the turret's first free
spell slot. Dragging an item away from the inventory throws it out: it glides off towards the
mouse and stays in space, exactly as it was (a spell keeps its uses left, a turret its spells),
until it is picked up again with E. The `throw_item` action plays on the thrown item.

Every kill also drops `scrap` (default 5), a gold diamond that drifts to the ship when it
comes close. How the ship collects is in `player_ship.json`:
`"pickups": { "radius": 30, "magnet_radius": 180, "magnet_speed": 420, "blink_time": 3,
"interact_radius": 70, "throw_speed": 360 }` (pixels and seconds; these are the defaults), so
an upgrade or a ship can reach further.

Scripts can lay out pickups of their own:
`world:spawn_pickup(sprite, position, on_collect [, { life = 15, magnetic = false, scale = 2, glow = 1.5, interact = false, label = "" }])`.
`on_collect(context)` runs when the ship flies over it, with `world`, `pickup`, `ship` and
`position`; return `false` to leave it lying there, anything else takes it. With
`interact = true` it waits for **E** instead, under a "Press E to pick up `label`" prompt
(`life = math.huge` keeps it around for good).

```lua
-- a health orb: heals 20 when the hull isn't full
world:spawn_pickup("Fire-projectile", position, function(context)
    local hull = context.world.ecs:get_health(context.ship)
    if hull.current >= hull.max then return false end
    hull:heal(20)
    effects.trigger("pickup", context.ship)
end, { magnetic = true })
```

Scrap is spent in the shop that opens after each cleared wave: it offers three random items
(bought turrets come with their usual `spells`), a hull repair and a reroll, and the next wave
waits until **NEXT WAVE** is pressed. An item costs its `price` in scrap (default 25 for spells,
80 for turrets, by quality for relics); `"price": -1` keeps it out of the shop. Bought items and pickups
only last for the run: Restart puts the pilot's kit back.

## Flying the ship

Each ship is a file in `assets/ships/`, named after its id (`player_ship.json`,
`interceptor.json`, `bulwark.json`); a pilot picks which one it flies (see Pilots below).
A ship file sets the built-in handling: `thrust` and `reverse_thrust` (W / S), `turn_rate`
(A / D, degrees per second) and `max_speed`, and `"color": [r, g, b]` tints its sprite.
`"name"` is what the pilot select screen calls it (its id, capitalised, without one). To
fly it your own way, name a Lua function as its `controller`, from the file's `script`:

```json
"script": "scripts/lua/ships/player.lua",
"controller": "fly_with_dash",
```

The controller runs once per simulation step in place of the built-in handling, with a
`ShipContext`: `world`, `entity` (the ship), `delta_time`, `fly_default()` (runs the built-in
handling, for controllers that add to it rather than replace it) and `forward()` (the way the
nose points, length 1). Read the player's controls with `controls.is_down("ability_1")` (the
actions in `src/game/Ship/Controls.h`, which Settings -> KEYBINDS changes), or any key with
`input.is_down("LShift")`: both are held for the world (see Input layers), so they are false
while the F12 console is open, a text field is typed into, or the press landed on a view;
and the handling numbers with `ecs:get_player(entity)` (`thrust`, `reverse_thrust`,
`turn_rate`, `max_speed`). Change the ship's `velocity` on its rigidbody and turn it with
`ecs:get_transform(entity):rotate(sf.degrees(angle))`; without `fly_default()` nothing caps the
speed. It doesn't run after the ship is destroyed.
`scripts/lua/ships/player.lua` is a working example: the built-in flying plus a dash on Left
Shift.

A controller that fails is switched off until F5, and the built-in handling flies the ship
meanwhile. A ship file whose `script`, `controller` or `lua` effect is broken still loads
without that part (the error is in the log), so a typo never leaves you without a ship.

## Pilots

A run starts with choosing a pilot (PLAY -> the pilot select screen). A pilot picks the
ship, makes it better or worse at things, can bring abilities on keys, hooks that react to
the run, its own controller and its own starting kit. Pilots are defined in Lua, in any file
in `scripts/lua/pilots/` (they all run when the game starts, in name order, and again on
F5); the select screen shows them in the order they were first defined.
`scripts/lua/pilots/pilots.lua` has three to start from:

```lua
pilots.define("vex", {
    name = "Vex",                         -- the id without one
    description = "Fast, fragile, and never where you aimed.",
    ship = "interceptor",                 -- assets/ships/interceptor.json (player_ship without one)
    portrait = "Pilot-Vex",               -- a sprite; the ship's sprite without one
    stats = { hull = 0.75, speed = 1.2, handling = 1.25, fire_rate = 1.1 },
    loadout = { turrets = { "repeater" }, spells = { "keen_edge", "ricochet_shard" } },
    abilities = {
        { name = "Blink", cooldown = 2.5, use = function(context) ... end }, -- on ABILITY 1
    },
    on_kill = function(context) ... end,
})
```

The portraits are 48x48 pixel art in `assets/sprites/Sheets/Pilots/`, two frames side by side
(eyes open, then a blink); `spritesheets_config.json` there names each sprite and sets how
often it blinks (`order_of_sprites`: many 0s, then a 1). Draw a new one at the same size,
with the bust running off the bottom edge: the select screen stands it on the bottom of its
panel, at the biggest whole-number scale that fits.

Everything but the id is optional, and `pilots.define` raises an error naming the pilot for
anything it can't use (a stat or an `on_` hook it doesn't know, a `loadout` list for no kind of
item, an ability without `use`). `locked = "Clear wave 5"` keeps the pilot locked in each save
file until an unlock rule says otherwise (see Unlocks).

**stats** multiply the ship's (1 = no change, 1.2 = 20% more):

| stat            | what it changes                                                          |
|-----------------|--------------------------------------------------------------------------|
| `hull`          | the ship's health                                                        |
| `speed`         | thrust, reverse thrust and top speed                                     |
| `handling`      | how fast it turns                                                        |
| `pickup_range`  | how far it picks things up, pulls them in, and reaches with E            |
| `magnet`        | how far it pulls scrap in, on top of that                                |
| `damage`        | what its shots, blasts and ramming deal                                  |
| `fire_rate`     | how fast its turrets' cast delay and recharge run out                    |
| `mana_recharge` | how fast its turrets' mana fills up                                      |
| `scrap_gain`    | scrap per piece picked up (fractions add up over the run)                |
| `bargain`       | how much less the shop asks, for everything: 10% at 1.1                  |

The first four go into what the ship is made of (`ecs:get_health(ship).max`,
`ecs:get_player(ship).max_speed`...), always worked out from the ship file's own values. A script
that changes those keeps its change when they are worked out again. The last four stay on the ship
as its `pilot_stats` and can change during the run: `ecs:get_pilot_stats(ship).fire_rate = 2`.

**loadout** is the kit the run starts with: turret ids (each with the spells its own file
gives it, onto the mounts in order), spell ids (into free slots) and `relics` ids. Without a
`loadout` the pilot gets what the item files mark `"starting": true`; with one, only what it lists
(an empty `loadout = {}` starts with nothing). Unknown and `enemy_only` ids are logged and left
out.

**abilities** each go on a key. Without a `key`, the abilities take the player's ABILITY 1
to ABILITY 4 controls in list order (Left Shift, Space, Q and R until the player changes
them in Settings -> KEYBINDS); a fifth one gets none. `key` fixes one key for it instead,
whatever the player's controls: a key name as in `sf.Keyboard.Key` (`"LShift"`, `"Space"`,
`"Q"`; also `sf.Keyboard.Key.Q`) or a mouse button (`"MouseRight"`, `"MouseExtra1"`).
Pressing the key runs `use(context)` once, if the ability is
ready, then it waits `cooldown` seconds. With a `duration`, `on_end(context)` runs that many
seconds later (for effects that last: a shield, a burst of fire rate), and the ability can't
be used again before then. `use` returning `false` means it wasn't used after all (nothing
to use it on), so it doesn't go on cooldown. Each use triggers the `"ability"` action on the
ship, for a sound or a flash in `actions.json`. The HUD shows each ability above the hull bar.

The `AbilityContext` has `world`, `ecs`, `entity` (the ship), `name`, `trait` (below), `position`
and `forward()` (the way the nose points), and `cooldown` and `duration`, which `use` may change
for this one use. `ecs:get_abilities(ship)` reaches them during the run, by name:
`names()`, `has(name)`, `is_ready(name)`, `remaining(name)` / `set_remaining(name, s)`,
`cooldown(name)` / `set_cooldown(name, s)` and `active(name)` (seconds until its `on_end`).

**Hooks** react to the run; each gets a `TraitContext` (`world`, `ecs`, `ship`, `trait`, and
`victim`, `wave`, `delta_time` or `event` where they apply):

| hook              | when                                                                     |
|-------------------|--------------------------------------------------------------------------|
| `on_start`        | the ship was made, at the start of a run (not when a saved run is carried on) |
| `on_kill`         | the ship killed an enemy (`victim`, still there to look at)              |
| `on_wave_started` | a wave began (`wave`)                                                    |
| `on_update`       | every step (`delta_time`), until the ship is lost: for what is always going on, or happens every so often |
| `on_deal_damage`  | the ship is about to deal damage, by a shot, a blast, a fire or ramming (a `DamageContext`, whose `entity` is the target and `source` the ship; return the amount to deal), before the target's own `on_damage` |
| `on_damage`       | like a ship's `on_damage` (a `DamageContext`; return the amount to take), after the ship file's own or the one `ecs:set_on_damage` gave it |
| `on_<event>`      | any other game event, whoever it is about, after the step it happened in: `on_scrap_picked_up`, `on_shop_opened`... with its fields in `event` (`context.event.amount`). The `events` table lists them |
| `controller`      | flies the ship in place of the ship file's controller (a `ShipContext`, see Flying the ship) |

`context.trait` is what the hook or ability belongs to (here the pilot): `id` (`"pilot:vex"`),
`strength` (1), `growth` (0; how much more its stats give than they did, set with
`context:grow(growth)`), and `state`, a table to keep things in for the rest of the run. The table is
saved with the run, so put only numbers, strings, booleans and tables of them in it:

```lua
on_kill = function(context)
    local state = context.trait.state
    state.streak = (state.streak or 0) + 1
end,
```

A hook or ability that fails is logged once and the run carries on.

## Save files

PLAY opens the five save files; each has three run slots. An empty slot starts a new run
(choosing a pilot first), a filled one carries on where it was last saved or is abandoned.
Files are under the game's save folder (`~/.local/share/MeteorShip/saves` on Linux):

```
saves/profile_<1..5>/profile.json   the save file: name, records, counters, the slots' cards
saves/profile_<1..5>/run_<1..3>.json  a run in progress
```

A deleted save file is moved into the `backups` folder next to `saves`, not removed.

Every file (these and `settings.json`) is `{"version": N, "data": {...}}`. When what a file
holds changes in a way an older file can't be read into, its version goes up and a migration
in `src/game/Saves/Migrations.cpp` brings older files along; a file nothing can bring up to
date (or a broken one) is moved into `backups` and the game goes on without it. Adding a
field needs no migration: a file that leaves it out gets its default.

**When a run is saved:** as it starts, when a wave is cleared (the shop opens), and when
the shop is closed. Quitting mid-wave and carrying on later starts from the last of those.
When the ship is lost the slot is emptied, and the save file keeps the run's records
(`bestScore`, `bestWave`, `runsLost`, its counters and its line in the run history; see Stats).

**What is saved:** the whole world, as every chunk filled so far and everything in it that
has a recipe, with its saved components (like an unloaded chunk, see Chunks): enemies, bodies,
and scrap and items lying in space, whether a chunk keeps them whole in memory or not. An enemy
or body a script made with `world:` and never made a member is saved too, with the chunk it lies
in (and is that chunk's member once the run is carried on). Then the ship (where it was, its
hull, how it flies, its pilot's `pilot_stats`, its abilities' cooldowns and its traits'
`state`), the inventory (spells with the uses they had left, turrets with their slots, aim and
mana), the reactor board, the score, scrap and counters, the waves, the shop's offers and the
run's random stream.
Things a recipe can't hold start over: a behavior tree halfway through, `ecs:state` tables, what a
script changed on a body after `make` (a body kind with `keep_whole` is made again from its kind
and seed), shots in flight, and pickups a script made with its own `on_collect`.

A spell, turret, relic or enemy whose definition is gone when a run is carried on is left out
(logged). What the save file has unlocked and found is kept in `profile.json` too (see Unlocks).
From Lua, `game.run_setup` says what the next run is (`pilot`, `profile` and
`slot`, numbered from 1 like the files, 0 for a run that isn't saved, and `resume`); set it
and change to the `"main"` scene to start or carry on a run.

### Making something savable (C++)

What you add decides where its saved data lives; each case is one step:

| What you are adding | What you do | Where it ends up |
|---|---|---|
| a kind of thing in the world (an enemy, a body, a pickup) | whatever makes it gives it an `ecs::Recipe` (its kind, id, seed and scale), and the components that change during play say `.save = true` in their mark | its chunk: in memory while the chunk is unloaded, then the run file |
| run state that isn't an entity | keep it in `run::CurrentRun` (`game/Run/CurrentRun.h`; a plain struct, a number, a map), which every new run starts afresh, and add a line to `run::RunSaver::listParts` | the run file's `parts` |
| a file of its own (like settings, a profile) | `engine::saves::File<T>` over a plain struct, with a `Format` in `Migrations.cpp` | that file |

```cpp
// a component: every public field is saved but the ones marked MS_NOT_SAVED
struct MS_COMPONENT_WITH(.save = true) Health {
    float current = 100.f;
    MS_NOT_SAVED bool dead = false; // a callback, a pointer, a cached value
};

// a run part: saved as it is, or through a getter and a setter
runParts.add("stats", stats)
    .add("shop", [this] { return shop.state(); }, [this](const run::Shop::State& saved) { shop.restore(saved); });
```

Every kind of thing is made in one place, whoever asks for it (a script's `spawn_*`, a structure's
piece, a chunk loaded again, a saved run): the world's `EntityMakers`
(`engine/Spatial/EntityMakers.h`). A new kind is a name in `world::recipe_kind`
(`game/World/Spawners.h`) and one `add`, in `EntityFactory::registerMakers` or next to the code
that makes it, as `world::bodyMaker` is:

```cpp
makers.add("mine", {
    // from a script, a structure or a save: the recipe says which one, where and how
    .make = [this](const EntityRecipe& recipe) { return layMine(recipe.id, recipe.position); },
    // only for a kind that needs more than its id, place, seed and size to be made again
    .dataOf = [](const SavedEntity& saved) { return boost::json::value(fuseOf(saved)); },
});
```

When it is made again, its saved components go on top (`saves::loadComponents`). The kind's name
is in the save files, so renaming one needs a migration.

A component that keeps only part of itself in its own way (abilities keep their time
left by name; their Lua functions come from the pilot again) gives itself `saveState()` and
`loadState(json)` (`engine/Saves/SavedFields.h`). Fields are saved by their C++ names, so renaming
one leaves older files without it (it gets its default) unless a migration renames it too.

## Unlocks

Each save file unlocks things as it goes. A pilot, turret, spell or relic is **locked** when its
definition has a `"locked"` hint (`locked = "..."` in `pilots.define`, `"locked": "..."` in a
spell's, turret's or relic's file): the text says how to unlock it, and the collection shows it. Until the
save file unlocks it, it never drops, the shop never offers it, and a locked pilot can't be
flown (the pilot select shows the hint in place of FLY). Things without a hint are open from
the start. A run without a save file (one started from Lua) has everything. Starting kits
(a pilot's `loadout`, `"starting"` items) are given whatever their locks.

When it is unlocked is up to Lua: **unlock rules**, in any file in `scripts/lua/unlocks/`
(`scripts/lua/unlocks/unlocks.lua` has the shipped ones):

```lua
unlocks.rule("pilot", "vex", function(save) return save.best_wave >= 5 end)
unlocks.rule("spell", "seeker_missile", function(save) return save:counter("kills.gunship") >= 10 end)
```

The game runs the rules of what a save file hasn't unlocked yet when a run starts, when the
ship kills an enemy, when a wave starts or is cleared, when the run is lost, and when the
pilot select or the collection opens; one that returns true unlocks its thing for good, and
the run shows "UNLOCKED spell: Seeker Missile" (and triggers the `"unlock"` action, a sound
in `actions.json`). A rule that fails is logged once and counts as not yet. A rule defined
again (F5) replaces the old one.

A rule's `save` (and `game.profile`, the save file of the run or the menus, nil without one)
is a **SaveFile**:

| field or method                 | what                                                         |
|---------------------------------|--------------------------------------------------------------|
| `name`                          | the save file's name                                         |
| `best_score`, `best_wave`       | best over every run (`best_wave`: most waves cleared in one) |
| `runs_started`, `runs_lost`, `play_time` | so far (play time in seconds)                       |
| `save:counter(name)`            | a counter, 0 when it was never counted: any of the game's (see Stats: `kills`, `kills.<enemy>`, `killed_by.<cause>`, `waves_cleared`, `deaths`, `scrap_collected`...), or one a script keeps |
| `save:add(name [, amount])`     | adds to a counter (1 by default) and returns it; kept with the save file |
| `save:unlock(kind, id)`         | unlocks it now (true when it was locked until now): `kind` is `"pilot"`, `"turret"`, `"spell"` or `"relic"` |
| `save:has_unlocked(kind, id)`   | whether the save file has unlocked it                        |
| `save:has_found(kind, id)`      | whether the player has had it in a run (picked up, bought, in the kit, flown) |

So a script can unlock things its own way, a boss's `on_death` for instance:
`if game.profile then game.profile:unlock("turret", "sweeper") end`.

**The collection** (COLLECTION on a save file's run slots) lists every pilot, turret,
spell and relic, a tab each, with how many are unlocked: locked ones as `???` (hover for the
hint), unlocked ones by name, marked found once the player has had them. Hovering an item shows
its card, a pilot its description.

## Stats

Every save file counts what happens in its runs, for its **RECORD** screen (RECORD on its run
slots), the **run report** when a ship is lost, unlock rules and Steam achievements. The game
keeps whole-number **counters** by name, twice: in the save file over all its runs, and in the
run itself (saved with it), which the report shows. A name with an id after a dot counts one
thing (`src/game/Saves/Stats.h` is the list):

| counter | what |
|---|---|
| `kills`, `kills.<enemy>` | enemies the ship destroyed, in all and by kind |
| `destroyed.<body>` | bodies the ship broke up (rocks), by kind |
| `deaths`, `deaths.<pilot>` | ships lost |
| `killed_by.<cause>` | what destroyed them: an enemy's id, a body's kind (`black_hole`), `unknown` or `self` |
| `runs.<pilot>`, `runs_abandoned` | runs started; runs given up from the run slots |
| `waves_cleared`, `waves_cleared.<pilot>` | waves cleared |
| `best_wave.<pilot>`, `best_score.<pilot>`, `best_kills`, `longest_run` | the best single runs (`longest_run` in seconds) |
| `time.<pilot>` | seconds flown |
| `scrap_collected`, `scrap_spent` | scrap picked up (after the pilot's `scrap_gain`) and spent |
| `items_bought`, `rerolls`, `repairs`, `items_picked_up` | the shop, and items picked up in space |
| `damage_dealt`, `damage_taken` | health the ship took from others, and lost (a hit counts at most the target's whole health) |
| `distance` | how far the ship flew, in world pixels (the screens count one as a metre) |

What destroyed the ship is what last damaged it: an enemy (or its shot, even once the enemy is
gone), a body (a black hole's horizon), or `unknown`. The save file also keeps the **last 40
runs** that ended (pilot, wave, score, kills, time, scrap, cause, date) for the RECORD's chart.

The **run report** tallies the run line by line (time, wave, score, scrap, damage, distance),
then scratches a mark for every kill, by kind, and stamps what destroyed the ship; a click,
Space, Enter or Escape shows it all at once. Each line and mark triggers the `"report_tick"`
action and the stamp `"report_stamp"` (sounds in `actions.json`). **RECORD** shows the save
file's numbers with a mark on the wall for every ship lost, every enemy kind with its kills
(those never killed as dark shapes), what destroyed the ships, the pilots, and the last runs
as bars (hover one for its file).

On the stats screens an enemy kind shows with its sprite and `"color"`, and a body kind by its
`name` and `icon` (see Bodies). Scripts can keep counters of their own with `save:add(name)`.

## Steam

The game runs with Steam when Steam is there and without it otherwise; nothing of Steam is
needed to build (STEAM.md says how to ship on Steam). Lua sees it as the `steam` table; every
call does nothing (returns false or nil) without Steam:

| call | what |
|---|---|
| `steam.available()` | whether the game runs with Steam |
| `steam.user_name()`, `steam.status()` | the player's Steam name; why Steam isn't there, or who it runs as |
| `steam.unlock(name)`, `steam.has_achievement(name)`, `steam.clear_achievement(name)` | achievements by their API names (clear: for testing) |
| `steam.progress(name, current, most)` | Steam's "3 / 10" notice for an achievement that counts up |
| `steam.set_stat(name, n)`, `steam.get_stat(name)`, `steam.add_stat(name [, n])` | Steam stats, whole numbers, by API name |
| `steam.presence(key, text)`, `steam.clear_presence()` | rich presence; `"status"` shows in the friends list (`scripts/lua/main.lua` sets it) |
| `steam.store()` | sends stats and achievements now (they go every few seconds anyway) |

**Achievements** are Lua rules, in any file in `scripts/lua/achievements/`
(`achievements.lua` has the shipped ones), checked like unlock rules (a run's start, kills,
waves, a lost run) against the save file being played:

```lua
achievements.define("GUNSHIP_HUNTER", function(save) return save:counter("kills.gunship") >= 25 end)
```

The name is the achievement's API name on the Steamworks site, where its title, text and icons
are set up; a rule whose achievement Steam already has isn't run again. Without Steam no rule
runs. The Steam overlay opening (Shift+Tab) pauses the run.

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
(default 0.4) when they fire. Every other sound is a `{ "sound": "name", "volume": 0.6 }`
effect on an action in `assets/effects/actions.json`: hits, explosions, deaths, pickups,
waves and the shop (see [SHADERS.md](SHADERS.md)). To give one enemy its own death sound,
list it in that enemy's `"effects": { "death": [...] }` (the list replaces the default, so
copy the explosion and light too if you want them). The old `death_sound` field is no
longer read. The master volume is the slider in Settings.

## Loot tables

What enemies, rocks, caches and the shop give comes from loot tables, one per file in
`assets/loot/` (named after its `id`):

```json
{
  "id": "heavy",
  "chance": 0.35,
  "rolls": 1,
  "tier": "source",
  "tier_offset": 0,
  "entries": [
    { "any": "spell", "weight": 4 },
    { "any": "spell", "type": "multicast", "weight": 1 },
    { "any": "turret", "weight": 0.4 },
    { "spell": "arc_lance", "weight": 1 },
    { "scrap": [8, 16], "weight": 1 },
    { "nothing": true, "weight": 2 },
    { "table": "raider", "weight": 1 }
  ]
}
```

A roll first takes `chance` (default 1) to drop anything at all, then picks `rolls` (default
1) lines by `weight` (default 1). A line is exactly one of: a `"spell"`, `"turret"` or `"relic"` by id,
`"any": "spell"` (optionally of one `"type"`: projectile, static_projectile, modifier,
material, other, multicast, utility), `"any": "turret"` or `"any": "relic"`, `"scrap"` (an amount or
`[least, most]`), `"nothing": true`, or another `"table"`'s roll.

**Tiers.** "Any" lines work like Noita's spawn levels. A roll happens at a tier from 0 to 6,
and every spell, turret and relic says at which tiers it turns up and how often against the others
there:

```json
"spawn": { "tiers": [2, 3, 4, 5], "weights": [1, 1, 1, 0.5] }
```

Without `spawn` it turns up at every tier, weight 1; `"spawn": false` (or no tiers) keeps it
out of "any" lines and the shop's picks, though a table can still name it. When nothing
fits the tier, the nearest tier below with something is used, then the nearest above.
`enemy_only` items never drop, nor does a relic the ship has already.

A table's `tier` says where its tier comes from:

| `tier`             | the tier                                                                 |
|--------------------|--------------------------------------------------------------------------|
| `"source"` (default) | what dropped it decides: a wave enemy and the shop the wave, a chunk's enemy, rock or cache how far it is from the start |
| `"wave"`           | 0 for waves 1-2, 1 for waves 3-4, ... up to 6                             |
| `"distance"`       | 0 for 0-1 chunks from the start, 1 for 2-3 chunks, ... up to 6            |
| `"highest"`        | the higher of the two                                                     |
| a number           | always that tier                                                          |

`tier_offset` is added on top (a boss's `2` drops two tiers better), within 0 to 6.

**Where tables are used.** An enemy's `loot` names one (see Enemies). The shop's offers come
from the table `shop` at the wave's tier (three different items it sells; without a `shop`
table, offers are picked evenly). Rocks name one as `loot` in their kind (see
`scripts/lua/bodies/rocks.lua`). From Lua:

- `world:spawn_loot(table, position [, { tier, life }])` rolls the table and leaves what it
  gave around `position` (a list of the new entities). The tier is the one for how far out
  `position` is, unless `tier` is given; the drops vanish after `life` seconds (15;
  `math.huge` keeps them).
- `chunk:spawn_loot(table, position)` in a chunk generator: the same, kept by the chunk and
  lying until collected.

What the tables name is checked when the game starts: an id that is no spell, turret, relic
or table, or names an `enemy_only` one, is logged, and that line never drops anything.

## Waves

`assets/waves/default.json` decides which enemies appear and when. It holds a list of
`waves`. Each wave has a `pause` (seconds of calm before it starts) and a list of `entries`:

```json
{ "enemy": "scout", "count": 6, "delay": 0, "interval": 0.4, "spawn": "edge" }
```

`enemy` is an enemy `id`, `delay` is the seconds after the wave starts, and `interval` is the
time between two spawns. `spawn` is `ring` (random points just outside the screen), `edge`
(along one side) or `formation` (a block just outside one side, all at once). These never
put enemies inside the view.

`spawn` can also name a Lua function from a `"script"` at the top of the wave file, which
says where each enemy appears. It gets a table: `enemy`, `index` and `count` (its place in the
entry, from 1), `side` (0-3, the entry's random side), `center` and `view_size` (the camera),
`ship` (its position, if any) and `world`; it returns an `sf.Vector2f`. If it fails, the
enemy appears on the ring. Unlike the patterns, it may put enemies anywhere, on screen too.

```lua
-- scripts/lua/waves.lua, with "script": "scripts/lua/waves.lua" and "spawn": "circle_ship"
function circle_ship(context)
    local angle = (context.index - 1) / context.count * 2 * math.pi
    local around = context.ship or context.center
    return around + sf.Vector2f(math.cos(angle), math.sin(angle)) * 500
end
```

The next wave starts once every enemy of this one is dead (or gone with `"when_far":
"remove"`). After the last wave the list starts again, with health multiplied by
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

## Game events

Scripts can listen for what happens in a run with `game.event_handler:on_<event>(function(event) ... end)`:

| event                   | fields                                  | when                                                   |
|-------------------------|-----------------------------------------|--------------------------------------------------------|
| `on_entity_damaged`     | `entity`, `source`, `projectile`, `amount`, `critical`, `damage_type`, `position`, `action` (`hit`, or `burn` for a fire's) | damage landed (shots, blasts, ramming, `ecs:damage`, `ecs:burn`) |
| `on_entity_died`        | `entity`, `killer`, `position`          | anything's health ran out                              |
| `on_player_died`        | `entity`                                | the ship was destroyed                                 |
| `on_enemy_spawned`      | `entity`, `position`                    | an enemy was made (a wave or `world:spawn_enemy`)      |
| `on_wave_started`       | `wave`                                  | a wave began (the first is 1)                          |
| `on_hit_detected`       | `first`, `second`                       | two hitboxes overlap, every step they do               |
| `on_remove_entity`      | `entity`                                | an entity is being removed                             |

Every action of [SHADERS.md](SHADERS.md) (Actions) is an event too, from `on_critical_hit`
to `on_shop_opened`; that table names them. `source` and `killer` are nil when nobody is
credited. Window input works the same way
(`on_key_pressed`, `on_mouse_button_pressed`... see `scripts/lua/main.lua`), for what no input
layer took (see Input layers).
`game.event_handler:on(name, fn)` does the same by name (`on("entity_died", fn)`), and the
`events` table lists every event Lua can listen to with its fields
(`events.entity_damaged` is `{"entity", "source", "amount", "critical"}`). Each call returns a
connection; `connection:disconnect()` stops it.

### Input layers

The keyboard and the mouse go through layers, top first, and a layer that takes an event keeps
it from the ones under it: the F12 console, then the views (a press on a node that takes the
mouse, a key a controller's `key(self, name)` returns `true` for, everything while a text field
is typed into), then layers scripts add, then the main scene's own keys (Escape, F1-F3, the
loadout, interact and map controls). What none of them takes goes to the `on_key_pressed`... listeners.
Under all of them is the world: the ship's controls and `input.is_down` read only what is held
for it, so a click on a button never fires the turrets, even while it is held, and nothing
counts while the console is open or the window is behind.

```lua
-- K for a log of your own, before the main scene's keys hear it
local layer = input.add_layer(function(name, event)
    if name == "key_pressed" and event.code == sf.Keyboard.Key.K then
        toggle_log()
        return true -- taken
    end
end)
input.remove_layer(layer)
```

The function gets each input event that reaches its layer as the listeners get it (`name` is
`"key_pressed"`, `"key_released"`, `"mouse_button_pressed"`, `"mouse_button_released"`,
`"mouse_moved"`, `"mouse_wheel_scrolled"` or `"text_entered"`). A press it takes is its own until
it is let go, so its release comes to it too. A second argument puts the layer elsewhere:
`"tools"` (over everything), `"ui"` (with the views), `"scripts"` (the default) or `"world"`. Layers
last until removed, or until F5 runs the scripts again. In C++ a layer is an
`engine::input::InputLayer` (`src/engine/Input/InputStack.h`) added to `game.getInput()`.

A new event in C++ is a small struct marked `MS_EVENT` next to the code that raises it
(`engine/Events/EventMark.h`); Lua hears it as `on_<name in snake_case>` with no other step.
An entity field that may be none gets `MS_LUA_MAYBE`, so Lua sees nil for it.

Events are queued during a simulation step and delivered after it, so by then the
entity may already be gone. For a reaction at the exact moment, with the entity still
there, give its action a `lua` effect (see [SHADERS.md](SHADERS.md), Actions: every action
is one of these events), or use the hooks on spells and enemies. Handlers a script
registers are dropped and registered again when F5 reruns it.

```lua
-- a running damage counter
local dealt = 0
game.event_handler:on_entity_damaged(function(event)
    dealt = dealt + event.amount
end)
game.event_handler:on_wave_started(function(event)
    log.info("wave " .. event.wave .. ", damage dealt so far: " .. dealt)
end)
```

## Chunks and spatial queries

The world is split into square chunks of 1024 px, with chunk `(0, 0)` at the origin and y
growing downwards. Chunks live in rings around the view, counted from the chunks the view
reaches into:

| Ring | Reach | What happens there |
|---|---|---|
| active | 1 more chunk on every side | simulated: things move, think, shoot and collide |
| load | 2 more | generated ahead of the player; their members are frozen (dormant) |
| unload | 3 more | a loaded chunk is unloaded only once it is past this ring |

A chunk that enters the load ring is queued and filled a couple per step, nearest first
(the ones already in the active ring at once). The first time, it is generated (see Chunk
generators). The entities a chunk generates are its *members*. When it is unloaded, its members
are stored as they were left, and loading the chunk again restores them instead of generating it
again, so a chunk is generated once per run. Enemies, bodies and scrap are stored as their
*recipe* (what made them: an enemy definition, a body kind with its seed and scale) and their
*saved components*, the ones whose C++ mark says `.save` (where it is and how it moves, its
health, what scrap is worth and how long it lies): an enemy is made again from its definition and
gets those back exactly, and its `on_spawn` runs again; its `ecs:state`, its behavior tree's progress and
whatever was done to it since (a script's `set_on_damage`, a slow) start over. A body is made again
by its kind's `make` from the same seed and scale, so it comes back the same, unless its kind says
`keep_whole`. Everything else
(items, script pickups, anything else a generator made a member) is stored whole and comes back exactly as it
was, the same entity with every component. Scrap and items that drop into space (loot, a thrown
item) become members of the chunk they land in, so they are frozen and stored with it too. The ring between "load" and "unload" keeps a chunk from
being stored and restored every time the ship crosses its edge.

A member of an active chunk that moves into another loaded chunk becomes a member of that
chunk: an enemy that gave chase belongs to wherever it got to, and is stored there.

Chunks can be grouped, for something that covers several of them (a station, a big body).
A group is in a ring as soon as any of its chunks is: touching its edge loads the whole
group, and wakes it all once one chunk of it is in the active ring, and it is stored only once
all of it is past the unload ring. So nothing in it is ever half awake, and pieces of it can
reach across chunk borders. A group's chunks are filled one after another, as soon as its
nearest chunk's turn comes. A group is a rectangle of at most 6 by 6 chunks, a chunk is in one
group at most, and groups last for the run. Everything awake in a group collides and is found by
queries as usual, even outside the active ring.

An entity stored whole stays alive, with no components at all, so handles to it (in `ecs:state`
tables, in hooks) still work when it comes back. Meanwhile `ecs:is_entity_alive(e)` is true
for it but every `has_<component>` is false, so check for the component you need rather
than only whether the entity is alive.

Collisions, hits, blasts, turret targeting and the queries below only see what is in an
active chunk, and projectiles that leave the active chunks are removed. Each active chunk
has its own quadtree; an entity that crosses a chunk border is in several of them, but every
query returns it once. F1 draws the chunks (see Debugging).

`world.spatial`:

| Call | Returns |
|---|---|
| `query(rect)` | the entities whose bounds overlap the `sf.FloatRect` |
| `query_radius(radius, position)` | the entities whose bounds overlap the circle |
| `query_all()` | everything indexed |
| `chunk_of(position)` | the chunk's `x, y` |
| `chunk_bounds(x, y)` | the chunk's `sf.FloatRect` |
| `is_active(position)` | whether that point is in an indexed chunk (the active ring, and the awake groups' rectangle) |
| `active_bounds` | the `sf.FloatRect` the active chunks cover |
| `chunk_size`, `active_chunk_count` | numbers |

`insert(entity, rect)`, `update(entity, rect)` and `remove(entity)` change the index by hand,
but only until the next step rebuilds it.

`world.chunks`:

| Call | Returns |
|---|---|
| `state_at(position)` | `"active"`, `"loaded"`, `"queued"`, or nil when that chunk is unloaded |
| `generator_at(position)` | the id of the generator that filled that chunk, or nil |
| `distance_at(position)` | how many chunks out it is from where the run started, as `min_distance` counts them |
| `home_of(entity)` | the `x, y` of the chunk it is a member of, or nil |
| `is_dormant(entity)` | whether it is frozen in a loaded chunk |
| `chunk_size`, `active_count`, `loaded_count`, `queued_count` | numbers |
| `add_member(entity)` | makes something made at any time a member of the chunk it is in, to be stored with it; false when that chunk isn't loaded or it is a member already |
| `structure_at(position)` | the id of the structure covering that chunk, or nil |
| `sector_count`, `structure_count` | sectors planned so far, and the structures in them |
| `add_group(x, y, width, height)` | makes those chunks a group; false when it is bigger than 6 by 6 or overlaps another group |
| `group_at(position)` | `x, y, width, height` of the group that chunk is in, or nil |
| `group_count` | how many groups there are |
| `stored_chunk_count`, `stored_whole_count`, `stored_recipe_count` | unloaded chunks kept in the store, the entities stored whole in them, and the enemies, scrap and bodies stored as recipes |

`ecs:for_each_<component>` also visits dormant entities. A script that does something to every
enemy, say, should skip `world.chunks:is_dormant(e)` ones, which are out of sight and frozen.

## Chunk generators

What lies out in space comes from chunk generators, `assets/chunks/*.json`. Each chunk is
generated with one of them, picked by weight from those that fit its distance from the chunk
the run starts in (counted in chunks, a diagonal step counting as one). A generator without
`generate` leaves its chunks empty; `open_space.json` is one, and its weight decides how
empty space is.

```json
{
  "id": "picket_post",
  "weight": 1.5,
  "min_distance": 2,
  "script": "scripts/lua/chunks/caches.lua",
  "generate": "picket_post"
}
```

| Field | Meaning |
|---|---|
| `id` | its name (use the file name) |
| `weight` | how often it is picked against the others that fit (default 1; 0 never) |
| `min_distance` | only this many chunks or more from the start (default 0) |
| `max_distance` | only this many chunks or fewer from the start (default -1: no limit) |
| `script`, `generate` | the Lua function that fills the chunk, given the chunk |

```lua
function picket_post(chunk)
    local center = chunk:random_point(240)
    for i = 1, 3 do
        chunk:spawn_scrap(8, center + sf.Vector2f(i * 20, 0))
    end
    chunk:spawn_enemy("picket", center)
end
```

The `chunk` it gets:

| Field or call | Meaning |
|---|---|
| `x`, `y`, `bounds`, `center`, `size` | where the chunk is |
| `distance` | chunks from where the run started |
| `generator`, `world` | this generator's id, and the world |
| `random_point([margin])` | a random point in the chunk, at least margin px from its edges |
| `spawn_enemy(id, position)` | an enemy that is a member of the chunk, or nil for an unknown id |
| `spawn_scrap(value, position)` | scrap that is a member of the chunk, lying there until collected |
| `spawn_body(kind, position [, options])` | a body that is a member of the chunk, or nil for an unknown kind (options as for `world:spawn_body`) |
| `add_member(entity)` | makes something made another way (`world:spawn_pickup`...) a member of the chunk; returns it |

The chunk's members are frozen while the chunk is only loaded, so a picket waits by its cache
until the ship comes near, and they are stored with the chunk when it unloads (see Chunks and spatial
queries). What the player killed or collected is simply not there any more. A chunk's
enemies never count towards clearing a wave, and are never brought back near the ship or
removed for being far away (`when_far`); the chunks look after them.

A generator runs once per chunk, in the chunk's own random stream: `math.random`,
`chunk:random_point` and whatever the spawned things roll are seeded from the run seed and the
chunk. So the same run seed makes the same chunks, whatever order the ship visits them in, and
generating doesn't change the run's other rolls. Spawn through `chunk:` (or `add_member` what you
made); a plain `world:spawn_enemy` here makes an ordinary enemy that the chunk knows nothing
about. Generated enemies run their `on_spawn` and
fire `on_enemy_spawned` like any other. The chunk is only usable during the call. New
generators show up on the next run (Restart); edits to their Lua with F5, for chunks generated
after that.

`world:spawn_scrap(value, position [, life])` makes scrap anywhere, gone after `life` seconds
(15 by default, `math.huge` to keep it until it is collected).

## Structures

Things too big for one chunk, an asteroid field or a station, are structures,
`assets/structures/*.json`. Above the chunks the world is split into sectors of 8 by 8 chunks,
and each sector is planned once per run, before any of its chunks loads. Its plan puts a
centre somewhere in the middle of the sector and picks a structure by weight from those that
fit that centre's distance from the start, like a chunk picks its generator. A structure
without `plan` leaves the sector empty; `empty_sector.json` is one, and its weight decides how
many sectors stay empty.

```json
{
  "id": "asteroid_field",
  "weight": 2,
  "min_distance": 2,
  "script": "scripts/lua/structures/asteroids.lua",
  "plan": "asteroid_field",
  "name": "Asteroid field",
  "map_icon": "rock",
  "map_color": [168, 152, 132]
}
```

| Field | Meaning |
|---|---|
| `id` | its name (use the file name) |
| `weight` | how often it is picked against the others that fit (default 1; 0 never) |
| `min_distance`, `max_distance` | chunks from the start to its centre, as for chunk generators |
| `script`, `plan` | the Lua function that lays it out, given the plan |
| `name` | what the map calls it once the ship has come across it (its id, prettified, without one) |
| `map_icon`, `map_color` | how the map draws it: `"rock"`, `"hole"` or another icon in `ICONS` (`scripts/lua/ui/parts/map_parts.lua`; a plain diamond for any other), in `[r, g, b]`, which also tints the ground it covers |

The plan function only says where the pieces go; nothing is made yet:

```lua
function wreck(plan)
    plan:body("asteroid", plan.center, { scale = 2 })
    for i = 1, 6 do
        plan:scrap(4, plan.center + sf.Vector2f(math.random(-300, 300), math.random(-300, 300)))
    end
    if plan.distance >= 5 then plan:enemy("warden", plan.center + sf.Vector2f(200, 0)) end
end
```

| Field or call | Meaning |
|---|---|
| `id`, `center`, `distance` | the structure's id, its centre, and chunks from the start to it |
| `reach` | px around the centre that pieces surely fit in (2048) |
| `piece_count` | how many pieces it has so far |
| `body(kind, position [, options])` | a body there; options as for `world:spawn_body`, but `seed` is picked for you. Returns the kind's table, for what the plan lays out around it (a black hole kind's `gravity(scale)`) |
| `enemy(id, position)` | an enemy there |
| `scrap(value, position)` | scrap lying there until collected |

A structure reaches at most two chunks around the chunk its centre is in, and never out of
its sector; pieces that would reach further are dropped. The chunks its pieces reach are its
footprint: they don't run a chunk generator, and each makes the pieces that lie in it when it
is first filled, as its members like anything a generator makes, so they are frozen, stored and
restored the same way. A footprint of more than one chunk is a chunk group, so the whole
structure loads and wakes at once. A plan runs in its sector's own random stream: the same run
seed lays out the same structures. New structures show up on the next run (Restart).

## Bodies

Bodies are the things lying in space that aren't ships or enemies: rocks, black holes, and
whatever else a script comes up with. Each kind is defined in Lua, with `bodies.define(id, kind)`,
and every file in `scripts/lua/bodies/` runs when a run starts (any other script may define kinds
too). The kind's `make` function builds a body out of components; the game only supplies the parts
(see Body parts) and makes, saves and remakes bodies. `scripts/lua/bodies/rocks.lua` and
`black_holes.lua` are the shipped kinds, each a small Lua function turning settings into a kind,
so a new rock or hole is a few lines of settings.

```lua
bodies.define("beacon", {
    radius = 24,                 -- px at scale 1: how far it reaches, for structures' chunks
    effects = { death = { { sound = "explosion", volume = 0.4 } } },
    make = function(body)
        local ecs, e = body.ecs, body.entity
        local shape = sf.VertexArray.new(sf.PrimitiveType.TriangleFan)
        for i = 0, 5 do
            local a = i / 6 * 2 * math.pi
            shape:append(sf.Vertex.new(sf.Vector2f(math.cos(a), math.sin(a)) * 24 * body.scale, sf.Color(90, 220, 255)))
        end
        local drawable = ecs:add_drawable(e)
        drawable:set_vertices(shape)
        drawable.glow = 1.5
        ecs:add_hitbox(e):add_rectangle(OBB2D.new(sf.FloatRect(sf.Vector2f(-20, -20), sf.Vector2f(40, 40))))
        ecs:add_bounding_box(e)
        local health = ecs:add_health(e)
        health.max, health.current = 40, 40
    end,
    on_death = function(body)
        body.world:spawn_scrap(10, body.position)
    end,
})
```

| Field | Meaning |
|---|---|
| `make(body)` | builds it (required); see below |
| `radius` | px at scale 1 that it reaches (default 32), for which chunks a structure's piece covers |
| `on_death(body)` | when its health runs out, before its `death` effects; `body.killer` is who did it (nil when unknown) |
| `effects` | its own effects by action, as an enemy's JSON `"effects"` but written as Lua tables; they replace `actions.json`'s for it |
| `keep_whole` | stored whole with its chunk, every component, instead of as a recipe made again from its kind (for a body scripts change, such as a black hole that grows); a saved run on disk still makes it again from its kind and seed (see Save files) |
| `name` | what the stats screens call it (its id, prettified, without one) |
| `icon`, `icon_color` | how the stats screens draw it: `"rock"`, `"hole"` or a sprite's name, in `{r, g, b}` (a dashed `?` without). The map shows a `"hole"` as a dark ring and any other body as a rock, in the same colour |

Anything else in the table is the kind's own (the shipped black holes keep `gravity(scale)` and
`resize(ecs, entity, radius)` there). `bodies.kinds[id]` is the kind, `kind.id` its name.
Defining an id again replaces the kind, so F5 picks up changes to `make` for bodies made after it.

Before `make` runs, the body already has a Transform (where it was put, turned by `rotation`),
a Rigidbody (`velocity`, `spin`) and a Body (`kind`, `scale`, `seed`, `keep_whole`). `make` runs
with `math.random` drawing from the body's own seed, so the same seed makes the same body: a rock's
outline comes out the same when its chunk makes it again. What `make` gets (and `on_death`):

| Field | Meaning |
|---|---|
| `entity`, `world`, `ecs` | the body, and where it is |
| `kind`, `scale`, `seed` | what it is made from; `seed` is a whole number, the same each time |
| `position` | where it is |
| `killer` | `on_death`: who killed it, or nil |

After `make` the `spawn` action runs on it. A `make` that raises an error is logged once and the
body isn't made.

`world:spawn_body(kind, position [, options])` makes one anywhere and returns it (nil for an unknown
kind, or when `make` failed). The options are all optional: `scale` (default 1), `rotation`
(degrees), `velocity` (an `sf.Vector2f`, px/s), `spin` (degrees per second) and `seed` (0, the
default, picks one; `body.seed` gives the same body again). It isn't a member of any chunk unless
a chunk makes it or `world.chunks:add_member(entity)` makes it one.

### Body parts

Besides the usual components (drawable, collision_shape, hitbox, bounding_box, health, light,
`effects.material`...), these are made for bodies. Each has `ecs:add_<name>`, `get_`, `has_` and
`remove_`:

| Component | What it does |
|---|---|
| `immovable` | moves for nobody when things collide: the ship and enemies bump off it, as off a rock. Two immovable things push each other apart |
| `gravity_well` | pulls everything around it: `strength` (px/s² at `radius`), `radius` (px, the body's own size), `reach` (px; nothing further out is pulled, and it fades out over the last quarter), `enemies_only` (nothing but enemies feels it), `falloff` (default 1). `pull_at(distance)` and `orbit_speed(distance)` (how fast something that far out must fly across the line to the centre to circle it). `GravityWell.new()` makes one to compute with |
| `horizon` | makes its gravity well's radius an event horizon: whatever crosses it is swallowed |
| `gravity_lens` | bends the stars behind its gravity well: `radius` (where a star right behind would show as a ring) and `reach` (where the bending stops), both in well radii, and `shader` (default `gravitational_lens`, SHADERS.md) |
| `body` | `kind`, `scale`, `seed` (read only) and `keep_whole` |

`drawable.layer` sets the draw order: lower layers are drawn first, under higher ones (0 by
default). A black hole's picture sits at -1, under the ships.

`tint` (`time_left`, `color`, `glow`) draws a drawable in one colour for a while, glowing at least
`glow` (the hit flash); `blink` (`time_left`, `alpha`, `rate`) makes it blink. Both go away when
their time is up: `ecs:add_tint(target).time_left = 0.5`.

**The pull.** At `d` px from the centre it is `strength * (radius / d) ^ falloff`, no stronger inside
the radius. With `falloff` 1 (gravity in a flat world) it is felt far out, and a circle round it
takes the same speed at every distance; with 2 it is only felt close in. The ship's thrust is
320 px/s², so it can't get away from where the pull is stronger than that. Ships, enemies, shots,
rocks and thrown items all fall alike (an enemy fights it with its `max_acceleration`, and one
steering with none just holds its course); gravity wells themselves aren't pulled, and nothing
frozen in a dormant chunk is.

**Swallowing.** Whatever comes closer than a horizon's radius is swallowed: the `swallow` action
runs on it (with the hole's own `swallow` effects first; listeners hear `on_swallowed` with `hole`), then a
ship or an enemy takes `Gravity` damage of more than its health, even right after a hit, and dies as
usual (score, loot, game over); anything else (a shot, a rock, scrap, an item) is removed. A
resistance of 0 to `Gravity` makes an enemy safe.

**The shipped black holes** (`black_hole`, `quasar`, `starved_hole`): a `gravity_well`, a `horizon`, a
`gravity_lens`, and a square picture drawn by the `black_hole` shader (SHADERS.md) whose look is its
settings' `look` uniforms; the Transform's scale is the horizon in px, so the picture is drawn in
horizon radii. `assets/structures/black_hole.json` puts one in a sector now and then, with rocks
circling it. A hole that grows with every meal:

```lua
game.event_handler:on_swallowed(function(event)
    local ecs = game.world.ecs
    local hole = event.hole
    if not hole or not ecs:is_entity_alive(hole) then return end
    local kind = bodies.kinds[ecs:get_body(hole).kind]
    if kind and kind.resize then
        kind.resize(ecs, hole, math.min(ecs:get_gravity_well(hole).radius * 1.03, 160))
    end
end)
```

## Units and errors

Velocity is in pixels per second and the engine applies delta time when it moves things, so
never multiply a velocity by `delta_time`. Use `delta_time` only when you change a position or
a timer yourself.

A Lua error never closes the game. It is written once to `logs/game.log` in the save folder
(`%LOCALAPPDATA%\MeteorShip` on Windows): a failing behavior node returns `FAILURE`, a failing
spell hook, utility spell, turret hook or `lua` action effect is switched off after its first
error (F5 switches it back on), and a definition file whose JSON, script or Lua function is
broken is skipped at load time.

## Per-entity state

`ecs:state(entity)` is a table that belongs to one entity: put a script's own values for it
there (a heading, a cooldown, how many bounces are left) instead of a table keyed by entity.
It is made on first use, kept across F5, and dropped when the entity is removed, however
that happens, so there is nothing to clean up. Every script sees the same table for an
entity, so give keys a clear name (`dash_cooldown`, not `t`). `scripts/lua/enemies/scout.lua`
keeps each scout's wander heading this way.

```lua
local state = ecs:state(context.entity)
state.shots_fired = (state.shots_fired or 0) + 1
```

## Component references

`ecs:get_<component>(entity)` and `ecs:add_<component>(entity)` return a reference that looks
the component up again on every access, so it is always safe to use, and safe to keep. If the
entity has died or lost the component, using the reference raises a Lua error;
`ref:is_valid()` checks first. `ecs:add_<component>(entity)` on an entity that already has
that component returns the one it has, unchanged; it never resets it to the defaults.

Values are returned as copies: vectors, rectangles, angles, colors, vertices and `sf.Sprite`s,
whether read from a field or returned by a method. `body.velocity = v` works, but
`body.velocity.x = 5` only changes the copy. The same goes for `hitbox:get_rectangle(i)`,
`layout:get_mount(i)` and `vertices:get_vertex(i)`; write them back with `set_rectangle(i,
rect)`, `set_mount(i, offset)` and `set_vertex(i, vertex)`.

`drawable:sprite()` and `drawable:vertices()` give the live animated sprite and vertex array
(nil when the drawable has none). Like component references they are found again on every
use, so they are safe to keep, and `is_valid()` says whether they still exist.
`behavior_tree.tree` is the tree itself, which stays usable after its enemy is gone.

Entity IDs are opaque handles; never do arithmetic on them. `ecs:destroy_entity(e)` queues the
removal, which happens after the current step. Any hook, behavior node or `for_each_<component>`
callback may spawn, add, remove or destroy: the engine runs Lua outside the loops that walk
the components.

## Debugging

F1 shows hitbox outlines and a panel with frame, step, AI (behavior tree) and chunk generation times,
entity, enemy, projectile, chunk and quadtree node counts, and the number of logged errors. It frames the
active chunks in cyan with their quadtree nodes in red, and tags each one on screen with its coordinates,
state, generator (or structure), how many members it has and how many entities are indexed in it. The panel
also counts planned sectors and their structures, stored chunks, the entities stored whole and the ones stored as recipes, with the least memory those take (the components
themselves, not what they point to). The chunk map in the top right outlines chunk groups in yellow and shows every chunk around the view by
state: active, loaded, queued, stored (unloaded, stored as it was left) or never loaded; the white frame is the
view and the white dot the chunk the run started in. F2 cycles what the screen shows: the
final image, the scene without post-processing, the glow buffer, and the bloom alone. F12 opens a console with the latest
log lines. Lua typed into it runs in the shared globals (not inside a script's environment),
so you can inspect or change things live, for example `game.world.ecs:alive_count()`. Up and Down recall earlier
commands, and Escape or F12 closes it.

Every run writes `Run seed N` to game.log. Spawns, drops, the shop, turret shuffles, spread, crits and
`math.random` in scripts all draw from that seed, so putting N into `gameplay.seed` in
settings.json (under `data`) makes the following runs roll the same way (0 means a new seed each run).
`math.randomseed(n)` in a script reseeds the same generator.

## Reserved

These are read or listed but do nothing yet: the `language` setting. In
settings.json, `window.fullscreen: true` opens the game fullscreen at the desktop resolution
on the next start, and `audio.master_volume` is the Settings slider.
