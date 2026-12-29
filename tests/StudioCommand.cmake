# The Studio's --game FOLDER and what the player refuses, in a folder whose name has letters outside
# the system's code page. No window: whatever would open one ends before it.
#   cmake -DSTUDIO=<program> -DPLAYER=<program> -DSOURCE=<the repository> -DOUT=<folder to work in> -P StudioCommand.cmake
set(folder "${OUT}/Café 中文")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${folder}")
file(COPY "${SOURCE}/games/sample/Resources" DESTINATION "${folder}")
file(WRITE "${folder}/Resources/assets-from.txt" "${SOURCE}/Resources\n")
get_filename_component(shaders "${STUDIO}" DIRECTORY)

function(run wanted says)
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${OUT}" RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err
        TIMEOUT 120 ENCODING UTF-8)
    if(NOT code EQUAL wanted OR NOT "${out}${err}" MATCHES "${says}")
        message(SEND_ERROR "${ARGN}\nexit code ${code}, not ${wanted}, or it doesn't say \"${says}\":\n${out}\n${err}")
    endif()
endfunction()

# The game's folder or its Resources, from where the caller is.
run(0 "OK: no problems.* in .*Café 中文/Resources" "${STUDIO}" --game "Café 中文" --check)
run(0 "OK: no problems" "${STUDIO}" --game "Café 中文/Resources" --check)
run(0 "" "${STUDIO}" --game "Café 中文" --map-image Kitchen --out kitchen.png)
if(NOT EXISTS "${OUT}/kitchen.png")
    message(SEND_ERROR "--out isn't taken from the caller's folder")
endif()
run(2 "there is no folder .*nowhere" "${STUDIO}" --game nowhere --check)
run(2 "isn't a game's folder" "${STUDIO}" --game . --check)
run(2 "--check needs a game" "${STUDIO}" --check)
run(2 "--game needs" "${STUDIO}" --game)

# --map-view opens the start map if none is named (that needs a window); its form is only "game".
run(2 "the only form here is game" "${STUDIO}" --game "Café 中文" --map-view --form nope --screenshot x.png)
run(2 "needs a map" "${STUDIO}" --game "Café 中文" --map-view --bench 1)
file(RENAME "${folder}/Resources/maps" "${folder}/maps")
run(1 "this game has no maps yet" "${STUDIO}" --game "Café 中文" --map-view)
file(RENAME "${folder}/maps" "${folder}/Resources/maps")

# What a game can't start with is said, by the check and by the player.
file(WRITE "${OUT}/s.play" "quit\n")
file(READ "${folder}/Resources/data/game.json" good)
string(REPLACE "\"Kitchen\"" "\"Kitchn\"" bad "${good}")
file(WRITE "${folder}/Resources/data/game.json" "${bad}")
run(1 "game.json:5: a new game can't start: there is no map \"Kitchn\"; did you mean \"Kitchen\"" "${STUDIO}" --game "Café 中文" --check)
run(1 "start.map: there is no maps/Kitchn_ground.csv" "${STUDIO}" --game "Café 中文" --script s.play)
file(WRITE "${folder}/Resources/data/game.json" "{ \"title\": ")
run(1 "game.json: not valid JSON" "${STUDIO}" --game "Café 中文" --check)

file(COPY "${PLAYER}" DESTINATION "${folder}")
get_filename_component(player "${PLAYER}" NAME)
file(WRITE "${folder}/Resources/data/game.json" "${good}")
run(1 "A file of the program is missing: .*Café 中文.*Base.vert" "${folder}/${player}" --script s.play)
run(2 "" "${folder}/${player}" --script s.play --edit)
run(2 "" "${folder}/${player}" --check)
file(RENAME "${folder}/Resources" "${folder}/Other")
run(1 "no Resources folder beside the program" "${folder}/${player}" --script s.play)

file(REMOVE_RECURSE "${OUT}")
