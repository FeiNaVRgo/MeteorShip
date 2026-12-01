-- Test fixture for tests/ScriptTests.cpp: a script that borrows a module's function.
local module = require("turrets.targeting")
function module_kind()
    return type(module)
end
function has_borrowed()
    return type(module.target_weakest)
end
