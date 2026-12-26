# What a content tool writes to stdout is only its output: the game's log lines
# go to stderr. Runs the program with its stdout sent to a file.
#   cmake -DGAME=<RPGEngine> -DOUT=<folder> -P ToolOutput.cmake
file(MAKE_DIRECTORY ${OUT})
set(ENV{RPGENGINE_USER_DIR} ${OUT}/user)

function(run_tool name)
    execute_process(COMMAND ${GAME} ${ARGN}
        OUTPUT_FILE ${OUT}/${name} ERROR_VARIABLE errors RESULT_VARIABLE code TIMEOUT 300)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "${ARGN}: ${code}\n${errors}")
    endif()
    file(STRINGS ${OUT}/${name} logged REGEX "\\[(trace|debug|info|warning|error|critical)\\]")
    if(logged)
        message(FATAL_ERROR "${ARGN}: log lines in the output:\n${logged}")
    endif()
endfunction()

run_tool(script.play --story-script case_assigned)
file(READ ${OUT}/script.play script)
if(NOT script MATCHES "^#")
    message(FATAL_ERROR "--story-script: the output is not a play script:\n${script}")
endif()
run_tool(report.txt --story-report)
run_tool(map.txt --map-text StartTown)

# The folder --check is given is the one it checks (nothing may look for the
# Resources folder before main has named it).
file(MAKE_DIRECTORY ${OUT}/empty)
execute_process(COMMAND ${GAME} --check ${OUT}/empty OUTPUT_QUIET ERROR_QUIET RESULT_VARIABLE code TIMEOUT 300)
if(code EQUAL 0)
    message(FATAL_ERROR "--check of an empty folder found no problems: it checked another one")
endif()
