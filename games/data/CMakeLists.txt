# The game a folder's data/game.json describes: every game made without C++
# (games/sample is one). Two programs are made with it:
#   RPGEngineStudio  makes, edits, checks, plays and exports such games (--game FOLDER)
#   RPGEnginePlayer  plays the one beside it, and nothing else: what an export copies
add_library(DataGame OBJECT DataGame.cpp)
rpgengine_link_engine(DataGame)
rpgengine_add_executable(RPGEngineStudio DataGame studio)
rpgengine_add_executable(RPGEnginePlayer DataGame player)

# What an export takes from here: the player, the shaders and the licences of what is linked into it.
# Both find PTSD's shaders only beside themselves, so a missing file shows here.
add_custom_target(StudioFiles ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/PTSD/assets/shaders ${CMAKE_CURRENT_BINARY_DIR}/ptsd-assets/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/licences ${CMAKE_CURRENT_BINARY_DIR}/licences
    VERBATIM)
add_dependencies(RPGEngineStudio StudioFiles RPGEnginePlayer)
add_dependencies(RPGEnginePlayer StudioFiles)
