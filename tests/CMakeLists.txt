# Headless game-logic tests (googletest, fetched by PTSD).
#   cmake --build build --target RPGEngineTests
#   ctest --test-dir build/tests --output-on-failure
# Test sources are listed in TEST_FILES in engine/files.cmake.

list(TRANSFORM TEST_FILES PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/)
add_executable(RPGEngineTests ${TEST_FILES})
target_link_libraries(RPGEngineTests PRIVATE DetectiveGame RPGEngineCore GTest::gtest_main)
# AssetNamesTest reads engine/src/ and games/ to check asset paths written in code.
target_compile_definitions(RPGEngineTests PRIVATE RPGENGINE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

if(MSVC)
    target_compile_options(RPGEngineTests PRIVATE /W4)
else()
    target_compile_options(RPGEngineTests PRIVATE -Wall -Wextra -pedantic)
endif()

if(MINGW)
    # Link the MinGW runtime statically, so the tests don't pick up whichever
    # libstdc++/winpthread DLL comes first on PATH (Git Bash ships older ones
    # that stop the executable from starting).
    target_link_options(RPGEngineTests PRIVATE -static)
endif()

include(GoogleTest)
# PRE_TEST: list the tests when ctest runs, not at build time.
gtest_discover_tests(RPGEngineTests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60)

# The engine with another game: its content passes the same checks.
if(TARGET RPGEngineSample)
    add_test(NAME SampleGame.ContentIsValid COMMAND RPGEngineSample --check)
endif()
