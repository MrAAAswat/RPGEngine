#include "PersonWindow.hpp"

#include "Fields.hpp"
#include "NpcEditor.hpp"
#include "NpcRules.hpp"
#include "RuleFormWidget.hpp"
#include "pch.hpp"   // ImGui

#include <algorithm>

using nlohmann::ordered_json;

namespace {

const ImVec4 YELLOW(1.0f, 0.85f, 0.4f, 1.0f), DIM(0.65f, 0.65f, 0.65f, 1.0f), RED(1.0f, 0.45f, 0.4f, 1.0f);
const char* const DIRECTIONS[] = {"Down", "Up", "Left", "Right"};

std::string Text(const ordered_json& entry, const std::string& field, const std::string& otherwise = "") {
    return entry.contains(field) && entry[field].is_string() ? entry[field].get<std::string>() : otherwise;
}

// A list to choose one of; true if another was chosen.
bool Choose(const char* label, std::string& value, const std::vector<std::string>& options, float width) {
    bool chosen = false;
    ImGui::SetNextItemWidth(width);
    if (ImGui::BeginCombo(label, value.c_str(), ImGuiComboFlags_HeightLarge)) {
        for (const auto& o : options)
            if (ImGui::Selectable(o.c_str(), o == value) && o != value) {
                value = o;
                chosen = true;
            }
        ImGui::EndCombo();
    }
    return chosen;
}

// A whole number typed in a box; counts when the box loses focus.
bool Number(const char* label, int& value, float width = 60) {
    std::string text = std::to_string(value);
    if (!RuleFormWidget::TextBox(label, text, width)) return false;
    try {
        value = std::stoi(text);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool Decimal(const char* label, float& value, float width = 60) {
    char shown[32];
    std::snprintf(shown, sizeof(shown), "%g", static_cast<double>(value));
    std::string text = shown;
    if (!RuleFormWidget::TextBox(label, text, width)) return false;
    try {
        value = std::stof(text);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

// A conditions or effects value with the rule form; `value` is what to write (null: nothing left).
bool EditRules(const Rules& rules, const KindCatalog& catalog, RuleForm::Mode mode, const ordered_json& now, const std::string& where,
            ordered_json& value) {
    RuleForm form(rules, mode, now, where);
    if (!RuleFormWidget::Draw(form, catalog)) return false;
    value = form.Value();
    if (value.is_array() && value.empty()) value = nullptr;
    return true;
}

}  // namespace

void PersonWindow::Open(int id) {
    m_Id = id;
    m_Open = true;
    m_Generation = -1;
}

bool PersonWindow::Draw(MapViewerModel& model, const Rules& rules, const std::vector<std::string>& flags) {
    if (!m_Open) return false;
    const ordered_json entry = model.NpcEntry(m_Id);
    if (!entry.is_object()) {   // taken out of npcs.json
        m_Open = false;
        return false;
    }
    if (m_Generation != model.Generation()) {
        m_Generation = model.Generation();
        m_Sprites = model.Sprites();
        m_Warnings = model.NpcWarnings(m_Id);
        m_Maps = model.Maps();
        std::vector<std::string> errors;
        ParseNpcRules(entry, rules, "npcs.json: NPC " + std::to_string(m_Id), errors);
        m_Problems.clear();
        for (const auto& e : errors) m_Problems.push_back(model.Plain(e));
    }
    const std::string name = Text(entry, "name");
    const std::string title = (model.simple ? (name.empty() ? std::string("A person without a name") : name)
                                            : "NPC " + std::to_string(m_Id) + (name.empty() ? "" : " " + name)) +
                              "###person";
    ImGui::SetNextWindowSize(ImVec2(640, 680), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(1.0f);
    if (!ImGui::Begin(title.c_str(), &m_Open, ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        return false;
    }
    KindCatalog catalog(rules);
    catalog.simple = model.simple;
    catalog.AddNames("flag", flags);
    catalog.AddNames("map", m_Maps);
    const std::string where = "npcs.json: NPC " + std::to_string(m_Id);
    bool changed = false;
    auto set = [&](const std::string& field, const ordered_json& value) { changed |= model.SetNpcField(m_Id, field, value); };
    // A value the game takes when the field is missing isn't written.
    auto setOr = [&](const std::string& field, const ordered_json& value, const ordered_json& otherwise) {
        if (!entry.contains(field) && value == otherwise) return;
        set(field, value);
    };
    ImGui::PushStyleColor(ImGuiCol_Text, RED);
    for (const auto& p : m_Problems) ImGui::TextWrapped("%s", p.c_str());
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, YELLOW);
    for (const auto& w : m_Warnings) ImGui::TextWrapped("%s", w.c_str());
    ImGui::PopStyleColor();

    // ---- Who ----
    ImGui::SeparatorText("Who");
    std::string typed = name;
    if (RuleFormWidget::TextBox("name", typed, 260)) set("name", typed.empty() ? ordered_json() : ordered_json(typed));
    ImGui::SameLine();
    ImGui::TextColored(DIM, "for you and the editor");
    std::string texture = Text(entry, "texture");
    if (Choose("picture", texture, m_Sprites, 180)) set("texture", texture);
    ImGui::SameLine();
    std::string facing = Text(entry, "facing", "Down");
    if (Choose("faces", facing, {std::begin(DIRECTIONS), std::end(DIRECTIONS)}, 90)) setOr("facing", facing, "Down");

    // ---- Moves and watches ----
    ImGui::SeparatorText("Moves");
    const ordered_json movementNow = entry.contains("movement") ? entry["movement"] : ordered_json();
    NpcEditor::Movement m = NpcEditor::MovementOf(movementNow);
    bool moved = Choose("##movement", m.type, NpcEditor::MovementTypes(), 140);
    if (m.type == "WANDER") {
        ImGui::SameLine();
        moved |= Number("cells around##radius", m.radius);
    }
    if (m.type != "STILL") {
        ImGui::SameLine();
        moved |= Decimal("seconds a step##interval", m.interval);
    }
    if (m.type == "PATROL") {
        ImGui::TextColored(DIM, "walks between these cells, in order:");
        for (size_t i = 0; i < m.points.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            moved |= Number("x", m.points[i].first, 50);
            ImGui::SameLine();
            moved |= Number("y", m.points[i].second, 50);
            ImGui::SameLine();
            if (ImGui::SmallButton("x##remove")) {
                m.points.erase(m.points.begin() + static_cast<std::ptrdiff_t>(i));
                moved = true;
                ImGui::PopID();
                break;
            }
            ImGui::PopID();
        }
        if (ImGui::SmallButton("+ a cell")) {
            m.points.push_back(m.points.empty() ? std::make_pair(0, 0) : m.points.back());
            moved = true;
        }
    }
    if (moved) set("movement", NpcEditor::FromMovement(m, movementNow));
    int sight = Fields(entry).Whole("sightRange", 0);
    if (Number("cells they see (0: they don't watch)##sight", sight)) set("sightRange", sight > 0 ? ordered_json(sight) : ordered_json());
    if (sight > 0) {
        ImGui::SameLine();
        std::string direction = Text(entry, "sightDirection");
        if (direction.empty()) direction = "Down";   // as the game reads it
        if (Choose("looking##sightDirection", direction, {std::begin(DIRECTIONS), std::end(DIRECTIONS)}, 90))
            setOr("sightDirection", direction, "Down");
        ImGui::TextColored(DIM, "Seeing the player, they walk up and talk; then they don't any more.");
    }

    // ---- When they are there ----
    ImGui::SeparatorText("Appears when");
    ordered_json value;
    if (EditRules(rules, catalog, RuleForm::Mode::CONDITIONS, entry.contains("visibleIf") ? entry["visibleIf"] : ordered_json(),
               where + ": visibleIf", value))
        set("visibleIf", value);

    // ---- What talking does ----
    ImGui::SeparatorText("After talking (quest flags, items...)");
    if (EditRules(rules, catalog, RuleForm::Mode::EFFECTS, entry.contains("then") ? entry["then"] : ordered_json(), where + ": then", value))
        set("then", value);


    // ---- What they say ----
    ImGui::SeparatorText("Says");
    const bool conversation = entry.contains("dialogue") && entry["dialogue"].is_string();
    if (conversation) {
        std::string id = entry["dialogue"].get<std::string>();
        if (Choose(model.simple ? "a conversation" : "a conversation (dialogues.json)", id, catalog.Names("dialogue"), 200))
            set("dialogue", id);
        if (ImGui::SmallButton("open it")) m_Conversation = id;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("its lines and answers, in the Story panel");
        ImGui::SameLine();
        if (ImGui::SmallButton("lines instead")) set("dialogue", ordered_json::array({{{"lines", ordered_json::array()}}}));
    } else {
        ordered_json said = entry.contains("dialogue") && entry["dialogue"].is_array() ? entry["dialogue"] : ordered_json::array();
        ImGui::TextColored(DIM, "The first whose conditions hold is said; with none, always.");
        for (size_t i = 0; i < said.size(); ++i) {
            ImGui::PushID(static_cast<int>(i) + 2000);
            ordered_json& one = said[i];
            if (!one.is_object()) one = ordered_json::object();   // written only if something is changed here
            bool saidChanged = false;
            ImGui::TextColored(DIM, "%d.", static_cast<int>(i) + 1);
            ImGui::SameLine();
            std::string lines = ArgValue::Join(ArgValue::List(one.contains("lines") ? one["lines"] : ordered_json()), "\n");
            if (RuleFormWidget::TextBox("##lines", lines, 420, true)) {
                one["lines"] = ArgValue::Split(lines, '\n');
                saidChanged = true;
            }
            ImGui::SameLine();
            ImGui::BeginGroup();
            if (ImGui::SmallButton("^") && i > 0) {
                std::swap(said[i], said[i - 1]);
                saidChanged = true;
            }
            if (ImGui::SmallButton("v") && i + 1 < said.size()) {
                std::swap(said[i], said[i + 1]);
                saidChanged = true;
            }
            const bool removed = ImGui::SmallButton("x");
            ImGui::EndGroup();
            if (removed) {
                said.erase(i);
                set("dialogue", said);
                ImGui::PopID();
                break;
            }
            ImGui::Indent();
            if (NpcEditor::NeverSaid(said, i)) ImGui::TextColored(YELLOW, "never said: the lines above always are");
            ImGui::TextColored(DIM, "when:");
            ordered_json when;
            if (!saidChanged && EditRules(rules, catalog, RuleForm::Mode::CONDITIONS, one.contains("if") ? one["if"] : ordered_json(),
                                       where + ": dialogue[" + std::to_string(i) + "].if", when)) {
                if (when.is_null()) one.erase("if");
                else one["if"] = when;
                saidChanged = true;
            }
            ImGui::Unindent();
            ImGui::PopID();
            if (saidChanged) {
                set("dialogue", said);
                break;
            }
        }
        if (ImGui::SmallButton("+ lines for another moment")) {
            said.push_back({{"lines", ordered_json::array()}});
            set("dialogue", said);
        }
        const std::string why = NpcEditor::ChoiceBlocked(said);
        ImGui::BeginDisabled(!why.empty());
        if (ImGui::SmallButton("Let the player choose...") && model.LetThemChoose(m_Id, &m_Conversation)) {
            changed = true;
            m_Open = false;   // the conversation opens in the Story panel, which this would cover
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", why.empty() ? "What they say becomes a question, with two answers to start from" : why.c_str());
        const auto ids = catalog.Names("dialogue");
        if (!ids.empty()) {
            ImGui::SameLine();
            const std::string blocked = NpcEditor::ConversationBlocked(said);
            ImGui::BeginDisabled(!blocked.empty());
            if (ImGui::SmallButton("a conversation instead")) set("dialogue", ids.front());
            ImGui::EndDisabled();
            if (!blocked.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", blocked.c_str());
        }
    }

    // ---- Looks ----
    ImGui::SeparatorText("Looks different when");
    ordered_json looks = entry.contains("looks") && entry["looks"].is_array() ? entry["looks"] : ordered_json::array();
    for (size_t i = 0; i < looks.size(); ++i) {
        ImGui::PushID(static_cast<int>(i) + 1000);
        ordered_json& look = looks[i];
        if (!look.is_object()) look = ordered_json::object();
        std::string tex = Text(look, "texture");
        bool lookChanged = Choose("picture##look", tex, m_Sprites, 180);
        if (lookChanged) look["texture"] = tex;
        ImGui::SameLine();
        if (ImGui::SmallButton("x##look")) {
            looks.erase(i);
            set("looks", looks.empty() ? ordered_json() : looks);
            ImGui::PopID();
            break;
        }
        ImGui::Indent();
        ordered_json when;
        if (EditRules(rules, catalog, RuleForm::Mode::CONDITIONS, look.contains("if") ? look["if"] : ordered_json(),
                   where + ": looks[" + std::to_string(i) + "].if", when)) {
            if (when.is_null()) look.erase("if");
            else look["if"] = when;
            lookChanged = true;
        }
        ImGui::Unindent();
        ImGui::PopID();
        if (lookChanged) set("looks", looks);
    }
    if (ImGui::SmallButton("+ another look")) {
        looks.push_back({{"if", ordered_json::array()}, {"texture", texture}});
        set("looks", looks);
    }

    ImGui::End();
    return changed;
}
