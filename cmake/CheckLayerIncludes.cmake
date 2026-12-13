# Run by the check_*_includes targets (see CMakeLists.txt) with -DLAYER_DIR=<folder>,
# -DLAYER_NAME=<how to call it> and -DFORBIDDEN=<top folders under src/ it must not include,
# separated by commas>. The layers stand on each other in one direction only:
# engine <- ui <- game, and the UI editor uses engine and ui but not the game. Every project
# include starts at src/ (or tools/), so a game one reads "game/..."; "../" could reach around
# that, so it is refused too.
string(REPLACE "," "|" forbidden "${FORBIDDEN}")
file(GLOB_RECURSE layer_files "${LAYER_DIR}/*.h" "${LAYER_DIR}/*.cpp")
set(offenders "")
foreach(layer_file IN LISTS layer_files)
    file(STRINGS "${layer_file}" bad_lines REGEX "^[ \t]*#[ \t]*include[ \t]*[\"<]((${forbidden})/|\\.\\./)")
    foreach(line IN LISTS bad_lines)
        file(RELATIVE_PATH shown "${LAYER_DIR}/../.." "${layer_file}")
        string(STRIP "${line}" line)
        list(APPEND offenders "  ${shown}: ${line}")
    endforeach()
endforeach()
if(offenders)
    list(JOIN offenders "\n" listing)
    message(FATAL_ERROR "${LAYER_NAME} must not include ${FORBIDDEN}, but:\n${listing}")
endif()
