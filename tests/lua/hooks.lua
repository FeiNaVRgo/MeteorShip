-- Test fixture for tests/LuaHookTests.cpp: a function that says it was called, then fails.
function fails_after_noting()
    note()
    error("on purpose")
end
