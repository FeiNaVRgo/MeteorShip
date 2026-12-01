-- Test fixture for tests/ScriptTests.cpp: defines the same name as env_b.lua, which
-- must not clash because every script runs in its own environment.
function which_script()
    return "a"
end

function fails_on_purpose()
    error("this function fails on purpose")
end
