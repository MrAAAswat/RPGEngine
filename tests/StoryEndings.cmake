# The scripts to the moments of a small game with endings (--story-scripts), written and played: one
# that is over with the last step, one past a page shown once, one with a page in the middle of a
# walk-up. The fourth needs the game to go on after it is over: it has to fail and say which ending
# it was. Opens windows: run by hand and in CI.
#   cmake -DSTUDIO=<program> -DSOURCE=<the repository> -DOUT=<folder to work in> -P tests/StoryEndings.cmake
get_filename_component(OUT "${OUT}" ABSOLUTE)
get_filename_component(STUDIO "${STUDIO}" ABSOLUTE)
get_filename_component(SOURCE "${SOURCE}" ABSOLUTE)
set(game "${SOURCE}/tests/play/moments")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
execute_process(COMMAND "${STUDIO}" --game "${game}" --story-scripts "${OUT}/scripts" RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 120)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "--story-scripts: exit code ${code}\n${out}\n${err}")
endif()
foreach(moment seen dreamt left met_after)
    execute_process(COMMAND "${STUDIO}" --game "${game}" --script "${OUT}/scripts/${moment}.play" --out "${OUT}/${moment}" --hidden
        WORKING_DIRECTORY "${OUT}" RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 120)
    file(READ "${OUT}/${moment}/report.txt" report)
    if(moment STREQUAL "met_after")
        if(NOT report MATCHES "talk 204: only in the overworld \\(now the ending \"home\"\\)")
            message(FATAL_ERROR "${moment} should stop at the ending\n${report}\n${err}")
        endif()
    elseif(NOT report MATCHES "PASSED")
        message(FATAL_ERROR "${moment}: exit code ${code}\n${report}\n${err}")
    endif()
    message(STATUS "${moment}: as it should be")
endforeach()
file(READ "${OUT}/left/reached.json" last)
if(NOT last MATCHES "\"over\": true")
    message(FATAL_ERROR "left: the page isn't up at the end\n${last}")
endif()
