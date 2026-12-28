# A game in a folder whose name has letters outside the system's code page is found and read,
# whichever way the folder is given: beside the program, in RPGENGINE_RESOURCE_DIR, as --check DIR.
# -DGAME=program -DRESOURCES=its Resources -DOUT=folder to work in
set(folder "${OUT}/Café 中文")
file(REMOVE_RECURSE "${folder}")
file(MAKE_DIRECTORY "${folder}")
file(COPY "${RESOURCES}" DESTINATION "${folder}")
file(COPY "${GAME}" DESTINATION "${folder}")
get_filename_component(program "${GAME}" NAME)

function(check how)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${OUT}" RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE log ENCODING UTF-8)
    if(NOT code EQUAL 0 OR NOT out MATCHES "Café 中文")
        message(SEND_ERROR "${how}: exit code ${code}\n${out}\n${log}")
    endif()
endfunction()
check("beside the program" "${folder}/${program}" --check)
check("RPGENGINE_RESOURCE_DIR" ${CMAKE_COMMAND} -E env "RPGENGINE_RESOURCE_DIR=${folder}/Resources" "${GAME}" --check)
check("--check DIR" "${GAME}" --check "${folder}/Resources")

file(REMOVE_RECURSE "${folder}")
