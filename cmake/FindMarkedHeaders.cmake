# Run by the find_marked_headers target (see CMakeLists.txt) on every build, with
# -DSOURCE_DIR=<src/> and -DOUTPUT=<header to write>. Writes an #include for every header
# under engine/ and game/ that marks a component (MS_COMPONENT, MS_COMPONENT_WITH) or a Lua
# helper (MS_LUA_HELPERS), so the component registry sees them all and nobody keeps a
# list. The header is rewritten only when the list changes; otherwise nothing that
# includes it rebuilds.
file(GLOB_RECURSE headers RELATIVE "${SOURCE_DIR}" "${SOURCE_DIR}/engine/*.h" "${SOURCE_DIR}/game/*.h")
list(SORT headers)
set(text "// Made by cmake/FindMarkedHeaders.cmake: every header with a component or Lua helper mark.\n")
foreach(header IN LISTS headers)
    # a use of a mark: not the #define of one, nor one in a comment
    file(STRINGS "${SOURCE_DIR}/${header}" uses REGEX "^[^/#]*MS_(COMPONENT|COMPONENT_WITH|LUA_HELPERS)([^A-Z_]|$)")
    if(uses)
        string(APPEND text "#include \"${header}\"\n")
    endif()
endforeach()
set(old "")
if(EXISTS "${OUTPUT}")
    file(READ "${OUTPUT}" old)
endif()
if(NOT old STREQUAL text)
    file(WRITE "${OUTPUT}" "${text}")
endif()
