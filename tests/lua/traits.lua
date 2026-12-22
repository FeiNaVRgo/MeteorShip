-- Test fixture for tests/TraitTests.cpp: what an item's hooks and ability do. What they saw is
-- kept in `pilots`, which every script shares.
local seen = { heard = 0 }
if pilots then pilots.seen = seen end

-- on_kill: counts in the trait's own table
function count(context)
    local trait = context.trait
    trait.state.kills = (trait.state.kills or 0) + 1
    seen.last = trait.id .. " " .. trait.strength .. " " .. trait.state.kills
    if context.victim == nil or context.event ~= nil then error("wrong context") end
end

-- on_shop_opened: any game event, with its fields as a table
function hear(context)
    if context.event.wave == 4 and context.victim == nil then seen.heard = seen.heard + 1 end
end

function soften(context)
    if context.trait.id ~= "" then return context.amount / 2 end
end

-- used the first time only
function vent(context)
    if context.trait.state.vented then return false end
    context.trait.state.vented = true
end

function vent_end(context) end
