-- Test fixture for tests/ScriptTests.cpp: a function for a "lua" action effect, which
-- gets (entity, x, y, action) like every action effect.
function describe_hit(entity, x, y, action)
    return string.format("%s %d at %g,%g", action, entity, x, y)
end
