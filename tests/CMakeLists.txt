# Headless game-logic tests (googletest, fetched by PTSD).
#   cmake --build build --target RPGEngineTests
#   ctest --test-dir build/tests --output-on-failure
# Test sources are listed in TEST_FILES in engine/files.cmake.

list(TRANSFORM TEST_FILES PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/)
add_executable(RPGEngineTests ${TEST_FILES})
target_link_libraries(RPGEngineTests PRIVATE DetectiveGame RPGEngineCore GTest::gtest_main)
rpgengine_utf8(RPGEngineTests)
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

# A content tool's stdout holds its output only (--story-script X > f.play runs).
if(TARGET RPGEngine)
    add_test(NAME Tools.OutputIsOnlyOutput
        COMMAND ${CMAKE_COMMAND} -DGAME=$<TARGET_FILE:RPGEngine> -DOUT=${CMAKE_CURRENT_BINARY_DIR}/tool_output
                -P ${CMAKE_CURRENT_SOURCE_DIR}/ToolOutput.cmake)
endif()

# --check of a folder that isn't there, in each program (they share one main).
foreach(game RPGEngine LostProperty)
    if(TARGET ${game})
        add_test(NAME Tools.NoSuchFolder.${game}
            COMMAND ${CMAKE_COMMAND} -DGAME=$<TARGET_FILE:${game}> -DDIR=${CMAKE_CURRENT_BINARY_DIR}/no_such_folder
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/NoSuchFolder.cmake)
    endif()
endforeach()

# The engine with another game: its content passes the same checks.
if(TARGET RPGEngineStudio)
    add_test(NAME SampleGame.ContentIsValid COMMAND RPGEngineStudio --game ${PROJECT_SOURCE_DIR}/games/sample --check)
    # What every new game starts as: no problems, and no warnings either.
    add_test(NAME StarterGame.ContentIsValid COMMAND RPGEngineStudio --game ${PROJECT_SOURCE_DIR}/games/starter --check)
    set_tests_properties(StarterGame.ContentIsValid PROPERTIES FAIL_REGULAR_EXPRESSION "warning:")
    # Exit Zero: no problems and no warnings. Its three missions can be done in any order, more orders than the
    # story search plays in a --check, so this looks at what it says and not at its exit code (3: INCOMPLETE).
    add_test(NAME ExitZeroGame.ContentIsValid COMMAND RPGEngineStudio --game ${PROJECT_SOURCE_DIR}/games/exit_zero --check)
    set_tests_properties(ExitZeroGame.ContentIsValid PROPERTIES PASS_REGULAR_EXPRESSION "no problems in" FAIL_REGULAR_EXPRESSION "warning:")
    # Two endings made in the Studio's forms, with the Studio's own game: a program of its own, as each links one
    # game. What they make is tests/play/endings: no problems, no warnings.
    add_executable(StudioGameTests TwoEndingsTest.cpp)
    target_link_libraries(StudioGameTests PRIVATE DataGame RPGEngineCore GTest::gtest_main)
    rpgengine_utf8(StudioGameTests)
    target_compile_definitions(StudioGameTests PRIVATE RPGENGINE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    if(MSVC)
        target_compile_options(StudioGameTests PRIVATE /W4)
    else()
        target_compile_options(StudioGameTests PRIVATE -Wall -Wextra -pedantic)
    endif()
    if(MINGW)
        target_link_options(StudioGameTests PRIVATE -static)
    endif()
    gtest_discover_tests(StudioGameTests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60)
    add_test(NAME TwoEndingsGame.ContentIsValid COMMAND RPGEngineStudio --game ${PROJECT_SOURCE_DIR}/tests/play/endings --check)
    set_tests_properties(TwoEndingsGame.ContentIsValid PROPERTIES FAIL_REGULAR_EXPRESSION "warning:")
    add_test(NAME Studio.NewGame
        COMMAND ${CMAKE_COMMAND} -DSTUDIO=$<TARGET_FILE:RPGEngineStudio> -DOUT=${CMAKE_CURRENT_BINARY_DIR}/studio_new
                -P ${CMAKE_CURRENT_SOURCE_DIR}/NewGame.cmake)
    add_test(NAME Studio.CommandLine
        COMMAND ${CMAKE_COMMAND} -DSTUDIO=$<TARGET_FILE:RPGEngineStudio> -DPLAYER=$<TARGET_FILE:RPGEnginePlayer> -DSOURCE=${PROJECT_SOURCE_DIR}
                -DOUT=${CMAKE_CURRENT_BINARY_DIR}/studio_command -P ${CMAKE_CURRENT_SOURCE_DIR}/StudioCommand.cmake)
endif()

# Lost Property has rules of its own, so its own test program (each links one game).
# It is put beside the game, where it finds the game's Resources.
if(TARGET LostProperty)
    add_executable(LostPropertyTests LostPropertyTest.cpp)
    target_link_libraries(LostPropertyTests PRIVATE LostPropertyGame RPGEngineCore GTest::gtest_main)
    rpgengine_utf8(LostPropertyTests)
    add_dependencies(LostPropertyTests LostPropertyResources)
    set_target_properties(LostPropertyTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY $<TARGET_FILE_DIR:LostProperty>)
    if(MINGW)
        target_link_options(LostPropertyTests PRIVATE -static)
    endif()
    gtest_discover_tests(LostPropertyTests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 60)
    add_test(NAME LostProperty.ContentIsValid COMMAND LostProperty --check)
    # Its story search can't try every order (take_back doesn't say what it changes),
    # so --check ends with exit code 3, not 0: ctest goes by the last line instead.
    set_tests_properties(LostProperty.ContentIsValid PROPERTIES
        PASS_REGULAR_EXPRESSION "INCOMPLETE: no problems.*not everything was checked.*take_back")
endif()
