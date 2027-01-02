#include "StoryRef.hpp"

#include <nlohmann/json.hpp>

#include <cctype>
#include <fstream>

namespace {

// The data files whose entries a ref can name by id: kind, file, list.
struct ListFile {
    const char* kind;
    const char* file;
    const char* list;
};
constexpr ListFile LIST_FILES[] = {
    {"npc", "npcs.json", "npcs"},          {"dialogue", "dialogues.json", "dialogues"}, {"trigger", "triggers.json", "triggers"},
    {"zone", "zones.json", "zones"},       {"item", "items.json", "items"},             {"prop", "props.json", "props"},
    {"tile", "tiles.json", "tiles"},       {"situation", "story.json", "situations"},   {"quest", "story.json", "quests"},
    {"ending", "story.json", "endings"},
};

std::string Escape(const std::string& key) {   // RFC 6901
    std::string out;
    for (char c : key) {
        if (c == '~') out += "~0";
        else if (c == '/') out += "~1";
        else out += c;
    }
    return out;
}

bool IdMatches(const nlohmann::json& id, const std::string& wanted) {
    if (id.is_string()) return id.get<std::string>() == wanted;
    if (id.is_number_integer()) return std::to_string(id.get<long long>()) == wanted;
    return false;
}

}  // namespace

std::string StoryRef::Text() const { return kind + ":" + id + (pointer.empty() ? "" : "#" + pointer); }

std::optional<StoryRef> StoryRef::Parse(const std::string& text) {
    const auto colon = text.find(':');
    if (colon == std::string::npos || colon == 0) return std::nullopt;
    StoryRef ref;
    ref.kind = text.substr(0, colon);
    for (char c : ref.kind)
        if (!std::islower(static_cast<unsigned char>(c))) return std::nullopt;
    const auto hash = text.find('#', colon + 1);
    ref.id = text.substr(colon + 1, hash == std::string::npos ? std::string::npos : hash - colon - 1);
    if (ref.id.empty()) return std::nullopt;
    if (hash != std::string::npos) {
        ref.pointer = text.substr(hash + 1);
        if (ref.pointer.empty() || ref.pointer[0] != '/') return std::nullopt;
    }
    return ref;
}

StoryRef StoryRef::Child(const std::string& key) const { return {kind, id, pointer + "/" + Escape(key)}; }
StoryRef StoryRef::Child(size_t index) const { return {kind, id, pointer + "/" + std::to_string(index)}; }

std::optional<StoryRef::Place> StoryRef::Resolve(const std::string& root) const {
    if (kind == "map") return Place{"maps/" + id + "_props.csv", pointer};
    if (kind == "data") return Place{"data/" + id, pointer};
    for (const auto& lf : LIST_FILES) {
        if (kind != lf.kind) continue;
        std::ifstream in(root + "/data/" + lf.file);
        if (!in) return std::nullopt;
        const auto file = nlohmann::json::parse(in, nullptr, false);
        if (!file.is_object() || !file.contains(lf.list) || !file[lf.list].is_array()) return std::nullopt;
        const auto& list = file[lf.list];
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i].is_object() && list[i].contains("id") && IdMatches(list[i]["id"], id))
                return Place{std::string("data/") + lf.file, "/" + std::string(lf.list) + "/" + std::to_string(i) + pointer};
        return std::nullopt;
    }
    return std::nullopt;
}
