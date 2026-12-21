#pragma once
// Conditions and effects: what game data can test and do, by name.
//
//   "if":   [{ "flag": "found_letter" }, { "has_item": "Key" }]           all must hold
//   "then": [{ "set_flag": "asked" }, { "give_item": "Key" }, { "say": "Hm." }]
//
// A condition or effect is a JSON object with one key, its kind, whose value is
// the argument. Built into Rules itself:
//   conditions  all: [conditions]   any: [conditions]   not: condition
//   effects     { "if": [conditions], "then": [effects], "else": [effects] }
// Everything else is registered: the engine's kinds by RegisterEngineRules,
// a game module's by its own Register*Rules (e.g. the Casebook's has_clue).
// Each kind checks its argument when data is loaded, so a mistake is reported
// with file and field ("npcs.json: NPC 101: then[0]: give_item: unknown item
// \"Lamb\"") instead of doing nothing at runtime.
//
// Rules also lists the event types triggers can react to, with their fields.
#include "GameContext.hpp"
#include "ShopData.hpp"
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

struct Condition;
using Conditions = std::vector<Condition>;   // all must hold; empty always holds

struct Condition {
    std::string kind;
    nlohmann::json arg;
    Conditions nested;   // all / any / not
};

struct Effect;
using Effects = std::vector<Effect>;

struct Effect {
    std::string kind;
    nlohmann::json arg;
    Conditions when;            // if
    Effects then, otherwise;    // if
};

// What running effects leaves for the screen.
struct EffectResult {
    std::vector<std::string> dialogue;   // `say` lines, in order
};

// What effects need from the screen. Implemented by App; tests use a fake.
class ActionScreen {
public:
    virtual ~ActionScreen() = default;
    virtual void OpenShop(const std::vector<ShopItem>& items) = 0;
    virtual void Warp(const std::string& mapFile, int x, int y) = 0;
    virtual void StartDialogue(const std::string& id) = 0;   // dialogues.json
    virtual void OpenScreen(const std::string& name) = 0;     // one of the game's screens
};

// What a kind is for, for people and tools (JSON Schema, the story report).
struct KindInfo {
    enum class Use { NONE, READS, SETS, CLEARS };
    std::string summary;    // one line, e.g. "true if the flag is set"
    std::string argument;   // the argument's shape, e.g. "\"flag_name\" or [\"a\", \"b\"]"
    std::string topic;      // what its argument names: "flag", "clue", "item", or ""
    Use use = Use::NONE;    // what it does with that
};

class Rules {
public:
    using Test = std::function<bool(const GameContext&, const nlohmann::json& arg)>;
    using Apply = std::function<void(GameContext&, const nlohmann::json& arg, EffectResult& out)>;
    // Checks an argument at load: "" if it is fine, else what is wrong.
    using Check = std::function<std::string(const nlohmann::json& arg)>;

    // Registers (or replaces) a kind. `check` may be empty (any argument).
    void AddCondition(const std::string& kind, Test test, Check check);
    void AddEffect(const std::string& kind, Apply apply, Check check);
    // An event type triggers can react to, and the fields it carries.
    void AddEvent(const std::string& type, std::vector<std::string> fields);
    // Documents a condition or effect kind (or an event type).
    void Describe(const std::string& kind, KindInfo info);
    // The documentation of a kind, or nullptr.
    const KindInfo* Info(const std::string& kind) const;
    std::vector<std::string> Topics() const;   // every topic a kind has, sorted

    bool HasCondition(const std::string& kind) const;
    bool HasEffect(const std::string& kind) const;
    // The fields of an event type, or nullptr if it isn't registered.
    const std::vector<std::string>* EventFields(const std::string& type) const;
    std::vector<std::string> ConditionKinds() const;   // sorted, built-ins included
    std::vector<std::string> EffectKinds() const;
    std::vector<std::string> EventTypes() const;

    // Reads conditions or effects: a list of objects, or a single object.
    // Problems are added to `errors` as "<where>: <problem>"; the parts that
    // are wrong are left out of the result.
    Conditions ParseConditions(const nlohmann::json& j, const std::string& where,
                               std::vector<std::string>& errors) const;
    Effects ParseEffects(const nlohmann::json& j, const std::string& where,
                         std::vector<std::string>& errors) const;

    bool Holds(const Conditions& conditions, const GameContext& game) const;
    // Applies the effects in order.
    void Run(const Effects& effects, GameContext& game, EffectResult& out) const;

private:
    std::optional<Condition> ParseCondition(const nlohmann::json& j, const std::string& where,
                                            std::vector<std::string>& errors) const;
    std::optional<Effect> ParseEffect(const nlohmann::json& j, const std::string& where,
                                      std::vector<std::string>& errors) const;
    bool Holds(const Condition& condition, const GameContext& game) const;

    struct ConditionKind {
        Test test;
        Check check;
    };
    struct EffectKind {
        Apply apply;
        Check check;
    };
    std::map<std::string, ConditionKind> m_Conditions;
    std::map<std::string, EffectKind> m_Effects;
    std::map<std::string, std::vector<std::string>> m_Events;
    std::map<std::string, KindInfo> m_Info;
};

// Argument checks and readers shared by rule kinds.
namespace RuleArgs {
// A non-empty string.
std::string CheckName(const nlohmann::json& arg);
// A non-empty string, or a non-empty array of them.
std::string CheckNames(const nlohmann::json& arg);
std::vector<std::string> Names(const nlohmann::json& arg);
// "Item" or {"item": "Item", "count": N} (count >= 1, default 1).
struct ItemArg {
    std::string item;
    int count = 1;
};
std::string CheckItem(const nlohmann::json& arg);
ItemArg ReadItem(const nlohmann::json& arg);
}  // namespace RuleArgs

// warp argument "<mapFile> <x> <y>".
struct WarpTarget {
    std::string mapFile;
    int x = 0;
    int y = 0;
};
std::optional<WarpTarget> ParseWarp(const std::string& data);

// The engine's kinds:
//   conditions  flag: NAME   not_flag: NAME   has_item: ITEM
//   effects     set_flag: NAME(S)   clear_flag: NAME(S)   give_item: ITEM
//               take_item: ITEM   say: LINE(S)   warp: "MAP X Y"
//               shop: [{"itemName": ..., "quantity": N}]   (quantity -1 = unlimited)
//   events      MapEntered{map}  NpcTalkedTo{npc}  DialogueEnded{npc, dialogue}
//               ItemObtained{item, count}  FlagChanged{flag, value}
//               PropExamined{map, prop, x, y}  (Z in front of a prop)
//               ZoneEntered{zone, map}  (zones.json)
// Items must exist in items.json (ItemDatabase, loaded first); warp maps must
// exist in Resources/maps.
void RegisterEngineRules(Rules& rules, ActionScreen& screen);
// effect open_screen: NAME, one of `names`.
void RegisterScreenRules(Rules& rules, ActionScreen& screen, const std::vector<std::string>& names);
