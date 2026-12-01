-- Test fixture for tests/ShipTests.cpp: a ship controller that does nothing.
function fly(context)
end

-- on_damage for tests/data/ships/shielded.json: halves every hit
function soak(context)
    return context.amount / 2
end
