#include "StoryPanel.hpp"

#include "FriendlyErrors.hpp"
#include "ItemDatabase.hpp"
#include "ProcessLauncher.hpp"
#include "ResourcePaths.hpp"
#include "RuleFormWidget.hpp"
#include "ToolWindow.hpp"
#include "pch.hpp"   // SDL, GLEW, ImGui

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

constexpr Uint32 POLL_MS = 500;
constexpr float MIN_ZOOM = 0.2f, MAX_ZOOM = 3.0f;

// The picture's units (pixels at zoom 1).
constexpr float BLOCK_W = 170, BLOCK_H = 56, COLUMN = 210, ROW = 68, HEADER = 26, GAP = 18, MARGIN = 18;
constexpr float TITLE_SIZE = 15, SMALL_SIZE = 11.5f, LANE_SIZE = 14;
constexpr float DETAILS_W = 340;

const ImU32 BACKGROUND = IM_COL32(22, 22, 26, 255);
const ImU32 BAND[2] = {IM_COL32(31, 33, 39, 255), IM_COL32(27, 29, 34, 255)};
const ImU32 LANE_TEXT = IM_COL32(170, 175, 190, 255);
const ImU32 FILL = IM_COL32(52, 57, 66, 255), FILL_HOVERED = IM_COL32(66, 73, 86, 255);
const ImU32 FILL_DIM = IM_COL32(40, 43, 50, 255);
const ImU32 BORDER = IM_COL32(92, 98, 110, 255), SELECTED = IM_COL32(255, 255, 255, 255);
const ImU32 FOUND = IM_COL32(90, 200, 230, 255), UNREACHABLE = IM_COL32(235, 90, 75, 255);
const ImU32 ENDS = IM_COL32(220, 180, 70, 255);
const ImU32 TEXT = IM_COL32(235, 235, 240, 255), TEXT_DIM = IM_COL32(150, 155, 165, 255);
const ImU32 ARROW = IM_COL32(125, 130, 142, 255), ARROW_LIT = IM_COL32(240, 200, 80, 255);
const ImU32 ARROW_DIM = IM_COL32(70, 73, 82, 255);
const ImVec4 ERROR_RED(1.0f, 0.45f, 0.4f, 1.0f), WARNING_YELLOW(1.0f, 0.85f, 0.4f, 1.0f);
constexpr float FORM_W = 430;   // the forms' boxes

using ordered_json = nlohmann::ordered_json;

std::string Text(const ordered_json& entry, const char* field) {
    return entry.is_object() && entry.contains(field) && entry[field].is_string() ? entry[field].get<std::string>() : "";
}

// "situation:solved" -> {"situation", "solved"}.
std::pair<std::string, std::string> TopicAndName(const std::string& id) {
    const size_t colon = id.find(':');
    if (colon == std::string::npos) return {"", id};
    return {id.substr(0, colon), id.substr(colon + 1)};
}

// A paragraph shown wrapped in a box; a click turns it into a box to type in
// (ImGui's own boxes don't wrap). True when the person is done changing it.
bool Paragraph(const char* label, std::string& value, float width) {
    static ImGuiID s_Open = 0;
    static int s_Frames = 0;
    const ImGuiID id = ImGui::GetID(label);
    if (s_Open == id) {
        if (s_Frames++ == 0) ImGui::SetKeyboardFocusHere();
        const bool done = RuleFormWidget::TextBox(label, value, width, true);
        if (s_Frames > 2 && !ImGui::IsItemActive()) s_Open = 0;
        return done;
    }
    const ImGuiStyle& style = ImGui::GetStyle();
    const char* shown = value.empty() ? "(nothing yet: click to write it)" : value.c_str();
    const float wrap = width - 2 * style.FramePadding.x;
    const ImVec2 text = ImGui::CalcTextSize(shown, nullptr, false, wrap);
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const ImVec2 size(width, text.y + 2 * style.FramePadding.y);
    ImGui::PushID(label);
    const bool clicked = ImGui::InvisibleButton("##shown", size);
    ImGui::PopID();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(corner, ImVec2(corner.x + size.x, corner.y + size.y),
                        ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg),
                        style.FrameRounding);
    draw->AddText(nullptr, 0.0f, ImVec2(corner.x + style.FramePadding.x, corner.y + style.FramePadding.y),
                  ImGui::GetColorU32(value.empty() ? ImGuiCol_TextDisabled : ImGuiCol_Text), shown, nullptr, wrap);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("click to change it");
    if (clicked) {
        s_Open = id;
        s_Frames = 0;
    }
    return false;
}

const char* FormTitle(const std::string& form) {
    if (form == "situation") return "New situation";
    if (form == "flag") return "New flag";
    if (form == "rename") return "Rename a flag";
    return "Take a situation away";
}

// Where the blocks go, in the picture's units.
struct Geometry {
    std::vector<float> bandTop;   // per StoryLayout band
    float width = 0, height = 0;

    explicit Geometry(const StoryLayout& layout) {
        float y = MARGIN;
        for (const auto& band : layout.bands) {
            bandTop.push_back(y);
            y += HEADER + static_cast<float>(band.rows) * ROW + GAP;
        }
        width = 2 * MARGIN + static_cast<float>(std::max(layout.columns, 1)) * COLUMN - (COLUMN - BLOCK_W);
        height = y - GAP + MARGIN;
    }
    // The top-left corner of the block in `cell`.
    ImVec2 Block(const StoryLayout& layout, const StoryLayout::Cell& cell) const {
        for (size_t b = 0; b < layout.bands.size(); ++b) {
            const auto& band = layout.bands[b];
            if (cell.row >= band.top && cell.row < band.top + band.rows)
                return {MARGIN + static_cast<float>(cell.column) * COLUMN,
                        bandTop[b] + HEADER + static_cast<float>(cell.row - band.top) * ROW + (ROW - BLOCK_H) / 2};
        }
        return {MARGIN, MARGIN};
    }
};

}  // namespace

StoryPanel::StoryPanel(std::string root, std::string backups) : m_Root(std::move(root)), m_Journal(std::move(backups)) {
    std::error_code ec;
    m_BuildCopy = fs::exists(fs::u8path(m_Root) / ".copied-by-build", ec);
    LoadFont();
    Reload(true);
    m_LastPoll = SDL_GetTicks();
}

StoryPanel::Stamps StoryPanel::StampsOf(const std::string& root) {
    Stamps out;
    for (const char* folder : {"data", "maps"}) {
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(fs::u8path(root) / folder, ec)) {
            if (!e.is_regular_file(ec)) continue;
            out[e.path().generic_u8string()] = {e.file_size(ec),
                                                static_cast<long long>(e.last_write_time(ec).time_since_epoch().count())};
        }
    }
    return out;
}

void StoryPanel::LoadFont() {
    const std::string path = ResourcePath("Fonts/micross.ttf");
    std::error_code ec;
    if (!fs::exists(fs::u8path(path), ec)) return;   // ImGui's own font, then
    ImGuiIO& io = ImGui::GetIO();
    const bool built = io.Fonts->IsBuilt();
    if (io.Fonts->Fonts.empty()) io.Fonts->AddFontDefault();   // the panels keep ImGui's font
    ImFontConfig config;
    config.OversampleH = config.OversampleV = 2;
    m_Font = io.Fonts->AddFontFromFileTTF(path.c_str(), 32.0f, &config);
    if (built && m_Font) {   // a frame was drawn already: make the font texture again
        ImGui_ImplOpenGL3_DestroyFontsTexture();
        ImGui_ImplOpenGL3_CreateFontsTexture();
    }
}

void StoryPanel::Reload(bool first) {
    ItemDatabase::Load(ResourcePath("/data/items.json"));
    auto game = std::make_unique<ContentTools::GameRuleSet>();
    auto model = std::make_unique<StoryViewerModel>();
    model->Load(*game, m_Root);
    m_Stamps = StampsOf(m_Root);
    if (!first && m_Model && !m_Model->Derived() && model->Derived())
        for (const auto& e : game->Errors())
            if (e.rfind("story.json:", 0) == 0) {   // half-typed, most likely
                m_Status = e + " (showing the story as it was)";
                return;
            }
    if (m_Model && !m_Model->Selected().empty()) model->Select(m_Model->Selected());
    m_Title = game->Definition().Title();
    m_Model = std::move(model);   // before the rules it points into go
    m_Game = std::move(game);
    if (!first) m_Status = "Read the story's files again.";
    // For editing: names for the rule forms, and story.json as written.
    std::set<std::string> flags;
    if (const StoryIndex* index = m_Model->Index()) flags = index->Names("flag");
    for (const auto& [name, entry] : m_Game->Outline().Flags()) flags.insert(name);
    m_Flags.assign(flags.begin(), flags.end());
    m_Maps = ContentTools::MapNames(m_Root);
    std::ifstream in(fs::u8path(m_Root + "/data/story.json"), std::ios::binary);
    m_StoryFile = in ? ordered_json::parse(in, nullptr, false) : ordered_json();
    if (m_StoryFile.is_discarded()) m_StoryFile = ordered_json();
    ++m_Generation;
}

bool StoryPanel::Poll() {
    if (SDL_GetTicks() - m_LastPoll < POLL_MS) return false;
    m_LastPoll = SDL_GetTicks();
    if (StampsOf(m_Root) == m_Stamps) return false;
    m_Journal.Sync();   // steps over a file saved outside end
    Reload(false);
    return true;
}

bool StoryPanel::Select(const std::string& id) {
    if (!m_Model->Select(id)) return false;
    m_CentreOn = m_Model->Selected();
    return true;
}

void StoryPanel::Draw(EditorContext& context) {
    m_Simple = context.simple;
    DrawToolbar();
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const float findings =
        std::min(static_cast<float>(std::max<size_t>(m_Model->Findings().size(), 1)), 4.0f) * line + 16.0f;
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float height = std::max(room.y - findings - line - 12.0f, 100.0f);
    if (m_Model->Selected().empty()) {
        DrawCanvas(room.x, height);
    } else if (room.x >= 2.6f * DETAILS_W) {   // the details beside the blocks
        DrawCanvas(room.x - DETAILS_W - ImGui::GetStyle().ItemSpacing.x, height);
        ImGui::SameLine();
        DrawDetails(context, DETAILS_W, height);
    } else {   // a narrow panel (docked in the studio): under them
        const float blocks = std::max(std::floor(height * 0.5f), 100.0f);
        DrawCanvas(room.x, blocks);
        DrawDetails(context, room.x, std::max(height - blocks - ImGui::GetStyle().ItemSpacing.y, 60.0f));
    }
    DrawFindings(findings);
    ImGui::TextUnformatted(m_Status.c_str());
    const ImGuiIO& io = ImGui::GetIO();
    const bool keys = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !io.WantTextInput;
    if (keys && ImGui::IsKeyPressed(ImGuiKey_Escape)) m_Model->ClearSelection();
    if (keys && m_Editing && io.KeyCtrl) {
        if (ImGui::IsKeyPressed(ImGuiKey_Z, false)) m_Step = io.KeyShift ? 1 : -1;
        if (ImGui::IsKeyPressed(ImGuiKey_Y, false)) m_Step = 1;
    }
    DrawForms();
    if (m_PlayWait > 0 && --m_PlayWait == 0) PlaySituation(std::exchange(m_PlayWanted, ""));
    // Written now that nothing drawn this frame points into what reading the files again replaces.
    WriteQueued();
    if (m_Step != 0) {
        std::string status;
        const auto result = m_Step < 0 ? m_Journal.Undo(status) : m_Journal.Redo(status);
        m_Step = 0;
        if (result == SafeFile::Result::DONE) Reload(false);
        m_Status = status;
    }
}

void StoryPanel::PlaySituation(const std::string& id) {
    namespace fs = std::filesystem;
    if (!m_Plays || m_PlaysStamps != m_Stamps) {   // the files changed since the last search
        m_Plays = std::make_unique<StoryScript::Written>(StoryScript::ForGame(StoryScript::Ending::PLAY));
        m_PlaysStamps = m_Stamps;
    }
    const auto it = m_Plays->scripts.find(id);
    if (it == m_Plays->scripts.end()) {
        const auto why = m_Plays->missing.find(id);
        m_Status = "Play this situation: " +
                   (why != m_Plays->missing.end() ? "no way to \"" + id + "\": " + why->second : "no situation \"" + id + "\"") + ".";
        return;
    }
    std::error_code ec;
    const fs::path dir = fs::absolute(fs::u8path("mapview") / "play", ec);
    fs::create_directories(dir, ec);
    const fs::path script = dir / fs::u8path(StoryScript::FileName(id));
    {
        std::ofstream f(script, std::ios::binary);
        f << it->second;
        if (!f) {
            m_Status = "Play this situation: cannot write " + script.u8string();
            return;
        }
    }
    const std::string self = ProcessLauncher::SelfPath();
    const std::string error =
        self.empty() ? "can't find this program's file"
                     : ProcessLauncher::Launch(self, {"--script", script.u8string(), "--out", (dir / "run").u8string()},
                                               (dir / "run.log").u8string());
    m_Status = error.empty() ? "Playing to \"" + id + "\" in the game's window; then the keyboard is yours (a new game; its saves are in mapview/play/run/user)."
                             : "Play this situation: " + error;
}

void StoryPanel::DrawToolbar() {
    const auto& graph = m_Model->Graph();
    using ToolWindow::SameLineIfFits;
    ImGui::TextUnformatted(m_Title.c_str());
    if (graph.derived) {
        const char* about = "no story.json: its flags, items and conversations, joined where one leads to another";
        SameLineIfFits(ImGui::CalcTextSize(about).x);
        ImGui::TextDisabled("%s", about);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("An arrow from A to B: one person, trigger or conversation reads A and sets B.\n"
                              "Outline the story in data/story.json to see its situations here (docs/CONTENT.md).");
    } else {
        size_t quests = 0;
        for (const auto& l : graph.lanes) quests += l.id.empty() ? 0 : 1;
        const std::string about = "story.json: " + std::to_string(graph.nodes.size()) + " situations in " +
                                  std::to_string(quests) + (quests == 1 ? " quest" : " quests");
        SameLineIfFits(ImGui::CalcTextSize(about.c_str()).x);
        ImGui::TextDisabled("%s", about.c_str());
    }
    SameLineIfFits(ToolWindow::ButtonWidth("fit"), 24);
    if (ImGui::Button("fit")) m_Fit = true;
    SameLineIfFits(220);
    ImGui::SetNextItemWidth(220);
    const bool enter = ImGui::InputTextWithHint("##find", "find a block", m_Find, sizeof m_Find,
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    const auto found = m_Model->Matching(m_Find);
    if (m_Find[0]) {
        const std::string count = std::to_string(found.size()) + " found";
        SameLineIfFits(ImGui::CalcTextSize(count.c_str()).x);
        ImGui::TextDisabled("%s", count.c_str());
    }
    if (enter && !found.empty()) Choose(found.front());
    SameLineIfFits(ToolWindow::CheckWidth("EDIT"), 24);
    const std::string why = WhyNotEditable();
    bool editing = m_Editing;
    ImGui::BeginDisabled(!why.empty());
    if (ImGui::Checkbox("EDIT", &editing)) SetEditing(editing);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", why.empty() ? "Change the story here: each change is saved in its file at once,\n"
                                              "and undo takes it back (Ctrl+Z, Ctrl+Y). A copy of each file is kept in mapview/backup."
                                            : ("Can't change the story here: " + why + ".").c_str());
    if (m_Editing) DrawEditTools();
}

void StoryPanel::DrawEditTools() {
    using ToolWindow::SameLineIfFits;
    SameLineIfFits(ToolWindow::ButtonWidth("+ situation"));
    if (ImGui::Button("+ situation")) OpenForm("situation");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("a new block: something that happens in the story");
    SameLineIfFits(ToolWindow::ButtonWidth("+ flag"));
    if (ImGui::Button("+ flag")) OpenForm("flag");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("a new flag: something the game remembers");
    auto step = [&](const char* label, bool can, int id, int direction, const char* key) {
        SameLineIfFits(ToolWindow::ButtonWidth(label));
        ImGui::BeginDisabled(!can);
        if (ImGui::Button(label)) m_Step = direction;
        ImGui::EndDisabled();
        if (can && ImGui::IsItemHovered()) ImGui::SetTooltip("%s: %s (%s)", label, m_Journal.What(id).c_str(), key);
    };
    step("undo", m_Journal.CanUndo(), m_Journal.NextUndo(), -1, "Ctrl+Z");
    step("redo", m_Journal.CanRedo(), m_Journal.NextRedo(), 1, "Ctrl+Y");
}

void StoryPanel::DrawCanvas(float width, float height) {
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("canvas", ImVec2(width, height),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle |
                               ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(corner.x + width, corner.y + height);
    draw->AddRectFilled(corner, end, BACKGROUND);
    const StoryGraph& graph = m_Model->Graph();
    const StoryLayout& layout = m_Model->Layout();
    if (graph.nodes.empty()) {
        draw->AddText(ImVec2(corner.x + 16, corner.y + 16), TEXT_DIM,
                      "Nothing to show: no situations in story.json, and nothing in the data sets or reads a flag.");
        return;
    }
    const Geometry geo(layout);
    const ImGuiIO& io = ImGui::GetIO();

    if (m_Fit) m_Zoom = std::clamp(std::min({width / geo.width, height / geo.height, 1.25f}), MIN_ZOOM, MAX_ZOOM);
    if (hovered && io.MouseWheel != 0) {   // zoom towards the mouse
        const float before = m_Zoom, mx = io.MousePos.x - corner.x, my = io.MousePos.y - corner.y;
        m_Fit = false;
        m_Zoom = std::clamp(m_Zoom * std::pow(1.15f, io.MouseWheel), MIN_ZOOM, MAX_ZOOM);
        m_PanX = mx - (mx - m_PanX) * m_Zoom / before;
        m_PanY = my - (my - m_PanY) * m_Zoom / before;
    }
    if (ImGui::IsItemActivated()) m_Dragged = false;
    for (int button = 0; button < 3; ++button) m_Dragged |= ImGui::IsItemActive() && ImGui::IsMouseDragging(button);
    if (ImGui::IsItemActive() && m_Dragged && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        m_Fit = false;
        m_PanX += io.MouseDelta.x;
        m_PanY += io.MouseDelta.y;
    }
    if (!m_CentreOn.empty()) {   // into the middle, unless the whole story fits
        if (const auto it = layout.cells.find(m_CentreOn); it != layout.cells.end() && !m_Fit) {
            const ImVec2 b = geo.Block(layout, it->second);
            m_PanX = width / 2 - (b.x + BLOCK_W / 2) * m_Zoom;
            m_PanY = height / 2 - (b.y + BLOCK_H / 2) * m_Zoom;
        }
        m_CentreOn.clear();
    }
    // A picture smaller than the view is centred; a bigger one always fills it.
    auto keep = [](float pan, float size, float view) {
        return size <= view ? (view - size) / 2 : std::clamp(pan, view - size, 0.0f);
    };
    m_PanX = std::round(keep(m_PanX, geo.width * m_Zoom, width));
    m_PanY = std::round(keep(m_PanY, geo.height * m_Zoom, height));
    const ImVec2 origin(corner.x + m_PanX, corner.y + m_PanY);
    const float z = m_Zoom;
    auto at = [&](float x, float y) { return ImVec2(origin.x + x * z, origin.y + y * z); };
    const ImFont* font = m_Font ? m_Font : ImGui::GetFont();

    // What the mouse is on.
    std::string under;
    if (hovered)
        for (const auto& [id, cell] : layout.cells) {
            const ImVec2 b = geo.Block(layout, cell);
            const float mx = (io.MousePos.x - origin.x) / z, my = (io.MousePos.y - origin.y) / z;
            if (mx >= b.x && mx < b.x + BLOCK_W && my >= b.y && my < b.y + BLOCK_H) under = id;
        }
    const std::string& selected = m_Model->Selected();
    const auto found = m_Model->Matching(m_Find);

    draw->PushClipRect(corner, end, true);
    for (size_t b = 0; b < layout.bands.size(); ++b) {
        const auto& band = layout.bands[b];
        draw->AddRectFilled(at(MARGIN / 2, geo.bandTop[b]),
                            at(geo.width - MARGIN / 2, geo.bandTop[b] + HEADER + static_cast<float>(band.rows) * ROW),
                            BAND[b % 2], 6 * z);
        std::string title = band.lane;
        bool main = false;
        for (const auto& l : graph.lanes)
            if (l.id == band.lane) {
                title = l.title;
                main = l.main;
            }
        if (main) title += "  (main quest)";
        draw->AddText(font, LANE_SIZE * z, at(MARGIN, geo.bandTop[b] + 6), LANE_TEXT, title.c_str());
    }

    // Arrows: from the right side of a block to the left side of the next.
    const std::string& lit = under.empty() ? selected : under;
    for (const auto& e : graph.edges) {
        const auto from = layout.cells.find(e.from), to = layout.cells.find(e.to);
        if (from == layout.cells.end() || to == layout.cells.end()) continue;
        const ImVec2 a = geo.Block(layout, from->second), b = geo.Block(layout, to->second);
        const ImVec2 p0(a.x + BLOCK_W, a.y + BLOCK_H / 2), p3(b.x, b.y + BLOCK_H / 2);
        ImVec2 p1, p2;
        if (p3.x > p0.x) {
            const float d = std::max((p3.x - p0.x) / 2, 20.0f);
            p1 = ImVec2(p0.x + d, p0.y);
            p2 = ImVec2(p3.x - d, p3.y);
        } else {   // back (a circle in a derived view): round below
            p1 = ImVec2(p0.x + 60, p0.y + ROW);
            p2 = ImVec2(p3.x - 60, p3.y + ROW);
        }
        const bool on = !lit.empty() && (e.from == lit || e.to == lit);
        const ImU32 colour = on ? ARROW_LIT : !lit.empty() ? ARROW_DIM : ARROW;
        const float thick = std::max((on ? 2.4f : 1.4f) * z, 1.0f);
        draw->AddBezierCubic(at(p0.x, p0.y), at(p1.x, p1.y), at(p2.x, p2.y), at(p3.x - 1, p3.y), colour, thick);
        draw->AddTriangleFilled(at(p3.x, p3.y), at(p3.x - 8, p3.y - 4.5f), at(p3.x - 8, p3.y + 4.5f), colour);
    }

    // Blocks.
    std::vector<std::string> near;   // what the selection is joined to
    if (!lit.empty()) {
        for (const auto& id : graph.Before(lit)) near.push_back(id);
        for (const auto& id : graph.After(lit)) near.push_back(id);
    }
    for (const auto& n : graph.nodes) {
        const auto cell = layout.cells.find(n.id);
        if (cell == layout.cells.end()) continue;
        const ImVec2 b = geo.Block(layout, cell->second);
        const ImVec2 p = at(b.x, b.y), q = at(b.x + BLOCK_W, b.y + BLOCK_H);
        const bool dim = !lit.empty() && n.id != lit && std::find(near.begin(), near.end(), n.id) == near.end();
        const std::string badge = m_Model->Badge(n.id);
        draw->AddRectFilled(p, q, n.id == under ? FILL_HOVERED : dim ? FILL_DIM : FILL, 6 * z);
        if (n.ends) draw->AddRectFilled(p, ImVec2(p.x + 5 * z, q.y), ENDS, 6 * z, ImDrawFlags_RoundCornersLeft);
        const bool isFound = m_Find[0] && std::find(found.begin(), found.end(), n.id) != found.end();
        const ImU32 border = n.id == selected ? SELECTED : !badge.empty() ? UNREACHABLE : isFound ? FOUND : BORDER;
        draw->AddRect(p, q, border, 6 * z, 0, std::max((n.id == selected || isFound ? 2.5f : 1.2f) * z, 1.0f));
        draw->PushClipRect(ImVec2(p.x + 1, p.y + 1), ImVec2(q.x - 1, q.y - 1), true);
        draw->AddText(font, TITLE_SIZE * z, at(b.x + 9, b.y + 5), dim ? TEXT_DIM : TEXT, n.title.c_str(), nullptr,
                      (BLOCK_W - 18) * z);
        std::string small = n.name;   // a derived block's title is its name: say how it is used instead
        if (graph.derived)
            small = n.topic == "dialogue" ? "started in " + std::to_string(n.sets)
                                          : "set " + std::to_string(n.sets) + ", read " + std::to_string(n.reads);
        if (!n.live) small += " (not in the game)";
        draw->AddText(font, SMALL_SIZE * z, at(b.x + 9, b.y + BLOCK_H - SMALL_SIZE - 5), TEXT_DIM, small.c_str());
        draw->PopClipRect();
        if (!badge.empty()) {
            const ImVec2 c = at(b.x + BLOCK_W - 3, b.y + 3);
            draw->AddCircleFilled(c, 8 * z, UNREACHABLE);
            const ImVec2 mark = font->CalcTextSizeA(SMALL_SIZE * z, FLT_MAX, 0, "!");
            draw->AddText(font, SMALL_SIZE * z, ImVec2(c.x - mark.x / 2, c.y - mark.y / 2), TEXT, "!");
        }
    }
    draw->PopClipRect();

    const bool clicked = ImGui::IsItemDeactivated() && !m_Dragged && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    if (clicked) {
        if (under.empty()) m_Model->ClearSelection();
        else Choose(under);
    }
    if (hovered && !under.empty() && !m_Simple && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        const auto d = m_Model->Describe(under);
        if (!d.where.kind.empty()) Open(d.where);
    }
    if (hovered && !under.empty() && !ImGui::IsItemActive()) {
        const auto d = m_Model->Describe(under);
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26);
        ImGui::TextUnformatted(d.title.c_str());
        if (!m_Simple) ImGui::TextDisabled("%s", d.id.c_str());
        if (!d.about.empty()) ImGui::TextUnformatted(d.about.c_str());
        if (!d.badge.empty()) ImGui::TextColored(ERROR_RED, "%s", d.badge.c_str());
        ImGui::TextDisabled(m_Simple ? "click: what it waits for and what reads it"
                                     : "click: what it waits for and what reads it; double-click: open in VS Code");
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

void StoryPanel::DrawDetails(EditorContext& context, float width, float height) {
    ImGui::BeginChild("details", ImVec2(width, height), ImGuiChildFlags_Border);
    const StoryViewerModel::Details d = m_Model->Describe(m_Model->Selected());
    if (!m_Back.empty()) {
        if (ImGui::SmallButton("< back")) {
            const std::string back = m_Back.back();
            m_Back.pop_back();
            if (m_Model->Select(back)) m_CentreOn = back;
        }
        ImGui::SameLine();
    }
    if (ImGui::SmallButton("close")) m_Model->ClearSelection();
    if (m_Font) {
        ImGui::PushFont(m_Font);
        ImGui::SetWindowFontScale(19.0f / 32.0f);
    }
    ImGui::TextWrapped("%s", d.title.c_str());
    if (m_Font) {
        ImGui::SetWindowFontScale(1.0f);
        ImGui::PopFont();
    }
    ImGui::TextDisabled("%s", d.id.c_str());
    ImGui::PushTextWrapPos(0);
    if (!d.badge.empty()) ImGui::TextColored(ERROR_RED, "%s", d.badge.c_str());
    const bool form = m_Editing && d.topic == "situation" && !d.where.kind.empty();   // one story.json has
    if (!form && !d.lane.empty() && d.topic == "situation")
        ImGui::TextDisabled("quest: %s%s", d.lane.c_str(), d.ends ? ", and it ends it" : "");
    if (!form && !(m_Editing && d.topic == "flag") && !d.about.empty()) ImGui::TextUnformatted(d.about.c_str());
    if (!d.where.kind.empty()) {
        if (!m_Simple) {
            if (ImGui::Button("Open in VS Code")) Open(d.where);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s; right-click to copy the place", d.where.Text().c_str());
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) Copy(d.where);
        }
        if (d.topic == "situation") {
            if (!m_Simple) ImGui::SameLine();
            if (ImGui::Button("Play this situation") && m_PlayWait == 0) {
                m_PlayWanted = d.name;
                m_PlayWait = 2;   // this frame and the next show the line below
                m_Status = "Working out a way to \"" + d.name + "\" (the story search plays every order: a few seconds)...";
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("start the game, play it from a new game until this situation is reached\n"
                                  "(the shortest way the story search finds), then give you the keyboard");
        }
    }
    std::string pick;   // chosen in a list below
    auto list = [&](const char* heading, const std::vector<std::string>& ids) {
        if (ids.empty()) return;
        ImGui::SeparatorText(heading);
        for (const auto& id : ids) {
            ImGui::PushID(id.c_str());
            if (ImGui::Selectable(NameOf(id).c_str())) pick = id;
            ImGui::PopID();
        }
    };
    if (form) {
        DrawSituationForm(d.name, pick);
        list("Leads to", d.after);
        DrawSituationRules(d.name);
    } else {
        list("Comes after", d.before);
        list("Leads to", d.after);
        if (d.topic == "situation" && !d.where.kind.empty()) {
            ImGui::SeparatorText("When");
            if (d.when.empty()) ImGui::TextDisabled("as soon as the situations before it are reached");
            for (const auto& w : d.when) ImGui::BulletText("%s", w.c_str());
        }
    }
    if (m_Editing && d.topic == "flag") DrawFlagForm(d.name);
    list(d.topic == "situation" ? "Flags and things it reads" : "In story.json", d.things);
    if (!d.uses.empty()) {
        ImGui::SeparatorText("Where it is used");
        for (size_t i = 0; i < d.uses.size(); ++i) {
            const auto& u = d.uses[i];
            ImGui::PushID(static_cast<int>(i));
            if (context.model && EditorContext::MayHavePlace(u.where)) {   // in the studio: show it on the map
                if (ImGui::SmallButton("map")) {
                    std::string why;
                    m_Status = context.Reveal(u.where, why) ? "Shown on the map: " + u.label + "."
                                                            : "Not on a map: " + why + ".";
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("show where it is on the map");
                ImGui::SameLine();
            }
            const std::string text = u.verb + " " + u.label + (u.live ? "" : " (stands on no map)");
            if (!u.live) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            if (m_Simple) ImGui::TextWrapped("%s", text.c_str());   // no files in simple mode
            else if (ImGui::Selectable(text.c_str())) Open(u.where);
            if (!u.live) ImGui::PopStyleColor();
            if (!m_Simple && ImGui::IsItemHovered())
                ImGui::SetTooltip("%s\nclick: open in VS Code; right-click: copy the place", u.where.Text().c_str());
            if (!m_Simple && ImGui::IsItemClicked(ImGuiMouseButton_Right)) Copy(u.where);
            ImGui::PopID();
        }
    } else if (d.topic != "situation") {
        ImGui::TextDisabled("Nothing in the data uses it.");
    }
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    if (!pick.empty()) Choose(pick);
}

void StoryPanel::DrawFindings(float height) {
    ImGui::BeginChild("findings", ImVec2(0, height), ImGuiChildFlags_Border);
    const auto& findings = m_Model->Findings();
    if (findings.empty()) ImGui::TextDisabled("No problems in the story.");
    for (size_t i = 0; i < findings.size(); ++i) {
        const auto& f = findings[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::PushStyleColor(ImGuiCol_Text, f.problem ? ERROR_RED : WARNING_YELLOW);
        const std::string text = (f.problem ? "" : "warning: ") + (m_Simple ? FriendlyErrors::Plain(f.text) : f.text);
        if (ImGui::Selectable(text.c_str()) && !f.node.empty()) Choose(f.node);
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void StoryPanel::Choose(const std::string& id) {
    const std::string before = m_Model->Selected();
    if (!m_Model->Select(id)) {
        m_Status = "Nothing in the story is called " + id + ".";
        return;
    }
    if (!before.empty() && before != m_Model->Selected()) m_Back.push_back(before);
    if (m_Back.size() > 50) m_Back.erase(m_Back.begin());
    m_CentreOn = m_Model->Selected();
}

void StoryPanel::Open(const StoryRef& ref) {
    const auto spot = StoryViewerModel::Locate(m_Root, ref);
    if (!spot) {
        m_Status = "Can't find " + ref.Text() + " in the files.";
        return;
    }
    const std::string place = spot->file + ":" + std::to_string(spot->line) + ":" + std::to_string(spot->col);
    if (SDL_OpenURL(StoryViewerModel::VsCodeUrl(*spot).c_str()) == 0) m_Status = "Opened " + place + " in VS Code.";
    else m_Status = "Can't open VS Code (" + std::string(SDL_GetError()) + "); the place is " + place;
}

void StoryPanel::Copy(const StoryRef& ref) {
    const auto spot = StoryViewerModel::Locate(m_Root, ref);
    const std::string place =
        spot ? spot->file + ":" + std::to_string(spot->line) + ":" + std::to_string(spot->col) : ref.Text();
    ImGui::SetClipboardText(place.c_str());
    m_Status = "Copied " + place + ".";
}

std::string StoryPanel::NameOf(const std::string& id) const {
    const StoryGraph::Node* n = m_Model->Graph().Find(id);
    if (n && n->title != n->name) return n->title + "  (" + n->name + ")";
    if (const auto [topic, name] = TopicAndName(id); topic == "situation")   // one the graph doesn't show
        if (const StorySituation* s = m_Game->Outline().Find(name); s && !s->title.empty()) return s->title + "  (" + name + ")";
    std::string text = id;   // "clue sealed_by_professor"
    if (const size_t colon = text.find(':'); colon != std::string::npos) text[colon] = ' ';
    return text;
}

// ---- Editing ----

KindCatalog StoryPanel::Catalog() const {
    KindCatalog catalog(m_Game->Get());
    catalog.AddNames("flag", m_Flags);
    catalog.AddNames("map", m_Maps);
    return catalog;
}

void StoryPanel::Refresh() {
    const std::string id = m_Model->Selected();
    if (m_Written.id == id && m_Written.generation == m_Generation) return;
    m_Written = Written();
    m_Written.id = id;
    m_Written.generation = m_Generation;
    const auto [topic, name] = TopicAndName(id);
    if (!m_StoryFile.is_object()) return;
    if (topic == "situation" && m_StoryFile.contains("situations") && m_StoryFile["situations"].is_array()) {
        for (const auto& s : m_StoryFile["situations"])
            if (Text(s, "id") == name) {
                m_Written.entry = s;
                break;
            }
        m_Written.triggers = StoryEditor::ReachedTriggers(m_Root, name);
        m_Written.before = StoryEditor::PossibleBefore(m_Root, name);
    } else if (topic == "flag" && m_StoryFile.contains("flags") && m_StoryFile["flags"].is_object() &&
               m_StoryFile["flags"].contains(name)) {
        m_Written.entry = m_StoryFile["flags"][name];
    }
}

void StoryPanel::Queue(StoryEditor::Edit edit, std::string select) { m_Queued.push_back({std::move(edit), std::move(select)}); }

void StoryPanel::WriteQueued() {
    if (m_Queued.empty()) return;
    std::vector<Queued> queued;
    queued.swap(m_Queued);
    std::string status, select;
    bool wrote = false;
    for (const auto& q : queued) {
        if (const std::string why = WhyNotEditable(); !why.empty()) {
            status = "Not changed: " + why + ".";
            break;
        }
        if (!q.edit.Ok()) {
            status = "Not changed: " + q.edit.error + ".";
            continue;
        }
        std::vector<EditJournal::Write> writes;
        for (const auto& f : q.edit.files) writes.emplace_back(f.path, f.after, f.before);
        std::string said;
        if (m_Journal.Do(writes, q.edit.what, said) != SafeFile::Result::DONE) {
            status = said;
            continue;
        }
        wrote = true;
        status = "Saved: " + q.edit.what + ".";
        if (!q.select.empty()) select = q.select;
    }
    if (wrote) Reload(false);
    m_Status = status;
    if (!select.empty()) Choose(select);
}

std::string StoryPanel::WhyNotEditable() const {
    if (m_BuildCopy && !m_EditCopy)
        return "this is the build folder's copy of Resources, which the next build overwrites: point "
               "RPGENGINE_RESOURCE_DIR at the game's own Resources folder to edit it (or pass --edit-copy)";
    return "";
}

void StoryPanel::SetEditing(bool on) {
    const std::string why = WhyNotEditable();
    if (on && !why.empty()) {
        m_Status = "Can't change the story here: " + why + ".";
        return;
    }
    m_Editing = on;
}

bool StoryPanel::OpenForm(const std::string& form) {
    if (const std::string why = WhyNotEditable(); !why.empty()) {
        m_Status = "Can't change the story here: " + why + ".";
        return false;
    }
    const auto [topic, name] = TopicAndName(m_Model->Selected());
    const Story& story = m_Game->Outline();
    m_FormError.clear();
    m_TypedName[0] = m_TypedAbout[0] = '\0';
    if (form == "situation") {
        m_FormAfter = topic == "situation" && story.Find(name) ? name : "";
        m_FormQuest.clear();
        if (!m_FormAfter.empty()) m_FormQuest = story.Find(m_FormAfter)->quest;
        else
            for (const auto& q : story.Quests())
                if (q.main) m_FormQuest = q.id;
    } else if (form == "flag") {
        m_FormSituation = topic == "situation" && story.Find(name) ? name : "";
        m_FirstUse = static_cast<int>(m_FormSituation.empty() ? StoryEditor::FirstUse::NONE
                                                              : StoryEditor::FirstUse::SET_WHEN_REACHED);
    } else if (form == "rename") {
        if (topic != "flag") return false;
        m_FormFrom = name;
        std::snprintf(m_TypedName, sizeof m_TypedName, "%s", name.c_str());
    } else if (form == "remove") {
        if (topic != "situation" || !story.Find(name)) return false;
        m_FormFrom = name;
    } else {
        return false;
    }
    m_Editing = true;
    m_OpenForm = form;
    return true;
}

void StoryPanel::DrawSituationForm(const std::string& id, std::string& pick) {
    Refresh();
    const ordered_json& s = m_Written.entry;
    if (!s.is_object()) return;
    auto set = [&](const char* field, const ordered_json& value) { Queue(StoryEditor::SetSituation(m_Root, id, field, value)); };
    const ImGuiStyle& style = ImGui::GetStyle();
    const float room = ImGui::GetContentRegionAvail().x;
    const float boxes = std::max(room - ImGui::CalcTextSize("quest").x - style.ItemInnerSpacing.x, 80.0f);
    ImGui::SeparatorText("Situation");
    std::string title = Text(s, "title");
    if (RuleFormWidget::TextBox("title", title, boxes)) set("title", title);
    const Story& story = m_Game->Outline();
    const std::string quest = Text(s, "quest");
    auto questName = [&](const StoryQuest& q) { return q.title.empty() ? q.id : q.title + "  (" + q.id + ")"; };
    const StoryQuest* now = story.FindQuest(quest);
    ImGui::SetNextItemWidth(boxes);
    if (ImGui::BeginCombo("quest", quest.empty() ? "(none)" : now ? questName(*now).c_str() : quest.c_str())) {
        if (ImGui::Selectable("(none)", quest.empty()) && !quest.empty()) set("quest", nullptr);
        for (const auto& q : story.Quests()) {
            ImGui::PushID(q.id.c_str());
            if (ImGui::Selectable(questName(q).c_str(), q.id == quest) && q.id != quest) set("quest", q.id);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    bool ends = s.contains("ends") && s["ends"].is_boolean() && s["ends"].get<bool>();
    if (ImGui::Checkbox("it ends its quest", &ends)) set("ends", ends);
    ImGui::TextDisabled("about it, for people:");
    std::string about = Text(s, "about");
    if (Paragraph("##about", about, room)) set("about", about);

    ImGui::SeparatorText("Comes after");
    std::vector<std::string> after;
    if (s.contains("after") && s["after"].is_string()) after.push_back(s["after"].get<std::string>());
    if (s.contains("after") && s["after"].is_array())
        for (const auto& a : s["after"])
            if (a.is_string()) after.push_back(a.get<std::string>());
    if (after.empty()) ImGui::TextDisabled("nothing: it can be reached from the start");
    for (size_t i = 0; i < after.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::SmallButton("x")) {
            auto rest = after;
            rest.erase(rest.begin() + static_cast<std::ptrdiff_t>(i));
            set("after", rest.empty() ? ordered_json() : ordered_json(rest));
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("it no longer waits for this one");
        ImGui::SameLine();
        if (ImGui::Selectable(NameOf("situation:" + after[i]).c_str())) pick = "situation:" + after[i];
        ImGui::PopID();
    }
    ImGui::SetNextItemWidth(room);
    if (ImGui::BeginCombo("##add after", "+ comes after...")) {
        if (m_Written.before.empty()) ImGui::TextDisabled("every other situation comes after it");
        for (const auto& b : m_Written.before)
            if (ImGui::Selectable(NameOf("situation:" + b).c_str())) {
                auto more = after;
                more.push_back(b);
                set("after", more);
            }
        ImGui::EndCombo();
    }
}

void StoryPanel::DrawSituationRules(const std::string& id) {
    const ordered_json& s = m_Written.entry;
    if (!s.is_object()) return;
    const Rules& rules = m_Game->Get();
    const KindCatalog catalog = Catalog();
    ImGui::SeparatorText("When");
    ImGui::TextDisabled("reached once these hold, after what it comes after:");
    RuleForm when(rules, RuleForm::Mode::CONDITIONS, s.contains("when") ? s["when"] : ordered_json::array(),
                  "story.json: situation \"" + id + "\": when");
    if (RuleFormWidget::Draw(when, catalog)) Queue(StoryEditor::SetSituation(m_Root, id, "when", when.Value()));

    ImGui::SeparatorText("When it is reached");
    if (m_Written.triggers.empty()) ImGui::TextDisabled("nothing happens (a trigger can do something then)");
    for (const auto& t : m_Written.triggers) {
        const std::string trigger = t["id"].get<std::string>();
        ImGui::PushID(trigger.c_str());
        ImGui::TextDisabled("trigger %s", trigger.c_str());
        if (!m_Simple) {
            ImGui::SameLine();
            if (ImGui::SmallButton("open")) Open(StoryRef{"trigger", trigger, ""});
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("open it in VS Code (triggers.json)");
        }
        ImGui::TextUnformatted("only if:");
        RuleForm only(rules, RuleForm::Mode::CONDITIONS, t.contains("if") ? t["if"] : ordered_json::array(),
                      "triggers.json: trigger \"" + trigger + "\": if");
        if (RuleFormWidget::Draw(only, catalog)) Queue(StoryEditor::SetTrigger(m_Root, trigger, "if", only.Value()));
        ImGui::TextUnformatted("it does:");
        RuleForm then(rules, RuleForm::Mode::EFFECTS, t.contains("then") ? t["then"] : ordered_json::array(),
                      "triggers.json: trigger \"" + trigger + "\": then");
        if (RuleFormWidget::Draw(then, catalog)) Queue(StoryEditor::SetTrigger(m_Root, trigger, "then", then.Value()));
        ImGui::PopID();
    }
    if (ImGui::Button("+ do something when it is reached")) Queue(StoryEditor::NewReachedTrigger(m_Root, id));
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("a trigger in triggers.json that waits for this situation");
    ImGui::Spacing();
    if (ImGui::Button("Take this situation away...")) OpenForm("remove");
}

void StoryPanel::DrawFlagForm(const std::string& name) {
    Refresh();
    const ordered_json& f = m_Written.entry;   // null: story.json doesn't list it
    ImGui::SeparatorText("In story.json's list of flags");
    if (!f.is_object()) ImGui::TextDisabled("not listed: say what it means to list it");
    const std::string about = Text(f, "about"), situation = Text(f, "situation");
    const float room = ImGui::GetContentRegionAvail().x;
    ImGui::TextDisabled("what it means, for people:");
    std::string typed = about;
    if (Paragraph("##flag about", typed, room)) Queue(StoryEditor::SetFlag(m_Root, name, typed, situation));
    ImGui::TextDisabled("the situation it belongs to:");
    ImGui::SetNextItemWidth(room);
    if (ImGui::BeginCombo("##belongs", situation.empty() ? "(no situation)" : NameOf("situation:" + situation).c_str())) {
        if (ImGui::Selectable("(no situation)", situation.empty()) && !situation.empty())
            Queue(StoryEditor::SetFlag(m_Root, name, about, ""));
        for (const auto& s : m_Game->Outline().Situations()) {
            ImGui::PushID(s.id.c_str());
            if (ImGui::Selectable(NameOf("situation:" + s.id).c_str(), s.id == situation) && s.id != situation)
                Queue(StoryEditor::SetFlag(m_Root, name, about, s.id));
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (f.is_object() && f.contains("was") && f["was"].is_array() && !f["was"].empty()) {
        std::string was;
        for (const auto& w : f["was"])
            if (w.is_string()) was += (was.empty() ? "" : ", ") + w.get<std::string>();
        ImGui::TextDisabled("called before: %s (saves made then carry over)", was.c_str());
    }
    if (ImGui::Button("Rename...")) OpenForm("rename");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("in every file that names it, as one step");
}

void StoryPanel::DrawForms() {
    if (!m_OpenForm.empty()) {
        m_Form = m_OpenForm;
        m_OpenForm.clear();
        ImGui::OpenPopup(FormTitle(m_Form));
    }
    if (m_Form.empty()) return;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(FormTitle(m_Form), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        m_Form.clear();
        return;
    }
    const Story& story = m_Game->Outline();
    const StoryIndex* index = m_Model->Index();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + FORM_W);
    ImGui::Dummy(ImVec2(FORM_W, 0));   // every form as wide
    auto typed = [&](const char* label, char* buffer, size_t size, bool first) {
        if (first && ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(FORM_W);
        return ImGui::InputText(label, buffer, size, ImGuiInputTextFlags_EnterReturnsTrue);
    };
    auto situations = [&](const char* label, std::string& chosen, const char* none) {
        ImGui::SetNextItemWidth(FORM_W);
        if (!ImGui::BeginCombo(label, chosen.empty() ? none : NameOf("situation:" + chosen).c_str())) return;
        if (ImGui::Selectable(none, chosen.empty())) chosen.clear();
        for (const auto& s : story.Situations()) {
            ImGui::PushID(s.id.c_str());
            if (ImGui::Selectable(NameOf("situation:" + s.id).c_str(), s.id == chosen)) chosen = s.id;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    };
    bool go = false;
    const char* ok = "Make it";
    if (m_Form == "situation") {
        ImGui::TextUnformatted("What happens, in a few words (its title):");
        go |= typed("##title", m_TypedName, sizeof m_TypedName, true);
        std::set<std::string> taken;
        for (const auto& s : story.Situations()) taken.insert(s.id);
        if (m_TypedName[0]) ImGui::TextDisabled("its id: %s", StoryEditor::IdFrom(m_TypedName, taken).c_str());
        ImGui::TextUnformatted("In the quest:");
        ImGui::SetNextItemWidth(FORM_W);
        const StoryQuest* quest = story.FindQuest(m_FormQuest);
        if (ImGui::BeginCombo("##quest", quest ? (quest->title.empty() ? quest->id : quest->title).c_str() : "(none)")) {
            if (ImGui::Selectable("(none)", m_FormQuest.empty())) m_FormQuest.clear();
            for (const auto& q : story.Quests())
                if (ImGui::Selectable((q.title.empty() ? q.id : q.title + "  (" + q.id + ")").c_str(), q.id == m_FormQuest))
                    m_FormQuest = q.id;
            ImGui::EndCombo();
        }
        ImGui::TextUnformatted("It comes after:");
        situations("##after", m_FormAfter, "(nothing: it can happen from the start)");
    } else if (m_Form == "flag") {
        ImGui::TextUnformatted("Its name (letters, digits and _):");
        go |= typed("##name", m_TypedName, sizeof m_TypedName, true);
        ImGui::TextUnformatted("What it means, for people:");
        go |= typed("##about", m_TypedAbout, sizeof m_TypedAbout, false);
        ImGui::TextUnformatted("The situation it belongs to:");
        situations("##situation", m_FormSituation, "(none)");
        ImGui::TextUnformatted("Its first use:");
        if (m_FormSituation.empty()) m_FirstUse = static_cast<int>(StoryEditor::FirstUse::NONE);
        ImGui::BeginDisabled(m_FormSituation.empty());
        ImGui::RadioButton("set when that situation is reached", &m_FirstUse, static_cast<int>(StoryEditor::FirstUse::SET_WHEN_REACHED));
        ImGui::RadioButton("that situation waits for it (in its when)", &m_FirstUse,
                           static_cast<int>(StoryEditor::FirstUse::WAITED_FOR));
        ImGui::EndDisabled();
        ImGui::RadioButton("none yet: only story.json's list names it", &m_FirstUse, static_cast<int>(StoryEditor::FirstUse::NONE));
    } else if (m_Form == "rename") {
        ok = "Rename";
        std::set<std::string> files;
        const auto uses = index ? index->Of("flag", m_FormFrom) : std::vector<StoryIndex::Entry>();
        for (const auto& u : uses)
            if (const auto place = u.where.Resolve(m_Root)) files.insert(place->file);
        ImGui::TextWrapped("\"%s\" is named in %s; each of them changes, as one step:", m_FormFrom.c_str(),
                           (std::to_string(uses.size()) + (uses.size() == 1 ? " place" : " places")).c_str());
        for (const auto& file : files) ImGui::BulletText("%s", file.c_str());
        if (files.empty()) ImGui::BulletText("only story.json's list of flags");
        ImGui::TextUnformatted("Its new name (letters, digits and _):");
        go |= typed("##name", m_TypedName, sizeof m_TypedName, true);
        ImGui::TextDisabled("story.json keeps the old name in \"was\": saves made before carry over.");
    } else {   // remove
        ok = "Take it away";
        const StorySituation* s = story.Find(m_FormFrom);
        size_t waiting = 0;
        for (const auto& other : story.Situations())
            waiting += std::count(other.after.begin(), other.after.end(), m_FormFrom) > 0 ? 1 : 0;
        ImGui::TextWrapped("Take \"%s\" away?", s && !s->title.empty() ? s->title.c_str() : m_FormFrom.c_str());
        ImGui::TextWrapped("It goes from story.json%s; flags that belong to it belong to none. Undo brings it back.",
                           waiting ? (", and from the \"after\" of the " + std::to_string(waiting) +
                                      (waiting == 1 ? " situation that waits for it" : " situations that wait for it"))
                                         .c_str()
                                   : "");
    }
    if (!m_FormError.empty()) ImGui::TextColored(ERROR_RED, "%s", m_FormError.c_str());
    ImGui::Spacing();
    go |= ImGui::Button(ok, ImVec2(120, 0));
    ImGui::SameLine();
    bool close = ImGui::Button("Cancel", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape);
    if (go && !index) {
        m_FormError = "the story isn't read yet";
    } else if (go) {
        StoryEditor::Edit edit;
        std::string select;
        if (m_Form == "situation") {
            std::string id;
            edit = StoryEditor::NewSituation(m_Root, m_TypedName, m_FormQuest, m_FormAfter, &id);
            select = "situation:" + id;
        } else if (m_Form == "flag") {
            edit = StoryEditor::NewFlag(m_Root, *index, m_TypedName, m_TypedAbout, m_FormSituation,
                                        static_cast<StoryEditor::FirstUse>(m_FirstUse));
            select = std::string("flag:") + m_TypedName;
        } else if (m_Form == "rename") {
            edit = StoryEditor::RenameFlag(m_Root, *index, m_FormFrom, m_TypedName);
            select = std::string("flag:") + m_TypedName;
        } else {
            edit = StoryEditor::RemoveSituation(m_Root, *index, m_FormFrom);
        }
        if (edit.Ok()) {
            Queue(std::move(edit), select);
            close = true;
        } else {
            m_FormError = edit.error;
        }
    }
    ImGui::PopTextWrapPos();
    if (close) {
        ImGui::CloseCurrentPopup();
        m_Form.clear();
    }
    ImGui::EndPopup();
}
