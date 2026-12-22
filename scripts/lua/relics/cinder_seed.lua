-- Cinder Seed (assets/entities/relics/cinder_seed.json): its damage grows with every kill.

local START = 5  -- % damage it gives by itself, as its file says
local EACH = 0.1 -- % more for each kill
local MOST = 40  -- % more, at the most

-- (what it grew is kept with the run, and grows with its strength as its stats do)
function feed(context)
    context:grow(math.min(context.trait.growth + EACH / START, MOST / START))
end
