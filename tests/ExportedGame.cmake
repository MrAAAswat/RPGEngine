# RPGEngineStudio --export, then the exported game played by a script from another folder, with the
# game it was made from gone. Opens a window: run by hand and in CI, beside PlayerFolder.cmake.
#   cmake -DSTUDIO=<program> -DSOURCE=<the repository> -DOUT=<folder to work in> -P tests/ExportedGame.cmake
get_filename_component(OUT "${OUT}" ABSOLUTE)
get_filename_component(STUDIO "${STUDIO}" ABSOLUTE)
get_filename_component(SOURCE "${SOURCE}" ABSOLUTE)
foreach(name RPGENGINE_RESOURCE_DIR RPGENGINE_USER_DIR PTSD_ASSETS_DIR)
    unset(ENV{${name}})   # an exported game finds its files by itself
endforeach()
set(game "${OUT}/Café 中文")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${game}" "${OUT}/elsewhere")
file(COPY "${SOURCE}/games/sample/Resources" DESTINATION "${game}")
file(WRITE "${game}/Resources/assets-from.txt" "${SOURCE}/Resources\n")
file(READ "${game}/Resources/data/game.json" json)
string(REPLACE "\"Two Rooms\"" "\"Två rum: 中文?\"" json "${json}")
file(WRITE "${game}/Resources/data/game.json" "${json}")

execute_process(COMMAND "${STUDIO}" --export "Café 中文" --to given WORKING_DIRECTORY "${OUT}"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 300 ENCODING UTF-8)
set(folder "${OUT}/given/Två rum 中文")
if(NOT code EQUAL 0 OR NOT out MATCHES "exported to ([^\n]*)\n$" OR NOT CMAKE_MATCH_1 STREQUAL folder)
    message(FATAL_ERROR "the export: exit code ${code}\n${out}\n${err}")
endif()
file(REMOVE_RECURSE "${game}")

get_filename_component(ending "${STUDIO}" EXT)
execute_process(COMMAND "${folder}/Två rum 中文${ending}" --script "${SOURCE}/games/sample/two_rooms.play" --out run --hidden
    WORKING_DIRECTORY "${OUT}/elsewhere" RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 300 ENCODING UTF-8)
set(report "no report.txt")
if(EXISTS "${OUT}/elsewhere/run/report.txt")
    file(READ "${OUT}/elsewhere/run/report.txt" report)
endif()
if(NOT report MATCHES "PASSED")   # a logged error fails it too, such as a picture that isn't there
    message(FATAL_ERROR "the exported game: exit code ${code}\n${report}\n${out}\n${err}")
endif()
string(FIND "${out}${err}" "Resources: ${folder}/Resources" own)
string(FIND "${out}${err}" "${SOURCE}/Resources" others)
if(own EQUAL -1 OR NOT others EQUAL -1)
    message(FATAL_ERROR "the exported game didn't use its own folder only:\n${out}\n${err}")
endif()
message(STATUS "PASSED, exit code ${code}")
