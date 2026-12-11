#include "ActionRegistry.hpp"
#include "Util/Logger.hpp"
#include <algorithm>
#include <sstream>

void ActionRegistry::Register(const std::string& name, ActionHandler handler) {
    m_Handlers[name] = std::move(handler);
}

bool ActionRegistry::Has(const std::string& name) const { return m_Handlers.count(name) > 0; }

std::optional<ActionResult> ActionRegistry::Run(const std::string& name, GameContext& game,
                                                const ActionArgs& args) const {
    auto it = m_Handlers.find(name);
    if (it == m_Handlers.end()) return std::nullopt;
    return it->second(game, args);
}

std::vector<std::string> ActionRegistry::Names() const {
    std::vector<std::string> names;
    names.reserve(m_Handlers.size());
    for (const auto& [name, handler] : m_Handlers) names.push_back(name);
    std::sort(names.begin(), names.end());
    return names;
}

std::string NormalizeActionName(const std::string& action) {
    return action == "NONE" ? std::string() : action;
}

std::vector<std::string> CheckNpcActions(const nlohmann::json& npcsFile,
                                         const ActionRegistry& registry,
                                         const std::string& fileName) {
    std::vector<std::string> errors;
    if (!npcsFile.is_object() || !npcsFile.contains("npcs") || !npcsFile["npcs"].is_array()) {
        errors.push_back(fileName + ": missing the top-level \"npcs\" array");
        return errors;
    }
    for (const auto& npc : npcsFile["npcs"]) {
        if (!npc.is_object() || !npc.contains("action")) continue;
        const std::string id = npc.contains("id") ? npc["id"].dump() : "?";
        if (!npc["action"].is_string()) {
            errors.push_back(fileName + ": NPC " + id + ": \"action\" must be a string");
            continue;
        }
        const std::string name = NormalizeActionName(npc["action"].get<std::string>());
        if (!name.empty() && !registry.Has(name))
            errors.push_back(fileName + ": NPC " + id + ": unknown action \"" + name + "\"");
    }
    return errors;
}

std::optional<WarpTarget> ParseWarp(const std::string& data) {
    std::istringstream ss(data);
    WarpTarget target;
    if (ss >> target.mapFile >> target.x >> target.y) return target;
    return std::nullopt;
}

void RegisterEngineActions(ActionRegistry& registry, ActionScreen& screen) {
    registry.Register("SET_FLAG", [](GameContext& game, const ActionArgs& args) {
        if (args.flag.empty())
            LOG_WARN("SET_FLAG without a flag (flagOnInteract) does nothing");
        else
            game.SetFlag(args.flag);
        return ActionResult{};
    });

    registry.Register("GIVE_ITEM", [](GameContext& game, const ActionArgs& args) {
        if (!args.flag.empty() && game.Flag(args.flag)) return ActionResult{};   // given already
        if (!args.data.empty()) {
            game.GiveItem(args.data, args.category, 1);
            LOG_INFO("Player received: {} (qty: 1)", args.data);
        }
        if (!args.flag.empty()) game.SetFlag(args.flag);
        return ActionResult{};
    });

    registry.Register("CHECK_ITEM", [](GameContext& game, const ActionArgs& args) {
        if (!args.data.empty() && game.ItemCount(args.data) > 0 && !args.flag.empty())
            game.SetFlag(args.flag);
        return ActionResult{};
    });

    registry.Register("SHOP", [&screen](GameContext&, const ActionArgs& args) {
        if (args.shopItems.empty())
            LOG_WARN("SHOP NPC had no shopItems – shop not opened.");
        else
            screen.OpenShop(args.shopItems);
        return ActionResult{};
    });

    registry.Register("WARP", [&screen](GameContext&, const ActionArgs& args) {
        if (auto warp = ParseWarp(args.data))
            screen.Warp(warp->mapFile, warp->x, warp->y);
        else
            LOG_ERROR("WARP: bad target '{}' (expected \"<map> <x> <y>\")", args.data);
        return ActionResult{};
    });
}
