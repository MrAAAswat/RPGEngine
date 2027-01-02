#pragma once
// A form for one conditions or effects value ("if", "visibleIf", "then"), as
// rows a person can change without typing JSON: what kind each is, its
// argument, groups (all, any, not; an effect's if/then/else), adding,
// removing, moving and wrapping. Pure: RuleFormWidget draws it.
//
// A place in the value is a JSON pointer ("" the value itself, "/0" its first
// entry, "/0/all/1", "/2/then/0"). Groups hold their entries in a container:
// a list, one object (a single entry, as "not" always has), or nothing yet.
// The value keeps its shape and key order: unchanged, Value() is the input.
#include "Rules.hpp"

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

class RuleForm {
public:
    enum class Mode { CONDITIONS, EFFECTS };
    struct Row {
        std::string path;      // the entry; for a section, its container
        int depth = 0;
        std::string kind;      // "flag", "all", "if"...; a section of an if: "then" or "else"
        nlohmann::ordered_json arg;   // the argument (null for groups and sections)
        bool condition = false;       // a condition (else an effect, or a section of effects)
        bool section = false;         // "then:" / "else:" of an if, not an entry
        std::string error;            // what is wrong with this entry alone, as Rules says it
    };

    // `where` names the value in errors, as the game's loader does: "npcs.json: NPC 101: then".
    RuleForm(const Rules& rules, Mode mode, nlohmann::ordered_json value, std::string where);

    const nlohmann::ordered_json& Value() const { return m_Value; }
    Mode RootMode() const { return m_Mode; }
    const std::string& Where() const { return m_Where; }
    std::vector<Row> Rows() const;
    // Whether the container at `path` holds conditions (else effects); nullopt if `path` is no container.
    std::optional<Mode> ContainerMode(const std::string& path) const;
    // Every problem, in the words of Rules::ParseConditions/ParseEffects (so --check says the same).
    std::vector<std::string> Errors() const;
    // Each condition entry and whether it holds now (groups included).
    std::vector<std::pair<std::string, bool>> Explain(const GameContext& game) const;

    // Adds an entry of `kind`, with its spec's default argument, at the end of the container
    // `parent` ("" for the value itself, "/0/then", "/1/all"; an if's "else" is made if missing).
    // Returns the new entry's path, or nullopt if `kind` doesn't belong there.
    std::optional<std::string> Add(const std::string& parent, const std::string& kind);
    // Changes an entry's kind; keeps the argument (or a group's entries) if it fits the new kind.
    bool SetKind(const std::string& path, const std::string& kind);
    bool SetArg(const std::string& path, nlohmann::ordered_json arg);
    bool Remove(const std::string& path);
    bool RemoveSection(const std::string& ifPath, const std::string& section);   // an if's "then" or "else"
    bool Move(const std::string& path, int by);
    // Puts an entry inside a group: conditions "not", "any" or "all"; effects "if" (as its "then").
    bool Wrap(const std::string& path, const std::string& group);

    // The default argument of a kind: what Add gives it.
    static nlohmann::ordered_json Default(const ArgSpec& spec);
    // A value in one line, with the kinds' names as the form shows them:
    // "flag met_ta1 and not has_item StudentCard"; "if ... then give_item StudentCard; set_flag met_ta1".
    static std::string Describe(const nlohmann::ordered_json& value, Mode mode);

private:
    struct Place {
        nlohmann::ordered_json* node = nullptr;
        nlohmann::ordered_json* parent = nullptr;   // the container: a list, or the group's object when it holds one
        std::string key;                            // the parent's key when it isn't a list
        size_t index = 0;
    };
    nlohmann::ordered_json* Node(const std::string& path);
    const nlohmann::ordered_json* Node(const std::string& path) const;
    std::string KindOf(const nlohmann::ordered_json& entry, bool condition) const;
    void AddRows(const nlohmann::ordered_json& container, const std::string& path, int depth, bool condition,
                 std::vector<Row>& rows) const;
    std::string ErrorOf(const nlohmann::ordered_json& entry, bool condition) const;
    nlohmann::ordered_json NewEntry(const std::string& kind, bool condition) const;
    bool ParentOf(const std::string& path, std::string& parent, std::string& last) const;
    bool Fits(const std::string& kind, bool condition) const;

    const Rules& m_Rules;
    Mode m_Mode;
    nlohmann::ordered_json m_Value;
    std::string m_Where;
};

// What a picker offers: the kinds for a place, what they are, and the names
// each argument can take. Built from the game's Rules; tools add names only
// they know (every flag in StoryIndex, the maps).
class KindCatalog {
public:
    explicit KindCatalog(const Rules& rules);
    // Built-in groups first, then the registered kinds, grouped by topic.
    std::vector<std::string> Kinds(RuleForm::Mode mode) const;
    const KindInfo* Info(const std::string& kind) const;
    std::string Summary(const std::string& kind) const;   // for a tooltip; the built-ins' too
    // What a form calls a kind: "remember (set_flag)", in simple mode "remember"; its real name if it has no plain words.
    std::string Label(const std::string& kind) const;
    bool simple = false;   // simple mode: no real names beside plain words
    std::vector<std::string> Names(const std::string& source) const;   // Rules::Names plus AddNames, sorted
    void AddNames(const std::string& source, const std::vector<std::string>& extra);
    // The names a value of `spec` can take (NAME, NAMES, ITEM: its source; ENUM: its values; MAP_CELL: "map").
    std::vector<std::string> Choices(const ArgSpec& spec) const;

private:
    const Rules& m_Rules;
    std::map<std::string, std::vector<std::string>> m_Extra;
};

// The parts of an argument a form shows in separate boxes, and back. Each
// From* gives `before` back when nothing changed, so a form that is only
// looked at never changes the file.
namespace ArgValue {
std::vector<std::string> List(const nlohmann::ordered_json& arg);   // NAMES, LINES: a string or a list of them
nlohmann::ordered_json FromList(const std::vector<std::string>& list, const nlohmann::ordered_json& before);
std::string Join(const std::vector<std::string>& list, const std::string& between);
std::vector<std::string> Split(const std::string& text, char at);   // trimmed; empty parts left out
struct ItemCount {
    std::string item;
    int count = 1;
};
ItemCount Item(const nlohmann::ordered_json& arg);
nlohmann::ordered_json FromItem(const ItemCount& item, const nlohmann::ordered_json& before);
struct Cell {
    std::string map;
    int x = 0, y = 0;
};
Cell MapCell(const nlohmann::ordered_json& arg);
nlohmann::ordered_json FromCell(const Cell& cell);
}  // namespace ArgValue
