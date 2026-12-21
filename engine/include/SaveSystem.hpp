#pragma once
#include "Character.hpp"   // InventoryData
#include "ResourcePaths.hpp"
#include "GameFlags.hpp"
#include "Item.hpp"
#include "Util/Logger.hpp"
#include <fstream>
#include <map>
#include <string>
#include <filesystem>
#include <vector>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace SaveSystem {

    const std::string SAVE_PATH = "savegame.json";
    constexpr int MAX_SAVE_SLOTS = 3;
    const std::string SAVE_SLOT_PREFIX = "save_slot";

    // Save format version written by SaveGame. A file without "version" is
    // version 1. Raise this when the format changes and add a step to
    // MigrateSave that turns the previous version into the new one.
    //   1  original format
    //   2  "version" and "modules" fields; "Sword Dance" renamed "Swords Dance"
    //   3  Pokémon game removed: no party, PC box or heal spot; item categories
    //      0 general, 1 key items (was 2); Pokémon-only items dropped
    constexpr int SAVE_VERSION = 3;

    // Full path of save slot `slot` (0-based) in the per-user folder.
    inline std::string SlotPath(int slot) {
        return ResourcePaths::UserFile(SAVE_SLOT_PREFIX + "_" + std::to_string(slot) + ".json");
    }

    struct GameState {
        std::string mapPath;
        int gridX;
        int gridY;
        int direction;
        int money = 0;  
        std::unordered_map<std::string, InventoryData> inventory;
        std::unordered_set<std::string> lootedItems;

        // Game modules' sections (GameContext::SaveModules / LoadModules).
        std::map<std::string, json> modules;
    };

    // ------------------------------------------------------------------
    // Migrations: bring a save's JSON up to SAVE_VERSION, one version at a time
    // ------------------------------------------------------------------
    namespace Detail {
        // 1 -> 2: the move "Sword Dance" was renamed "Swords Dance".
        inline void MigrateV1ToV2(json& j) {
            for (const char* list : {"party", "pcBox"}) {
                if (!j.contains(list) || !j[list].is_array()) continue;
                for (auto& pkmn : j[list]) {
                    if (!pkmn.is_object() || !pkmn.contains("moves")) continue;
                    for (auto& move : pkmn["moves"]) {
                        if (move.is_string() && move.get<std::string>() == "Sword Dance")
                            move = "Swords Dance";
                        else if (move.is_object() && move.value("name", "") == "Sword Dance")
                            move["name"] = "Swords Dance";
                    }
                }
            }
        }

        // 2 -> 3: the Pokémon game was removed (tag pokemon-final).
        inline void MigrateV2ToV3(json& j) {
            for (const char* key : {"party", "pcBox", "lastHealMapPath", "lastHealX", "lastHealY"})
                j.erase(key);
            if (!j.contains("inventory") || !j["inventory"].is_object()) return;

            // Items that only worked on Pokémon, as they were named in items.json.
            static const std::unordered_set<std::string> removed = {
                "Potion", "Potion1", "Antidote", "Paralyze Heal", "Burn Heal", "Ice Heal",
                "Awakening", "Full Heal", "Rare Candy"};
            json kept = json::object();
            for (auto& [name, data] : j["inventory"].items()) {
                if (data.is_object()) {   // anything else is corrupt; LoadGame rejects it
                    const int category = data.value("category", 0);
                    if (category == 1 || removed.count(name)) continue;   // 1 was Poké Balls
                    if (category == 2) data["category"] = 1;              // key items
                }
                kept[name] = data;
            }
            j["inventory"] = kept;
        }
    } // namespace Detail

    // Turns save JSON of any older version into SAVE_VERSION in place and
    // returns the version it had. Returns -1 (and changes nothing) if the save
    // is newer than this build understands.
    inline int MigrateSave(json& j) {
        const int from = j.value("version", 1);
        if (from > SAVE_VERSION) return -1;
        int version = from;
        if (version == 1) { Detail::MigrateV1ToV2(j); version = 2; }
        if (version == 2) { Detail::MigrateV2ToV3(j); version = 3; }
        // Next format change: if (version == 3) { Detail::MigrateV3ToV4(j); version = 4; }
        j["version"] = version;
        return from;
    }

    inline std::string ToRelativeMapPath(const std::string& fullPath) {
        if (fullPath.empty()) return fullPath;
        const std::string& resDir = ResourcePaths::Root();
        if (fullPath.rfind(resDir, 0) == 0) {
            std::string rel = fullPath.substr(resDir.length());
            while (!rel.empty() && (rel[0] == '/' || rel[0] == '\\'))
                rel.erase(0, 1);
            return rel;
        }
        return fullPath;
    }

    inline std::string ToAbsoluteMapPath(const std::string& storedPath) {
        if (storedPath.empty()) return storedPath;
        if (!storedPath.empty() &&
            (storedPath[0] == '/' || storedPath[0] == '\\' ||
             (storedPath.size() >= 2 && storedPath[1] == ':')))
            return storedPath;
        if (storedPath.find("GENERATED_CAVE") == 0)
            return storedPath;
        return ResourcePaths::Root() + "/" + storedPath;
    }

    // Where LoadGame keeps a copy of a save it couldn't read:
    // save_slot_1.json -> save_slot_1.corrupt.json.
    inline std::string CorruptCopyPath(const std::string& path) {
        std::filesystem::path p = std::filesystem::u8path(path);
        return (p.parent_path() / std::filesystem::u8path(p.stem().u8string() + ".corrupt" +
                                                          p.extension().u8string())).u8string();
    }

    // ------------------------------------------------------------------
    // SaveGame
    // ------------------------------------------------------------------
    // Writes `path` + ".tmp" and renames it over `path`, so a crash or a full
    // disk mid-write leaves the previous save intact. Returns false (and
    // logs) if the save couldn't be written; the old file is then unchanged.
    inline bool SaveGame(const GameState& state,
                         const std::string& path = SAVE_PATH) {
        json j;

        j["version"]   = SAVE_VERSION;
        j["mapPath"]   = ToRelativeMapPath(state.mapPath);
        j["gridX"]     = state.gridX;
        j["gridY"]     = state.gridY;
        j["direction"] = state.direction;
        j["money"]     = state.money;

        j["flags"] = json::object();
        for (const auto& [name, value] : GameFlags::Flags)
            j["flags"][name] = value;

        j["lootedItems"] = state.lootedItems;

        j["inventory"] = json::object();
        for (const auto& [itemName, data] : state.inventory) {
            j["inventory"][itemName] = {
                {"quantity", data.quantity},
                {"category", static_cast<int>(data.category)}
            };
        }

        j["modules"] = json::object();
        for (const auto& [key, data] : state.modules)
            j["modules"][key] = data;

        namespace fs = std::filesystem;
        const fs::path target = fs::u8path(path);
        const fs::path temp = fs::u8path(path + ".tmp");
        {
            std::ofstream outFile(temp, std::ios::binary | std::ios::trunc);
            outFile << j.dump(4);
            outFile.flush();
            if (!outFile) {
                LOG_ERROR("Could not write save file {}", temp.u8string());
                outFile.close();
                std::error_code ignored;
                fs::remove(temp, ignored);
                return false;
            }
        }
        std::error_code ec;
        fs::rename(temp, target, ec);   // replaces the old save in one step
        if (ec) {
            LOG_ERROR("Could not replace save file {}: {}", path, ec.message());
            std::error_code ignored;
            fs::remove(temp, ignored);
            return false;
        }
        LOG_INFO("Game Saved as JSON: Map={}, Pos={},{}",
                 ToRelativeMapPath(state.mapPath), state.gridX, state.gridY);
        return true;
    }

    // ------------------------------------------------------------------
    // LoadGame
    // ------------------------------------------------------------------
    // Keeps an unreadable save as CorruptCopyPath(path), so saving over the
    // slot doesn't destroy what might still be recovered by hand.
    inline void KeepCorruptCopy(const std::string& path) {
        std::error_code ec;
        std::filesystem::copy_file(std::filesystem::u8path(path), std::filesystem::u8path(CorruptCopyPath(path)),
                                   std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) LOG_ERROR("Could not keep a copy of corrupt save {}: {}", path, ec.message());
        else LOG_ERROR("Kept the corrupt save as {}", CorruptCopyPath(path));
    }

    inline bool LoadGame(GameState& outState,
                         const std::string& path = SAVE_PATH) {
        if (!std::filesystem::exists(path)) return false;

        std::ifstream inFile(path);
        if (!inFile.is_open()) return false;

        // Read everything into locals first, so a corrupt or truncated file
        // leaves outState and GameFlags untouched.
        GameState state;
        std::unordered_map<std::string, bool> flags;
        try {
            json j;
            inFile >> j;
            if (!j.is_object()) {
                LOG_ERROR("Save file {} is not a JSON object; ignoring it", path);
                KeepCorruptCopy(path);
                return false;
            }
            const int fileVersion = MigrateSave(j);
            if (fileVersion < 0) {
                LOG_ERROR("Save file {} is version {}, newer than this game understands ({}); "
                          "ignoring it", path, j.value("version", 0), SAVE_VERSION);
                return false;
            }
            if (fileVersion < SAVE_VERSION)
                LOG_INFO("Save file {} upgraded from version {} to {}", path, fileVersion,
                         SAVE_VERSION);

            state.mapPath   = ToAbsoluteMapPath(j.value("mapPath", ""));
            state.gridX     = j.value("gridX", 0);
            state.gridY     = j.value("gridY", 0);
            state.direction = j.value("direction", 0);
            state.money     = j.value("money", 0);

            if (j.contains("flags")) {
                for (auto& [key, value] : j["flags"].items())
                    flags[key] = value.get<bool>();
            }

            // Looted items are stored relative; convert back to absolute paths.
            if (j.contains("lootedItems")) {
                for (const auto& item : j["lootedItems"])
                    state.lootedItems.insert(ToAbsoluteMapPath(item.get<std::string>()));
            }

            if (j.contains("inventory")) {
                for (auto& [key, value] : j["inventory"].items()) {
                    state.inventory[key].quantity = value["quantity"].get<int>();
                    const int category = value["category"].get<int>();
                    if (category < 0 || category >= static_cast<int>(ItemCategory::COUNT))
                        throw json::type_error::create(302, "unknown item category", &value);
                    state.inventory[key].category = static_cast<ItemCategory>(category);
                }
            }

            if (j.contains("modules") && j["modules"].is_object()) {
                for (auto& [key, value] : j["modules"].items())
                    state.modules[key] = value;
            }
        } catch (const json::exception& e) {
            LOG_ERROR("Save file {} is corrupt ({}); ignoring it", path, e.what());
            KeepCorruptCopy(path);
            return false;
        }

        for (const auto& [key, value] : flags) GameFlags::Set(key, value);
        outState = std::move(state);
        return true;
    }

} // namespace SaveSystem