#include "StoryViewer.hpp"

#include "Core/Context.hpp"
#include "ItemDatabase.hpp"
#include "ResourcePaths.hpp"
#include "ToolWindow.hpp"
#include "pch.hpp"   // SDL, GLEW, ImGui

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>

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

StoryViewer::Stamps StoryViewer::StampsOf(const std::string& root) {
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

void StoryViewer::LoadFont() {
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

void StoryViewer::Reload(bool first) {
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
}

int StoryViewer::Run(const Shot& shot) {
    const bool hidden = !shot.file.empty();
    m_Root = ResourcePaths::Root();
    Core::Context::GetInstance();   // the window and ImGui
    SDL_Window* window = ToolWindow::Prepare(hidden);
    if (!window) {
        std::cerr << "story-view: can't open a window" << std::endl;
        return 1;
    }
    LoadFont();
    Reload(true);
    if (!shot.select.empty()) {
        if (!m_Model->Select(shot.select)) {
            std::cerr << "story-view: nothing in the story is called " << shot.select << std::endl;
            return 2;
        }
        m_CentreOn = m_Model->Selected();
    }
    SDL_SetWindowTitle(window, ("Story: " + m_Title).c_str());

    Uint32 lastPoll = SDL_GetTicks();
    int code = 0;
    int framesToDraw = 4;   // ImGui needs a few frames to settle after a change; then nothing is drawn
    for (int frame = 0;; ++frame) {
        bool quit = false;
        SDL_Event event;
        if (!hidden && SDL_WaitEventTimeout(&event, 30)) {
            framesToDraw = 4;
            do {
                ImGui_ImplSDL2_ProcessEvent(&event);
                quit |= event.type == SDL_QUIT;
            } while (SDL_PollEvent(&event) != 0);
        }
        if (quit) break;
        if (!hidden && SDL_GetTicks() - lastPoll >= POLL_MS) {
            lastPoll = SDL_GetTicks();
            if (StampsOf(m_Root) != m_Stamps) {
                Reload(false);
                framesToDraw = 4;
            }
        }
        if (!hidden && framesToDraw-- <= 0) {
            framesToDraw = 0;
            continue;
        }
        Core::Context::GetInstance()->Setup();
        DrawFrame();
        ImGui::Render();
        glClearColor(0.12f, 0.12f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (hidden && frame == 3) {
            std::string error;
            code = ToolWindow::SaveFrame(shot.file, error) ? 0 : 1;
            if (code) std::cerr << "story-view: " << error << std::endl;
            break;
        }
        SDL_GL_SwapWindow(window);
    }
    return code;
}

void StoryViewer::DrawFrame() {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::Begin("story view", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus);
    DrawToolbar();
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const float findings =
        std::min(static_cast<float>(std::max<size_t>(m_Model->Findings().size(), 1)), 4.0f) * line + 16.0f;
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float height = std::max(room.y - findings - line - 12.0f, 100.0f);
    if (m_Model->Selected().empty()) {
        DrawCanvas(room.x, height);
    } else {
        DrawCanvas(std::max(room.x - DETAILS_W - ImGui::GetStyle().ItemSpacing.x, 100.0f), height);
        ImGui::SameLine();
        DrawDetails(DETAILS_W, height);
    }
    DrawFindings(findings);
    ImGui::TextUnformatted(m_Status.c_str());
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::GetIO().WantTextInput) m_Model->ClearSelection();
    ImGui::End();
}

void StoryViewer::DrawToolbar() {
    const auto& graph = m_Model->Graph();
    ImGui::TextUnformatted(m_Title.c_str());
    ImGui::SameLine();
    if (graph.derived) {
        ImGui::TextDisabled("no story.json: its flags, items and conversations, joined where one leads to another");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("An arrow from A to B: one person, trigger or conversation reads A and sets B.\n"
                              "Outline the story in data/story.json to see its situations here (docs/CONTENT.md).");
    } else {
        size_t quests = 0;
        for (const auto& l : graph.lanes) quests += l.id.empty() ? 0 : 1;
        ImGui::TextDisabled("story.json: %zu situations in %zu quest%s", graph.nodes.size(), quests,
                            quests == 1 ? "" : "s");
    }
    ImGui::SameLine(0, 24);
    if (ImGui::Button("fit")) m_Fit = true;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(220);
    const bool enter = ImGui::InputTextWithHint("##find", "find a block", m_Find, sizeof m_Find,
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    const auto found = m_Model->Matching(m_Find);
    if (m_Find[0]) {
        ImGui::SameLine();
        ImGui::TextDisabled("%zu found", found.size());
    }
    if (enter && !found.empty()) Choose(found.front());
}

void StoryViewer::DrawCanvas(float width, float height) {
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
    if (hovered && !under.empty() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        const auto d = m_Model->Describe(under);
        if (!d.where.kind.empty()) Open(d.where);
    }
    if (hovered && !under.empty() && !ImGui::IsItemActive()) {
        const auto d = m_Model->Describe(under);
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26);
        ImGui::TextUnformatted(d.title.c_str());
        ImGui::TextDisabled("%s", d.id.c_str());
        if (!d.about.empty()) ImGui::TextUnformatted(d.about.c_str());
        if (!d.badge.empty()) ImGui::TextColored(ERROR_RED, "%s", d.badge.c_str());
        ImGui::TextDisabled("click: what it waits for and what reads it; double-click: open in VS Code");
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

void StoryViewer::DrawDetails(float width, float height) {
    ImGui::BeginChild("details", ImVec2(width, height), ImGuiChildFlags_Border);
    const StoryViewerModel::Details d = m_Model->Describe(m_Model->Selected());
    const StoryGraph& graph = m_Model->Graph();
    auto name = [&](const std::string& id) {
        const StoryGraph::Node* n = graph.Find(id);
        if (n && n->title != n->name) return n->title + "  (" + n->name + ")";
        std::string text = id;   // "clue sealed_by_professor"
        if (const size_t colon = text.find(':'); colon != std::string::npos) text[colon] = ' ';
        return text;
    };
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
    if (!d.lane.empty() && d.topic == "situation")
        ImGui::TextDisabled("quest: %s%s", d.lane.c_str(), d.ends ? ", and it ends it" : "");
    if (!d.about.empty()) ImGui::TextUnformatted(d.about.c_str());
    if (!d.where.kind.empty()) {
        if (ImGui::Button("Open in VS Code")) Open(d.where);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s; right-click to copy the place", d.where.Text().c_str());
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) Copy(d.where);
    }
    std::string pick;   // chosen in a list below
    auto list = [&](const char* heading, const std::vector<std::string>& ids) {
        if (ids.empty()) return;
        ImGui::SeparatorText(heading);
        for (const auto& id : ids) {
            ImGui::PushID(id.c_str());
            if (ImGui::Selectable(name(id).c_str())) pick = id;
            ImGui::PopID();
        }
    };
    list("Comes after", d.before);
    list("Leads to", d.after);
    if (d.topic == "situation" && !d.where.kind.empty()) {
        ImGui::SeparatorText("When");
        if (d.when.empty()) ImGui::TextDisabled("as soon as the situations before it are reached");
        for (const auto& w : d.when) ImGui::BulletText("%s", w.c_str());
    }
    list(d.topic == "situation" ? "Flags and things it reads" : "In story.json", d.things);
    if (!d.uses.empty()) {
        ImGui::SeparatorText("Where it is used");
        for (size_t i = 0; i < d.uses.size(); ++i) {
            const auto& u = d.uses[i];
            ImGui::PushID(static_cast<int>(i));
            const std::string text = u.verb + " " + u.label + (u.live ? "" : " (stands on no map)");
            if (!u.live) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            if (ImGui::Selectable(text.c_str())) Open(u.where);
            if (!u.live) ImGui::PopStyleColor();
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s\nclick: open in VS Code; right-click: copy the place", u.where.Text().c_str());
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) Copy(u.where);
            ImGui::PopID();
        }
    } else if (d.topic != "situation") {
        ImGui::TextDisabled("Nothing in the data uses it.");
    }
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    if (!pick.empty()) Choose(pick);
}

void StoryViewer::DrawFindings(float height) {
    ImGui::BeginChild("findings", ImVec2(0, height), ImGuiChildFlags_Border);
    const auto& findings = m_Model->Findings();
    if (findings.empty()) ImGui::TextDisabled("No problems in the story.");
    for (size_t i = 0; i < findings.size(); ++i) {
        const auto& f = findings[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::PushStyleColor(ImGuiCol_Text, f.problem ? ERROR_RED : WARNING_YELLOW);
        const std::string text = (f.problem ? "" : "warning: ") + f.text;
        if (ImGui::Selectable(text.c_str()) && !f.node.empty()) Choose(f.node);
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void StoryViewer::Choose(const std::string& id) {
    const std::string before = m_Model->Selected();
    if (!m_Model->Select(id)) {
        m_Status = "Nothing in the story is called " + id + ".";
        return;
    }
    if (!before.empty() && before != m_Model->Selected()) m_Back.push_back(before);
    if (m_Back.size() > 50) m_Back.erase(m_Back.begin());
    m_CentreOn = m_Model->Selected();
}

void StoryViewer::Open(const StoryRef& ref) {
    const auto spot = StoryViewerModel::Locate(m_Root, ref);
    if (!spot) {
        m_Status = "Can't find " + ref.Text() + " in the files.";
        return;
    }
    const std::string place = spot->file + ":" + std::to_string(spot->line) + ":" + std::to_string(spot->col);
    if (SDL_OpenURL(StoryViewerModel::VsCodeUrl(*spot).c_str()) == 0) m_Status = "Opened " + place + " in VS Code.";
    else m_Status = "Can't open VS Code (" + std::string(SDL_GetError()) + "); the place is " + place;
}

void StoryViewer::Copy(const StoryRef& ref) {
    const auto spot = StoryViewerModel::Locate(m_Root, ref);
    const std::string place =
        spot ? spot->file + ":" + std::to_string(spot->line) + ":" + std::to_string(spot->col) : ref.Text();
    ImGui::SetClipboardText(place.c_str());
    m_Status = "Copied " + place + ".";
}

int RunStoryViewer(const StoryViewer::Shot& shot) { return StoryViewer().Run(shot); }
