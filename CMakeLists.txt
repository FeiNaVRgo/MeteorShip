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
# the UI's view files (assets/screens/*.xml); BehaviorTree.CPP brings it along already
find_package(tinyxml2 CONFIG REQUIRED)

# ---- Sources ----
# src/engine: what any game built on this engine could use: the ECS, rendering, physics,
#             chunks and spatial index, audio, the Lua runtime and sf.* bindings, the UI kit.
#             Namespace ms::engine. It never uses anything from src/game.
# src/game:   MeteorShip itself: its components and systems, content, inventory, scenes,
#             the Game class and the Lua API that scripts use. Namespace ms; it names engine
#             things as engine::... (engine::World, engine::ecs::Entity).
# Includes start at src/ and say which side they come from: "engine/ECS/World.h",
# "game/Inventory/Spell.h". The check_engine_includes target stops the build when an
# engine file includes anything from src/game.
file(GLOB_RECURSE ENGINE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/engine/*.cpp")
file(GLOB_RECURSE ENGINE_INCLUDE CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/engine/*.h")
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/game/*.cpp")
file(GLOB_RECURSE GAME_INCLUDE CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/game/*.h")
# The Lua binding files are the heaviest to compile (up to ~2.8 GB of RAM each); a parallel
# build that lands on several at once can run the machine out of memory. With Ninja, at most
# METEORSHIP_LUA_BINDING_JOBS of them compile at a time, whatever -j says; everything else
# keeps building in parallel around them.
set(METEORSHIP_LUA_BINDING_JOBS 2 CACHE STRING "How many Lua binding files may compile at once (Ninja)")
file(GLOB_RECURSE LUA_BINDING_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/src/engine/LuaBindings/*.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/LuaBindings/*.cpp")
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
# and so do the drawing pieces under it and Nuklear itself (its vertex conversion was the UI's
# biggest cost in a Debug build).
option(METEORSHIP_OPTIMIZE_LUA_GLUE "Compile the Lua binding files with -Og in Debug builds" ON)
if(METEORSHIP_OPTIMIZE_LUA_GLUE)
    set_property(SOURCE ${LUA_BINDING_SOURCES} "${CMAKE_CURRENT_LIST_DIR}/src/game/BTNodes/LuaBehaviorNode.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Stage.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Model.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Layout.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Paint.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Css.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Node.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/UiHudData.cpp" "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/UiDraw.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/engine/nuklear_impl.cpp"
            APPEND PROPERTY COMPILE_OPTIONS "$<$<CONFIG:Debug>:-Og>")
endif()

# DataPath.cpp is built into each executable instead: METEORSHIP_DATA_DIR differs between them
set(DATA_PATH_SOURCE "${CMAKE_CURRENT_LIST_DIR}/src/engine/Utility/DataPath.cpp")
list(FILTER ENGINE_SOURCES EXCLUDE REGEX "/src/engine/Utility/DataPath\\.cpp$")

# A static library (libMeteorShipEngine.a): compiled once, and each executable that links
# it (the game, the unit tests) takes only the engine objects it uses.
add_library(MeteorShipEngine STATIC ${ENGINE_INCLUDE} ${ENGINE_SOURCES})
target_include_directories(MeteorShipEngine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_options(MeteorShipEngine PUBLIC -freflection)

# Runs on every build (it only reads the engine's files) and fails it when engine code
# includes game code, so the engine stays usable without src/game.
add_custom_target(check_engine_includes
        COMMAND ${CMAKE_COMMAND} "-DENGINE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/src/engine"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckEngineIncludes.cmake"
        VERBATIM)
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
        nuklear
        BT::behaviortree_cpp
        unofficial::lua::lua
        sol2::sol2
        tinyxml2::tinyxml2
        # dlopen, for the Steamworks library (engine/Platform/Steam.cpp)
        ${CMAKE_DL_LIBS}
)

if(OpenCL_FOUND)
    target_link_libraries(MeteorShipEngine PUBLIC OpenCL::OpenCL)
    target_compile_definitions(MeteorShipEngine PUBLIC METEORSHIP_HAS_OPENCL)
else()
    message(STATUS "OpenCL not found: collision detection will run on the CPU only")
endif()

# The UI's views (UI_SCREENS.md): the scene graph, its look and fonts, and the ui.* Lua that
# controllers use. A library of its own, so the game, the tests and the UI editor share it.
set(VIEW_SOURCES
        "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Css.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Graphics.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Layout.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Model.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Node.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Paint.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/Stage.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/Graph/ViewFile.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/UiDraw.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/UI/UiToolkit.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/src/game/LuaBindings/lua_ui_bindings.cpp")
list(REMOVE_ITEM GAME_SOURCES ${VIEW_SOURCES})
add_library(MeteorShipViews STATIC ${VIEW_SOURCES})
target_link_libraries(MeteorShipViews PUBLIC MeteorShipEngine)

add_executable(${PROJECT_NAME}
        "${CMAKE_CURRENT_LIST_DIR}/main.cpp"
        ${GAME_INCLUDE}
        ${GAME_SOURCES}
        "${DATA_PATH_SOURCE}"
)
target_link_libraries(${PROJECT_NAME} PRIVATE MeteorShipViews MeteorShipEngine)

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
            "${CMAKE_CURRENT_LIST_DIR}/src/game/SceneLogic/Waves.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/SceneLogic/Shop.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Scripting/Pilots.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/SceneLogic/Saves/Profiles.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/SceneLogic/Loot.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/SceneLogic/Saves/Unlocks.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Scripting/Unlocks.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/SceneLogic/Saves/Stats.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/game/Scripting/Achievements.cpp"
            # the UI editor's view documents and attribute list (tests/UiEditorTests.cpp)
            "${CMAKE_CURRENT_LIST_DIR}/tools/ui_editor/ViewDocument.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/tools/ui_editor/Attributes.cpp"
            "${DATA_PATH_SOURCE}"
    )
    target_link_libraries(MeteorShipTests PRIVATE MeteorShipViews MeteorShipEngine)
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
# files. Its own panels are Dear ImGui; the preview is the game's own stage, fonts and Lua.
option(METEORSHIP_BUILD_UI_EDITOR "Build the UI editor (MeteorShipUiEditor)" ON)
if(METEORSHIP_BUILD_UI_EDITOR)
    find_package(imgui CONFIG REQUIRED)
    file(GLOB UI_EDITOR_SOURCES CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_LIST_DIR}/tools/ui_editor/*.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/tools/ui_editor/*.h")
    add_executable(MeteorShipUiEditor ${UI_EDITOR_SOURCES} "${DATA_PATH_SOURCE}")
    target_link_libraries(MeteorShipUiEditor PRIVATE MeteorShipViews MeteorShipEngine imgui::imgui)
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
# The game finds its data through utility::dataPath (src/Utility/DataPath.h), never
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
