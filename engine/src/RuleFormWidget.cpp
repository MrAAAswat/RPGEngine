#include "RuleFormWidget.hpp"

#include "pch.hpp"   // ImGui

#include <algorithm>
#include <climits>

using nlohmann::ordered_json;

namespace {

const ImVec4 RED(1.0f, 0.45f, 0.4f, 1.0f), DIM(0.65f, 0.65f, 0.65f, 1.0f);
constexpr float INDENT = 18.0f, KIND_WIDTH = 120.0f, NAME_WIDTH = 170.0f, LINES_WIDTH = 360.0f;

// The text of the box being typed in, kept until it loses focus.
ImGuiID s_Typing = 0;
std::string s_Text;

bool TextField(const char* label, std::string& value, float width, bool lines = false) {
    const ImGuiID id = ImGui::GetID(label);
    std::string shown = s_Typing == id ? s_Text : value;
    std::vector<char> room(std::max<size_t>(2048, shown.size() + 1024));   // never cuts what is there
    char* buffer = room.data();
    std::copy(shown.begin(), shown.end(), room.begin());
    if (lines) ImGui::InputTextMultiline(label, buffer, room.size(), ImVec2(width, ImGui::GetTextLineHeight() * 3.6f));
    else {
        ImGui::SetNextItemWidth(width);
        ImGui::InputText(label, buffer, room.size());
    }
    if (ImGui::IsItemActive()) {
        s_Typing = id;
        s_Text = buffer;
    }
    if (ImGui::IsItemDeactivated() && s_Typing == id) s_Typing = 0;
    if (!ImGui::IsItemDeactivatedAfterEdit()) return false;
    value = buffer;
    return true;
}

// A ▼ button with the names to choose; the chosen one goes to `chosen`.
bool Picker(const char* label, const std::vector<std::string>& names, const std::string& current, std::string& chosen) {
    if (names.empty()) return false;
    bool picked = false;
    ImGui::SameLine(0, 0);
    if (ImGui::BeginCombo(label, nullptr, ImGuiComboFlags_NoPreview | ImGuiComboFlags_HeightLarge | ImGuiComboFlags_PopupAlignLeft)) {
        for (const auto& n : names)
            if (ImGui::Selectable(n.c_str(), n == current)) {
                chosen = n;
                picked = true;
            }
        ImGui::EndCombo();
    }
    return picked;
}

bool EditArg(const ArgSpec& spec, ordered_json& arg, const KindCatalog& catalog);

bool EditName(const ArgSpec& spec, ordered_json& arg, const KindCatalog& catalog) {
    std::string text = arg.is_string() ? arg.get<std::string>() : arg.dump();
    std::string chosen;
    bool changed = TextField("##name", text, NAME_WIDTH);
    if (Picker("##names", catalog.Choices(spec), text, chosen)) {
        text = chosen;
        changed = true;
    }
    if (changed) arg = text;
    return changed;
}

bool EditNames(const ArgSpec& spec, ordered_json& arg, const KindCatalog& catalog) {
    auto list = ArgValue::List(arg);
    std::string text = ArgValue::Join(list, ", "), chosen;
    bool changed = TextField("##names", text, NAME_WIDTH);
    if (changed) list = ArgValue::Split(text, ',');
    if (Picker("##choose", catalog.Choices(spec), "", chosen)) {   // adds one
        if (std::find(list.begin(), list.end(), chosen) == list.end()) list.push_back(chosen);
        changed = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("adds a name; several are separated by commas");
    if (changed) arg = ArgValue::FromList(list, arg);
    return changed;
}

bool EditItem(const ArgSpec& spec, ordered_json& arg, const KindCatalog& catalog) {
    ArgValue::ItemCount item = ArgValue::Item(arg);
    std::string chosen;
    bool changed = TextField("##item", item.item, NAME_WIDTH);
    if (Picker("##items", catalog.Choices(spec), item.item, chosen)) {
        item.item = chosen;
        changed = true;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(80);
    if (ImGui::InputInt("##count", &item.count) && item.count >= 1) changed = true;
    item.count = std::max(item.count, 1);
    if (changed) arg = ArgValue::FromItem(item, arg);
    return changed;
}

bool EditCell(const ArgSpec& spec, ordered_json& arg, const KindCatalog& catalog) {
    ArgValue::Cell cell = ArgValue::MapCell(arg);
    std::string chosen;
    bool changed = TextField("##map", cell.map, NAME_WIDTH);
    if (Picker("##maps", catalog.Choices(spec), cell.map, chosen)) {
        cell.map = chosen;
        changed = true;
    }
    for (auto [label, value] : {std::pair<const char*, int*>{"x", &cell.x}, {"y", &cell.y}}) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(80);
        changed |= ImGui::InputInt(label, value);
    }
    if (changed) arg = ArgValue::FromCell(cell);
    return changed;
}

bool EditLines(ordered_json& arg) {
    auto list = ArgValue::List(arg);
    std::string text = ArgValue::Join(list, "\n");
    if (!TextField("##lines", text, std::min(LINES_WIDTH, ImGui::GetContentRegionAvail().x), true)) return false;
    arg = ArgValue::FromList(ArgValue::Split(text, '\n'), arg);
    return true;
}

bool EditObject(const ArgSpec& spec, ordered_json& arg, const KindCatalog& catalog) {
    if (!arg.is_object()) arg = RuleForm::Default(spec);
    bool changed = false;
    ImGui::BeginGroup();
    for (const auto& field : spec.fields) {
        ImGui::PushID(field.key.c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(DIM, "%s%s", field.key.c_str(), field.optional ? " (may be left out)" : "");
        ImGui::SameLine();
        ordered_json value = arg.contains(field.key) ? arg[field.key] : RuleForm::Default(field);
        if (EditArg(field, value, catalog)) {
            arg[field.key] = value;
            changed = true;
        }
        if (field.optional && arg.contains(field.key)) {
            ImGui::SameLine();
            if (ImGui::SmallButton("leave out")) {
                arg.erase(field.key);
                changed = true;
            }
        }
        ImGui::PopID();
    }
    ImGui::EndGroup();
    return changed;
}

bool EditList(const ArgSpec& spec, ordered_json& arg, const KindCatalog& catalog) {
    if (!arg.is_array()) arg = ordered_json::array();
    const ArgSpec element = spec.fields.empty() ? ArgSpec{} : spec.fields.front();
    bool changed = false;
    ImGui::BeginGroup();
    for (size_t i = 0; i < arg.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::SmallButton("x")) {
            arg.erase(i);
            ImGui::PopID();
            changed = true;
            break;
        }
        ImGui::SameLine();
        changed |= EditArg(element, arg[i], catalog);
        ImGui::PopID();
    }
    if (ImGui::SmallButton("+ one more")) {
        arg.push_back(RuleForm::Default(element));
        changed = true;
    }
    ImGui::EndGroup();
    return changed;
}

bool EditArg(const ArgSpec& spec, ordered_json& arg, const KindCatalog& catalog) {
    switch (spec.type) {
    case ArgSpec::Type::NAME: return EditName(spec, arg, catalog);
    case ArgSpec::Type::NAMES: return EditNames(spec, arg, catalog);
    case ArgSpec::Type::ITEM: return EditItem(spec, arg, catalog);
    case ArgSpec::Type::MAP_CELL: return EditCell(spec, arg, catalog);
    case ArgSpec::Type::LINES: return EditLines(arg);
    case ArgSpec::Type::ENUM: {
        const std::string current = arg.is_string() ? arg.get<std::string>() : "";
        bool changed = false;
        ImGui::SetNextItemWidth(NAME_WIDTH);
        if (ImGui::BeginCombo("##enum", current.c_str())) {
            for (const auto& v : spec.values)
                if (ImGui::Selectable(v.c_str(), v == current) && v != current) {
                    arg = v;
                    changed = true;
                }
            ImGui::EndCombo();
        }
        return changed;
    }
    case ArgSpec::Type::INTEGER: {
        int value = arg.is_number_integer() ? arg.get<int>() : 0;
        ImGui::SetNextItemWidth(100);
        if (!ImGui::InputInt("##number", &value)) return false;
        value = std::clamp(value, spec.min.value_or(INT_MIN), spec.max.value_or(INT_MAX));
        arg = value;
        return true;
    }
    case ArgSpec::Type::BOOL: {
        bool value = arg.is_boolean() && arg.get<bool>();
        if (!ImGui::Checkbox("##yes", &value)) return false;
        arg = value;
        return true;
    }
    case ArgSpec::Type::OBJECT: return EditObject(spec, arg, catalog);
    case ArgSpec::Type::LIST: return EditList(spec, arg, catalog);
    case ArgSpec::Type::JSON:
    default: {
        std::string text = arg.dump();
        if (!TextField("##json", text, NAME_WIDTH)) return false;
        const ordered_json parsed = ordered_json::parse(text, nullptr, false);
        if (parsed.is_discarded()) return false;
        arg = parsed;
        return true;
    }
    }
}

// How wide EditArg draws it (a guess for what has parts of its own).
float ArgWidth(const ArgSpec& spec) {
    const float space = ImGui::GetStyle().ItemSpacing.x, name = NAME_WIDTH + ImGui::GetFrameHeight();
    switch (spec.type) {
    case ArgSpec::Type::NAME:
    case ArgSpec::Type::NAMES: return name;
    case ArgSpec::Type::ITEM: return name + space + 80;
    case ArgSpec::Type::MAP_CELL: return name + 2 * (space + 80 + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize("x").x);
    case ArgSpec::Type::LINES: return LINES_WIDTH;
    default: return NAME_WIDTH;
    }
}

float SmallButtons(std::initializer_list<const char*> labels) {   // side by side
    float width = -ImGui::GetStyle().ItemSpacing.x;
    for (const char* l : labels) width += ImGui::CalcTextSize(l).x + 2 * ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x;
    return width;
}

// The "+" button's menu: the kinds that fit `container`. True if one was added.
bool AddMenu(RuleForm& form, const KindCatalog& catalog, const std::string& container, const char* label) {
    const auto mode = form.ContainerMode(container);
    if (!mode) return false;
    bool added = false;
    if (ImGui::SmallButton(label)) ImGui::OpenPopup("add");
    if (ImGui::BeginPopup("add")) {
        for (const auto& kind : catalog.Kinds(*mode)) {
            if (ImGui::Selectable((catalog.Label(kind) + "###" + kind).c_str())) added = form.Add(container, kind).has_value();
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", catalog.Summary(kind).c_str());
        }
        ImGui::EndPopup();
    }
    return added;
}

}  // namespace

bool RuleFormWidget::TextBox(const char* label, std::string& value, float width, bool lines) {
    return TextField(label, value, width, lines);
}

bool RuleFormWidget::Draw(RuleForm& form, const KindCatalog& catalog) {
    ImGui::PushID(form.Where().c_str());
    bool changed = false;
    const auto rows = form.Rows();
    if (rows.empty()) ImGui::TextColored(DIM, form.RootMode() == RuleForm::Mode::CONDITIONS ? "(always)" : "(nothing)");
    for (const auto& row : rows) {
        ImGui::PushID((row.path + (row.section ? "#" + row.kind : "")).c_str());
        const float indent = INDENT * static_cast<float>(row.depth);
        if (indent > 0) ImGui::Indent(indent);
        if (row.section) {   // then: / else:
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted((row.kind + ":").c_str());
            ImGui::SameLine();
            changed |= AddMenu(form, catalog, row.path, "+");
            if (row.kind == "else") {
                ImGui::SameLine();
                if (ImGui::SmallButton("x")) changed |= form.RemoveSection(row.path.substr(0, row.path.size() - 5), "else");
            }
        } else {
            // The kind, as a list of the kinds that fit here.
            const auto mode = row.condition ? RuleForm::Mode::CONDITIONS : RuleForm::Mode::EFFECTS;
            const std::string label = catalog.Label(row.kind);
            const float room = ImGui::GetContentRegionAvail().x, space = ImGui::GetStyle().ItemSpacing.x;
            const float kindWidth =
                std::max(KIND_WIDTH, ImGui::CalcTextSize(label.c_str()).x + ImGui::GetFrameHeight() + 2 * ImGui::GetStyle().FramePadding.x);
            ImGui::SetNextItemWidth(kindWidth);
            if (ImGui::BeginCombo("##kind", label.c_str(), ImGuiComboFlags_HeightLarge)) {
                for (const auto& kind : catalog.Kinds(mode)) {
                    if (ImGui::Selectable((catalog.Label(kind) + "###" + kind).c_str(), kind == row.kind) && kind != row.kind)
                        changed |= form.SetKind(row.path, kind);
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", catalog.Summary(kind).c_str());
                }
                ImGui::EndCombo();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", catalog.Summary(row.kind).c_str());
            const bool group = row.condition ? (row.kind == "all" || row.kind == "any" || row.kind == "not") : row.kind == "if";
            const KindInfo* info = catalog.Info(row.kind);
            // All on one line; or what it is about on the next, the buttons where there is room for them.
            const float argWidth = group ? SmallButtons({"+", "+ else"}) : ArgWidth(info ? info->spec : ArgSpec{});
            const float buttonsWidth = SmallButtons({"^", "v", "wrap", "x"});
            const auto buttons = [&] {   // move, wrap, remove
                if (ImGui::SmallButton("^")) changed |= form.Move(row.path, -1);
                ImGui::SameLine();
                if (ImGui::SmallButton("v")) changed |= form.Move(row.path, 1);
                ImGui::SameLine();
                if (ImGui::SmallButton("wrap")) ImGui::OpenPopup("wrap");
                if (ImGui::BeginPopup("wrap")) {
                    for (const char* g : row.condition ? std::vector<const char*>{"not", "any", "all"} : std::vector<const char*>{"if"})
                        if (ImGui::Selectable(g)) changed |= form.Wrap(row.path, g);
                    ImGui::EndPopup();
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("x")) changed |= form.Remove(row.path);
            };
            const bool oneLine = kindWidth + space + argWidth + space + buttonsWidth <= room;
            const bool buttonsFirst = !oneLine && kindWidth + space + buttonsWidth <= room;
            if (oneLine || buttonsFirst) ImGui::SameLine();
            if (buttonsFirst) buttons();
            if (changed) {
                // the row isn't as it was drawn any more
            } else if (group) {
                const std::string inside = row.path + "/" + row.kind;   // an if's conditions are under "if" too
                auto has = [&](const std::string& path) {
                    return std::any_of(rows.begin(), rows.end(), [&](const RuleForm::Row& r) { return r.path == path; });
                };
                if (row.kind != "not" || !has(inside)) changed |= AddMenu(form, catalog, inside, "+");   // a not holds one
                if (row.kind == "if" && !has(row.path + "/else")) {
                    ImGui::SameLine();
                    ImGui::PushID("else");
                    changed |= AddMenu(form, catalog, row.path + "/else", "+ else");
                    ImGui::PopID();
                }
            } else if (info) {
                ordered_json arg = row.arg;
                if (EditArg(info->spec, arg, catalog)) changed |= form.SetArg(row.path, arg);
            } else {
                ordered_json arg = row.arg;
                if (EditArg(ArgSpec{}, arg, catalog)) changed |= form.SetArg(row.path, arg);
            }
            if (!buttonsFirst) {
                if (oneLine || argWidth + space + buttonsWidth <= room) ImGui::SameLine();
                buttons();
            }
            if (!row.error.empty()) ImGui::TextColored(RED, "%s", row.error.c_str());
        }
        if (indent > 0) ImGui::Unindent(indent);
        ImGui::PopID();
        if (changed) break;   // the rows' places have changed
    }
    if (!changed) changed |= AddMenu(form, catalog, "", form.RootMode() == RuleForm::Mode::CONDITIONS ? "+ condition" : "+ effect");
    ImGui::PopID();
    return changed;
}
