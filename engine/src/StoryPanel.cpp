#include "StoryPanel.hpp"

#include "Fields.hpp"
#include "FriendlyErrors.hpp"
#include "ItemDatabase.hpp"
#include "LiveRules.hpp"
#include "ProcessLauncher.hpp"
#include "ResourcePaths.hpp"
#include "RememberedChoices.hpp"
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
    if (form == "node") return "New node";
    if (form == "ending") return "New ending";
    return "Take a situation away";
}

// How big the blocks are and how far apart, in the picture's units.
struct Sizes {
    float blockW = BLOCK_W, blockH = BLOCK_H, column = COLUMN, row = ROW;
};
// A conversation's boxes: wider, for their words, and further apart, for the choices' words.
const Sizes NODE_SIZES{200, 62, 340, 80};

// Where the blocks go, in the picture's units.
struct Geometry {
    Sizes size;
    std::vector<float> bandTop;   // per StoryLayout band
    float width = 0, height = 0;

    explicit Geometry(const StoryLayout& layout, Sizes sizes = {}) : size(sizes) {
        float y = MARGIN;
        for (const auto& band : layout.bands) {
            bandTop.push_back(y);
            y += HEADER + static_cast<float>(band.rows) * size.row + GAP;
        }
        width = 2 * MARGIN + static_cast<float>(std::max(layout.columns, 1)) * size.column - (size.column - size.blockW);
        height = y - GAP + MARGIN;
    }
    // The top-left corner of the block in `cell`.
    ImVec2 Block(const StoryLayout& layout, const StoryLayout::Cell& cell) const {
        for (size_t b = 0; b < layout.bands.size(); ++b) {
            const auto& band = layout.bands[b];
            if (cell.row >= band.top && cell.row < band.top + band.rows)
                return {MARGIN + static_cast<float>(cell.column) * size.column,
                        bandTop[b] + HEADER + static_cast<float>(cell.row - band.top) * size.row + (size.row - size.blockH) / 2};
        }
        return {MARGIN, MARGIN};
    }
};

// A point of the cubic curve p0..p3 at t.
ImVec2 OnCurve(const ImVec2& p0, const ImVec2& p1, const ImVec2& p2, const ImVec2& p3, float t) {
    const float u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
    return {a * p0.x + b * p1.x + c * p2.x + d * p3.x, a * p0.y + b * p1.y + c * p2.y + d * p3.y};
}

// `text` cut to fit `width` at `size`, with "..." if it was cut.
std::string Fitted(const ImFont* font, float size, const std::string& text, float width) {
    if (font->CalcTextSizeA(size, FLT_MAX, 0, text.c_str()).x <= width) return text;
    std::string cut = text;
    while (!cut.empty() && font->CalcTextSizeA(size, FLT_MAX, 0, (cut + "...").c_str()).x > width) cut.pop_back();
    return cut + "...";
}

// Lines typed in a box, one per line; empty ones left out.
std::vector<std::string> LinesOf(const std::string& typed) {
    std::vector<std::string> out;
    size_t from = 0;
    while (from <= typed.size()) {
        const size_t to = std::min(typed.find('\n', from), typed.size());
        std::string line = typed.substr(from, to - from);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) out.push_back(line);
        from = to + 1;
    }
    return out;
}

// "/nodes/seal/then/0" -> "seal".
std::string NodeInPointer(const std::string& pointer) {
    if (pointer.rfind("/nodes/", 0) != 0) return "";
    std::string node = pointer.substr(7, pointer.find('/', 7) == std::string::npos ? std::string::npos : pointer.find('/', 7) - 7);
    for (size_t k = 0; (k = node.find('~', k)) != std::string::npos; ++k)
        node.replace(k, 2, node.compare(k, 2, "~1") == 0 ? "/" : "~");
    return node;
}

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
    const std::string path = ResourcePaths::Font("menu");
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

bool StoryPanel::Reload(bool first) {
    m_Stamps = StampsOf(m_Root);
    // Half typed, most likely; the files no block comes from don't matter.
    m_HalfTyped = LiveRules::Broken(m_Root, {"props.json", "tiles.json", "bgm_mapping.json", "display.json"});
    if (!first && !m_HalfTyped.empty()) {
        m_Status = m_HalfTyped + "; showing the story as it was.";
        return false;
    }
    ItemDatabase::Load(ResourcePath("/data/items.json"));
    auto game = std::make_unique<ContentTools::GameRuleSet>();
    auto model = std::make_unique<StoryViewerModel>();
    model->Load(*game, m_Root);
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
    std::ifstream dialogues(fs::u8path(DialoguesPath()), std::ios::binary);
    m_DialogueText = dialogues ? std::string((std::istreambuf_iterator<char>(dialogues)), std::istreambuf_iterator<char>()) : "";
    m_Trees = DialogueGraph::Trees(m_DialogueText);
    ++m_Generation;
    return true;
}

bool StoryPanel::OpenConversation(const std::string& tree) {
    Poll(true);
    const DialogueGraph graph = DialogueGraph::Of(m_DialogueText, tree);
    if (!OpenDialogue(tree, graph.arrows.empty() ? "" : graph.arrows[0].to)) return false;
    SetEditing(true);
    return true;
}

bool StoryPanel::Poll(bool now) {
    if (!now && SDL_GetTicks() - m_LastPoll < POLL_MS) return false;
    m_LastPoll = SDL_GetTicks();
    if (StampsOf(m_Root) == m_Stamps) return false;
    const size_t steps = m_Journal.History().size();
    m_Journal.Sync();   // steps over a file saved outside (by the map window too) end
    const bool lost = m_Journal.History().size() < steps;
    Reload(false);
    if (lost) m_Status = "A file this panel had changed was saved elsewhere; the undo steps from before that are gone.";
    return true;
}

bool StoryPanel::Select(const std::string& id) {
    if (id.rfind("dialogue:", 0) == 0) {   // a conversation, on the canvas
        const auto ref = StoryRef::Parse(id);
        if (ref && OpenDialogue(ref->id, NodeInPointer(ref->pointer))) return true;
    }
    if (id.rfind("ending:", 0) == 0) return OpenEndings(id.substr(7));
    if (!m_Model->Select(id)) return false;
    CloseDialogue();
    m_EndingsOpen = false;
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
    if (m_EndingsOpen) {
        DrawEndings(context, room.x, height);
    } else if (!m_Tree.empty()) {   // a conversation, its node beside it
        RefreshTree();
        if (room.x >= 2.6f * DETAILS_W) {
            DrawDialogueCanvas(room.x - DETAILS_W - ImGui::GetStyle().ItemSpacing.x, height);
            ImGui::SameLine();
            DrawDialogueDetails(context, DETAILS_W, height);
        } else {
            const float boxes = std::max(std::floor(height * 0.5f), 100.0f);
            DrawDialogueCanvas(room.x, boxes);
            DrawDialogueDetails(context, room.x, std::max(height - boxes - ImGui::GetStyle().ItemSpacing.y, 60.0f));
        }
    } else if (m_Model->Selected().empty()) {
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
    if (keys && ImGui::IsKeyPressed(ImGuiKey_Escape) && m_Form.empty()) {
        if (m_EndingsOpen) m_EndingsOpen = false;
        else if (!m_Tree.empty() && !m_Node.empty()) m_Node.clear();
        else if (!m_Tree.empty()) CloseDialogue();
        else m_Model->ClearSelection();
    }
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
        if (result == SafeFile::Result::DONE && !Reload(false)) status += " " + m_Status;
        m_Status = status;
    }
}

void StoryPanel::PlaySituation(const std::string& id) {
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
    const std::string error = StartGame(StoryScript::FileName(id), it->second);
    m_Status = error.empty() ? "Playing to \"" + id + "\" in the game's window; then the keyboard is yours (a new game; its saves are in mapview/play/run/user)."
                             : "Play this situation: " + error;
}

std::string StoryPanel::StartGame(const std::string& file, const std::string& text) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir = fs::absolute(fs::u8path("mapview") / "play", ec);
    fs::create_directories(dir, ec);
    const fs::path script = dir / fs::u8path(file);
    {
        std::ofstream f(script, std::ios::binary);
        f << text;
        if (!f) return "cannot write " + script.u8string();
    }
    return ProcessLauncher::LaunchSelf({"--script", script.u8string(), "--out", (dir / "run").u8string()}, (dir / "run.log").u8string());
}

std::string StoryPanel::About() const {
    const StoryGraph& graph = m_Model->Graph();
    if (graph.derived)
        return std::string(m_StoryFile.is_object() ? "no situations in story.json" : "no story.json") +
               ": its flags, items and conversations, joined where one leads to another";
    size_t quests = 0;
    for (const auto& l : graph.lanes) quests += l.id.empty() ? 0 : 1;
    return "story.json: " + std::to_string(graph.nodes.size()) + " situations in " + std::to_string(quests) + (quests == 1 ? " quest" : " quests");
}

void StoryPanel::DrawToolbar() {
    const auto& graph = m_Model->Graph();
    using ToolWindow::SameLineIfFits;
    ImGui::TextUnformatted(m_Title.c_str());
    const std::string about = About();
    SameLineIfFits(ImGui::CalcTextSize(about.c_str()).x);
    ImGui::TextDisabled("%s", about.c_str());
    if (graph.derived && ImGui::IsItemHovered())
        ImGui::SetTooltip("An arrow from A to B: one person, trigger or conversation reads A and sets B.\n"
                          "Outline the story in data/story.json to see its situations here (docs/CONTENT.md).");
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
    if (!m_Trees.empty()) {
        SameLineIfFits(200);
        ImGui::SetNextItemWidth(200);
        if (ImGui::BeginCombo("##conversation", m_Tree.empty() ? "a conversation..." : ("conversation: " + m_Tree).c_str())) {
            for (const auto& t : m_Trees)
                if (ImGui::Selectable(t.c_str(), t == m_Tree)) OpenDialogue(t);
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("show a conversation of dialogues.json on the canvas: its nodes and choices");
    }
    SameLineIfFits(ToolWindow::ButtonWidth("Endings..."));
    if (ImGui::Button("Endings...")) OpenEndings();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("how the game can end: what the player reads, and what leads there");
    if (!m_Tree.empty() || m_EndingsOpen) {
        SameLineIfFits(ToolWindow::ButtonWidth("< the story"));
        if (ImGui::Button("< the story")) {
            CloseDialogue();
            m_EndingsOpen = false;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("back to the story's blocks (Esc)");
    }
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
        DrawUses(context, d.uses);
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
    if (id.rfind("ending:", 0) == 0) {
        OpenEndings(id.substr(7));
        return;
    }
    const std::string before = m_Model->Selected();
    if (!m_Model->Select(id)) {
        m_Status = "Nothing in the story is called " + id + ".";
        return;
    }
    m_EndingsOpen = false;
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

void StoryPanel::DrawUses(EditorContext& context, const std::vector<StoryViewerModel::Use>& uses) {
    ImGui::SeparatorText("Where it is used");
    for (size_t i = 0; i < uses.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        DrawUse(context, uses[i]);
        ImGui::PopID();
    }
}

void StoryPanel::DrawUse(EditorContext& context, const StoryViewerModel::Use& u) {
    if (context.model && EditorContext::MayHavePlace(u.where)) {   // in the studio: show it on the map
        if (ImGui::SmallButton("map")) {
            std::string why;
            m_Status = context.Reveal(u.where, why) ? "Shown on the map: " + u.label + "."
                                                    : "Not on a map: " + why + ".";
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("show where it is on the map");
        ImGui::SameLine();
    }
    if (u.where.kind == "dialogue" && std::find(m_Trees.begin(), m_Trees.end(), u.where.id) != m_Trees.end()) {
        if (ImGui::SmallButton("open")) OpenDialogue(u.where.id, NodeInPointer(u.where.pointer));
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("show this conversation on the canvas");
        ImGui::SameLine();
    }
    const std::string text = (u.verb.empty() ? "" : u.verb + " ") + u.label + (u.live ? "" : " (stands on no map)");
    if (!u.live) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    if (m_Simple) ImGui::TextWrapped("%s", text.c_str());   // no files in simple mode
    else if (ImGui::Selectable(text.c_str())) Open(u.where);
    if (!u.live) ImGui::PopStyleColor();
    if (!m_Simple && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s\n%s\nclick: open in VS Code; right-click: copy the place", text.c_str(), u.where.Text().c_str());
    if (!m_Simple && ImGui::IsItemClicked(ImGuiMouseButton_Right)) Copy(u.where);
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
    catalog.simple = m_Simple;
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

void StoryPanel::Queue(StoryEditor::Edit edit, std::string select) { m_Queued.push_back({std::move(edit), std::move(select), ""}); }

void StoryPanel::WriteQueued() {
    if (m_Queued.empty()) return;
    std::vector<Queued> queued;
    queued.swap(m_Queued);
    std::string status, select, node;
    bool wrote = false, nodeChosen = false;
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
        if (!q.node.empty()) {
            node = q.node;
            nodeChosen = true;
        }
    }
    if (wrote && !Reload(false)) status += " " + m_Status;
    m_Status = status;
    if (!select.empty()) Choose(select);
    if (nodeChosen && !m_Tree.empty()) m_Node = node;
}

std::string StoryPanel::WhyNotEditable() const {
    if (m_BuildCopy && !m_EditCopy)
        return "this is the build folder's copy of Resources, which the next build overwrites: point "
               "RPGENGINE_RESOURCE_DIR at the game's own Resources folder to edit it (or pass --edit-copy)";
    // What is shown is from before, or without that file: a page's or an answer's place may be another's now.
    if (!m_HalfTyped.empty()) return m_HalfTyped + ": put that right first";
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
    } else if (form == "ending") {
        // only its title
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
    } else if (form == "node") {
        if (m_Tree.empty()) return false;
        RefreshTree();
        m_FormNode = m_TreeGraph.Find(m_Node) ? m_Node : "";
        m_NodeLink = m_FormNode.empty() ? 2 : 0;
        std::snprintf(m_TypedName, sizeof m_TypedName, "%s", DialogueEditor::FreeName(m_DialogueText, m_Tree, "node").c_str());
        m_TypedChoice[0] = '\0';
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
    if (ImGui::Checkbox("the last part of its quest", &ends)) set("ends", ends);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("the quest is done then; the game goes on (Endings... is where a game ends)");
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
    } else if (m_Form == "ending") {
        ImGui::TextUnformatted("Its title, which the player reads above its page:");
        go |= typed("##title", m_TypedName, sizeof m_TypedName, true);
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
    } else if (m_Form == "node") {
        ImGui::TextUnformatted("Its name (letters, digits and _):");
        go |= typed("##name", m_TypedName, sizeof m_TypedName, true);
        ImGui::TextUnformatted("What it says first:");
        go |= typed("##line", m_TypedAbout, sizeof m_TypedAbout, false);
        ImGui::TextUnformatted("How the conversation gets there:");
        if (m_FormNode.empty()) m_NodeLink = 2;
        ImGui::BeginDisabled(m_FormNode.empty());
        ImGui::RadioButton(m_FormNode.empty() ? "after a node's lines" : ("after what \"" + m_FormNode + "\" says").c_str(), &m_NodeLink, 0);
        ImGui::RadioButton(m_FormNode.empty() ? "as a new choice" : ("as a new choice of \"" + m_FormNode + "\":").c_str(), &m_NodeLink, 1);
        if (m_NodeLink == 1) go |= typed("##choice", m_TypedChoice, sizeof m_TypedChoice, false);
        ImGui::EndDisabled();
        ImGui::RadioButton("not yet: I'll link it myself", &m_NodeLink, 2);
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
        } else if (m_Form == "ending") {
            std::string id;
            edit = EndingEditor::New(m_Root, m_TypedName, &id);
            select = "ending:" + id;
        } else if (m_Form == "flag") {
            edit = StoryEditor::NewFlag(m_Root, *index, m_TypedName, m_TypedAbout, m_FormSituation,
                                        static_cast<StoryEditor::FirstUse>(m_FirstUse));
            select = std::string("flag:") + m_TypedName;
        } else if (m_Form == "rename") {
            edit = StoryEditor::RenameFlag(m_Root, *index, m_FormFrom, m_TypedName);
            select = std::string("flag:") + m_TypedName;
        } else if (m_Form == "node") {
            const std::vector<std::string> lines = m_TypedAbout[0] ? std::vector<std::string>{m_TypedAbout} : std::vector<std::string>{};
            const auto r = DialogueEditor::AddNode(m_DialogueText, m_Tree, m_TypedName, lines, m_NodeLink == 2 ? "" : m_FormNode,
                                                   m_NodeLink == 1 ? std::string(m_TypedChoice[0] ? m_TypedChoice : "...") : "");
            edit = DialogueEditor::AsEdit(DialoguesPath(), m_DialogueText, r);
            if (edit.Ok()) {
                Queue(std::move(edit));
                m_Queued.back().node = m_TypedName;
                edit = StoryEditor::Edit();
                close = true;
            }
        } else {
            edit = StoryEditor::RemoveSituation(m_Root, *index, m_FormFrom);
        }
        if (edit.Ok()) {
            Queue(std::move(edit), select);
            close = true;
        } else if (!close) {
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

// ---- The dialogue canvas ----

namespace {

const ImU32 START_FILL = IM_COL32(44, 64, 52, 255);
const ImU32 ARROW_CHOICE = IM_COL32(120, 170, 220, 255), ARROW_SHOW = IM_COL32(215, 160, 80, 255);
const ImU32 ARROW_START = IM_COL32(110, 190, 130, 255);
const ImU32 LABEL_BACK = IM_COL32(22, 22, 26, 225);

// A line as said: in quotes, unless it has its own.
std::string Said(const std::string& line) { return !line.empty() && line[0] == '"' ? line : "\"" + line + "\""; }

// A node in a list: its name and the start of what it says.
std::string NodeLabel(const DialogueGraph::Node& n) {
    return n.name + (n.lines.empty() ? "" : "   " + Fitted(ImGui::GetFont(), ImGui::GetFontSize(), n.lines.front(), 200));
}

// The tree's nodes to pick from (`none` first, if given); true with `chosen` when another is picked.
bool PickNode(const char* label, const DialogueGraph& g, const std::string& now, const char* none, float width, std::string& chosen) {
    const DialogueGraph::Node* current = g.Find(now);
    const std::string preview = now.empty() ? (none ? none : "") : current ? NodeLabel(*current) : now + " (no such node)";
    ImGui::SetNextItemWidth(width);
    if (!ImGui::BeginCombo(label, preview.c_str())) return false;
    bool picked = false;
    if (none && ImGui::Selectable(none, now.empty()) && !now.empty()) {
        chosen.clear();
        picked = true;
    }
    for (const auto& n : g.nodes) {
        ImGui::PushID(n.name.c_str());
        if (ImGui::Selectable(NodeLabel(n).c_str(), n.name == now) && n.name != now) {
            chosen = n.name;
            picked = true;
        }
        ImGui::PopID();
    }
    ImGui::EndCombo();
    return picked;
}

std::string Joined(const std::vector<std::string>& lines) {
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) out += (i ? "\n" : "") + lines[i];
    return out;
}

ordered_json ListOrEmpty(const ordered_json& j, const char* key) {
    return j.is_object() && j.contains(key) ? j[key] : ordered_json::array();
}

// A conversation's start as a list of entries ("start": "node" is one).
ordered_json StartList(const ordered_json& tree) {
    const ordered_json start = ListOrEmpty(tree, "start");
    if (start.is_string()) return ordered_json::array({ordered_json{{"node", start}}});
    return start.is_array() ? start : ordered_json::array();
}

}  // namespace

bool StoryPanel::OpenDialogue(const std::string& tree, const std::string& node) {
    if (std::find(m_Trees.begin(), m_Trees.end(), tree) == m_Trees.end()) {
        m_Status = "dialogues.json has no conversation \"" + tree + "\".";
        return false;
    }
    if (tree != m_Tree) m_TreeFit = true;
    m_EndingsOpen = false;
    m_Tree = tree;
    RefreshTree();
    m_Node = node == DialogueGraph::START || m_TreeGraph.Find(node) ? node : "";
    if (const std::string id = "dialogue:" + tree; !m_Model->Resolve(id).empty()) m_Model->Select(id);
    return true;
}

void StoryPanel::CloseDialogue() {
    m_Tree.clear();
    m_Node.clear();
}

void StoryPanel::RefreshTree() {
    if (m_TreeShown == m_Tree && m_TreeGeneration == m_Generation) return;
    if (m_TreeShown != m_Tree) m_TreeFit = true;
    m_TreeGraph = DialogueGraph::Of(m_DialogueText, m_Tree);
    m_TreeLayout = StoryLayout::Arrange(m_TreeGraph.Blocks());
    m_TreeShown = m_Tree;
    m_TreeGeneration = m_Generation;
    if (!m_Node.empty() && m_Node != DialogueGraph::START && !m_TreeGraph.Find(m_Node)) m_Node.clear();
}

void StoryPanel::QueueTree(const DialogueEditor::Result& result, const std::string& node) {
    StoryEditor::Edit edit = RememberedChoices::KeepWords(m_Root, DialogueEditor::AsEdit(DialoguesPath(), m_DialogueText, result), m_Tree);
    if (!edit.Ok()) {
        m_Status = "Not changed: " + edit.error + ".";
        return;
    }
    Queue(std::move(edit));
    m_Queued.back().node = node;
}

void StoryPanel::DrawDialogueCanvas(float width, float height) {
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("tree canvas", ImVec2(width, height),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle |
                               ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(corner.x + width, corner.y + height);
    draw->AddRectFilled(corner, end, BACKGROUND);
    const DialogueGraph& graph = m_TreeGraph;
    if (!graph.found) {
        draw->AddText(ImVec2(corner.x + 16, corner.y + 16), TEXT_DIM, ("dialogues.json has no conversation \"" + m_Tree + "\".").c_str());
        return;
    }
    const StoryLayout& layout = m_TreeLayout;
    const Geometry geo(layout, NODE_SIZES);
    const Sizes& size = geo.size;
    const ImGuiIO& io = ImGui::GetIO();

    // Zoom and pan, as the story's canvas does.
    if (m_TreeFit) m_TreeZoom = std::clamp(std::min({width / geo.width, height / geo.height, 1.25f}), MIN_ZOOM, MAX_ZOOM);
    if (hovered && io.MouseWheel != 0) {
        const float before = m_TreeZoom, mx = io.MousePos.x - corner.x, my = io.MousePos.y - corner.y;
        m_TreeFit = false;
        m_TreeZoom = std::clamp(m_TreeZoom * std::pow(1.15f, io.MouseWheel), MIN_ZOOM, MAX_ZOOM);
        m_TreePanX = mx - (mx - m_TreePanX) * m_TreeZoom / before;
        m_TreePanY = my - (my - m_TreePanY) * m_TreeZoom / before;
    }
    if (ImGui::IsItemActivated()) m_TreeDragged = false;
    for (int button = 0; button < 3; ++button) m_TreeDragged |= ImGui::IsItemActive() && ImGui::IsMouseDragging(button);
    if (ImGui::IsItemActive() && m_TreeDragged && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        m_TreeFit = false;
        m_TreePanX += io.MouseDelta.x;
        m_TreePanY += io.MouseDelta.y;
    }
    auto keep = [](float pan, float extent, float view) {
        return extent <= view ? (view - extent) / 2 : std::clamp(pan, view - extent, 0.0f);
    };
    m_TreePanX = std::round(keep(m_TreePanX, geo.width * m_TreeZoom, width));
    m_TreePanY = std::round(keep(m_TreePanY, geo.height * m_TreeZoom, height));
    const ImVec2 origin(corner.x + m_TreePanX, corner.y + m_TreePanY);
    const float z = m_TreeZoom;
    auto at = [&](float x, float y) { return ImVec2(origin.x + x * z, origin.y + y * z); };
    const ImFont* font = m_Font ? m_Font : ImGui::GetFont();
    auto blockOf = [&](const std::string& node) { return node.empty() ? std::string(DialogueGraph::START) : DialogueGraph::BlockId(node); };

    std::string under;   // the block the mouse is on
    if (hovered)
        for (const auto& [id, cell] : layout.cells) {
            const ImVec2 b = geo.Block(layout, cell);
            const float mx = (io.MousePos.x - origin.x) / z, my = (io.MousePos.y - origin.y) / z;
            if (mx >= b.x && mx < b.x + size.blockW && my >= b.y && my < b.y + size.blockH) under = id;
        }
    const std::string selected = m_Node.empty() ? "" : m_Node == DialogueGraph::START ? DialogueGraph::START : DialogueGraph::BlockId(m_Node);
    const std::string& lit = under.empty() ? selected : under;

    draw->PushClipRect(corner, end, true);
    if (!layout.bands.empty())
        draw->AddRectFilled(at(MARGIN / 2, geo.bandTop[0]),
                            at(geo.width - MARGIN / 2, geo.bandTop[0] + HEADER + static_cast<float>(layout.bands[0].rows) * size.row),
                            BAND[0], 6 * z);
    draw->AddText(font, LANE_SIZE * z, at(MARGIN, geo.bandTop.empty() ? MARGIN : geo.bandTop[0] + 6), LANE_TEXT,
                  ("conversation " + m_Tree).c_str());

    // Arrows leave a box spread down its right side and come in spread down the left side of the next.
    std::map<std::string, std::vector<size_t>> outOf, into;
    for (size_t i = 0; i < graph.arrows.size(); ++i) {
        const auto& a = graph.arrows[i];
        if (!layout.cells.count(blockOf(a.from)) || !layout.cells.count(blockOf(a.to))) continue;
        outOf[blockOf(a.from)].push_back(i);
        into[blockOf(a.to)].push_back(i);
    }
    auto spread = [&](const std::vector<size_t>& list, size_t i) {
        const size_t k = static_cast<size_t>(std::find(list.begin(), list.end(), i) - list.begin());
        return size.blockH * static_cast<float>(k + 1) / static_cast<float>(list.size() + 1);
    };
    struct Label {
        ImVec2 at;
        std::string text;
        ImU32 colour;
    };
    std::vector<Label> labels;
    for (size_t i = 0; i < graph.arrows.size(); ++i) {
        const auto& a = graph.arrows[i];
        const std::string from = blockOf(a.from), to = blockOf(a.to);
        const auto fc = layout.cells.find(from), tc = layout.cells.find(to);
        if (fc == layout.cells.end() || tc == layout.cells.end()) continue;
        const ImVec2 fb = geo.Block(layout, fc->second), tb = geo.Block(layout, tc->second);
        const ImVec2 p0(fb.x + size.blockW, fb.y + spread(outOf[from], i)), p3(tb.x, tb.y + spread(into[to], i));
        ImVec2 p1, p2;
        const bool back = p3.x <= p0.x;
        if (!back) {
            const float d = std::max((p3.x - p0.x) / 2, 20.0f);
            p1 = ImVec2(p0.x + d, p0.y);
            p2 = ImVec2(p3.x - d, p3.y);
        } else {   // back to a box before it (a hub the conversation returns to): round below
            const float drop = size.row * 0.75f + 10 * static_cast<float>(i % 4);
            p1 = ImVec2(p0.x + 70, std::max(p0.y, p3.y) + drop);
            p2 = ImVec2(p3.x - 70, std::max(p0.y, p3.y) + drop);
        }
        const bool on = !lit.empty() && (from == lit || to == lit);
        ImU32 colour = a.kind == DialogueGraph::Arrow::Kind::CHOICE    ? ARROW_CHOICE
                       : a.kind == DialogueGraph::Arrow::Kind::PRESENT ? ARROW_SHOW
                       : a.kind == DialogueGraph::Arrow::Kind::START   ? ARROW_START
                                                                       : ARROW;
        if (on) colour = ARROW_LIT;
        else if (!lit.empty()) colour = ARROW_DIM;
        const float thick = std::max((on ? 2.4f : 1.4f) * z, 1.0f);
        const ImVec2 q0 = at(p0.x, p0.y), q1 = at(p1.x, p1.y), q2 = at(p2.x, p2.y), q3 = at(p3.x - 1, p3.y);
        if (a.kind == DialogueGraph::Arrow::Kind::PRESENT) {   // dashed: showing a thing
            constexpr int STEPS = 28;
            for (int s = 0; s < STEPS; s += 2)
                draw->AddLine(OnCurve(q0, q1, q2, q3, static_cast<float>(s) / STEPS), OnCurve(q0, q1, q2, q3, static_cast<float>(s + 1) / STEPS),
                              colour, thick);
        } else {
            draw->AddBezierCubic(q0, q1, q2, q3, colour, thick);
        }
        draw->AddTriangleFilled(at(p3.x, p3.y), at(p3.x - 8, p3.y - 4.5f), at(p3.x - 8, p3.y + 4.5f), colour);
        std::string text;
        if (a.kind == DialogueGraph::Arrow::Kind::CHOICE) text = (a.when ? "(if) " : "") + a.label;
        else if (a.kind == DialogueGraph::Arrow::Kind::PRESENT) text = a.label == "default" ? "shows anything else" : "shows " + a.label;
        else if (a.kind == DialogueGraph::Arrow::Kind::START && a.when) text = "if...";
        if (!text.empty() && (lit.empty() || on))
            labels.push_back({OnCurve(q0, q1, q2, q3, back ? 0.5f : 0.6f), text, on ? ARROW_LIT : colour});
    }
    const float labelSize = SMALL_SIZE * z, labelWidth = (size.column - size.blockW + 40) * z;
    for (const auto& l : labels) {
        const std::string text = Fitted(font, labelSize, l.text, labelWidth);
        const ImVec2 extent = font->CalcTextSizeA(labelSize, FLT_MAX, 0, text.c_str());
        const ImVec2 p(l.at.x - extent.x / 2, l.at.y - extent.y / 2);
        draw->AddRectFilled(ImVec2(p.x - 3, p.y - 1), ImVec2(p.x + extent.x + 3, p.y + extent.y + 1), LABEL_BACK, 3);
        draw->AddText(font, labelSize, p, l.colour, text.c_str());
    }

    // Boxes.
    std::vector<std::string> near;
    for (const auto& a : graph.arrows)
        if (blockOf(a.from) == lit) near.push_back(blockOf(a.to));
        else if (blockOf(a.to) == lit) near.push_back(blockOf(a.from));
    auto box = [&](const std::string& id, const std::string& title, const std::string& small, bool reached, bool ends, ImU32 fill) {
        const auto cell = layout.cells.find(id);
        if (cell == layout.cells.end()) return;
        const ImVec2 b = geo.Block(layout, cell->second);
        const ImVec2 p = at(b.x, b.y), q = at(b.x + size.blockW, b.y + size.blockH);
        const bool dim = !lit.empty() && id != lit && std::find(near.begin(), near.end(), id) == near.end();
        draw->AddRectFilled(p, q, id == under ? FILL_HOVERED : dim ? FILL_DIM : fill, 6 * z);
        if (ends) draw->AddRectFilled(ImVec2(q.x - 5 * z, p.y), q, ENDS, 6 * z, ImDrawFlags_RoundCornersRight);
        const ImU32 border = id == selected ? SELECTED : !reached ? UNREACHABLE : BORDER;
        draw->AddRect(p, q, border, 6 * z, 0, std::max((id == selected ? 2.5f : 1.2f) * z, 1.0f));
        draw->PushClipRect(ImVec2(p.x + 1, p.y + 1), ImVec2(q.x - 1, q.y - SMALL_SIZE * z - 6 * z), true);
        draw->AddText(font, 13.5f * z, at(b.x + 9, b.y + 5), dim ? TEXT_DIM : TEXT, title.c_str(), nullptr, (size.blockW - 18) * z);
        draw->PopClipRect();
        draw->PushClipRect(ImVec2(p.x + 1, p.y + 1), ImVec2(q.x - 1, q.y - 1), true);
        draw->AddText(font, SMALL_SIZE * z, at(b.x + 9, b.y + size.blockH - SMALL_SIZE - 5), TEXT_DIM, small.c_str());
        draw->PopClipRect();
        if (!reached) {
            const ImVec2 c = at(b.x + size.blockW - 3, b.y + 3);
            draw->AddCircleFilled(c, 8 * z, UNREACHABLE);
            const ImVec2 mark = font->CalcTextSizeA(SMALL_SIZE * z, FLT_MAX, 0, "!");
            draw->AddText(font, SMALL_SIZE * z, ImVec2(c.x - mark.x / 2, c.y - mark.y / 2), TEXT, "!");
        }
    };
    size_t starts = 0;
    for (const auto& a : graph.arrows) starts += a.kind == DialogueGraph::Arrow::Kind::START ? 1 : 0;
    box(DialogueGraph::START, "start", graph.startConditions ? std::to_string(starts) + " ways in, by conditions" : "", true, false,
        START_FILL);
    for (const auto& n : graph.nodes) {
        std::string small = n.name;
        if (n.then) small += " - does things";
        if (!n.choices.empty()) small += " - " + std::to_string(n.choices.size()) + (n.choices.size() == 1 ? " choice" : " choices");
        if (!n.present.empty()) small += " - shown things";
        box(DialogueGraph::BlockId(n.name), n.lines.empty() ? "(says nothing)" : Said(n.lines.front()), small, n.reached, n.ends,
            FILL);
    }
    draw->PopClipRect();

    const bool clicked = ImGui::IsItemDeactivated() && !m_TreeDragged && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    if (clicked) m_Node = under.empty() ? "" : under == DialogueGraph::START ? std::string(DialogueGraph::START) : DialogueGraph::NodeOf(under);
    if (hovered && !under.empty() && !m_Simple && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        Open(StoryRef{"dialogue", m_Tree, under == DialogueGraph::START ? "/start" : "/nodes/" + DialogueGraph::NodeOf(under)});
    if (hovered && !under.empty() && !ImGui::IsItemActive()) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26);
        if (const DialogueGraph::Node* n = graph.Find(DialogueGraph::NodeOf(under))) {
            ImGui::TextUnformatted(n->name.c_str());
            for (const auto& line : n->lines) ImGui::TextDisabled("%s", Said(line).c_str());
            if (!n->reached) ImGui::TextColored(ERROR_RED, "nothing leads to it");
            if (n->ends) ImGui::TextDisabled("the conversation can end here");
        } else {
            ImGui::TextUnformatted("where the conversation starts");
        }
        ImGui::TextDisabled(m_Simple ? "click: what it says and where it goes" : "click: what it says and where it goes; double-click: open in VS Code");
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

void StoryPanel::DrawDialogueDetails(EditorContext& context, float width, float height) {
    ImGui::BeginChild("tree details", ImVec2(width, height), ImGuiChildFlags_Border);
    if (ImGui::SmallButton("< the story")) CloseDialogue();
    if (!m_Node.empty()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("the whole conversation")) m_Node.clear();
    }
    const DialogueGraph& graph = m_TreeGraph;
    const DialogueGraph::Node* node = graph.Find(m_Node);
    if (m_Font) {
        ImGui::PushFont(m_Font);
        ImGui::SetWindowFontScale(19.0f / 32.0f);
    }
    ImGui::TextWrapped("%s", node ? ("Node " + node->name).c_str() : m_Node == DialogueGraph::START ? "Where it starts" : ("Conversation " + m_Tree).c_str());
    if (m_Font) {
        ImGui::SetWindowFontScale(1.0f);
        ImGui::PopFont();
    }
    const std::string ref = "dialogue:" + m_Tree + (node ? "#/nodes/" + node->name : "");
    if (!m_Simple) ImGui::TextDisabled("%s", ref.c_str());
    ImGui::PushTextWrapPos(0);
    // The game's problems with this conversation.
    const std::string prefix = "dialogues.json: dialogue \"" + m_Tree + "\"";
    for (const auto& e : m_Game->Errors())
        if (e.rfind(prefix, 0) == 0 && (!node || e.find("node \"" + node->name + "\"") != std::string::npos))
            ImGui::TextColored(ERROR_RED, "%s", m_Simple ? FriendlyErrors::Plain(e).c_str() : e.c_str());
    if (!graph.found) {
        ImGui::PopTextWrapPos();
        ImGui::EndChild();
        return;
    }
    if (!node) {
        if (m_Editing) DrawStartForm();
        else {
            ImGui::SeparatorText("It starts at");
            const ordered_json start = StartList(graph.written);
            for (size_t i = 0; i < start.size(); ++i) {
                const std::string to = Fields(start[i]).Text("node", "");
                const std::string when = start[i].contains("if") ? RuleForm::Describe(start[i]["if"], RuleForm::Mode::CONDITIONS) : "";
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Selectable(((when.empty() ? std::string(i + 1 < start.size() ? "always: " : "else: ") : "if " + when + ": ") + to).c_str()))
                    m_Node = to;
                ImGui::PopID();
            }
        }
        if (m_Node.empty()) {
            ImGui::SeparatorText("Nodes");
            for (const auto& n : graph.nodes) {
                ImGui::PushID(n.name.c_str());
                if (!n.reached) ImGui::PushStyleColor(ImGuiCol_Text, ERROR_RED);
                if (ImGui::Selectable(NodeLabel(n).c_str())) m_Node = n.name;
                if (!n.reached) ImGui::PopStyleColor();
                ImGui::PopID();
            }
            const std::string id = "dialogue:" + m_Tree;
            if (!m_Model->Resolve(id).empty()) {
                if (const std::string badge = m_Model->Badge(id); !badge.empty()) ImGui::TextColored(ERROR_RED, "%s", badge.c_str());
                const auto d = m_Model->Describe(id);
                if (!d.uses.empty()) DrawUses(context, d.uses);
            } else {
                ImGui::TextDisabled("Nothing in the data starts it.");
            }
        }
        if (m_Editing) {
            ImGui::Spacing();
            if (ImGui::Button("+ new node...")) OpenForm("node");
        }
    } else {
        if (m_Editing) DrawNodeForm(context, *node);
        else DrawNodeText(*node);
        const auto leading = graph.LeadingTo(node->name);
        ImGui::SeparatorText("Led to by");
        if (leading.empty()) ImGui::TextColored(ERROR_RED, "nothing: the conversation never gets here");
        for (const auto& l : leading) ImGui::TextWrapped("- %s", l.c_str());
        if (!m_Simple) {
            if (ImGui::Button("Open in VS Code")) Open(StoryRef{"dialogue", m_Tree, "/nodes/" + node->name});
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) Copy(StoryRef{"dialogue", m_Tree, "/nodes/" + node->name});
        }
    }
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
}

void StoryPanel::DrawNodeText(const DialogueGraph::Node& node) {
    const ordered_json& w = m_TreeGraph.written["nodes"][node.name];
    ImGui::SeparatorText("It says");
    if (node.lines.empty()) ImGui::TextDisabled("nothing");
    for (const auto& line : node.lines) ImGui::TextWrapped("%s", Said(line).c_str());
    if (w.contains("then")) {
        ImGui::SeparatorText("Then it does");
        ImGui::TextWrapped("%s", RuleForm::Describe(w["then"], RuleForm::Mode::EFFECTS).c_str());
    }
    std::string pick;
    if (!node.choices.empty()) {
        ImGui::SeparatorText("The player chooses");
        for (size_t i = 0; i < node.choices.size(); ++i) {
            const auto& c = node.choices[i];
            const ordered_json& cw = w["choices"][i];
            std::string text = "\"" + c.text + "\"  -> " + (c.to.empty() ? "the end" : c.to);
            if (c.when) text += "\n    only if " + RuleForm::Describe(cw["if"], RuleForm::Mode::CONDITIONS);
            if (c.then) text += "\n    does " + RuleForm::Describe(cw["then"], RuleForm::Mode::EFFECTS);
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(text.c_str()) && !c.to.empty()) pick = c.to;
            ImGui::PopID();
        }
    }
    if (!node.present.empty()) {
        ImGui::SeparatorText("Showing a thing");
        for (const auto& [thing, to] : node.present) {
            ImGui::PushID(thing.c_str());
            if (ImGui::Selectable(((thing == "default" ? std::string("anything else") : thing) + "  -> " + to).c_str())) pick = to;
            ImGui::PopID();
        }
    }
    ImGui::SeparatorText("After its lines");
    if (!node.to.empty()) {
        if (ImGui::Selectable(("-> " + node.to).c_str())) pick = node.to;
    } else {
        ImGui::TextDisabled(node.choices.empty() && node.present.empty() ? "the conversation ends" : "if nothing is chosen, it ends");
    }
    if (!pick.empty()) m_Node = pick;
}

void StoryPanel::DrawStartForm() {
    const DialogueGraph& g = m_TreeGraph;
    const ordered_json start = StartList(g.written);
    const Rules& rules = m_Game->Get();
    const KindCatalog catalog = Catalog();
    const float room = ImGui::GetContentRegionAvail().x;
    ImGui::SeparatorText("It starts at");
    ImGui::TextDisabled("the first of these whose conditions hold:");
    for (size_t i = 0; i < start.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        std::string to;
        if (PickNode("##start", g, Fields(start[i]).Text("node", ""), nullptr, room - 30, to))
            QueueTree(DialogueEditor::SetStart(m_DialogueText, m_Tree, i, to));
        ImGui::SameLine();
        ImGui::BeginDisabled(start.size() < 2);
        if (ImGui::SmallButton("x")) QueueTree(DialogueEditor::RemoveStart(m_DialogueText, m_Tree, i));
        ImGui::EndDisabled();
        RuleForm when(rules, RuleForm::Mode::CONDITIONS, ListOrEmpty(start[i], "if"),
                      "dialogues.json: dialogue \"" + m_Tree + "\": start[" + std::to_string(i) + "].if");
        if (RuleFormWidget::Draw(when, catalog)) QueueTree(DialogueEditor::SetStartIf(m_DialogueText, m_Tree, i, when.Value()));
        ImGui::Separator();
        ImGui::PopID();
    }
    std::string to;
    if (PickNode("##add start", g, "", "+ it can also start at...", room, to) && !to.empty())
        QueueTree(DialogueEditor::AddStart(m_DialogueText, m_Tree, to));
}

// What remembers an answer: a tick for each flag its own steps set, or where else it is set; and
// under each, what asks about it.
void StoryPanel::DrawRemembered(EditorContext& context, const std::string& node, size_t choice) {
    const StoryIndex* index = m_Model->Index();
    if (!index) return;
    const auto memories = RememberedChoices::Of(m_TreeGraph, node, choice);
    if (memories.empty()) {
        bool on = false;
        if (ImGui::Checkbox("remember this choice", &on)) Queue(RememberedChoices::Remember(m_Root, *index, m_Tree, node, choice));
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("so that people, endings and other answers can ask about it later.\n"
                              "Asked again and answered differently, the last answer counts.");
    }
    for (const auto& m : memories) {
        ImGui::PushID(m.flag.c_str());
        if (m.own) {
            bool on = true;
            const std::string what = memories.size() > 1 ? ": " + FlagText(m.flag) : "";
            if (ImGui::Checkbox(("remember this choice" + what + "###remember").c_str(), &on))
                Queue(RememberedChoices::Forget(m_Root, *index, m_Tree, node, choice, m.flag));
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", FlagText(m.flag).c_str());
        } else if (m.node.empty()) {
            ImGui::TextWrapped("It is remembered under a condition, in what picking it does: %s", FlagText(m.flag).c_str());
        } else {
            if (ImGui::SmallButton("show")) m_Node = m.node;
            ImGui::SameLine();
            ImGui::TextWrapped("It is remembered where it leads, at \"%s\": %s", m.node.c_str(), FlagText(m.flag).c_str());
        }
        ImGui::Indent();
        const auto asking = RememberedChoices::Asking(*index, m.flag);
        ImGui::TextDisabled(asking.empty() ? "Later: nothing asks about it yet." : "Later, these ask about it directly:");
        for (size_t i = 0; i < asking.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            DrawUse(context, {"", asking[i].label, asking[i].where, asking[i].live});
            ImGui::PopID();
        }
        ImGui::Unindent();
        ImGui::PopID();
    }
}

void StoryPanel::DrawNodeForm(EditorContext& context, const DialogueGraph::Node& node) {
    const DialogueGraph& g = m_TreeGraph;
    const ordered_json& w = g.written["nodes"][node.name];
    const Rules& rules = m_Game->Get();
    const KindCatalog catalog = Catalog();
    const float room = ImGui::GetContentRegionAvail().x;
    const std::string where = "dialogues.json: dialogue \"" + m_Tree + "\": node \"" + node.name + "\"";
    const std::string& text = m_DialogueText;

    ImGui::SeparatorText("Node");
    std::string name = node.name;
    if (RuleFormWidget::TextBox("name", name, std::max(room - ImGui::CalcTextSize("name").x - 8, 80.0f)) && name != node.name)
        QueueTree(DialogueEditor::RenameNode(text, m_Tree, node.name, name), name);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Enter renames it; every arrow to it follows");
    ImGui::TextDisabled("what it says, a line each:");
    std::string said = Joined(node.lines);
    if (Paragraph("##lines", said, room)) QueueTree(DialogueEditor::SetLines(text, m_Tree, node.name, LinesOf(said)));
    ImGui::TextDisabled("then it does:");
    RuleForm then(rules, RuleForm::Mode::EFFECTS, ListOrEmpty(w, "then"), where + ": then");
    if (RuleFormWidget::Draw(then, catalog)) QueueTree(DialogueEditor::SetEffects(text, m_Tree, node.name, then.Value()));
    ImGui::TextDisabled("after its lines it goes to:");
    std::string to;
    if (PickNode("##goto", g, node.to, "(the conversation ends)", room, to)) QueueTree(DialogueEditor::Link(text, m_Tree, node.name, to));

    ImGui::SeparatorText("The player chooses");
    const ordered_json choices = ListOrEmpty(w, "choices");
    for (size_t i = 0; i < node.choices.size() && i < choices.size(); ++i) {
        const auto& c = node.choices[i];
        ImGui::PushID(static_cast<int>(i));
        const float buttons = 3 * (ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x);
        std::string words = c.text;
        if (RuleFormWidget::TextBox("##text", words, std::max(room - buttons, 80.0f)) && words != c.text)
            QueueTree(DialogueEditor::SetChoice(text, m_Tree, node.name, i, "text", words));
        ImGui::SameLine();
        ImGui::BeginDisabled(i == 0);
        if (ImGui::SmallButton("^")) QueueTree(DialogueEditor::MoveChoice(text, m_Tree, node.name, i, -1));
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(i + 1 == node.choices.size());
        if (ImGui::SmallButton("v")) QueueTree(DialogueEditor::MoveChoice(text, m_Tree, node.name, i, 1));
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::SmallButton("x") && m_Model->Index()) Queue(RememberedChoices::RemoveAnswer(m_Root, *m_Model->Index(), m_Tree, node.name, i));
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("take this choice away");
        if (PickNode("##to", g, c.to, "(the conversation ends)", room, to))
            QueueTree(DialogueEditor::SetChoice(text, m_Tree, node.name, i, "goto", to.empty() ? ordered_json() : ordered_json(to)));
        ImGui::TextDisabled("offered only if:");
        RuleForm when(rules, RuleForm::Mode::CONDITIONS, ListOrEmpty(choices[i], "if"), where + ": choices[" + std::to_string(i) + "].if");
        if (RuleFormWidget::Draw(when, catalog)) QueueTree(DialogueEditor::SetChoice(text, m_Tree, node.name, i, "if", when.Value()));
        ImGui::TextDisabled("picking it does:");
        RuleForm does(rules, RuleForm::Mode::EFFECTS, ListOrEmpty(choices[i], "then"), where + ": choices[" + std::to_string(i) + "].then");
        if (RuleFormWidget::Draw(does, catalog)) QueueTree(DialogueEditor::SetChoice(text, m_Tree, node.name, i, "then", does.Value()));
        DrawRemembered(context, node.name, i);
        ImGui::Separator();
        ImGui::PopID();
    }
    const float add = ToolWindow::ButtonWidth("+ choice");
    ImGui::SetNextItemWidth(std::max(room - add - ImGui::GetStyle().ItemSpacing.x, 80.0f));
    const bool enter = ImGui::InputTextWithHint("##new choice", "what the player can say", m_TypedChoice, sizeof m_TypedChoice,
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button("+ choice") || enter) {
        QueueTree(DialogueEditor::AddChoice(text, m_Tree, node.name, m_TypedChoice));
        m_TypedChoice[0] = '\0';
    }

    ImGui::SeparatorText("Showing a thing");
    const std::string topic = m_Game->PresentTopic();
    if (topic.empty()) {
        ImGui::TextDisabled("this game has nothing to show in a conversation");
    } else if (node.present.empty()) {
        if (PickNode("##takes", g, "", ("+ the player can show a " + topic + " here, and it goes to...").c_str(), room, to) && !to.empty())
            QueueTree(DialogueEditor::SetPresent(text, m_Tree, node.name, "default", to));
    } else {
        const std::vector<std::string> things = rules.Names(topic);
        std::string otherwise;
        for (const auto& [thing, target] : node.present) {
            if (thing == "default") otherwise = target;
            ImGui::PushID(thing.c_str());
            ImGui::TextUnformatted(thing == "default" ? ("any other " + topic).c_str() : thing.c_str());
            if (PickNode("##to", g, target, nullptr, std::max(room - 30, 80.0f), to))
                QueueTree(DialogueEditor::SetPresent(text, m_Tree, node.name, thing, to, &things));
            ImGui::SameLine();
            if (ImGui::SmallButton("x")) QueueTree(DialogueEditor::SetPresent(text, m_Tree, node.name, thing, "", &things));
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip(thing == "default" ? "the player can't show things here any more" : "it leads where any other does");
            ImGui::PopID();
        }
        ImGui::SetNextItemWidth(room);
        if (ImGui::BeginCombo("##more", ("+ what showing a " + topic + " leads to...").c_str())) {
            for (const auto& t : things) {
                if (std::any_of(node.present.begin(), node.present.end(), [&](const auto& p) { return p.first == t; })) continue;
                if (ImGui::Selectable(t.c_str()))
                    QueueTree(DialogueEditor::SetPresent(text, m_Tree, node.name, t, otherwise.empty() ? node.name : otherwise, &things));
            }
            ImGui::EndCombo();
        }
    }
    ImGui::Spacing();
    if (ImGui::Button("+ new node...")) OpenForm("node");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("a node reached from this one");
    ImGui::SameLine();
    if (ImGui::Button("Take this node away")) QueueTree(DialogueEditor::RemoveNode(text, m_Tree, node.name));
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("only once nothing leads to it");
}
