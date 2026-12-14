cmake_minimum_required(VERSION 4.0.2)
project(MeteorShip LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# C++26 reflection currently needs GCC 16+ (on every platform).
# macOS: Apple's clang won't work, install GCC via Homebrew and configure with it,
#        e.g. -DCMAKE_CXX_COMPILER=g++-16
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS 16)
    message(FATAL_ERROR "This project requires GCC 16+ for C++26 reflection, found ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
endif()

# ---- Dependencies ----
# OpenCL is optional: without it collision runs on the CPU only (see OpenCLCollisionDetector)
find_package(OpenCL)
find_package(glad CONFIG REQUIRED)
find_package(SFML COMPONENTS Network Graphics Window Audio System CONFIG REQUIRED)
find_package(boost_json CONFIG REQUIRED)
find_package(boost_signals2 CONFIG REQUIRED)
find_package(unofficial-nuklear CONFIG REQUIRED)
find_package(behaviortree_cpp CONFIG REQUIRED)
find_package(unofficial-lua CONFIG REQUIRED)
find_package(sol2 CONFIG REQUIRED)
# the UI's view files (assets/screens/*.xml, src/ui); BehaviorTree.CPP brings it along already
find_package(tinyxml2 CONFIG REQUIRED)

# ---- Sources ----
# src/engine: what any game built on this engine could use, a folder per subsystem: Core
#             (log, maths, reflection), Files, Saves, Assets, ECS, Physics, Spatial (chunks,
#             sectors, the spatial index), Graphics, Behavior (behavior trees), Scripting (the
#             Lua runtime and sf.* bindings), Audio, Events, Platform. A subsystem's components
#             and systems sit with it. Namespace ms::engine. It uses nothing from src/ui or src/game.
# src/ui:     the UI library: views (XML + a stylesheet + Lua controllers) in a scene graph,
#             drawn with Nuklear in the look a look file gives (UI_SCREENS.md), and the F12
#             console. Namespace ms::ui. It uses the engine, never src/game.
# src/game:   MeteorShip itself, a folder per feature: Content (definitions, the entity
#             factory), Ship, Combat, Enemies, Inventory, World, Drawing, Run (waves, loot, the
#             shop), Saves, Pilots, Scenes, Screens and Lua (the core of the API scripts use).
#             A feature's components, systems and Lua bindings sit with it. The Game class is
#             at the top. Namespace ms; it names the others as engine::... and ui::...
#             (engine::World, ui::graph::Stage).
# Inside each part a namespace follows its folder (engine/Physics is ms::engine::physics,
# game/Combat is ms::combat, ui/Nuklear is ms::ui::nuklear); only engine::World, engine::Event
# and engine::log (logging) are kept short, being used everywhere.
# Includes start at src/ and say which part they come from: "engine/ECS/World.h",
# "ui/Graph/Stage.h", "game/Inventory/Spell.h". The check_*_includes targets stop the build
# when a part includes one it must not (engine <- ui <- game; the UI editor uses engine and
# ui only), so each stays usable without the ones above it.
file(GLOB_RECURSE ENGINE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/engine/*.cpp")
file(GLOB_RECURSE ENGINE_INCLUDE CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/engine/*.h")
file(GLOB_RECURSE UI_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/ui/*.cpp")
file(GLOB_RECURSE UI_INCLUDE CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/ui/*.h")
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/game/*.cpp")
file(GLOB_RECURSE GAME_INCLUDE CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/game/*.h")
# The Lua binding files are the heaviest to compile (up to ~2.8 GB of RAM each); a parallel
# build that lands on several at once can run the machine out of memory. With Ninja, at most
# METEORSHIP_LUA_BINDING_JOBS of them compile at a time, whatever -j says; everything else
# keeps building in parallel around them. A binding file is named for it, *_bindings.cpp,
# wherever it sits next to what it binds.
set(METEORSHIP_LUA_BINDING_JOBS 2 CACHE STRING "How many Lua binding files may compile at once (Ninja)")
file(GLOB_RECURSE LUA_BINDING_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/*_bindings.cpp")

# Marked components (engine/ECS/ComponentMark.h) get their Lua bindings from the component
# registry (engine/Scripting/ComponentRegistry.h), with no list of them anywhere:
#  - find_marked_headers runs on every build and writes generated/game/Lua/marked_headers.h,
#    an #include for each header that marks a component or a Lua helper
#    (cmake/FindMarkedHeaders.cmake); it is rewritten only when that list changes;
#  - the registry's work is split over METEORSHIP_COMPONENT_SHARDS binding files (each
#    component costs a few hundred MB to compile), made here, plus
#    generated/game/Lua/marked_component_shards.h, which runs them all.
set(METEORSHIP_COMPONENT_SHARDS 6 CACHE STRING "How many files the marked components' Lua bindings are split over")
set(GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(MARKED_HEADERS "${GENERATED_DIR}/game/Lua/marked_headers.h")
add_custom_target(find_marked_headers
        COMMAND ${CMAKE_COMMAND} "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/src" "-DOUTPUT=${MARKED_HEADERS}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/FindMarkedHeaders.cmake"
        BYPRODUCTS "${MARKED_HEADERS}"
        VERBATIM)
set(COMPONENT_SHARD_SOURCES "")
set(shard_declarations "")
set(shard_calls "")
math(EXPR last_shard "${METEORSHIP_COMPONENT_SHARDS} - 1")
foreach(shard RANGE ${last_shard})
    set(shard_source "${GENERATED_DIR}/game/Lua/lua_marked_components_${shard}_bindings.cpp")
    file(CONFIGURE OUTPUT "${shard_source}" CONTENT
"// Made by CMakeLists.txt: shard ${shard} of ${METEORSHIP_COMPONENT_SHARDS} of the marked components' Lua bindings.
#include \"game/Lua/marked_component_shard.h\"

namespace ms::lua {
    void lua_marked_components_${shard}_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType, sol::table& types) {
        bind_marked_shard<${shard}, ${METEORSHIP_COMPONENT_SHARDS}>(lua, ecsType, types);
    }
}
")
    list(APPEND COMPONENT_SHARD_SOURCES "${shard_source}")
    string(APPEND shard_declarations "    void lua_marked_components_${shard}_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType, sol::table& types);\n")
    string(APPEND shard_calls "        lua_marked_components_${shard}_bind(lua, ecsType, types);\n")
endforeach()
file(CONFIGURE OUTPUT "${GENERATED_DIR}/game/Lua/marked_component_shards.h" CONTENT
"// Made by CMakeLists.txt: runs every shard of the marked components' Lua bindings.
#pragma once

#include <sol/sol.hpp>

#include \"engine/ECS/ECS.h\"

namespace ms::lua {
${shard_declarations}
    // every marked component's Lua type and ecs:get_/add_/... functions; the types also
    // go in the `components` table, by their C++ names
    inline void lua_marked_components_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType) {
        sol::table types = lua.create_named_table(\"components\");
${shard_calls}    }
}
")
list(APPEND LUA_BINDING_SOURCES ${COMPONENT_SHARD_SOURCES})
if(CMAKE_VERSION VERSION_GREATER_EQUAL 4.2)
    set_property(GLOBAL APPEND PROPERTY JOB_POOLS lua_bindings=${METEORSHIP_LUA_BINDING_JOBS})
    set_source_files_properties(${LUA_BINDING_SOURCES} PROPERTIES JOB_POOL_COMPILE lua_bindings)
else()
    message(STATUS "CMake ${CMAKE_VERSION} can't limit single files (needs 4.2): Lua bindings compile without a limit")
endif()

# In a Debug build the Lua glue (the binding files and the behavior tree's Lua nodes)
# compiles with -Og. Unoptimized, every call between Lua and C++ goes through dozens of
# sol2 template layers (~10 us each), and the enemies' behavior trees make thousands a
# second: a fight with 20 enemies took 7.3 ms a frame with -Og against 10.3 ms without
# (debug build, 2026-12-09). -Og stays debuggable and compiles no slower than -O0.
# The UI's scene graph (UI_SCREENS.md) joins them: it binds, lays out and draws every frame,
# and so do the drawing pieces under it, the game's HUD readings and Nuklear itself (its
# vertex conversion was the UI's biggest cost in a Debug build).
option(METEORSHIP_OPTIMIZE_LUA_GLUE "Compile the Lua binding files with -Og in Debug builds" ON)
if(METEORSHIP_OPTIMIZE_LUA_GLUE)
    set_property(SOURCE ${LUA_BINDING_SOURCES} "${CMAKE_CURRENT_LIST_DIR}/src/game/Enemies/Behavior/LuaBehaviorNode.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/ui/Graph/Stage.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/ui/Graph/Model.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/ui/Graph/Layout.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/ui/Graph/Paint.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/ui/Graph/Css.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/ui/Graph/Node.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/ui/Graph/Theme.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/ui/Draw.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Screens/UiHudData.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/ui/Nuklear/nuklear_impl.cpp"
            APPEND PROPERTY COMPILE_OPTIONS "$<$<CONFIG:Debug>:-Og>")
endif()

# DataPath.cpp is built into each executable instead: METEORSHIP_DATA_DIR differs between them
set(DATA_PATH_SOURCE "${CMAKE_CURRENT_LIST_DIR}/src/engine/Files/DataPath.cpp")
list(FILTER ENGINE_SOURCES EXCLUDE REGEX "/src/engine/Files/DataPath\\.cpp$")

# Each check runs on every build (it only reads the files) and fails the build when the part
# includes one it must not.
function(meteorship_check_includes target folder forbidden)
    add_custom_target(${target}
            COMMAND ${CMAKE_COMMAND} "-DLAYER_DIR=${CMAKE_CURRENT_SOURCE_DIR}/${folder}" "-DLAYER_NAME=${folder}"
                    "-DFORBIDDEN=${forbidden}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckLayerIncludes.cmake"
            VERBATIM)
endfunction()

# Static libraries (libMeteorShipEngine.a, libMeteorShipUi.a): compiled once, and each
# executable that links them (the game, the unit tests, the UI editor) takes only the objects
# it uses. Static on purpose: every third-party library is linked statically (vcpkg's
# x64-linux), and a shared library would carry its own copy of Lua, SFML and glad next to
# the game's.
add_library(MeteorShipEngine STATIC ${ENGINE_INCLUDE} ${ENGINE_SOURCES})
target_include_directories(MeteorShipEngine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_options(MeteorShipEngine PUBLIC -freflection)
meteorship_check_includes(check_engine_includes src/engine "game,ui")
add_dependencies(MeteorShipEngine check_engine_includes)

target_compile_definitions(MeteorShipEngine PUBLIC
        # Match BehaviorTree.CPP's expected-lite ABI when its headers are used with C++26.
        nsel_CONFIG_SELECT_EXPECTED=1
)

target_link_libraries(MeteorShipEngine PUBLIC
        glad::glad
        SFML::Network SFML::Graphics SFML::Window SFML::Audio SFML::System
        Boost::json
        Boost::signals2
        BT::behaviortree_cpp
        unofficial::lua::lua
        sol2::sol2
        # dlopen, for the Steamworks library (engine/Platform/Steam.cpp)
        ${CMAKE_DL_LIBS}
)

if(OpenCL_FOUND)
    target_link_libraries(MeteorShipEngine PUBLIC OpenCL::OpenCL)
    target_compile_definitions(MeteorShipEngine PUBLIC METEORSHIP_HAS_OPENCL)
else()
    message(STATUS "OpenCL not found: collision detection will run on the CPU only")
endif()

# The UI library (src/ui, UI_SCREENS.md): the game, the tests and the UI editor share it.
add_library(MeteorShipUi STATIC ${UI_INCLUDE} ${UI_SOURCES})
target_link_libraries(MeteorShipUi PUBLIC MeteorShipEngine nuklear tinyxml2::tinyxml2)
meteorship_check_includes(check_ui_includes src/ui "game")
add_dependencies(MeteorShipUi check_ui_includes)

add_executable(${PROJECT_NAME}
        "${CMAKE_CURRENT_LIST_DIR}/main.cpp"
        ${GAME_INCLUDE}
        ${GAME_SOURCES}
        ${COMPONENT_SHARD_SOURCES}
        "${DATA_PATH_SOURCE}"
)
target_link_libraries(${PROJECT_NAME} PRIVATE MeteorShipUi MeteorShipEngine)
target_include_directories(${PROJECT_NAME} PRIVATE "${GENERATED_DIR}")
add_dependencies(${PROJECT_NAME} find_marked_headers)

# Steam (engine/Platform/Steam.h, STEAM.md): nothing of it is needed to build. The game's
# app id goes into the two files that start Steam only, so changing it rebuilds just them.
# 0 while developing: Steam then takes the id from a steam_appid.txt in the working folder,
# and a game started without Steam isn't handed over to Steam.
set(METEORSHIP_STEAM_APP_ID 0 CACHE STRING "The game's Steam app id (0 while developing)")
set_property(SOURCE "${CMAKE_CURRENT_LIST_DIR}/main.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/game/Game.cpp"
        APPEND PROPERTY COMPILE_DEFINITIONS "METEORSHIP_STEAM_APP_ID=${METEORSHIP_STEAM_APP_ID}")

# ---- Unit tests (run with ctest, or the MeteorShipTests target in CLion) ----
option(METEORSHIP_BUILD_TESTS "Build the unit tests" ON)
if(METEORSHIP_BUILD_TESTS)
    enable_testing()
    file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/tests/*.cpp")
    # The engine (already compiled) and the game code under test. Game code that needs a
    # running Game (a window, a World) stays out; tests/EngineStubs.cpp stands in for the
    # few calls into game systems that these files make.
    add_executable(MeteorShipTests
            ${TEST_SOURCES}
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Content/ActionTable.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Content/DefinitionLoader.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Content/Look.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Inventory/Inventory.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Inventory/ItemInfo.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Inventory/Payload.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Inventory/Spell.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Inventory/Turret.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Run/Waves.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Run/Shop.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Pilots/Pilots.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Saves/Profiles.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Run/Loot.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Saves/Unlocks.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Saves/UnlockRules.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Saves/Stats.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Saves/Achievements.cpp"
            # the UI editor's view documents and attribute list (tests/UiEditorTests.cpp)
            "${CMAKE_CURRENT_LIST_DIR}/tools/ui_editor/ViewDocument.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/tools/ui_editor/Attributes.cpp"
            "${DATA_PATH_SOURCE}"
    )
    target_link_libraries(MeteorShipTests PRIVATE MeteorShipUi MeteorShipEngine)
    target_include_directories(MeteorShipTests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/tools")
    # the tests read the OpenCL kernel straight from the source folder
    target_compile_definitions(MeteorShipTests PRIVATE METEORSHIP_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME MeteorShipTests COMMAND MeteorShipTests)
    if(WIN32)
        add_custom_command(TARGET MeteorShipTests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E
                $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:MeteorShipTests>>,copy,true>
                $<TARGET_RUNTIME_DLLS:MeteorShipTests>
                $<TARGET_FILE_DIR:MeteorShipTests>
                COMMAND_EXPAND_LISTS
        )
    endif()
endif()

# ---- The UI editor (tools/ui_editor, UI_SCREENS.md): views edited with a live preview ----
# A tool for making the game, not part of it: it reads and writes the source folder's view
# files. Its own panels are Dear ImGui; the preview is the ui library's stage, in the look and
# with the Lua controllers of the game's data folder. It uses engine and ui, never src/game.
option(METEORSHIP_BUILD_UI_EDITOR "Build the UI editor (MeteorShipUiEditor)" ON)
if(METEORSHIP_BUILD_UI_EDITOR)
    find_package(imgui CONFIG REQUIRED)
    file(GLOB UI_EDITOR_SOURCES CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_LIST_DIR}/tools/ui_editor/*.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/tools/ui_editor/*.h")
    add_executable(MeteorShipUiEditor ${UI_EDITOR_SOURCES} "${DATA_PATH_SOURCE}")
    target_link_libraries(MeteorShipUiEditor PRIVATE MeteorShipUi MeteorShipEngine imgui::imgui)
    meteorship_check_includes(check_ui_editor_includes tools/ui_editor "game")
    add_dependencies(MeteorShipUiEditor check_ui_editor_includes)
    target_include_directories(MeteorShipUiEditor PRIVATE "${CMAKE_CURRENT_LIST_DIR}/tools")
    # always the source folder: the files it edits are the ones in git
    target_compile_definitions(MeteorShipUiEditor PRIVATE METEORSHIP_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    if(WIN32)
        add_custom_command(TARGET MeteorShipUiEditor POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E
                $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:MeteorShipUiEditor>>,copy,true>
                $<TARGET_RUNTIME_DLLS:MeteorShipUiEditor>
                $<TARGET_FILE_DIR:MeteorShipUiEditor>
                COMMAND_EXPAND_LISTS
        )
    endif()
endif()

# ---- Runtime libraries: make the exe runnable outside the IDE ----
if(WIN32)
    # 1) Copy every dependent DLL (SFML, Lua, Boost, ...) next to the exe.
    #    The IF() skips the command when there is nothing to copy.
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E
            $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:${PROJECT_NAME}>>,copy,true>
            $<TARGET_RUNTIME_DLLS:${PROJECT_NAME}>
            $<TARGET_FILE_DIR:${PROJECT_NAME}>
            COMMAND_EXPAND_LISTS
    )

    # 2) Copy the MinGW runtime DLLs. The vcpkg DLLs depend on them too, so they
    #    must stay shared (do NOT link the runtime statically with a dynamic triplet).
    get_filename_component(MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(RUNTIME_DLL libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
        if(EXISTS "${MINGW_BIN_DIR}/${RUNTIME_DLL}")
            add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${MINGW_BIN_DIR}/${RUNTIME_DLL}"
                    $<TARGET_FILE_DIR:${PROJECT_NAME}>
            )
        endif()
    endforeach()
elseif(APPLE)
    # Look for bundled .dylib files next to the executable.
    set_target_properties(${PROJECT_NAME} PROPERTIES
            BUILD_RPATH "@executable_path"
            INSTALL_RPATH "@executable_path"
    )
else()
    # Linux: look for bundled .so files next to the executable.
    set_target_properties(${PROJECT_NAME} PROPERTIES
            BUILD_RPATH_USE_ORIGIN ON
            INSTALL_RPATH "$ORIGIN"
    )
endif()

# ---- Game data ----
# The game finds its data through engine::files::dataPath (src/engine/Files/DataPath.h), never
# through the working directory. With this option on it reads assets, scripts and
# BTreeXML straight from this source folder, so an edited script shows up with F5
# (hot reload) without rebuilding. Turn it off for a build you hand out: the game then
# reads the copies made next to the exe below.
option(METEORSHIP_DATA_FROM_SOURCE "Read game data from the source folder (for development)" ON)
if(METEORSHIP_DATA_FROM_SOURCE)
    target_compile_definitions(${PROJECT_NAME} PRIVATE METEORSHIP_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
endif()

# Copies next to the exe, so the build folder runs on its own. Only changed files are copied.
add_custom_target(copy_assets
        COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different ${CMAKE_CURRENT_LIST_DIR}/assets ${CMAKE_CURRENT_BINARY_DIR}/assets
)
add_custom_target(copy_scripts
        COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different ${CMAKE_CURRENT_LIST_DIR}/scripts ${CMAKE_CURRENT_BINARY_DIR}/scripts
)
add_custom_target(copy_behavior
        COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different ${CMAKE_CURRENT_LIST_DIR}/BTreeXML ${CMAKE_CURRENT_BINARY_DIR}/BTreeXML
)
add_dependencies(${PROJECT_NAME} copy_assets copy_scripts copy_behavior)
