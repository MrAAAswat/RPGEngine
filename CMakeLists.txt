cmake_minimum_required(VERSION 3.16)
project(RPGEngine VERSION 0.1.0)

# Single-config generators (Makefiles, Ninja) default to Debug, as before.
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(CMAKE_CXX_STANDARD 17)

# build/compile_commands.json, for clangd and other editor tooling.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

cmake_policy(SET CMP0135 NEW)

include(FetchContent)
set(FETCHCONTENT_QUIET FALSE)

# PTSD is vendored and modified in this repo: use the local folder and never
# download the upstream release over it.
set(FETCHCONTENT_SOURCE_DIR_PTSD ${CMAKE_CURRENT_SOURCE_DIR}/PTSD CACHE PATH "Local modified PTSD" FORCE)

FetchContent_Declare(
    ptsd

    URL         https://github.com/ntut-open-source-club/practical-tools-for-simple-design/archive/refs/tags/v0.2.zip

    # Or alternatively if you want to use a specific git commit instead of a release:
    # GIT_REPOSITORY  https://github.com/ntut-open-source-club/practical-tools-for-simple-design.git
    # GIT_TAG         <git_tag>

    SOURCE_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/PTSD
)

FetchContent_MakeAvailable(ptsd)

FetchContent_Declare(json
  URL https://github.com/nlohmann/json/releases/download/v3.11.2/json.tar.xz
)
# Errors about a value name its place in the file ("/triggers/1/once"). It changes the
# library's types, so it is set here for everything that uses them, never per target.
set(JSON_Diagnostics ON CACHE BOOL "Name the place of a wrong value in JSON errors" FORCE)
FetchContent_MakeAvailable(json)

include(engine/files.cmake)
set(SRC_DIR ${CMAKE_SOURCE_DIR}/engine/src)
set(INCLUDE_DIR ${CMAKE_SOURCE_DIR}/engine/include)
list(TRANSFORM SRC_FILES PREPEND ${SRC_DIR}/)
list(TRANSFORM INCLUDE_FILES PREPEND ${INCLUDE_DIR}/)

# The engine: a library that names no game. A game (games/<name>/) defines MakeGame().
add_library(RPGEngineCore STATIC
    ${SRC_FILES}
    ${INCLUDE_FILES}
)

if(MSVC)
    target_compile_options(RPGEngineCore PRIVATE /W4)
else()
    target_compile_options(RPGEngineCore PRIVATE -Wall -Wextra -pedantic)
endif()

# The map preview's pixel loops are many times slower unoptimised, so they are
# optimised in Debug builds too (the preview should appear as you save).
if(NOT MSVC)
    foreach(file Raster PngIO DepthOrder MapPreview MapRender)
        set_source_files_properties(${SRC_DIR}/${file}.cpp PROPERTIES COMPILE_OPTIONS "-O2")
    endforeach()
endif()

# Resources/ is found at runtime (engine/include/ResourcePaths.hpp). The source-tree
# path is only the last fallback, for running straight from the build folder.
target_compile_definitions(RPGEngineCore PUBLIC DEV_RESOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Resources")

target_include_directories(RPGEngineCore SYSTEM PUBLIC ${DEPENDENCY_INCLUDE_DIRS})
target_include_directories(RPGEngineCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/PTSD/include)
target_include_directories(RPGEngineCore PUBLIC ${INCLUDE_DIR})

target_link_libraries(RPGEngineCore PUBLIC
    PTSD
    nlohmann_json::nlohmann_json
)
if(WIN32)
    target_link_libraries(RPGEngineCore PUBLIC ole32 uuid)   # FolderDialog
endif()

# A game's code: an object library, so that the engine finds its MakeGame().
function(rpgengine_link_engine game)
    target_link_libraries(${game} PUBLIC RPGEngineCore)
    if(MSVC)
        target_compile_options(${game} PRIVATE /W4)
    else()
        target_compile_options(${game} PRIVATE -Wall -Wextra -pedantic)
    endif()
endfunction()

# On Windows a program's narrow strings (std::ifstream, getenv, SDL's and PTSD's file names) are in the
# system's code page unless its manifest says UTF-8, as the engine's strings are. Without it a folder
# named with letters outside that code page can't be read. Every program needs it. (Windows 10 1903 and up.)
if(WIN32)
    enable_language(RC)
endif()
function(rpgengine_utf8 target)
    if(MSVC)
        target_sources(${target} PRIVATE ${CMAKE_SOURCE_DIR}/engine/windows/utf8.manifest)
    elseif(WIN32)
        target_sources(${target} PRIVATE ${CMAKE_SOURCE_DIR}/engine/windows/utf8.rc)
        set_source_files_properties(${CMAKE_SOURCE_DIR}/engine/windows/utf8.rc TARGET_DIRECTORY ${target}
            PROPERTIES OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/engine/windows/utf8.manifest)
    endif()
endfunction()

# The program for a game: the engine's main.cpp and the game. A third argument, studio or player,
# makes one of the two programs for games without C++ (games/data).
function(rpgengine_add_executable name game)
    add_executable(${name} ${SRC_DIR}/main.cpp)
    if(MSVC)
        target_compile_options(${name} PRIVATE /W4)
    else()
        target_compile_options(${name} PRIVATE -Wall -Wextra -pedantic)
    endif()
    target_link_libraries(${name} SDL2::SDL2main ${game} RPGEngineCore)
    rpgengine_utf8(${name})
    if(ARGN STREQUAL "studio")
        target_compile_definitions(${name} PRIVATE RPGENGINE_STUDIO)
    elseif(ARGN STREQUAL "player")
        target_compile_definitions(${name} PRIVATE RPGENGINE_PLAYER)
        set_target_properties(${name} PROPERTIES WIN32_EXECUTABLE ON)   # no console window
    endif()
    if(ARGN AND UNIX AND NOT APPLE)
        target_link_options(${name} PRIVATE -static-libstdc++ -static-libgcc)   # goes to other people's computers
    endif()
    if(MINGW)
        # Link the MinGW runtime (libstdc++, libgcc, winpthread) into the .exe so it
        # runs on machines without MinGW, whatever DLLs are on PATH.
        target_link_options(${name} PRIVATE -static)
    endif()
endfunction()

add_subdirectory(games/detective)
rpgengine_add_executable(${PROJECT_NAME} DetectiveGame)

option(RPGENGINE_BUILD_STUDIO "Build RPGEngine Studio and the player (games/data)" ON)
if(RPGENGINE_BUILD_STUDIO)
    add_subdirectory(games/data)
endif()

option(RPGENGINE_BUILD_LOST_PROPERTY "Build Lost Property (games/lost_property)" ON)
if(RPGENGINE_BUILD_LOST_PROPERTY)
    add_subdirectory(games/lost_property)
endif()

# ---- Install / package ---------------------------------------------------
# Flat layout, runnable from any folder:
#   RPGEngine[.exe]
#   Resources/            game data and assets
#   ptsd-assets/shaders/  PTSD's shaders (PTSD/include/Util/AssetsPath.hpp)
# Only the "game" component is packaged: the bundled libraries (SDL, freetype,
# spdlog, ...) register install rules of their own that we don't want.
#   cmake --build build --config Release
#   cmake --install build --component game --prefix dist
#   cpack --config build/CPackConfig.cmake      (makes a .zip)
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION . COMPONENT game)
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/Resources/ DESTINATION Resources COMPONENT game
        PATTERN "PotentialAssests" EXCLUDE      # unused candidate assets
        PATTERN ".gitkeep" EXCLUDE)
install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/PTSD/assets/shaders DESTINATION ptsd-assets COMPONENT game)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/README.md ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE
        DESTINATION . COMPONENT game)
# RPGEngine Studio, a zip of its own (component "studio"): the two programs and, as in the build
# folder, what they need beside them (games/data/CMakeLists.txt).
if(RPGENGINE_BUILD_STUDIO)
    install(TARGETS RPGEngineStudio RPGEnginePlayer RUNTIME DESTINATION . COMPONENT studio)
    foreach(folder ptsd-assets licences starter)
        install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/games/data/${folder} DESTINATION . COMPONENT studio)
    endforeach()
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/games/data/READ ME.txt" ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE
            DESTINATION . COMPONENT studio)
endif()

set(CPACK_PACKAGE_NAME ${PROJECT_NAME})
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_GENERATOR ZIP)
set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
set(CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY ON)   # zip contains RPGEngine-<ver>-<OS>/
set(CPACK_COMPONENTS_ALL game)
if(RPGENGINE_BUILD_STUDIO)
    list(APPEND CPACK_COMPONENTS_ALL studio)
endif()
set(CPACK_STRIP_FILES ON)
set(CPACK_PACKAGE_FILE_NAME "${PROJECT_NAME}-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}")
set(CPACK_ARCHIVE_GAME_FILE_NAME "${PROJECT_NAME}-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}")
set(CPACK_ARCHIVE_STUDIO_FILE_NAME "RPGEngineStudio-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}")
include(CPack)

# ---- Tests ---------------------------------------------------------------
# Headless tests of the game logic (no window). See tests/CMakeLists.txt.
option(RPGENGINE_BUILD_TESTS "Build the game-logic tests" ON)
if(RPGENGINE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
