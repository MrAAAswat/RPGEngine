# "Lost Property": five lost things, four people, one night. All of its content
# is in Resources/ here; only the fonts come from the main game's folder.
add_library(LostPropertyGame OBJECT
    LastTrainScreen.cpp
    LedgerScreen.cpp
    LostProperty.cpp
    LostPropertyGame.cpp
)
target_include_directories(LostPropertyGame PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
rpgengine_link_engine(LostPropertyGame)
rpgengine_add_executable(LostProperty LostPropertyGame)

# Next to the program; copied on every build, so that edited data is used. To
# edit its maps, run the viewer on the folder here (RPGENGINE_RESOURCE_DIR); run
# on that folder, the game takes the fonts through Resources/assets-from.txt.
set(OUT ${CMAKE_CURRENT_BINARY_DIR}/Resources)
add_custom_target(LostPropertyResources ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/Resources/Fonts ${OUT}/Fonts
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/Resources ${OUT}
    # The map editor won't edit a copy (MapViewerModel::WhyNotEditable).
    COMMAND ${CMAKE_COMMAND} -E touch ${OUT}/.copied-by-build
    COMMENT "Lost Property's Resources"
    VERBATIM)
add_dependencies(LostProperty LostPropertyResources)
