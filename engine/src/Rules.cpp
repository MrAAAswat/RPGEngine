#include "Rules.hpp"

#include "ItemDatabase.hpp"
#include "ResourcePaths.hpp"
#include "Util/Logger.hpp"
#include <algorithm>
#include <filesystem>
#include <set>
#include <sstream>

using json = nlohmann::json;

namespace {

const char* const BUILT_IN_CONDITIONS[] = {"all", "any", "not"};

bool IsBuiltInCondition(const std::string& kind) {
    for (const char* k : BUILT_IN_CONDITIONS)
        if (kind == k) return true;
    return false;
}

// The single key of a rule object, or an error.
std::optional<std::string> SingleKey(const json& j, const std::string& where, const char* what,
                                     std::vector<std::string>& errors) {
    if (!j.is_object() || j.size() != 1) {
        errors.push_back(where + ": expected a " + what + " like {\"kind\": argument}, got " + j.dump());
        return std::nullopt;
    }
    return j.begin().key();
}

std::string Quoted(const std::string& s) { return "\"" + s + "\""; }

}  // namespace

// ---- Registration ----

void Rules::AddCondition(const std::string& kind, Test test, Check check) {
    m_Conditions[kind] = {std::move(test), std::move(check)};
}

void Rules::AddEffect(const std::string& kind, Apply apply, Check check) {
    m_Effects[kind] = {std::move(apply), std::move(check)};
}

void Rules::Describe(const std::string& kind, KindInfo info) { m_Info[kind] = std::move(info); }

void Rules::DescribeEvent(const std::string& type, std::string summary, std::vector<ArgSpec> fields) {
    std::vector<std::string> keys;
    for (const auto& f : fields) keys.push_back(f.key);
    AddEvent(type, std::move(keys));
    m_EventInfo[type] = {std::move(summary), std::move(fields)};
}

const EventInfo* Rules::Event(const std::string& type) const {
    const auto it = m_EventInfo.find(type);
    return it == m_EventInfo.end() ? nullptr : &it->second;
}

void Rules::AddNames(const std::string& source, std::function<std::vector<std::string>()> list) { m_Names[source] = std::move(list); }

std::vector<std::string> Rules::Names(const std::string& source) const {
    const auto it = m_Names.find(source);
    if (it == m_Names.end() || !it->second) return {};
    std::vector<std::string> names = it->second();
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

std::vector<std::string> Rules::NameSources() const {
    std::vector<std::string> sources;
    for (const auto& [source, list] : m_Names) sources.push_back(source);
    return sources;
}

// ---- ArgSpec ----

ArgSpec ArgSpec::Name(std::string source) {
    ArgSpec s;
    s.type = Type::NAME;
    s.names = std::move(source);
    return s;
}
ArgSpec ArgSpec::Names(std::string source) {
    ArgSpec s = Name(std::move(source));
    s.type = Type::NAMES;
    return s;
}
ArgSpec ArgSpec::Item(std::string source) {
    ArgSpec s = Name(std::move(source));
    s.type = Type::ITEM;
    return s;
}
ArgSpec ArgSpec::MapCell() {
    ArgSpec s = Name("map");
    s.type = Type::MAP_CELL;
    return s;
}
ArgSpec ArgSpec::Lines() {
    ArgSpec s;
    s.type = Type::LINES;
    return s;
}
ArgSpec ArgSpec::Enum(std::vector<std::string> values) {
    ArgSpec s;
    s.type = Type::ENUM;
    s.values = std::move(values);
    return s;
}
ArgSpec ArgSpec::Integer(std::optional<int> min, std::optional<int> max) {
    ArgSpec s;
    s.type = Type::INTEGER;
    s.min = min;
    s.max = max;
    return s;
}
ArgSpec ArgSpec::Bool() {
    ArgSpec s;
    s.type = Type::BOOL;
    return s;
}
ArgSpec ArgSpec::Object(std::vector<ArgSpec> fields) {
    ArgSpec s;
    s.type = Type::OBJECT;
    s.fields = std::move(fields);
    return s;
}
ArgSpec ArgSpec::List(ArgSpec element) {
    ArgSpec s;
    s.type = Type::LIST;
    s.fields = {std::move(element)};
    return s;
}
ArgSpec ArgSpec::Key(std::string name) const {
    ArgSpec s = *this;
    s.key = std::move(name);
    return s;
}
ArgSpec ArgSpec::Optional() const {
    ArgSpec s = *this;
    s.optional = true;
    return s;
}

namespace {

// `named`: `arg` is where the names are: the whole argument, or a field of the topic's.
void AddNamesIn(const ArgSpec& spec, const json& arg, const std::string& topic, bool named, std::vector<std::string>& names) {
    const auto add = [&](const json& name) {
        if (name.is_string()) names.push_back(name.get<std::string>());
    };
    if (spec.type == ArgSpec::Type::OBJECT) {
        for (const auto& field : spec.fields)
            if (arg.is_object() && arg.contains(field.key))
                AddNamesIn(field, arg[field.key], topic, field.names == topic || field.key == topic, names);
    } else if (spec.type == ArgSpec::Type::LIST) {
        if (arg.is_array() && !spec.fields.empty())
            for (const auto& element : arg) AddNamesIn(spec.fields[0], element, topic, named, names);
    } else if (named && arg.is_array()) {
        for (const auto& name : arg) add(name);
    } else if (named) {
        add(arg.is_object() && arg.contains("item") ? arg["item"] : arg);
    }
}

}  // namespace

std::vector<std::string> ArgSpec::NamesIn(const json& arg, const std::string& topic) const {
    std::vector<std::string> names;
    AddNamesIn(*this, arg, topic, true, names);
    return names;
}

std::vector<std::string> Rules::Topics() const {
    std::set<std::string> topics;
    for (const auto& [kind, info] : m_Info)
        if (!info.topic.empty()) topics.insert(info.topic);
    return {topics.begin(), topics.end()};
}

const KindInfo* Rules::Info(const std::string& kind) const {
    const auto it = m_Info.find(kind);
    return it == m_Info.end() ? nullptr : &it->second;
}

void Rules::AddEvent(const std::string& type, std::vector<std::string> fields) {
    m_Events[type] = std::move(fields);
}

bool Rules::HasCondition(const std::string& kind) const {
    return IsBuiltInCondition(kind) || m_Conditions.count(kind) > 0;
}

bool Rules::HasEffect(const std::string& kind) const { return kind == "if" || m_Effects.count(kind) > 0; }

const std::vector<std::string>* Rules::EventFields(const std::string& type) const {
    const auto it = m_Events.find(type);
    return it == m_Events.end() ? nullptr : &it->second;
}

std::vector<std::string> Rules::ConditionKinds() const {
    std::map<std::string, bool> kinds;
    for (const char* k : BUILT_IN_CONDITIONS) kinds[k] = true;
    for (const auto& [k, v] : m_Conditions) kinds[k] = true;
    std::vector<std::string> out;
    for (const auto& [k, v] : kinds) out.push_back(k);
    return out;
}

std::vector<std::string> Rules::EffectKinds() const {
    std::vector<std::string> out = {"if"};
    for (const auto& [k, v] : m_Effects) out.push_back(k);
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> Rules::EventTypes() const {
    std::vector<std::string> out;
    for (const auto& [k, v] : m_Events) out.push_back(k);
    return out;
}

// ---- Parsing ----

Conditions Rules::ParseConditions(const json& j, const std::string& where,
                                  std::vector<std::string>& errors) const {
    Conditions out;
    if (j.is_array()) {
        for (size_t i = 0; i < j.size(); ++i)
            if (auto c = ParseCondition(j[i], where + "[" + std::to_string(i) + "]", errors))
                out.push_back(std::move(*c));
    } else if (auto c = ParseCondition(j, where, errors)) {
        out.push_back(std::move(*c));
    }
    return out;
}

std::optional<Condition> Rules::ParseCondition(const json& j, const std::string& where,
                                               std::vector<std::string>& errors) const {
    const auto kind = SingleKey(j, where, "condition", errors);
    if (!kind) return std::nullopt;
    const json& arg = j.begin().value();
    const std::string here = where + ": " + *kind;

    Condition c;
    c.kind = *kind;
    if (*kind == "all" || *kind == "any") {
        if (!arg.is_array()) {
            errors.push_back(here + ": expected a list of conditions");
            return std::nullopt;
        }
        c.nested = ParseConditions(arg, here, errors);
        return c;
    }
    if (*kind == "not") {
        auto inner = ParseCondition(arg, here, errors);
        if (!inner) return std::nullopt;
        c.nested.push_back(std::move(*inner));
        return c;
    }
    const auto it = m_Conditions.find(*kind);
    if (it == m_Conditions.end()) {
        errors.push_back(where + ": unknown condition " + Quoted(*kind));
        return std::nullopt;
    }
    if (it->second.check) {
        if (const std::string problem = it->second.check(arg); !problem.empty()) {
            errors.push_back(here + ": " + problem);
            return std::nullopt;
        }
    }
    c.arg = arg;
    return c;
}

Effects Rules::ParseEffects(const json& j, const std::string& where, std::vector<std::string>& errors) const {
    Effects out;
    if (j.is_array()) {
        for (size_t i = 0; i < j.size(); ++i)
            if (auto e = ParseEffect(j[i], where + "[" + std::to_string(i) + "]", errors))
                out.push_back(std::move(*e));
    } else if (auto e = ParseEffect(j, where, errors)) {
        out.push_back(std::move(*e));
    }
    return out;
}

std::optional<Effect> Rules::ParseEffect(const json& j, const std::string& where,
                                         std::vector<std::string>& errors) const {
    Effect e;
    if (j.is_object() && j.contains("if")) {   // {"if": [...], "then": [...], "else": [...]}
        for (const auto& [key, value] : j.items()) {
            if (key != "if" && key != "then" && key != "else") {
                errors.push_back(where + ": unexpected " + Quoted(key) + " in an if (if, then, else)");
                return std::nullopt;
            }
        }
        if (!j.contains("then") && !j.contains("else")) {
            errors.push_back(where + ": an if needs \"then\" or \"else\"");
            return std::nullopt;
        }
        e.kind = "if";
        e.when = ParseConditions(j["if"], where + ".if", errors);
        if (j.contains("then")) e.then = ParseEffects(j["then"], where + ".then", errors);
        if (j.contains("else")) e.otherwise = ParseEffects(j["else"], where + ".else", errors);
        return e;
    }

    const auto kind = SingleKey(j, where, "effect", errors);
    if (!kind) return std::nullopt;
    const json& arg = j.begin().value();
    const auto it = m_Effects.find(*kind);
    if (it == m_Effects.end()) {
        errors.push_back(where + ": unknown effect " + Quoted(*kind));
        return std::nullopt;
    }
    if (it->second.check) {
        if (const std::string problem = it->second.check(arg); !problem.empty()) {
            errors.push_back(where + ": " + *kind + ": " + problem);
            return std::nullopt;
        }
    }
    e.kind = *kind;
    e.arg = arg;
    return e;
}

// ---- Evaluation ----

bool Rules::Holds(const Conditions& conditions, const GameContext& game) const {
    for (const auto& c : conditions)
        if (!Holds(c, game)) return false;
    return true;
}

bool Rules::Holds(const Condition& c, const GameContext& game) const {
    if (c.kind == "all") return Holds(c.nested, game);
    if (c.kind == "any") {
        for (const auto& n : c.nested)
            if (Holds(n, game)) return true;
        return false;
    }
    if (c.kind == "not") return !c.nested.empty() && !Holds(c.nested.front(), game);
    if (m_Watcher) m_Watcher(c.kind, c.arg);
    const auto it = m_Conditions.find(c.kind);
    if (it == m_Conditions.end()) {
        LOG_ERROR("Rules: condition \"{}\" is not registered", c.kind);
        return false;
    }
    return it->second.test(game, c.arg);
}

void Rules::Run(const Effects& effects, GameContext& game, EffectResult& out) const {
    for (const auto& e : effects) {
        if (e.kind == "if") {
            Run(Holds(e.when, game) ? e.then : e.otherwise, game, out);
            continue;
        }
        const auto it = m_Effects.find(e.kind);
        if (it == m_Effects.end()) {
            LOG_ERROR("Rules: effect \"{}\" is not registered", e.kind);
            continue;
        }
        if (m_Watcher) m_Watcher(e.kind, e.arg);
        it->second.apply(game, e.arg, out);
    }
}

// ---- Arguments ----

namespace RuleArgs {

std::string CheckName(const json& arg) {
    if (!arg.is_string() || arg.get<std::string>().empty()) return "expected a name, got " + arg.dump();
    return "";
}

std::string CheckNames(const json& arg) {
    if (arg.is_string()) return CheckName(arg);
    if (!arg.is_array() || arg.empty()) return "expected a name or a list of names, got " + arg.dump();
    for (const auto& a : arg)
        if (const std::string p = CheckName(a); !p.empty()) return p;
    return "";
}

std::vector<std::string> Names(const json& arg) {
    if (arg.is_string()) return {arg.get<std::string>()};
    std::vector<std::string> out;
    for (const auto& a : arg) out.push_back(a.get<std::string>());
    return out;
}

std::string CheckItem(const json& arg) {
    std::string name;
    if (arg.is_string()) {
        name = arg.get<std::string>();
    } else if (arg.is_object() && arg.contains("item") && arg["item"].is_string()) {
        for (const auto& [key, value] : arg.items())
            if (key != "item" && key != "count") return "unexpected " + Quoted(key) + " (item, count)";
        if (arg.contains("count") && (!arg["count"].is_number_integer() || arg["count"].get<int>() < 1))
            return "count must be a whole number >= 1";
        name = arg["item"].get<std::string>();
    } else {
        return "expected an item name or {\"item\": NAME, \"count\": N}, got " + arg.dump();
    }
    if (!ItemDatabase::Has(name)) return "unknown item " + Quoted(name) + " (not in items.json)";
    return "";
}

ItemArg ReadItem(const json& arg) {
    if (arg.is_string()) return {arg.get<std::string>(), 1};
    return {arg["item"].get<std::string>(), arg.value("count", 1)};
}

}  // namespace RuleArgs

std::optional<WarpTarget> ParseWarp(const std::string& data) {
    std::istringstream ss(data);
    WarpTarget target;
    std::string extra;
    if (ss >> target.mapFile >> target.x >> target.y && !(ss >> extra)) return target;
    return std::nullopt;
}

// ---- The engine's kinds ----

void RegisterEngineRules(Rules& rules, ActionScreen& screen) {
    using namespace RuleArgs;

    rules.AddCondition(
        "flag", [](const GameContext& g, const json& a) { return g.Flag(a.get<std::string>()); }, CheckName);
    rules.AddCondition(
        "not_flag", [](const GameContext& g, const json& a) { return !g.Flag(a.get<std::string>()); },
        CheckName);
    rules.AddCondition(
        "has_item",
        [](const GameContext& g, const json& a) {
            const auto item = ReadItem(a);
            return g.ItemCount(item.item) >= item.count;
        },
        CheckItem);

    rules.AddEffect(
        "set_flag",
        [](GameContext& g, const json& a, EffectResult&) {
            for (const auto& name : Names(a)) g.SetFlag(name, true);
        },
        CheckNames);
    rules.AddEffect(
        "clear_flag",
        [](GameContext& g, const json& a, EffectResult&) {
            for (const auto& name : Names(a)) g.SetFlag(name, false);
        },
        CheckNames);
    rules.AddEffect(
        "give_item",
        [](GameContext& g, const json& a, EffectResult&) {
            const auto item = ReadItem(a);
            g.GiveItem(item.item, ItemDatabase::GetProperties(item.item).category, item.count);
            LOG_INFO("Player received: {} (qty: {})", item.item, item.count);
        },
        CheckItem);
    rules.AddEffect(
        "take_item",
        [](GameContext& g, const json& a, EffectResult&) {
            const auto item = ReadItem(a);
            if (!g.TakeItem(item.item, item.count))
                LOG_WARN("take_item: the player has fewer than {} {}; nothing taken", item.count, item.item);
        },
        CheckItem);
    rules.AddEffect(
        "say",
        [](GameContext&, const json& a, EffectResult& out) {
            for (const auto& line : Names(a)) out.dialogue.push_back(line);
        },
        [](const json& a) { return CheckNames(a).empty() ? "" : "expected a line or a list of lines"; });
    rules.AddEffect(
        "warp",
        [&screen](GameContext&, const json& a, EffectResult&) {
            const auto target = ParseWarp(a.get<std::string>());
            screen.Warp(target->mapFile, target->x, target->y);
        },
        [](const json& a) -> std::string {
            const auto target = a.is_string() ? ParseWarp(a.get<std::string>()) : std::nullopt;
            if (!target) return "expected \"MAP X Y\", got " + a.dump();
            const std::string ground = ResourcePaths::Root() + "/maps/" + target->mapFile + "_ground.csv";
            if (!std::filesystem::exists(std::filesystem::u8path(ground)))
                return "no map " + Quoted(target->mapFile) + " in Resources/maps";
            return "";
        });
    rules.AddEffect(
        "shop",
        [&screen](GameContext&, const json& a, EffectResult&) {
            std::vector<ShopItem> items;
            for (const auto& entry : a) items.push_back({entry["itemName"].get<std::string>(), entry.value("quantity", -1)});
            screen.OpenShop(items);
        },
        [](const json& a) -> std::string {
            if (!a.is_array() || a.empty()) return "expected a list of {\"itemName\": NAME, \"quantity\": N}";
            for (const auto& entry : a) {
                if (!entry.is_object() || !entry.contains("itemName") || !entry["itemName"].is_string())
                    return "each item needs \"itemName\", got " + entry.dump();
                const std::string name = entry["itemName"].get<std::string>();
                if (!ItemDatabase::Has(name)) return "unknown item " + Quoted(name) + " (not in items.json)";
                if (entry.contains("quantity") && !entry["quantity"].is_number_integer())
                    return "quantity must be a whole number (-1 = unlimited)";
            }
            return "";
        });

    using Use = KindInfo::Use;
    const std::string name = "\"name\" or [\"name\", ...]";
    const std::string item = "\"Item\" or {\"item\": \"Item\", \"count\": N}";
    rules.Describe("flag", {"true if the flag is set", "\"flag_name\"", "flag", Use::READS, ArgSpec::Name("flag")});
    rules.Describe("not_flag", {"true if the flag is not set", "\"flag_name\"", "flag", Use::READS, ArgSpec::Name("flag")});
    rules.Describe("has_item", {"true if the player has the item (count, default 1)", item, "item", Use::READS, ArgSpec::Item()});
    rules.Describe("set_flag", {"sets one or more flags", name, "flag", Use::SETS, ArgSpec::Names("flag")});
    rules.Describe("clear_flag", {"clears one or more flags", name, "flag", Use::CLEARS, ArgSpec::Names("flag")});
    rules.Describe("give_item", {"gives the player an item from items.json", item, "item", Use::SETS, ArgSpec::Item()});
    rules.Describe("take_item", {"takes an item, only if the player has enough", item, "item", Use::CLEARS, ArgSpec::Item()});
    rules.Describe("say", {"shows lines after the effects run", "\"line\" or [\"line\", ...]", "", Use::NONE, ArgSpec::Lines()});
    rules.Describe("warp", {"moves the player to a map", "\"MapName X Y\"", "", Use::NONE, ArgSpec::MapCell()});
    rules.Describe("shop", {"opens a shop", "[{\"itemName\": \"Item\", \"quantity\": N}, ...]", "item", Use::SETS,   // what it sells can be had
                            ArgSpec::List(ArgSpec::Object({ArgSpec::Name("item").Key("itemName"), ArgSpec::Integer(-1).Key("quantity").Optional()}))});
    rules.AddNames("item", [] { return ItemDatabase::Names(); });

    using A = ArgSpec;
    rules.DescribeEvent("MapEntered", "the player arrives in a map", {A::Name("map").Key("map")});
    rules.DescribeEvent("NpcTalkedTo", "the player starts talking to an NPC", {A::Integer(0).Key("npc")});
    rules.DescribeEvent("DialogueEnded", "a dialogue closes", {A::Integer(0).Key("npc"), A::Name("dialogue").Key("dialogue")});
    rules.DescribeEvent("ItemObtained", "the player gets an item", {A::Name("item").Key("item"), A::Integer(1).Key("count")});
    rules.DescribeEvent("FlagChanged", "a flag is set or cleared", {A::Name("flag").Key("flag"), A::Bool().Key("value")});
    rules.DescribeEvent("PropExamined", "the player examines a prop",
                        {A::Name("map").Key("map"), A::Integer(0).Key("prop"), A::Integer(0).Key("x"), A::Integer(0).Key("y")});
    rules.DescribeEvent("ZoneEntered", "the player stands still in a zone of zones.json", {A::Name("zone").Key("zone"), A::Name("map").Key("map")});
}

void RegisterScreenRules(Rules& rules, ActionScreen& screen, const std::vector<std::string>& names) {
    std::string known;
    for (const auto& name : names) known += (known.empty() ? "" : ", ") + name;
    rules.AddEffect(
        "open_screen", [&screen](GameContext&, const json& a, EffectResult&) { screen.OpenScreen(a.get<std::string>()); },
        [names, known](const json& a) -> std::string {
            if (const std::string p = RuleArgs::CheckName(a); !p.empty()) return p;
            const bool ok = std::find(names.begin(), names.end(), a.get<std::string>()) != names.end();
            return ok ? "" : "no screen " + a.dump() + " (" + known + ")";
        });
    rules.Describe("open_screen", {"opens a screen of the game (" + known + ")", "\"name\"", "screen", KindInfo::Use::SETS, ArgSpec::Name("screen")});
    rules.AddNames("screen", [names] { return names; });
}
