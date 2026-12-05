# Run by the check_engine_includes target (see CMakeLists.txt) with -DENGINE_DIR=<src/engine>.
# The engine must build without the game, so no engine file may include a game header.
# Every project include starts at src/, so a game one reads "game/..."; "../" could reach
# around that, so it is refused too.
file(GLOB_RECURSE engine_files "${ENGINE_DIR}/*.h" "${ENGINE_DIR}/*.cpp")
set(offenders "")
foreach(engine_file IN LISTS engine_files)
    file(STRINGS "${engine_file}" bad_lines REGEX "^[ \t]*#[ \t]*include[ \t]*[\"<](game/|\\.\\./)")
    foreach(line IN LISTS bad_lines)
        file(RELATIVE_PATH shown "${ENGINE_DIR}/../.." "${engine_file}")
        string(STRIP "${line}" line)
        list(APPEND offenders "  ${shown}: ${line}")
    endforeach()
endforeach()
if(offenders)
    list(JOIN offenders "\n" listing)
    message(FATAL_ERROR "src/engine must not include src/game, but:\n${listing}")
endif()
