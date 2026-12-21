# The detective game, "The Finals": its code. Its content is Resources/ at the top of the repo.
add_library(DetectiveGame OBJECT
    AccusationScreen.cpp
    CaseFile.cpp
    Casebook.cpp
    DetectiveGame.cpp
    NotebookScreen.cpp
)
target_include_directories(DetectiveGame PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
rpgengine_link_engine(DetectiveGame)
