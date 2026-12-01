-- Hooks for the enemies in assets/entities/enemies. Every enemy file that names a
-- function here has "script": "scripts/lua/enemies/hostiles.lua".

-- kamikaze darts: ram the ship for 25 and blow up (dart.json, "contact_damage": 0)
explode_on_contact = require("enemies.behaviors").explode_on_contact

------------------------------------------------------------------------------------------
-- Splitter: bursts into three darts when destroyed

function burst_into_darts(context)
    local world = context.world
    local position = world.ecs:get_transform(context.entity).position
    for i = 0, 2 do
        local angle = i / 3 * 2 * math.pi
        world:spawn_enemy("dart", position + sf.Vector2f(math.cos(angle), math.sin(angle)) * 26)
    end
end

------------------------------------------------------------------------------------------
-- Warden: a shield soaks the first 60 damage. Electric damage goes straight through.

local SHIELD = 60

function warden_spawn(context)
    context.world.ecs:state(context.entity).shield = SHIELD
    effects.material(context.entity, "pulse", { uniforms = { color = { 0.4, 0.7, 1.0 }, speed = 4, amount = 0.45 } })
end

function warden_shield(context)
    local ecs = context.world.ecs
    local state = ecs:state(context.entity)
    local shield = state.shield or 0
    if shield <= 0 or context.damage_type == ComponentDamageType.Electric then return end
    local soaked = math.min(shield, context.amount)
    state.shield = shield - soaked
    if state.shield <= 0 then
        -- the shield breaks: its look goes, with a crackle
        effects.clear(context.entity)
        local at = ecs:get_transform(context.entity).position
        effects.flash(at.x, at.y, { color = { 120, 180, 255 }, radius = 160, intensity = 2, duration = 0.3 })
        effects.sound("hit", 0.7)
    end
    return context.amount - soaked
end

------------------------------------------------------------------------------------------
-- Dreadnought (the boss): an entrance, and a second phase at half health that calls
-- in an escort of darts

function dreadnought_spawn(context)
    effects.screen("chromatic", { duration = 1.2, uniforms = { strength = 0.01 } })
    effects.sound("wave", 1)
    effects.material(context.entity, "pulse", { uniforms = { color = { 1.0, 0.3, 0.25 }, speed = 2, amount = 0.25 } })
end

function dreadnought_damage(context)
    local world = context.world
    local ecs = world.ecs
    local state = ecs:state(context.entity)
    local health = ecs:get_health(context.entity)
    if not state.enraged and context.health - context.amount <= health.max / 2 then
        state.enraged = true
        local at = ecs:get_transform(context.entity).position
        effects.screen("shockwave", { follow = context.entity, duration = 1, uniforms = { strength = 0.04, size = 0.4 } })
        effects.material(context.entity, "pulse", { uniforms = { color = { 1.0, 0.1, 0.05 }, speed = 7, amount = 0.45 } })
        for i = 0, 3 do
            local angle = i / 4 * 2 * math.pi
            world:spawn_enemy("dart", at + sf.Vector2f(math.cos(angle), math.sin(angle)) * 90)
        end
    end
end
