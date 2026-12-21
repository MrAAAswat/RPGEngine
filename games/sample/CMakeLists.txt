# The smallest game on this engine: two rooms, somebody to talk to, and no
# detective anywhere. It shows what a new game needs, and that the engine
# works without the other one.
add_library(SampleGame OBJECT SampleGame.cpp)
rpgengine_link_engine(SampleGame)
rpgengine_add_executable(RPGEngineSample SampleGame)

# Its folder: the engine's own pictures and fonts and the few images it uses
# from the main game, then its own data and maps.
set(OUT ${CMAKE_CURRENT_BINARY_DIR}/Resources)
set(MAIN ${CMAKE_SOURCE_DIR}/Resources)
add_custom_command(TARGET RPGEngineSample POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${MAIN}/UI ${OUT}/UI
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${MAIN}/Fonts ${OUT}/Fonts
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${MAIN}/player ${OUT}/player
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${MAIN}/tiles ${OUT}/tiles
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${MAIN}/props ${OUT}/props
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${MAIN}/npcs ${OUT}/npcs
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${MAIN}/items ${OUT}/items
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/Resources ${OUT}
    COMMENT "The sample game's Resources"
    VERBATIM)
