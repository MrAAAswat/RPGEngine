#pragma once
// Bringing a person's pictures into a game (phase 34): PNG files, chosen or dropped on the
// studio, become npcs/<Name>_<Dir>.png (and <Dir>2, <Dir>3 for the steps), named exactly as
// the game looks for them (NPC::BuildWalkCycle). A name that only differs in case from
// pictures already there is refused: Windows would write over them, and Linux would not find
// them. Pure, but for reading PNG headers (PngSize); MapViewerModel::ImportSprites writes a
// plan as one undo step.
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <glm/vec2.hpp>

namespace SpriteImport {

enum class Dir { DOWN, UP, LEFT, RIGHT };
const char* DirName(Dir d);   // "Down", "Up", "Left", "Right": as in the file names

// A file and what it shows: a direction and a frame (1 standing, 2 and 3 the steps).
struct Pick {
    std::string file;   // the PNG, an absolute path
    Dir dir = Dir::DOWN;
    int frame = 1;
};

// What a file's name says it shows: "janitor down.png", "Janitor_Left2.png", "walk-up-3.png";
// "front" is down, "back" up. nullopt if it names no direction.
std::optional<Pick> Guess(const std::string& file);
// A name from the files' names: the words they share before the direction, capitalised
// ("janitor down.png", "janitor up.png": "Janitor"); "" if there are none.
std::string NameFrom(const std::vector<std::string>& files);

// The file a pick becomes, relative to Resources: "npcs/Janitor_Down.png", "npcs/Janitor_Left2.png".
std::string Target(const std::string& name, Dir dir, int frame);

struct Plan {
    std::vector<std::pair<std::string, std::string>> copies;   // the PNG and where it goes ("npcs/...")
    std::vector<std::string> problems;   // nothing is copied while there is one
    std::vector<std::string> notes;      // what the game does about what is missing; sizes
    bool Ready() const { return problems.empty() && !copies.empty(); }
};

// A picture as the game would see it: its size ({0, 0} if it can't be read), and why the game
// couldn't draw it ("" = it can).
struct Picture {
    glm::ivec2 size{0, 0};
    std::string problem;
};

// What importing `picks` as `name` does. `existing`: the names of the files in npcs/ now (every
// folder the game reads pictures from); `look(file)`: what the picture is (PngLook reads only its
// size). A down picture is needed (it is how a look is found); other directions and steps may be
// left out, and the notes say what the game shows instead.
Plan Make(const std::string& name, const std::vector<Pick>& picks, const std::vector<std::string>& existing,
          const std::function<Picture(const std::string&)>& look);

// The size of most people in the game: 16 x 24 pixels (drawn three times as big).
constexpr int USUAL_W = 16, USUAL_H = 24;

// A PNG's width and height, from its header; {0, 0} if the file isn't a PNG.
glm::ivec2 PngSize(const std::string& file);
Picture PngLook(const std::string& file);   // {PngSize(file), ""}

}  // namespace SpriteImport
