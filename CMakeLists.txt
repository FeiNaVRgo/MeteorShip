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

# ---- Sources ----
file(GLOB_RECURSE PROJECT_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
file(GLOB_RECURSE PROJECT_INCLUDE CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/src/*.h")

add_executable(${PROJECT_NAME}
        "${CMAKE_CURRENT_LIST_DIR}/main.cpp"
        ${PROJECT_INCLUDE}
        ${PROJECT_SOURCES}
)

target_include_directories(${PROJECT_NAME} PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_options(${PROJECT_NAME} PRIVATE -freflection)

target_compile_definitions(${PROJECT_NAME} PRIVATE
        # Match BehaviorTree.CPP's expected-lite ABI when its headers are used with C++26.
        nsel_CONFIG_SELECT_EXPECTED=1
)

target_link_libraries(${PROJECT_NAME} PRIVATE
        glad::glad
        SFML::Network SFML::Graphics SFML::Window SFML::Audio SFML::System
        Boost::json
        Boost::signals2
        nuklear
        BT::behaviortree_cpp
        unofficial::lua::lua
        sol2::sol2
)

if(OpenCL_FOUND)
    target_link_libraries(${PROJECT_NAME} PRIVATE OpenCL::OpenCL)
    target_compile_definitions(${PROJECT_NAME} PRIVATE METEORSHIP_HAS_OPENCL)
else()
    message(STATUS "OpenCL not found: collision detection will run on the CPU only")
endif()

# ---- Unit tests (run with ctest, or the MeteorShipTests target in CLion) ----
option(METEORSHIP_BUILD_TESTS "Build the unit tests" ON)
if(METEORSHIP_BUILD_TESTS)
    enable_testing()
    file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/tests/*.cpp")
    # The game code under test. Code that needs a running Game (a window, a World) stays
    # out; tests/EngineStubs.cpp stands in for the few engine calls these files make.
    add_executable(MeteorShipTests
            ${TEST_SOURCES}
            "${CMAKE_CURRENT_LIST_DIR}/src/Content/ActionTable.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Content/DefinitionLoader.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Content/Look.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Graphics/ShaderUniforms.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Inventory/Inventory.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Inventory/ItemInfo.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Inventory/Payload.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Inventory/Spell.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Inventory/Turret.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/SceneLogic/Waves.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/SceneLogic/Shop.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Scripting/ScriptManager.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Systems/Physics/OpenCLCollisionDetector.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Systems/Spatial/ChunkMap.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Systems/Spatial/SectorMap.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Utility/AssetManager.cpp"
            "${CMAKE_CURRENT_LIST_DIR}/src/Utility/DataPath.cpp"
    )
    target_include_directories(MeteorShipTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_compile_options(MeteorShipTests PRIVATE -freflection)
    target_link_libraries(MeteorShipTests PRIVATE
            BT::behaviortree_cpp
            Boost::json Boost::signals2
            glad::glad
            SFML::Graphics SFML::Window SFML::System
            unofficial::lua::lua sol2::sol2)
    # the tests read the OpenCL kernel straight from the source folder
    target_compile_definitions(MeteorShipTests PRIVATE METEORSHIP_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    if(OpenCL_FOUND)
        target_link_libraries(MeteorShipTests PRIVATE OpenCL::OpenCL)
        target_compile_definitions(MeteorShipTests PRIVATE METEORSHIP_HAS_OPENCL)
    endif()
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
