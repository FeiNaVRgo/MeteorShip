-- Mine Layer (assets/entities/relics/mine_layer.json): a mine behind the ship every few seconds, while
-- there is an enemy on screen. It is the spell drift_mine's.

local EVERY = 8   -- s
local DAMAGE = 28 -- as drift_mine.json says
local BEHIND = 40 -- px

function lay(context)
    local state, ecs = context.trait.state, context.ecs
    state.wait = math.max(0, (state.wait or EVERY) - context.delta_time)
    if state.wait > 0 then return end
    local transform = ecs:get_transform(context.ship)
    if not context.world:nearest_enemy(transform.position) then return end
    state.wait = EVERY
    local nose = transform.rotation:as_radians()
    local at = transform.position - sf.Vector2f(math.sin(nose), -math.cos(nose)) * BEHIND
    local mine = context.world:cast("drift_mine", context.ship, at, at + sf.Vector2f(1, 0))
    if mine then ecs:get_damage_amount(mine).amount = DAMAGE * context.trait.strength end
end
