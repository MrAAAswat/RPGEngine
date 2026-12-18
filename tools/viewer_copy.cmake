# Copies the built game to build/viewer/, where the VS Code task "map: open
# viewer" runs it: an open viewer then doesn't lock build/RPGEngine.exe on
# Windows, and the game can be rebuilt. Run from the repository's root:
#   cmake -P tools/viewer_copy.cmake
if(CMAKE_HOST_WIN32)
    set(from build/RPGEngine.exe)
    set(to build/viewer/RPGEngine-viewer.exe)
else()
    set(from build/RPGEngine)
    set(to build/viewer/RPGEngine-viewer)
endif()
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${from}")
    message(FATAL_ERROR "${from} isn't built yet. Run: cmake -B build, then: cmake --build build -j4")
endif()
file(MAKE_DIRECTORY build/viewer)
execute_process(COMMAND ${CMAKE_COMMAND} -E copy_if_different ${from} ${to} RESULT_VARIABLE failed ERROR_QUIET)
if(failed)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${to}")
        message(FATAL_ERROR "can't write ${to}")
    endif()
    # A viewer is open. It can still be asked to show another map.
    message("The open viewer is an older build; close it and open it again to update it.")
endif()
