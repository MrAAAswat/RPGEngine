#include "MapViewer.hpp"

#include "Core/Context.hpp"
#include "GameConfig.hpp"
#include "ResourcePaths.hpp"
#include "pch.hpp"   // SDL, GLEW, ImGui

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>

namespace {

constexpr const char* MAPVIEW_DIR = "mapview";
constexpr int POLL_MS = 300;
constexpr float MAX_ZOOM = 8.0f;

const ImVec4 ERROR_RED(1.0f, 0.45f, 0.4f, 1.0f), WARNING_YELLOW(1.0f, 0.85f, 0.4f, 1.0f);

bool SaveBackBuffer(const std::string& path) {
    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(SDL_GL_GetCurrentWindow(), &w, &h);
    Rgba frame = Rgba::Blank(w, h), flipped = Rgba::Blank(w, h);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, frame.px.data());
    for (int y = 0; y < h; ++y)   // OpenGL's rows go up, a PNG's go down
        for (int x = 0; x < w; ++x)
            flipped.px[static_cast<size_t>(y) * w + x] = frame.px[static_cast<size_t>(h - 1 - y) * w + x] | 0xFF000000u;
    std::error_code ec;
    if (const auto folder = std::filesystem::u8path(path).parent_path(); !folder.empty())
        std::filesystem::create_directories(folder, ec);
    std::string error;
    if (PngIO::SavePng(flipped, path, error)) return true;
    std::cerr << "map-view: " << error << '\n';
    return false;
}

}  // namespace

int MapViewer::Run(const std::string& map, const std::string& screenshot) {
    const bool hidden = !screenshot.empty();
    m_Model = MapViewerModel(ResourcePaths::Root(), MAPVIEW_DIR);
    m_Model.options.legend = false;   // it takes half the window, and hovering says the same

    if (!hidden && !m_Model.ClaimLock(MapViewerModel::CurrentProcessId(), MapViewerModel::ViewerProcessAlive)) {
        m_Model.WriteRequest(map);
        // The open viewer looks every 300 ms, but may be busy drawing a big map.
        for (int waited = 0; waited < 5000 && m_Model.RequestPending(); waited += 50)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        if (!m_Model.RequestPending()) {
            std::cout << "map-view: switched the open viewer to " << map << std::endl;
            return 0;
        }
        m_Model.TakeRequest();
        std::cerr << "map-view: the open viewer doesn't answer; close it and try again" << std::endl;
        return 1;
    }

    const auto context = Core::Context::GetInstance();
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    if (!window) {
        std::cerr << "map-view: can't open a window" << std::endl;
        m_Model.ReleaseLock();
        return 1;
    }
    if (hidden) SDL_HideWindow(window);
    SDL_SetWindowResizable(window, SDL_TRUE);
    SDL_SetWindowMinimumSize(window, 640, 400);
    ImGui::GetIO().IniFilename = nullptr;   // don't leave an imgui.ini in the project
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &m_MaxTexture);
    glGenTextures(1, &m_Texture);
    Show(map);

    Uint32 lastPoll = SDL_GetTicks();
    int code = 0;
    int framesToDraw = 4;   // ImGui needs a few frames to settle after a change; then nothing is drawn
    // Not Context::Update: PTSD's event loop hides the mouse from ImGui, or a
    // closed window from us, depending on where the mouse is.
    for (int frame = 0;; ++frame) {
        bool quit = false;
        SDL_Event event;
        // Sleeps while nothing happens, but wakes to look at the files.
        if (!hidden && SDL_WaitEventTimeout(&event, 30)) {
            framesToDraw = 4;
            do {
                ImGui_ImplSDL2_ProcessEvent(&event);
                quit |= event.type == SDL_QUIT;
            } while (SDL_PollEvent(&event) != 0);
        }
        if (quit) break;

        if (SDL_GetTicks() - lastPoll >= POLL_MS) {
            lastPoll = SDL_GetTicks();
            if (const std::string requested = m_Model.TakeRequest(); !requested.empty()) {
                Show(requested);
                SDL_RaiseWindow(window);
                framesToDraw = 4;
            } else if (m_Model.Poll()) {
                Upload();
                framesToDraw = 4;
            }
        }

        if (!hidden && framesToDraw-- <= 0) {
            framesToDraw = 0;
            continue;
        }
        context->Setup();
        DrawFrame();
        ImGui::Render();
        glClearColor(0.12f, 0.12f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (hidden && frame == 3) {
            code = SaveBackBuffer(screenshot) ? 0 : 1;
            break;
        }
        SDL_GL_SwapWindow(window);
    }
    glDeleteTextures(1, &m_Texture);
    m_Model.ReleaseLock();
    return code;
}

void MapViewer::Show(const std::string& map) {
    if (!m_Model.Open(map)) return;   // the status line says why
    m_Map = map;
    m_Fit = true;
    m_MarkedX = m_MarkedY = -1;
    Upload();
    SDL_SetWindowTitle(SDL_GL_GetCurrentWindow(), ("Map viewer: " + map).c_str());
}

void MapViewer::Upload() {
    const Rgba& picture = m_Model.Picture();
    if (picture.w <= 0 || picture.w > m_MaxTexture || picture.h > m_MaxTexture) return;
    glBindTexture(GL_TEXTURE_2D, m_Texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, picture.w, picture.h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                 picture.px.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);    // shrunk to fit
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);   // crisp pixels
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void MapViewer::DrawFrame() {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::Begin("map viewer", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus);
    DrawToolbar();
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const float problems = std::min(static_cast<float>(m_Model.Problems().size()), 5.0f) * line + line + 14.0f;
    const ImVec2 room = ImGui::GetContentRegionAvail();
    DrawMap(room.x, std::max(room.y - problems - line - 12.0f, 100.0f));
    DrawProblems(problems);
    ImGui::TextUnformatted(m_Model.statusLine.c_str());
    ImGui::End();
}

void MapViewer::DrawToolbar() {
    ImGui::SetNextItemWidth(180);
    std::string chosen;
    if (ImGui::BeginCombo("##map", m_Map.c_str(), ImGuiComboFlags_HeightLarge)) {
        if (ImGui::IsWindowAppearing()) m_Maps = m_Model.Maps();   // maps may have been added
        for (const auto& name : m_Maps)
            if (ImGui::Selectable(name.c_str(), name == m_Map)) chosen = name;
        ImGui::EndCombo();
    }
    if (!chosen.empty()) Show(chosen);
    ImGui::SameLine();
    if (ImGui::RadioButton("fit", m_Fit)) m_Fit = true;
    for (int zoom = 1; zoom <= 4; ++zoom) {
        ImGui::SameLine();
        if (!ImGui::RadioButton((std::to_string(zoom) + "x").c_str(), !m_Fit && m_Zoom == static_cast<float>(zoom))) continue;
        m_Fit = false;
        m_Zoom = static_cast<float>(zoom);
    }
    bool changed = false;
    auto toggle = [&](const char* label, bool& value) {
        ImGui::SameLine();
        changed |= ImGui::Checkbox(label, &value);
    };
    ImGui::SameLine(0, 24);
    changed |= ImGui::Checkbox("grid", &m_Model.options.grid);
    toggle("walls", m_Model.options.walls);
    toggle("warps", m_Model.options.warps);
    toggle("legend", m_Model.options.legend);
    toggle("noir grade", m_Model.options.grade);
    if (!changed) return;
    m_Model.Redraw();
    Upload();
}

void MapViewer::DrawMap(float width, float height) {
    const Rgba& picture = m_Model.Picture();
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("picture", ImVec2(width, height),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(corner.x + width, corner.y + height);
    draw->AddRectFilled(corner, end, IM_COL32(24, 24, 24, 255));
    if (picture.w <= 0) return;
    if (picture.w > m_MaxTexture || picture.h > m_MaxTexture) {
        draw->AddText(ImVec2(corner.x + 12, corner.y + 12), IM_COL32_WHITE,
                      "This map is too big for the graphics card; use --map-image instead.");
        return;
    }

    const ImGuiIO& io = ImGui::GetIO();
    const float w = static_cast<float>(picture.w), h = static_cast<float>(picture.h);
    if (m_Fit) m_Zoom = std::min({width / w, height / h, 4.0f});
    if (hovered && io.MouseWheel != 0) {   // zoom towards the mouse
        const float before = m_Zoom, mx = io.MousePos.x - corner.x, my = io.MousePos.y - corner.y;
        m_Fit = false;
        m_Zoom = std::clamp(m_Zoom * std::pow(1.2f, io.MouseWheel), 0.1f, MAX_ZOOM);
        m_PanX = mx - (mx - m_PanX) * m_Zoom / before;
        m_PanY = my - (my - m_PanY) * m_Zoom / before;
    }
    if (ImGui::IsItemActive() && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        m_Fit = false;
        m_PanX += io.MouseDelta.x;
        m_PanY += io.MouseDelta.y;
    }
    const float cell = GameConfig::EFFECTIVE_TILE_SIZE / GameConfig::SCALE * static_cast<float>(m_Model.options.scale);
    if (m_CentreX >= 0) {
        const auto p = MapPreview::CellToPixel(m_Model.CurrentScene(), m_Model.options, m_CentreX, m_CentreY);
        m_Fit = false;
        m_Zoom = std::max(m_Zoom, 2.0f);
        m_PanX = width / 2 - (static_cast<float>(p.x) + cell / 2) * m_Zoom;
        m_PanY = height / 2 - (static_cast<float>(p.y) + cell / 2) * m_Zoom;
        m_CentreX = -1;
    }
    // A picture smaller than the view is centred; a bigger one always fills it.
    auto keep = [](float pan, float size, float view) {
        return size <= view ? (view - size) / 2 : std::clamp(pan, view - size, 0.0f);
    };
    m_PanX = std::round(keep(m_PanX, w * m_Zoom, width));
    m_PanY = std::round(keep(m_PanY, h * m_Zoom, height));

    const ImVec2 origin(corner.x + m_PanX, corner.y + m_PanY);
    draw->PushClipRect(corner, end, true);
    draw->AddImage(reinterpret_cast<ImTextureID>(static_cast<intptr_t>(m_Texture)), origin,
                   ImVec2(origin.x + w * m_Zoom, origin.y + h * m_Zoom));
    auto outline = [&](int x, int y, ImU32 colour) {
        const auto p = MapPreview::CellToPixel(m_Model.CurrentScene(), m_Model.options, x, y);
        const ImVec2 a(origin.x + static_cast<float>(p.x) * m_Zoom, origin.y + static_cast<float>(p.y) * m_Zoom);
        draw->AddRect(a, ImVec2(a.x + cell * m_Zoom, a.y + cell * m_Zoom), colour, 0, 0, 2.0f);
    };
    if (m_MarkedX >= 0) outline(m_MarkedX, m_MarkedY, IM_COL32(255, 80, 60, 255));
    if (hovered && !ImGui::IsItemActive()) {
        const auto c = m_Model.CellAtPixel((io.MousePos.x - origin.x) / m_Zoom, (io.MousePos.y - origin.y) / m_Zoom);
        if (const std::string text = m_Model.HoverText(c.x, c.y); !text.empty()) {
            outline(c.x, c.y, IM_COL32(255, 216, 0, 255));
            ImGui::SetTooltip("%s", text.c_str());
        }
    }
    draw->PopClipRect();
}

void MapViewer::DrawProblems(float height) {
    const auto& problems = m_Model.Problems();
    const auto errors = std::count_if(problems.begin(), problems.end(), [](const Diagnostic& d) { return d.error; });
    ImGui::BeginChild("problems", ImVec2(0, height), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::Text("Problems: %d error(s), %d warning(s)", static_cast<int>(errors),
                static_cast<int>(problems.size()) - static_cast<int>(errors));
    const std::string cwd = std::filesystem::current_path().generic_u8string();
    for (size_t i = 0; i < problems.size(); ++i) {
        const Diagnostic& d = problems[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::PushStyleColor(ImGuiCol_Text, d.error ? ERROR_RED : WARNING_YELLOW);
        if (ImGui::Selectable(d.Format(cwd).c_str(), d.x >= 0 && d.x == m_MarkedX && d.y == m_MarkedY) && d.x >= 0)
            CentreOn(d.x, d.y);
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void MapViewer::CentreOn(int x, int y) {
    m_MarkedX = m_CentreX = x;
    m_MarkedY = m_CentreY = y;
}

int RunMapViewer(const std::string& target, const std::string& screenshot) {
    const auto names = ContentTools::MapNames();
    const std::string map = ContentTools::MapTargetName(target, names);
    if (map.empty() || map.rfind("GENERATED_", 0) == 0) {
        std::cerr << "map-view: "
                  << (map.empty() ? ContentTools::NotAMap(target, names) : map + " is made by MapGenerator when you enter it")
                  << std::endl;
        return 2;
    }
    return MapViewer().Run(map, screenshot);
}
