#include "StoryViewerModel.hpp"

#include "JsonEdit.hpp"
#include "RuleForm.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

std::pair<std::string, std::string> Split(const std::string& id) {
    const size_t colon = id.find(':');
    if (colon == std::string::npos) return {"", id};
    return {id.substr(0, colon), id.substr(colon + 1)};
}

std::string Lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void AddOnce(std::vector<std::string>& list, const std::string& value) {
    if (std::find(list.begin(), list.end(), value) == list.end()) list.push_back(value);
}

// What conditions read: "flag:x" for {"flag": "x"}, inside all/any/not too.
void ReadBy(const json& j, const Rules& rules, std::vector<std::string>& out) {
    if (j.is_array()) {
        for (const auto& e : j) ReadBy(e, rules, out);
        return;
    }
    if (!j.is_object()) return;
    for (const auto& [key, value] : j.items()) {
        if (const KindInfo* info = rules.Info(key);
            info && !info->topic.empty() && info->use == KindInfo::Use::READS) {
            if (value.is_string()) AddOnce(out, info->topic + ":" + value.get<std::string>());
            if (value.is_array())
                for (const auto& v : value)
                    if (v.is_string()) AddOnce(out, info->topic + ":" + v.get<std::string>());
        }
        ReadBy(value, rules, out);
    }
}

bool ReadFile(const std::string& path, std::string& text) {
    std::ifstream in(fs::u8path(path), std::ios::binary);
    if (!in) return false;
    std::ostringstream s;
    s << in.rdbuf();
    text = s.str();
    return true;
}

}  // namespace

void StoryViewerModel::Show(const Rules& rules, const Story& story, StoryIndex index, StoryReach reach,
                            std::vector<Finding> findings) {
    m_Rules = &rules;
    m_Story = &story;
    m_Index = std::make_unique<StoryIndex>(std::move(index));
    m_Reach = std::move(reach);
    m_Graph = StoryGraph::FromStory(story, *m_Index);
    m_Layout = StoryLayout::Arrange(m_Graph);
    m_Findings = std::move(findings);
    if (!m_Selected.empty() && !Known(m_Selected)) m_Selected.clear();
}

void StoryViewerModel::Load(const ContentTools::GameRuleSet& game, const std::string& root) {
    StoryIndex index = game.Story();
    StoryReach reach = game.Reach();
    std::vector<Finding> findings;
    auto add = [&](const std::vector<std::string>& texts, bool problem) {
        for (const auto& t : texts) findings.push_back({t, problem, NodeIn(t)});
    };
    add(game.Errors(), true);
    add(ContentTools::CheckNpcs(game.Get()), true);
    add(ContentTools::CheckTriggers(game.Get()), true);
    const ContentTools::StoryFindings outline = ContentTools::CheckStoryOutline(game.Outline(), reach, index, root);
    add(outline.problems, true);
    add(outline.warnings, false);
    Show(game.Get(), game.Outline(), std::move(index), std::move(reach), std::move(findings));
}

bool StoryViewerModel::Known(const std::string& id) const {
    if (m_Graph.Find(id)) return true;
    const auto [topic, name] = Split(id);
    if (topic.empty() || !m_Index) return false;
    if (topic == "situation") return m_Story && m_Story->Find(name);
    if (m_Index->Things().count({topic, name})) return true;
    if (topic == "flag" && m_Story && m_Story->Flags().count(name)) return true;   // listed in story.json, used nowhere yet
    if (topic == "dialogue")
        for (const auto& s : m_Index->Starts())
            if (s.dialogue == name) return true;
    return false;
}

std::string StoryViewerModel::Resolve(const std::string& id) const {
    if (Known(id)) return id;
    if (id.find(':') != std::string::npos) return "";
    for (const auto& n : m_Graph.nodes)
        if (n.name == id) return n.id;
    return "";
}

bool StoryViewerModel::Select(const std::string& id) {
    const std::string full = Resolve(id);
    if (full.empty()) return false;
    m_Selected = full;
    return true;
}

std::string StoryViewerModel::Badge(const std::string& id) const {
    const auto [topic, name] = Split(id);
    if (topic.empty() || !m_Index) return "";
    if (topic == "situation") {
        const StorySituation* s = m_Story ? m_Story->Find(name) : nullptr;
        if (!s || m_Reach.Got("situation", name)) return "";
        return "can never be reached: " + ContentTools::WhyUnreachable(*s, m_Reach);
    }
    if (topic == "dialogue") return m_Reach.dialogues.count(name) ? "" : "nobody can ever start it";
    bool set = false, setLive = false;
    for (const auto& e : m_Index->Of(topic, name))
        if (e.use == StoryIndex::Use::SETS) {
            set = true;
            setLive = setLive || e.live;
        }
    if (!set) return "nothing sets it";
    if (!setLive) return "only people who stand on no map set it";
    return m_Reach.Got(topic, name) ? "" : "can never be got";
}

StoryViewerModel::Details StoryViewerModel::Describe(const std::string& id) const {
    Details d;
    d.id = id;
    std::tie(d.topic, d.name) = Split(id);
    d.title = d.name;
    if (const StoryGraph::Node* n = m_Graph.Find(id)) {
        d.block = true;
        d.title = n->title;
        d.ends = n->ends;
        d.lane = n->lane;
        for (const auto& l : m_Graph.lanes)
            if (l.id == n->lane) d.lane = l.title;
        d.before = m_Graph.Before(id);
        d.after = m_Graph.After(id);
    }
    if (m_Story && m_Rules && d.topic == "situation")
        if (const StorySituation* s = m_Story->Find(d.name)) {
            d.about = s->about;
            d.where = {"situation", s->id, ""};
            const json& when = s->whenWritten;
            for (const auto& c : when.is_array() ? when : when.is_null() ? json::array() : json::array({when}))
                d.when.push_back(
                    RuleForm::Describe(nlohmann::ordered_json::parse(c.dump()), RuleForm::Mode::CONDITIONS));
            ReadBy(when, *m_Rules, d.things);
            for (const auto& [flag, info] : m_Story->Flags())
                if (info.situation == s->id) AddOnce(d.things, "flag:" + flag);
        }
    if (m_Story && d.topic == "flag")
        if (const auto it = m_Story->Flags().find(d.name); it != m_Story->Flags().end()) {
            d.about = it->second.about;
            if (!it->second.situation.empty()) AddOnce(d.things, "situation:" + it->second.situation);
        }
    d.badge = Badge(id);
    if (m_Index) {
        for (const auto& e : m_Index->Of(d.topic, d.name)) {
            if (e.where == d.where) continue;   // a situation's own entry: "Open in VS Code"
            const char* verb = e.use == StoryIndex::Use::SETS    ? "set by"
                               : e.use == StoryIndex::Use::READS ? "read by"
                                                                 : "cleared by";
            d.uses.push_back({verb, e.label, e.where, e.live});
        }
        if (d.topic == "dialogue")
            for (const auto& s : m_Index->Starts())
                if (s.dialogue == d.name) d.uses.push_back({"started by", s.label, s.where, true});
    }
    return d;
}

std::vector<std::string> StoryViewerModel::Matching(const std::string& text) const {
    std::vector<std::string> out;
    const std::string want = Lower(text);
    if (want.empty()) return out;
    for (const auto& n : m_Graph.nodes) {
        std::string about;
        if (m_Story && n.topic == "situation")
            if (const StorySituation* s = m_Story->Find(n.name)) about = s->about;
        if (Lower(n.id).find(want) != std::string::npos || Lower(n.title).find(want) != std::string::npos ||
            Lower(about).find(want) != std::string::npos)
            out.push_back(n.id);
    }
    return out;
}

std::optional<StoryViewerModel::Spot> StoryViewerModel::Locate(const std::string& root, const StoryRef& ref) {
    const auto place = ref.Resolve(root);
    if (!place) return std::nullopt;
    Spot spot;
    spot.file = root + "/" + place->file;
    std::string text;
    if (!ReadFile(spot.file, text)) return std::nullopt;
    const std::string& p = place->pointer;
    if (place->file.size() > 4 && place->file.compare(place->file.size() - 4, 4, ".csv") == 0) {
        // "/row/column" of a map layer: the row's line, the column's field.
        int row = 0, column = 0;
        if (std::sscanf(p.c_str(), "/%d/%d", &row, &column) != 2 || row < 0 || column < 0) return spot;
        size_t at = 0;
        for (int r = 0; r < row && at != std::string::npos; ++r)
            if ((at = text.find('\n', at)) != std::string::npos) ++at;
        if (at == std::string::npos) return spot;
        spot.line = row + 1;
        size_t field = at;
        for (int c = 0; c < column; ++c) {
            const size_t comma = text.find(',', field);
            if (comma == std::string::npos || text.find('\n', field) < comma) return spot;
            field = comma + 1;
        }
        spot.col = 1 + static_cast<int>(field - at);
        return spot;
    }
    // The value, or the nearest thing around it that the file has.
    for (std::string pointer = p;; pointer = pointer.substr(0, pointer.rfind('/'))) {
        if (const auto loc = JsonEdit::LocatePointer(text, pointer)) {
            spot.line = loc->line;
            spot.col = loc->col;
            return spot;
        }
        if (pointer.empty()) return spot;
    }
}

std::string StoryViewerModel::VsCodeUrl(const Spot& spot) {
    std::string path = spot.file;
    std::replace(path.begin(), path.end(), '\\', '/');
    std::string url = "vscode://file";
    if (path.empty() || path[0] != '/') url += '/';
    static const char* HEX = "0123456789ABCDEF";
    for (const char ch : path) {
        const auto c = static_cast<unsigned char>(ch);
        if (std::isalnum(c) || c == '/' || c == ':' || c == '-' || c == '_' || c == '.' || c == '~') url += ch;
        else {
            url += '%';
            url += HEX[c >> 4];
            url += HEX[c & 15];
        }
    }
    return url + ":" + std::to_string(spot.line) + ":" + std::to_string(spot.col);
}

std::string StoryViewerModel::NodeIn(const std::string& text) {
    size_t best = std::string::npos;
    std::string found;
    for (const char* topic : {"situation", "flag", "ending"}) {
        const std::string mark = std::string(topic) + " \"";
        const size_t at = text.find(mark);
        if (at == std::string::npos || at >= best) continue;
        const size_t from = at + mark.size(), to = text.find('"', from);
        if (to == std::string::npos) continue;
        best = at;
        found = std::string(topic) + ":" + text.substr(from, to - from);
    }
    return found;
}
