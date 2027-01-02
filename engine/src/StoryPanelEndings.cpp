// The Story panel's endings view: story.json's endings, their pages, what comes after them
// and every place that leads to one. The changes are EndingEditor's, queued as the panel's others.
#include "RuleFormWidget.hpp"
#include "StoryPanel.hpp"
#include "ToolWindow.hpp"
#include "pch.hpp"   // SDL, GLEW, ImGui

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace {

using EndingEditor::When;
using ordered_json = nlohmann::ordered_json;
namespace fs = std::filesystem;

const ImVec4 YELLOW(1.0f, 0.85f, 0.4f, 1.0f);
constexpr float LIST_W = 190, NARROW = 560;

struct Kind {
    When when;
    const char* says;   // "It happens when the player..."
    const char* none;   // said when there is nothing to choose
};
constexpr Kind KINDS[] = {
    {When::TALK, "talks to somebody", "there is nobody yet: + New person... in the map editor makes one"},
    {When::ANSWER, "picks an answer in a conversation", "no conversation has answers yet"},
    {When::ZONE, "walks into a zone", "there are no zones yet: the map editor's Zones tool draws them"},
    {When::MAP, "comes to a map", "there are no maps yet"},
    {When::ITEM, "gets an item", "there are no items yet"},
    {When::MOMENT, "reaches a moment of the story", "the story has no moments yet: + situation makes one"},
};
constexpr const char* ONLY[] = {"(always)", "has an item", "doesn't have an item", "picked a remembered choice", "didn't pick a remembered choice"};

std::string Quoted(const std::string& s) { return !s.empty() && s[0] == '"' ? s : "\"" + s + "\""; }

std::string Text(const ordered_json& entry, const char* field) {
    return entry.is_object() && entry.contains(field) && entry[field].is_string() ? entry[field].get<std::string>() : "";
}

// A box's lines; an empty one between others is kept (it parts two paragraphs), those at the end aren't.
ordered_json LinesTyped(const std::string& typed) {
    std::vector<std::string> lines;
    for (size_t from = 0; from <= typed.size();) {
        const size_t to = std::min(typed.find('\n', from), typed.size());
        std::string line = typed.substr(from, to - from);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        lines.push_back(line);
        from = to + 1;
    }
    while (!lines.empty() && lines.back().empty()) lines.pop_back();
    return lines;
}

bool Asks(const ordered_json& conditions, const char* kind) {   // somewhere in them
    if (conditions.is_object() && conditions.contains(kind)) return true;
    return conditions.is_structured() && std::any_of(conditions.begin(), conditions.end(), [&](const ordered_json& c) { return Asks(c, kind); });
}

ordered_json OneCondition(int only, const std::string& name) {
    if (only == 1) return {{"has_item", name}};
    if (only == 2) return {{"not", {{"has_item", name}}}};
    if (only == 3) return {{"flag", name}};
    if (only == 4) return {{"not_flag", name}};
    return nullptr;
}

}  // namespace

bool StoryPanel::OpenEndings(const std::string& id) {
    if (!id.empty() && !EndingEntry(id).is_object()) return false;
    SetEditing(true);
    if (!m_Editing) return false;   // the status line says why
    CloseDialogue();
    m_EndingsOpen = true;
    if (!id.empty()) m_Ending = id;
    return true;
}

ordered_json StoryPanel::EndingEntry(const std::string& id) const {
    if (m_StoryFile.is_object() && m_StoryFile.contains("endings") && m_StoryFile["endings"].is_array())
        for (const auto& e : m_StoryFile["endings"])
            if (const std::string name = Text(e, "id"); !name.empty() && (id.empty() || name == id)) return e;   // "": the first
    return nullptr;
}

std::string StoryPanel::OpenEnding() {
    RefreshEndings();
    return m_Ending;
}

std::vector<std::string> StoryPanel::EndingPlaces() {
    RefreshEndings();
    std::vector<std::string> out;
    for (const auto& p : m_Now.places) out.push_back(PlaceText(p));
    return out;
}

void StoryPanel::DrawLookAtPage(const std::string& id) {
    ImGui::SeparatorText("Look at the page");
    if (!m_Game->Outline().FindEnding(id)) {
        ImGui::TextDisabled("It has a mistake to put right first.");
        return;
    }
    const LookAtPage::Asked& asked = m_Now.asked;
    const bool ticks = !asked.flags.empty() || !asked.items.empty();
    const auto tick = [&](const std::string& words, const std::string& name, std::set<std::string>& in) {
        bool on = in.count(name) > 0;
        if (!ImGui::Checkbox((words + "###" + name).c_str(), &on)) return;
        if (on) in.insert(name);
        else in.erase(name);
    };
    if (ticks) ImGui::TextDisabled("It asks about these. Tick what is so:");
    ImGui::PushID("look");
    for (const auto& flag : asked.flags) tick(FlagText(flag), flag, m_Ticks.flags);
    for (const auto& [item, count] : asked.items)
        tick("they have " + (count > 1 ? std::to_string(count) + " of " : std::string()) + item, item, m_Ticks.items);
    ImGui::PopID();
    if (ticks) ImGui::TextDisabled("What the game says because of these comes before the page.");
    for (const auto& other : asked.others) ImGui::TextDisabled("It also asks \"%s\", which can't be ticked: it is as in a new game.", other.c_str());
    if (!m_Now.over.empty())
        ImGui::TextColored(YELLOW, "The game is over as it starts here (\"%s\" comes at once), so only that page can be seen.", TitleOf(m_Now.over).c_str());
    ImGui::BeginDisabled(!m_Now.over.empty() && m_Now.over != id);
    const bool look = ImGui::Button("Look at the page");
    ImGui::EndDisabled();
    if (look) {
        const std::string error = StartGame(LookAtPage::FileName(id), LookScript());
        m_Status = error.empty() ? "The page opens in the game's window; then the keyboard is yours (a new game; its saves are in mapview/play/run/user)."
                                 : "Look at the page: " + error;
    }
}

std::string StoryPanel::LookScript() {
    RefreshEndings();
    const StoryEnding* ending = m_Game->Outline().FindEnding(m_Ending);
    if (!ending || (!m_Now.over.empty() && m_Now.over != m_Ending)) return "";   // (the game never gets as far)
    return LookAtPage::Script(*ending, m_Ticks, LookAtPage::End::PLAY, !m_Now.over.empty());
}

void StoryPanel::RefreshEndings() {
    if (m_Now.generation == m_Generation && m_Now.ending == m_Ending) return;
    if (!EndingEntry(m_Ending).is_object() || m_Ending.empty()) m_Ending = Text(EndingEntry(""), "id");   // taken away
    m_Now = EndingsNow();
    m_Now.generation = m_Generation;
    m_Now.ending = m_Ending;
    if (!m_Ending.empty()) m_Now.entry = EndingEntry(m_Ending);
    if (const StoryIndex* index = m_Model->Index(); index && !m_Ending.empty()) m_Now.places = EndingEditor::Places(m_Root, *index, m_Ending);
    if (const StoryEnding* ending = m_Game->Outline().FindEnding(m_Ending)) {
        m_Now.asked = LookAtPage::AskedBy(*ending);
        m_Now.over = LookAtPage::OverAtStart();
    }
    const auto read = [&](const char* file, const char* list) {
        std::ifstream in(fs::u8path(m_Root + "/data/" + file), std::ios::binary);
        const ordered_json j = in ? ordered_json::parse(in, nullptr, false) : ordered_json();
        return j.is_object() && j.contains(list) && j[list].is_array() ? j[list] : ordered_json::array();
    };
    for (const auto& n : read("npcs.json", "npcs")) {
        if (!n.is_object() || !n.contains("id") || !n["id"].is_number_integer()) continue;
        m_Now.people.push_back({n["id"].get<int>(), Text(n, "name"), Text(n, "texture"), Text(n, "dialogue")});
    }
    for (const auto& z : read("zones.json", "zones"))
        if (const std::string id = Text(z, "id"); !id.empty()) m_Now.zones.push_back(id);
    for (const auto& tree : m_Trees) {
        const DialogueGraph g = DialogueGraph::Of(m_DialogueText, tree);
        for (const auto& node : g.nodes)
            for (size_t i = 0; i < node.choices.size(); ++i)
                m_Now.answers.push_back({tree, node.name, i, node.choices[i].text, node.lines.empty() ? "" : node.lines.back()});
    }
}

std::string StoryPanel::TitleOf(const std::string& ending) const {
    const std::string title = Text(EndingEntry(ending), "title");
    return title.empty() ? ending : title;
}

std::string StoryPanel::PersonName(int id) const {
    for (const auto& p : m_Now.people)
        if (p.id == id) return !p.name.empty() ? p.name : m_Simple ? "the person drawn as " + p.texture : "NPC " + std::to_string(id) + " (" + p.texture + ")";
    return "NPC " + std::to_string(id);
}

std::string StoryPanel::AnswerText(const Answer& a) const { return Quoted(a.text) + (a.question.empty() ? "" : " to " + Quoted(a.question)); }

std::string StoryPanel::FlagText(const std::string& flag) const {
    const auto& flags = m_Game->Outline().Flags();
    const auto it = flags.find(flag);
    if (it == flags.end() || it->second.about.empty()) return flag;
    return m_Simple ? it->second.about : it->second.about + "  (" + flag + ")";
}

std::string StoryPanel::PlaceText(const EndingEditor::Found& found) const {
    const EndingEditor::Place& p = found.place;
    std::string text;
    if (!found.known) return (m_Simple ? std::string("something else in the story") : found.label) + (found.removable ? "" : " (among other steps: change it there)");
    switch (p.when) {
    case When::TALK: text = "talks to " + PersonName(p.npc); break;
    case When::ANSWER:
        text = "picks an answer";
        for (const auto& a : m_Now.answers)
            if (a.tree == p.dialogue && a.node == p.node && a.index == p.choice) text = "answers " + AnswerText(a);
        break;
    case When::ZONE: text = "walks into the zone " + p.name; break;
    case When::MAP: text = "comes to the map " + p.name; break;
    case When::ITEM: text = "gets " + p.name; break;
    case When::MOMENT: {
        const StorySituation* s = m_Game->Outline().Find(p.name);
        text = "reaches " + Quoted(s && !s->title.empty() ? s->title : p.name);
        break;
    }
    }
    std::string only;
    for (const auto& c : p.onlyIf.is_array() ? p.onlyIf : p.onlyIf.is_null() ? ordered_json::array() : ordered_json::array({p.onlyIf})) {
        std::string one = RuleForm::Describe(c, RuleForm::Mode::CONDITIONS);
        for (int kind = 1; kind <= 4; ++kind)
            for (const auto& name : {Text(c, "has_item"), c.contains("not") ? Text(c["not"], "has_item") : "", Text(c, "flag"), Text(c, "not_flag")})
                if (!name.empty() && c == OneCondition(kind, name))
                    one = kind == 1 ? "they have " + name : kind == 2 ? "they don't have " + name : (kind == 3 ? "it is so: " : "it isn't so: ") + FlagText(name);
        only += (only.empty() ? ", only if " : " and ") + one;
    }
    if (!found.endedBy.empty()) only += ", but it never comes: " + Quoted(TitleOf(found.endedBy)) + " always ends the game first there";
    else if (found.warpedAway) only += ", but it never comes: their conversation always takes the player to another map";
    return text + only + (found.live ? "" : " (stands on no map)");
}

void StoryPanel::ShowPlace(EditorContext& context, const EndingEditor::Found& found) {
    StoryRef where{found.where.kind, found.where.id, ""};
    if (where.kind == "dialogue") {
        const std::string node = found.place.node;   // OpenDialogue closes this view
        OpenDialogue(where.id, node);
        return;
    }
    if (found.known && (found.place.when == When::ITEM || found.place.when == When::MOMENT)) {
        const std::string id = (found.place.when == When::ITEM ? "item:" : "situation:") + found.place.name;
        if (!Select(id)) m_Status = "Nothing in the story is called " + found.place.name + ".";
        return;
    }
    if (found.known && found.place.when == When::ZONE) where = {"zone", found.place.name, ""};
    if (found.known && found.place.when == When::MAP) where = {"map", found.place.name, ""};
    std::string why;
    m_Status = context.Reveal(where, why) ? "Shown on the map: the player " + PlaceText(found) + "." : "Not on a map: " + why + ".";
}

void StoryPanel::DrawEndings(EditorContext& context, float width, float height) {
    RefreshEndings();
    ImGui::BeginChild("endings", ImVec2(width, height), ImGuiChildFlags_Border);
    if (ImGui::Button("+ new ending...")) OpenForm("ending");
    const bool wide = width >= NARROW;
    size_t count = 0;
    if (m_StoryFile.is_object() && m_StoryFile.contains("endings") && m_StoryFile["endings"].is_array()) count = m_StoryFile["endings"].size();
    if (count > 0) {
        const float rows = static_cast<float>(std::min<size_t>(count, 4)) * ImGui::GetTextLineHeightWithSpacing() + 2 * ImGui::GetStyle().WindowPadding.y;
        ImGui::BeginChild("list", wide ? ImVec2(LIST_W, 0) : ImVec2(0, rows), ImGuiChildFlags_Border);
        std::string pick;
        for (const auto& e : m_StoryFile["endings"]) {
            const std::string id = Text(e, "id"), title = Text(e, "title");
            if (id.empty()) continue;
            ImGui::PushID(id.c_str());
            if (ImGui::Selectable(((title.empty() ? id : title) + "###ending").c_str(), id == m_Ending)) pick = id;
            ImGui::PopID();
        }
        ImGui::EndChild();
        if (wide) ImGui::SameLine();
        ImGui::BeginChild("ending", ImVec2(0, 0));
        ImGui::BeginDisabled(!m_Editing);
        ImGui::PushTextWrapPos(0);
        DrawEnding(context);
        ImGui::PopTextWrapPos();
        ImGui::EndDisabled();
        ImGui::EndChild();
        if (!pick.empty()) m_Ending = pick;
    } else {
        ImGui::PushTextWrapPos(0);
        ImGui::TextDisabled("This game has no ending yet. An ending is a page the player reads; then the game is over, or they go on.");
        ImGui::PopTextWrapPos();
    }
    ImGui::EndChild();
}

void StoryPanel::DrawEnding(EditorContext& context) {
    const ordered_json entry = m_Now.entry;
    if (!entry.is_object()) return;
    const std::string id = m_Now.ending;
    const float room = ImGui::GetContentRegionAvail().x - 4;
    ImGui::SeparatorText("Ending");
    std::string title = Text(entry, "title");
    if (RuleFormWidget::TextBox("title", title, std::max(room - ImGui::CalcTextSize("title").x - 8, 80.0f))) Queue(EndingEditor::SetTitle(m_Root, id, title));
    if (!m_Simple) ImGui::TextDisabled("its id: %s", id.c_str());
    DrawEndingPages(entry, id, room);

    ImGui::SeparatorText("Then");
    const bool goOn = entry.contains("goOn") && entry["goOn"] == true;
    bool once = entry.contains("once") && entry["once"] == true;
    if (ImGui::RadioButton("the game is over (back to the title)", !goOn) && goOn) Queue(EndingEditor::SetGoOn(m_Root, id, false));
    if (ImGui::RadioButton("the player goes on", goOn) && !goOn) Queue(EndingEditor::SetGoOn(m_Root, id, true));
    if (goOn) {
        ImGui::Indent();
        if (ImGui::Checkbox("only the first time", &once)) Queue(EndingEditor::SetOnce(m_Root, id, once));
        ImGui::Unindent();
    } else {
        ImGui::TextDisabled("A player who hasn't saved starts again.");
    }
    DrawEndingPlaces(context, id, room);
    DrawLookAtPage(id);
    ImGui::Separator();
    if (ImGui::Button("Take this ending away"))
        if (const StoryIndex* index = m_Model->Index()) Queue(EndingEditor::Remove(m_Root, *index, id));
}

void StoryPanel::DrawEndingPages(const ordered_json& entry, const std::string& id, float room) {
    const ordered_json pages = entry.contains("pages") && entry["pages"].is_array() ? entry["pages"] : ordered_json::array();
    const KindCatalog catalog = Catalog();
    ImGui::PushID("pages");
    for (size_t p = 0; p < pages.size(); ++p) {
        const ordered_json& page = pages[p];
        if (!page.is_object()) continue;
        ImGui::PushID(static_cast<int>(p));
        ImGui::SeparatorText(("Page " + std::to_string(p + 1)).c_str());
        std::string words = ArgValue::Join(ArgValue::List(page.contains("lines") ? page["lines"] : ordered_json()), "\n");
        if (RuleFormWidget::TextBox("##lines", words, room, true)) Queue(EndingEditor::SetPage(m_Root, id, p, "lines", LinesTyped(words)));
        ImGui::TextDisabled("It says that only if:");
        RuleForm when(m_Game->Get(), RuleForm::Mode::CONDITIONS, page.contains("if") ? page["if"] : ordered_json::array(),
                      "story.json: ending \"" + id + "\": pages[" + std::to_string(p) + "]: if");
        if (RuleFormWidget::Draw(when, catalog)) Queue(EndingEditor::SetPage(m_Root, id, p, "if", when.Value()));
        if (Asks(when.Value(), "has_item"))
            ImGui::TextDisabled("Asked when the page opens: what they gave away before it is gone by then.");
        if (page.contains("if")) {
            ImGui::TextDisabled("otherwise it says (nothing: the page is left out):");
            words = ArgValue::Join(ArgValue::List(page.contains("else") ? page["else"] : ordered_json()), "\n");
            if (RuleFormWidget::TextBox("##else", words, room, true)) Queue(EndingEditor::SetPage(m_Root, id, p, "else", LinesTyped(words)));
        }
        if (pages.size() > 1) {
            ImGui::BeginDisabled(p == 0);
            if (ImGui::SmallButton("^")) Queue(EndingEditor::MovePage(m_Root, id, p, -1));
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(p + 1 == pages.size());
            if (ImGui::SmallButton("v")) Queue(EndingEditor::MovePage(m_Root, id, p, 1));
            ImGui::EndDisabled();
            ImGui::SameLine();
        }
        if (ImGui::SmallButton("take this page away")) Queue(EndingEditor::RemovePage(m_Root, id, p));
        ImGui::PopID();
    }
    ImGui::PopID();
    if (pages.empty()) ImGui::TextDisabled("No page: the player sees only its title.");
    if (ImGui::Button("+ page")) Queue(EndingEditor::AddPage(m_Root, id));
}

void StoryPanel::DrawEndingPlaces(EditorContext& context, const std::string& id, float room) {
    // ---- A new place ----
    ImGui::SeparatorText("It happens when the player...");
    const float box = std::min(room, 420.0f);
    const Kind& kind = KINDS[m_Adding.when];
    ImGui::SetNextItemWidth(box);
    if (ImGui::BeginCombo("##when", kind.says)) {
        for (int i = 0; i < static_cast<int>(std::size(KINDS)); ++i)
            if (ImGui::Selectable(KINDS[i].says, i == m_Adding.when) && i != m_Adding.when) {
                m_Adding = Adding();
                m_Adding.when = i;
            }
        ImGui::EndCombo();
    }
    // What can be chosen: its key, and its words. A name that is its own words has no key.
    struct Option {
        std::string key, words;
    };
    std::vector<Option> options;
    switch (kind.when) {
    case When::TALK:
        for (const auto& p : m_Now.people) options.push_back({std::to_string(p.id), PersonName(p.id) + "###person"});
        break;
    case When::ANSWER:
        for (const auto& a : m_Now.answers) options.push_back({a.tree + "/" + a.node + "/" + std::to_string(a.index), AnswerText(a) + "###answer"});
        break;
    case When::ZONE:
        for (const auto& z : m_Now.zones) options.push_back({z, z});
        break;
    case When::MAP:
        for (const auto& m : m_Maps) options.push_back({m, m});
        break;
    case When::ITEM:
        for (const auto& i : m_Game->Get().Names("item")) options.push_back({i, i});
        break;
    case When::MOMENT:
        for (const auto& s : m_Game->Outline().Situations()) options.push_back({s.id, NameOf("situation:" + s.id) + "###moment"});
        break;
    }
    const auto shown = [](const std::string& words) { return words.substr(0, words.find("###")); };
    const auto choose = [&](const char* label, const std::vector<Option>& from, const char* none, std::string& chosen) {
        std::string now = none;
        for (const auto& o : from)
            if (o.key == chosen) now = shown(o.words);
        ImGui::SetNextItemWidth(box);
        if (!ImGui::BeginCombo(label, now.c_str(), ImGuiComboFlags_HeightLarge)) return;
        for (const auto& o : from) {
            const bool keyed = o.words != o.key;
            if (keyed) ImGui::PushID(o.key.c_str());
            if (ImGui::Selectable(o.words.c_str(), o.key == chosen)) chosen = o.key;
            if (keyed) ImGui::PopID();
        }
        ImGui::EndCombo();
    };
    if (options.empty()) ImGui::TextDisabled("%s", kind.none);
    else choose("##which", options, "which one?", m_Adding.which);

    EndingEditor::Place place;
    place.when = kind.when;
    bool ready = !m_Adding.which.empty();
    if (kind.when == When::ANSWER) {
        for (const auto& a : m_Now.answers)
            if (a.tree + "/" + a.node + "/" + std::to_string(a.index) == m_Adding.which) {
                place.dialogue = a.tree;
                place.node = a.node;
                place.choice = a.index;
            }
        ready = ready && !place.dialogue.empty();
        ImGui::TextDisabled("When the answer can be picked is in its conversation (\"offered only if\").");
        if (ready && ImGui::SmallButton("open the conversation")) {
            const std::string tree = place.dialogue, node = place.node;
            OpenDialogue(tree, node);
        }
    } else {
        place.name = m_Adding.which;
        if (kind.when == When::TALK && ready) {
            place.npc = std::stoi(m_Adding.which);
            for (const auto& p : m_Now.people)
                if (p.id == place.npc && !p.tree.empty()) {
                    ImGui::TextDisabled("It comes after the conversation, whatever they answer. For one answer only, take \"picks an answer in a conversation\".");
                    const DialogueGraph talk = DialogueGraph::Of(m_DialogueText, p.tree);
                    if (EndingEditor::AlwaysWarps(talk))
                        ImGui::TextColored(YELLOW, "Every answer there takes the player to another map, so the ending never comes.");
                    else if (EndingEditor::CanWarp(talk.written))
                        ImGui::TextColored(YELLOW, "An answer there takes the player to another map: the ending doesn't come after that one.");
                }
        }
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("and only if the player");
        ImGui::SetNextItemWidth(box);
        if (ImGui::BeginCombo("##only", ONLY[m_Adding.only])) {
            for (int i = 0; i < static_cast<int>(std::size(ONLY)); ++i)
                if (ImGui::Selectable(ONLY[i], i == m_Adding.only) && i != m_Adding.only) {
                    m_Adding.only = i;
                    m_Adding.onlyWhich.clear();
                }
            ImGui::EndCombo();
        }
        if (m_Adding.only > 0) {
            std::vector<Option> things;
            if (m_Adding.only <= 2) {
                for (const auto& i : m_Game->Get().Names("item")) things.push_back({i, i});
            } else {   // the remembered choices first
                const auto& flags = m_Game->Outline().Flags();
                const auto remembered = [&](const std::string& f) { return flags.count(f) > 0 && flags.at(f).choice; };
                for (const bool first : {true, false})
                    for (const auto& f : m_Flags)
                        if (remembered(f) == first) things.push_back({f, FlagText(f) + "###flag"});
            }
            if (things.empty()) ImGui::TextDisabled(m_Adding.only <= 2 ? "there are no items yet" : "no choice is remembered yet");
            else choose("##only which", things, m_Adding.only <= 2 ? "which item?" : "which choice?", m_Adding.onlyWhich);
            ready = ready && !m_Adding.onlyWhich.empty();
            place.onlyIf = OneCondition(m_Adding.only, m_Adding.onlyWhich);
        }
        if (kind.when == When::MAP || kind.when == When::MOMENT)
            ImGui::TextDisabled("It doesn't come as a saved game is loaded: try it from a new game.");
    }
    ImGui::BeginDisabled(!ready);
    if (ImGui::Button("Add")) {
        Queue(EndingEditor::AddPlace(m_Root, id, place));
        const int when = m_Adding.when;
        m_Adding = Adding();
        m_Adding.when = when;
    }
    ImGui::EndDisabled();

    // ---- Those there are ----
    ImGui::SeparatorText("Where it happens");
    if (m_Now.places.empty()) ImGui::TextColored(YELLOW, "Nothing leads here yet.");
    ImGui::PushID("places");
    for (size_t i = 0; i < m_Now.places.size(); ++i) {
        const EndingEditor::Found found = m_Now.places[i];
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::SmallButton("show")) ShowPlace(context, found);
        ImGui::SameLine();
        ImGui::BeginDisabled(!found.removable);
        if (ImGui::SmallButton("x")) Queue(EndingEditor::RemovePlace(m_Root, id, found.where));
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", found.removable ? "it no longer leads here" : "it stands among other steps: change it there (show)");
        if (found.movable) {
            for (const auto& [label, by] : {std::pair<const char*, int>{"^", -1}, {"v", 1}}) {
                ImGui::SameLine();
                if (ImGui::SmallButton(label)) Queue(EndingEditor::MovePlace(m_Root, id, found.where, by));
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("several endings stand on them: the first that holds is asked for first");
            }
        }
        ImGui::SameLine();
        const bool never = !found.endedBy.empty() || found.warpedAway;
        ImGui::PushStyleColor(ImGuiCol_Text, never ? YELLOW : ImGui::GetStyleColorVec4(ImGuiCol_Text));
        ImGui::TextUnformatted(PlaceText(found).c_str());
        ImGui::PopStyleColor();
        if (!m_Simple && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", found.where.Text().c_str());
        ImGui::PopID();
    }
    ImGui::PopID();
}
