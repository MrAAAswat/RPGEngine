#include "RuleForm.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <sstream>

using nlohmann::ordered_json;
using Pointer = ordered_json::json_pointer;

namespace {

const char* const HERE = "@";   // where, in errors about one entry alone

bool IsGroup(const std::string& kind) { return kind == "all" || kind == "any" || kind == "not"; }

// The first problem, without the "@: " that names the entry.
std::string FirstProblem(const std::vector<std::string>& errors) {
    if (errors.empty()) return "";
    const std::string prefix = std::string(HERE) + ": ";
    return errors.front().rfind(prefix, 0) == 0 ? errors.front().substr(prefix.size()) : errors.front();
}

bool IsIndex(const std::string& token) {
    return !token.empty() && std::all_of(token.begin(), token.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
}

bool Empty(const ordered_json& container) { return container.is_null() || ((container.is_object() || container.is_array()) && container.empty()); }

}  // namespace

// ---- RuleForm ----

RuleForm::RuleForm(const Rules& rules, Mode mode, ordered_json value, std::string where)
    : m_Rules(rules), m_Mode(mode), m_Value(std::move(value)), m_Where(std::move(where)) {}

ordered_json* RuleForm::Node(const std::string& path) {
    try {
        const Pointer p(path);
        return m_Value.contains(p) ? &m_Value.at(p) : nullptr;
    } catch (const std::exception&) {
        return nullptr;
    }
}

const ordered_json* RuleForm::Node(const std::string& path) const { return const_cast<RuleForm*>(this)->Node(path); }

std::optional<RuleForm::Mode> RuleForm::ContainerMode(const std::string& path) const {
    Mode mode = m_Mode;
    std::vector<std::string> tokens;
    // Walk the pointer's tokens: a group's key says what its container holds.
    std::string rest = path;
    while (!rest.empty()) {
        if (rest[0] != '/') return std::nullopt;
        const size_t next = rest.find('/', 1);
        tokens.push_back(rest.substr(1, next == std::string::npos ? std::string::npos : next - 1));
        rest = next == std::string::npos ? "" : rest.substr(next);
    }
    for (const auto& t : tokens) {
        if (t == "all" || t == "any" || t == "not" || t == "if") mode = Mode::CONDITIONS;
        else if (t == "then" || t == "else") mode = Mode::EFFECTS;
        else if (!IsIndex(t)) return std::nullopt;
    }
    const ordered_json* node = Node(path);
    if (node) {
        if (node->is_array() || node->is_null()) return mode;
        // One object: an entry standing alone in its container (the value, or a group's only entry).
        if (!node->is_object()) return std::nullopt;
        if (tokens.empty() || !IsIndex(tokens.back())) return mode;
        return std::nullopt;
    }
    // An if's "then" or "else" that isn't there yet.
    if (tokens.empty() || (tokens.back() != "then" && tokens.back() != "else")) return std::nullopt;
    const ordered_json* owner = Node(path.substr(0, path.size() - tokens.back().size() - 1));
    if (owner && owner->is_object() && owner->contains("if")) return Mode::EFFECTS;
    return std::nullopt;
}

std::string RuleForm::KindOf(const ordered_json& entry, bool condition) const {
    if (!condition && entry.is_object() && entry.contains("if")) return "if";
    if (entry.is_object() && entry.size() == 1) return entry.begin().key();
    return "?";
}

std::string RuleForm::ErrorOf(const ordered_json& entry, bool condition) const {
    std::vector<std::string> errors;
    const std::string kind = KindOf(entry, condition);
    if (condition && (kind == "all" || kind == "any")) {
        if (!entry.begin().value().is_array()) return kind + ": expected a list of conditions";
        return "";
    }
    if (condition && kind == "not") {
        const ordered_json& inner = entry.begin().value();
        if (inner.is_object() && !inner.empty()) return "";
        if (Empty(inner)) return "not: choose the condition it turns around";
        m_Rules.ParseConditions(nlohmann::json(entry), HERE, errors);
        return FirstProblem(errors);
    }
    if (!condition && kind == "if") {   // its own problems only; its entries have rows
        m_Rules.ParseEffects(nlohmann::json(entry), HERE, errors);
        const std::string own = std::string(HERE) + ": ";
        for (const auto& e : errors)
            if (e.rfind(own, 0) == 0) return e.substr(own.size());
        return "";
    }
    if (condition) m_Rules.ParseConditions(nlohmann::json(entry), HERE, errors);
    else m_Rules.ParseEffects(nlohmann::json(entry), HERE, errors);
    return FirstProblem(errors);
}

void RuleForm::AddRows(const ordered_json& container, const std::string& path, int depth, bool condition,
                       std::vector<Row>& rows) const {
    auto entry = [&](const ordered_json& e, const std::string& at) {
        Row row;
        row.path = at;
        row.depth = depth;
        row.condition = condition;
        row.kind = KindOf(e, condition);
        row.error = ErrorOf(e, condition);
        const bool group = condition ? IsGroup(row.kind) : row.kind == "if";
        if (!group && row.kind != "?") row.arg = e.begin().value();
        rows.push_back(row);
        if (condition && (row.kind == "all" || row.kind == "any") && e.begin().value().is_array())
            AddRows(e.begin().value(), at + "/" + row.kind, depth + 1, true, rows);
        else if (condition && row.kind == "not")
            AddRows(e.begin().value(), at + "/not", depth + 1, true, rows);
        else if (!condition && row.kind == "if") {
            AddRows(e["if"], at + "/if", depth + 1, true, rows);
            for (const char* section : {"then", "else"}) {
                if (!e.contains(section)) continue;
                Row head;
                head.path = at + "/" + section;
                head.depth = depth;
                head.kind = section;
                head.section = true;
                rows.push_back(head);
                AddRows(e[section], head.path, depth + 1, false, rows);
            }
        }
    };
    if (container.is_array()) {
        for (size_t i = 0; i < container.size(); ++i) entry(container[i], path + "/" + std::to_string(i));
    } else if (container.is_object() && !container.empty()) {
        entry(container, path);
    } else if (!container.is_null()) {
        Row bad;   // a number or a string where entries belong
        bad.path = path;
        bad.depth = depth;
        bad.kind = "?";
        bad.condition = condition;
        bad.error = condition ? "expected a condition or a list of them" : "expected an effect or a list of them";
        rows.push_back(bad);
    }
}

std::vector<RuleForm::Row> RuleForm::Rows() const {
    std::vector<Row> rows;
    AddRows(m_Value, "", 0, m_Mode == Mode::CONDITIONS, rows);
    return rows;
}

std::vector<std::string> RuleForm::Errors() const {
    std::vector<std::string> errors;
    if (m_Value.is_null()) return errors;   // nothing written yet
    if (m_Mode == Mode::CONDITIONS) m_Rules.ParseConditions(nlohmann::json(m_Value), m_Where, errors);
    else m_Rules.ParseEffects(nlohmann::json(m_Value), m_Where, errors);
    return errors;
}

std::vector<std::pair<std::string, bool>> RuleForm::Explain(const GameContext& game) const {
    std::vector<std::pair<std::string, bool>> out;
    for (const Row& row : Rows()) {
        if (!row.condition || row.section) continue;
        const ordered_json* entry = Node(row.path);
        std::vector<std::string> errors;
        const Conditions parsed = entry ? m_Rules.ParseConditions(nlohmann::json(*entry), HERE, errors) : Conditions{};
        out.emplace_back(row.path, errors.empty() && entry && m_Rules.Holds(parsed, game));
    }
    return out;
}

// ---- Changes ----

ordered_json RuleForm::Default(const ArgSpec& spec) {
    switch (spec.type) {
    case ArgSpec::Type::ENUM: return spec.values.empty() ? ordered_json("") : ordered_json(spec.values.front());
    case ArgSpec::Type::INTEGER: {
        int value = 0;
        if (spec.min && value < *spec.min) value = *spec.min;
        if (spec.max && value > *spec.max) value = *spec.max;
        return value;
    }
    case ArgSpec::Type::BOOL: return false;
    case ArgSpec::Type::OBJECT: {
        ordered_json o = ordered_json::object();
        for (const auto& f : spec.fields)
            if (!f.optional) o[f.key] = Default(f);
        return o;
    }
    case ArgSpec::Type::LIST: return ordered_json::array();
    default: return "";   // a name, lines, a map cell: chosen or typed next
    }
}

std::string RuleForm::Describe(const ordered_json& value, Mode mode) {
    const bool condition = mode == Mode::CONDITIONS;
    std::vector<std::string> parts;
    auto one = [&](const ordered_json& e) -> std::string {
        if (!e.is_object() || e.empty()) return "?";
        if (!condition && e.contains("if")) {
            std::string text = "if " + Describe(e["if"], Mode::CONDITIONS);
            if (e.contains("then")) text += " then " + Describe(e["then"], Mode::EFFECTS);
            if (e.contains("else")) text += " else " + Describe(e["else"], Mode::EFFECTS);
            return text;
        }
        const std::string kind = e.begin().key();
        const ordered_json& arg = e.begin().value();
        if (condition && kind == "not") return "not " + Describe(arg, mode);
        if (condition && (kind == "all" || kind == "any")) {
            std::string inner;
            for (const auto& c : arg.is_array() ? arg : ordered_json::array())
                inner += (inner.empty() ? "" : kind == "all" ? " and " : " or ") + Describe(c, mode);
            return "(" + inner + ")";
        }
        std::string text;
        if (arg.is_string()) text = arg.get<std::string>();
        else if (arg.is_array() && std::all_of(arg.begin(), arg.end(), [](const ordered_json& a) { return a.is_string(); }))
            text = ArgValue::Join(ArgValue::List(arg), ", ");
        else text = arg.dump();
        return kind + (text.empty() ? "" : " " + text);
    };
    if (value.is_array())
        for (const auto& e : value) parts.push_back(one(e));
    else if (value.is_object() && !value.empty())
        parts.push_back(one(value));
    if (parts.empty()) return condition ? "always" : "nothing";
    return ArgValue::Join(parts, condition ? " and " : "; ");
}

bool RuleForm::Fits(const std::string& kind, bool condition) const {
    return condition ? m_Rules.HasCondition(kind) : m_Rules.HasEffect(kind);
}

ordered_json RuleForm::NewEntry(const std::string& kind, bool condition) const {
    ordered_json e = ordered_json::object();
    if (condition && (kind == "all" || kind == "any")) e[kind] = ordered_json::array();
    else if (condition && kind == "not") e[kind] = ordered_json::object();
    else if (!condition && kind == "if") {
        e["if"] = ordered_json::array();
        e["then"] = ordered_json::array();
    } else {
        const KindInfo* info = m_Rules.Info(kind);
        e[kind] = info ? Default(info->spec) : ordered_json("");
    }
    return e;
}

// The container an entry is in: its parent list, or the entry itself when it stands alone.
bool RuleForm::ParentOf(const std::string& path, std::string& parent, std::string& last) const {
    const size_t slash = path.rfind('/');
    if (slash == std::string::npos) {   // the value itself
        parent = path;
        last.clear();
        return true;
    }
    last = path.substr(slash + 1);
    parent = path.substr(0, slash);
    const ordered_json* container = Node(parent);
    if (IsIndex(last) && container && container->is_array()) return true;
    parent = path;   // alone in its container
    last.clear();
    return true;
}

std::optional<std::string> RuleForm::Add(const std::string& parent, const std::string& kind) {
    const auto mode = ContainerMode(parent);
    if (!mode) return std::nullopt;
    const bool condition = *mode == Mode::CONDITIONS;
    if (!Fits(kind, condition)) return std::nullopt;
    ordered_json* container = Node(parent);
    if (!container) {   // an if's new "else" (or "then")
        const size_t slash = parent.rfind('/');
        ordered_json* owner = Node(parent.substr(0, slash));
        if (!owner) return std::nullopt;
        (*owner)[parent.substr(slash + 1)] = ordered_json::array();
        container = Node(parent);
    }
    const bool slot = parent.size() >= 4 && parent.compare(parent.size() - 4, 4, "/not") == 0;   // holds one
    ordered_json entry = NewEntry(kind, condition);
    if (Empty(*container)) {
        if (slot) {
            *container = std::move(entry);
            return parent;
        }
        *container = ordered_json::array({std::move(entry)});
        return parent + "/0";
    }
    if (container->is_array()) {
        container->push_back(std::move(entry));
        return parent + "/" + std::to_string(container->size() - 1);
    }
    if (slot || !container->is_object()) return std::nullopt;
    *container = ordered_json::array({*container, std::move(entry)});   // one entry becomes a list of two
    return parent + "/1";
}

bool RuleForm::SetKind(const std::string& path, const std::string& kind) {
    ordered_json* entry = Node(path);
    std::string parent, last;
    if (!entry || !entry->is_object() || !ParentOf(path, parent, last)) return false;
    const auto mode = ContainerMode(parent);
    if (!mode) return false;
    const bool condition = *mode == Mode::CONDITIONS;
    const std::string old = KindOf(*entry, condition);
    if (!Fits(kind, condition)) return false;
    if (old == kind) return true;
    const bool oldGroup = condition ? IsGroup(old) : old == "if";
    const bool newGroup = condition ? IsGroup(kind) : kind == "if";
    if (condition && (old == "all" || old == "any") && (kind == "all" || kind == "any")) {
        ordered_json e = ordered_json::object();
        e[kind] = entry->begin().value();
        *entry = std::move(e);
        return true;
    }
    if (oldGroup || newGroup || old == "?") {
        *entry = NewEntry(kind, condition);
        return true;
    }
    // A plain kind keeps its argument if the new kind takes it.
    ordered_json kept = ordered_json::object();
    kept[kind] = entry->begin().value();
    std::vector<std::string> errors;
    if (condition) m_Rules.ParseConditions(nlohmann::json(kept), HERE, errors);
    else m_Rules.ParseEffects(nlohmann::json(kept), HERE, errors);
    *entry = errors.empty() ? std::move(kept) : NewEntry(kind, condition);
    return true;
}

bool RuleForm::SetArg(const std::string& path, ordered_json arg) {
    ordered_json* entry = Node(path);
    std::string parent, last;
    if (!entry || !entry->is_object() || entry->size() != 1 || !ParentOf(path, parent, last)) return false;
    const auto mode = ContainerMode(parent);
    if (!mode) return false;
    const std::string kind = entry->begin().key();
    if (*mode == Mode::CONDITIONS ? IsGroup(kind) : kind == "if") return false;
    entry->begin().value() = std::move(arg);
    return true;
}

bool RuleForm::Remove(const std::string& path) {
    ordered_json* entry = Node(path);
    std::string parent, last;
    if (!entry || !entry->is_object() || !ParentOf(path, parent, last)) return false;
    if (!last.empty()) {
        Node(parent)->erase(static_cast<size_t>(std::stoul(last)));
        return true;
    }
    // Alone in its container: the container is left empty (a not keeps its place, to be filled).
    const bool slot = path.size() >= 4 && path.compare(path.size() - 4, 4, "/not") == 0;
    *entry = slot ? ordered_json::object() : ordered_json::array();
    return true;
}

bool RuleForm::RemoveSection(const std::string& ifPath, const std::string& section) {
    ordered_json* entry = Node(ifPath);
    if (!entry || !entry->is_object() || !entry->contains("if") || (section != "then" && section != "else")) return false;
    if (!entry->contains(section)) return false;
    entry->erase(section);
    return true;
}

bool RuleForm::Move(const std::string& path, int by) {
    std::string parent, last;
    if (!Node(path) || !ParentOf(path, parent, last) || last.empty()) return false;
    ordered_json& list = *Node(parent);
    const long from = std::stol(last), to = from + by;
    if (to < 0 || to >= static_cast<long>(list.size())) return false;
    ordered_json moved = list[static_cast<size_t>(from)];
    list.erase(static_cast<size_t>(from));
    list.insert(list.begin() + to, std::move(moved));
    return true;
}

bool RuleForm::Wrap(const std::string& path, const std::string& group) {
    ordered_json* entry = Node(path);
    std::string parent, last;
    if (!entry || !entry->is_object() || entry->empty() || !ParentOf(path, parent, last)) return false;
    const auto mode = ContainerMode(parent);
    if (!mode) return false;
    ordered_json wrapped = ordered_json::object();
    if (*mode == Mode::CONDITIONS && group == "not") wrapped["not"] = *entry;
    else if (*mode == Mode::CONDITIONS && (group == "all" || group == "any")) wrapped[group] = ordered_json::array({*entry});
    else if (*mode == Mode::EFFECTS && group == "if") {
        wrapped["if"] = ordered_json::array();
        wrapped["then"] = ordered_json::array({*entry});
    } else {
        return false;
    }
    *entry = std::move(wrapped);
    return true;
}

// ---- KindCatalog ----

std::string KindCatalog::Label(const std::string& kind) const {
    const KindInfo* info = Info(kind);
    if (!info || info->plain.empty() || info->plain == kind) return kind;
    return simple ? info->plain : info->plain + " (" + kind + ")";
}

KindCatalog::KindCatalog(const Rules& rules) : m_Rules(rules) {}

std::vector<std::string> KindCatalog::Kinds(RuleForm::Mode mode) const {
    const bool condition = mode == RuleForm::Mode::CONDITIONS;
    std::vector<std::string> out = condition ? std::vector<std::string>{"all", "any", "not"} : std::vector<std::string>{"if"};
    std::vector<std::pair<std::string, std::string>> rest;   // (topic, kind); no topic last
    for (const auto& kind : condition ? m_Rules.ConditionKinds() : m_Rules.EffectKinds()) {
        if (std::find(out.begin(), out.end(), kind) != out.end()) continue;
        const KindInfo* info = m_Rules.Info(kind);
        rest.emplace_back(info && !info->topic.empty() ? info->topic : "~", kind);
    }
    std::sort(rest.begin(), rest.end());
    for (const auto& [topic, kind] : rest) out.push_back(kind);
    return out;
}

const KindInfo* KindCatalog::Info(const std::string& kind) const { return m_Rules.Info(kind); }

std::string KindCatalog::Summary(const std::string& kind) const {
    if (kind == "all") return "true if every condition in it holds";
    if (kind == "any") return "true if at least one condition in it holds";
    if (kind == "not") return "true if the condition in it doesn't hold";
    if (kind == "if") return "runs \"then\" if the conditions hold, else \"else\"";
    const KindInfo* info = m_Rules.Info(kind);
    return info ? info->summary : "";
}

std::vector<std::string> KindCatalog::Names(const std::string& source) const {
    std::set<std::string> all;
    for (auto& n : m_Rules.Names(source)) all.insert(n);
    if (const auto it = m_Extra.find(source); it != m_Extra.end())
        for (auto& n : it->second) all.insert(n);
    all.erase("");
    return {all.begin(), all.end()};
}

void KindCatalog::AddNames(const std::string& source, const std::vector<std::string>& extra) {
    auto& list = m_Extra[source];
    list.insert(list.end(), extra.begin(), extra.end());
}

std::vector<std::string> KindCatalog::Choices(const ArgSpec& spec) const {
    switch (spec.type) {
    case ArgSpec::Type::NAME:
    case ArgSpec::Type::NAMES:
    case ArgSpec::Type::ITEM:
    case ArgSpec::Type::MAP_CELL: return Names(spec.names);
    case ArgSpec::Type::ENUM: return spec.values;
    default: return {};
    }
}

// ---- ArgValue ----

namespace ArgValue {

std::vector<std::string> List(const ordered_json& arg) {
    std::vector<std::string> out;
    if (arg.is_string()) out.push_back(arg.get<std::string>());
    else if (arg.is_array())
        for (const auto& e : arg) out.push_back(e.is_string() ? e.get<std::string>() : e.dump());
    return out;
}

ordered_json FromList(const std::vector<std::string>& list, const ordered_json& before) {
    if (List(before) == list && (before.is_string() || before.is_array())) return before;
    if (list.empty()) return "";
    if (list.size() == 1) return list.front();
    return ordered_json(list);
}

std::string Join(const std::vector<std::string>& list, const std::string& between) {
    std::string out;
    for (size_t i = 0; i < list.size(); ++i) out += (i ? between : "") + list[i];
    return out;
}

std::vector<std::string> Split(const std::string& text, char at) {
    std::vector<std::string> out;
    std::string part;
    std::istringstream in(text);
    while (std::getline(in, part, at)) {
        const size_t a = part.find_first_not_of(" \t\r\n"), b = part.find_last_not_of(" \t\r\n");
        if (a != std::string::npos) out.push_back(part.substr(a, b - a + 1));
    }
    return out;
}

ItemCount Item(const ordered_json& arg) {
    ItemCount out;
    if (arg.is_string()) out.item = arg.get<std::string>();
    else if (arg.is_object()) {
        if (arg.contains("item") && arg["item"].is_string()) out.item = arg["item"].get<std::string>();
        if (arg.contains("count") && arg["count"].is_number_integer()) out.count = arg["count"].get<int>();
    }
    return out;
}

ordered_json FromItem(const ItemCount& item, const ordered_json& before) {
    const ItemCount was = Item(before);
    if (was.item == item.item && was.count == item.count && (before.is_string() || before.is_object())) return before;
    if (item.count == 1 && !before.is_object()) return item.item;
    ordered_json o = ordered_json::object();
    o["item"] = item.item;
    if (item.count != 1 || (before.is_object() && before.contains("count"))) o["count"] = item.count;
    return o;
}

Cell MapCell(const ordered_json& arg) {
    Cell out;
    if (!arg.is_string()) return out;
    std::istringstream in(arg.get<std::string>());
    in >> out.map >> out.x >> out.y;
    return out;
}

ordered_json FromCell(const Cell& cell) { return cell.map + " " + std::to_string(cell.x) + " " + std::to_string(cell.y); }

}  // namespace ArgValue
