#pragma once
// What an NPC does after its dialogue closes ("action" in npcs.json), as
// named handlers instead of a fixed enum. Game rules are registered here and
// run on a GameContext; anything that needs the screen goes through the
// ActionScreen interface, which App implements and tests replace with a fake.
//
// Adding an action: write a handler, Register() it in RegisterEngineActions
// (or a game module's Register*Actions), and use its name in npcs.json.
#include "GameContext.hpp"
#include "Item.hpp"
#include "ShopData.hpp"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class Pokemon;

// The NPC's action settings, copied out of the NPC when its dialogue closes
// (the NPC may be destroyed by the action, e.g. a warp).
struct ActionArgs {
    std::string data;   // action-specific: item name, "<map> <x> <y>", species, ...
    std::string flag;   // story flag the action sets (the NPC's flagOnInteract)
    ItemCategory category = ItemCategory::GENERAL;
    std::vector<ShopItem> shopItems;   // SHOP

    // Pokémon game only (removed with it): BATTLE
    std::vector<std::shared_ptr<Pokemon>> party;
    std::string rewardItem;
    ItemCategory rewardCategory = ItemCategory::GENERAL;
    int rewardQty   = 0;
    int rewardMoney = 0;
};

// An action by name with its arguments.
struct ActionCall {
    std::string name;   // empty: no action
    ActionArgs args;
};

struct ActionResult {
    std::vector<std::string> dialogue;   // shown in the dialogue box afterwards, if any
};

// What actions need from the screen. Implemented by App.
class ActionScreen {
public:
    virtual ~ActionScreen() = default;
    virtual void OpenShop(const std::vector<ShopItem>& items) = 0;
    virtual void Warp(const std::string& mapFile, int x, int y) = 0;

    // Pokémon game only (removed with it)
    virtual void SetRespawnPointHere() = 0;   // where a white-out returns the player
    virtual void StartTrainerBattle(const ActionArgs& args) = 0;
    virtual void OfferStarter(std::shared_ptr<Pokemon> starter) = 0;
};

using ActionHandler = std::function<ActionResult(GameContext&, const ActionArgs&)>;

class ActionRegistry {
public:
    // Registers (or replaces) the handler for `name`.
    void Register(const std::string& name, ActionHandler handler);
    bool Has(const std::string& name) const;
    // Runs `name`. nullopt if no such action is registered.
    std::optional<ActionResult> Run(const std::string& name, GameContext& game,
                                    const ActionArgs& args) const;
    std::vector<std::string> Names() const;   // sorted

private:
    std::unordered_map<std::string, ActionHandler> m_Handlers;
};

// npcs.json "action" value -> registry name: "NONE" and "" mean no action.
std::string NormalizeActionName(const std::string& action);

// Content errors for NPC actions in an npcs.json document ({"npcs": [...]}):
// one message per NPC whose action isn't registered, naming the file and NPC,
// e.g. `npcs.json: NPC 104: unknown action "HEALL"`.
std::vector<std::string> CheckNpcActions(const nlohmann::json& npcsFile,
                                         const ActionRegistry& registry,
                                         const std::string& fileName = "npcs.json");

// WARP data "<mapFile> <x> <y>".
struct WarpTarget {
    std::string mapFile;
    int x = 0;
    int y = 0;
};
std::optional<WarpTarget> ParseWarp(const std::string& data);

// Engine actions:
//   GIVE_ITEM   give `data` (1, `category`); set `flag`
//   CHECK_ITEM  set `flag` if the player has `data`
//   SHOP        open the shop with `shopItems`
//   WARP        go to `data` ("<mapFile> <x> <y>")
void RegisterEngineActions(ActionRegistry& registry, ActionScreen& screen);
