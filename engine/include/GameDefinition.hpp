#pragma once
// What a game adds to the engine: its modules, rules, data files and screens.
// The game that is linked in defines MakeGame(). The running game (App) and
// the content tools both set it up with SetUpGame, so they know the same rules.
#include "Dialogue.hpp"
#include "GameContext.hpp"
#include "GameScreen.hpp"
#include "Rules.hpp"
#include "StoryReach.hpp"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Util { class Renderer; }
class StoryIndex;

struct ScreenInfo {
    std::string name;        // for open_screen
    std::string menuLabel;   // in the start menu; "" = not there
};

struct StartPosition {
    std::string map;
    int x = 0, y = 0;
};

class GameDefinition {
public:
    virtual ~GameDefinition() = default;

    virtual std::string Title() const = 0;     // for the title screen and the window
    // The per-user folder for its saves and settings (%APPDATA%\\<this>, ~/.local/share/<this>).
    virtual std::string SaveFolder() const = 0;
    virtual StartPosition Start() const = 0;   // of a new game
    virtual std::vector<ScreenInfo> Screens() const { return {}; }
    // Whether the start menu shows them.
    virtual bool HasBag() const { return true; }
    virtual bool HasMoney() const { return true; }
    // How high the player is drawn, as npcs.json's visualOffsetY: at 0 the feet of a picture 24 pixels high
    // are 2 of its pixels above their cell's lower edge.
    virtual float PlayerOffsetY() const { return -9.0f; }
    // About a save (its JSON), on the title page: the money and the bag, if the game doesn't say.
    virtual std::string AboutSave(const nlohmann::json& save) const;

    // Adds the game's modules to `game` and its kinds to `rules`, reads its
    // data files and says what can be shown in dialogue. No window needed.
    virtual void SetUp(GameContext& game, Rules& rules, DialogueLibrary& dialogues, std::vector<std::string>& errors) = 0;

    // The screen with this name, after SetUp. Needs a window. `rules` and `game` outlive it.
    virtual std::unique_ptr<GameScreen> MakeScreen(const std::string& name, std::shared_ptr<Util::Renderer> renderer,
                                                   const Rules& rules, GameContext& game) = 0;

    // The game's own data files as JSON Schemas (file name, schema), and
    // problems that only the whole story shows.
    virtual std::vector<std::pair<std::string, nlohmann::json>> Schemas() const { return {}; }
    virtual std::vector<std::string> CheckStory(const Rules&, const StoryReach&) const { return {}; }
    // Adds where the game's own data files under `root` (a Resources folder)
    // set and read things (StoryIndex::Add, Walk), for the story report and the editors.
    virtual void AddStoryUses(const Rules&, StoryIndex&, const std::string& /*root*/) const {}
};

std::unique_ptr<GameDefinition> MakeGame();

// The engine's rules, then the game's, then dialogues.json and story.json (the
// Story module, which it adds to `game`). Problems go to `errors`.
void SetUpGame(GameDefinition& definition, GameContext& game, Rules& rules, DialogueLibrary& dialogues, ActionScreen& screen,
               std::vector<std::string>& errors);

// Resources/data/<name> as JSON; discarded (is_discarded), and a message in `errors`, if it is
// missing or broken. Whatever it holds is returned, null too: whoever reads it says what is wrong.
nlohmann::json LoadDataFile(const std::string& name, std::vector<std::string>& errors);
// A data file a game may leave out (story.json): only the game's own folder,
// never the one assets-from.txt names; null without a message if it isn't there, and with one if
// it is broken or holds null.
nlohmann::json LoadOwnDataFile(const std::string& name, std::vector<std::string>& errors);
