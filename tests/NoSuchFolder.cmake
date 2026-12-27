# --check of a folder that isn't there says so and ends with 2, instead of
# checking the program's own.
#   cmake -DGAME=<program> -DDIR=<a path that doesn't exist> -P NoSuchFolder.cmake
execute_process(COMMAND ${GAME} --check ${DIR} OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE code TIMEOUT 300)
if(NOT code EQUAL 2 OR NOT err MATCHES "there is no folder ${DIR}" OR NOT out STREQUAL "")
    message(FATAL_ERROR "--check ${DIR}: ${code}\n${out}\n${err}")
endif()
