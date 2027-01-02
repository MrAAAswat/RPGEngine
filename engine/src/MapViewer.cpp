#include "MapViewer.hpp"

#include "CommandLine.hpp"
#include "Core/Context.hpp"
#include "EditorKeys.hpp"
#include "GameConfig.hpp"
#include "GameEditor.hpp"
#include "ItemDatabase.hpp"
#include "MapGrid.hpp"
#include "MapLayout.hpp"
#include "PlayFromHere.hpp"
#include "ProcessLauncher.hpp"
#include "ResourcePaths.hpp"
#include "StoryPanel.hpp"
#include "ToolWindow.hpp"
#include "pch.hpp"   // SDL, GLEW, ImGui

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

namespace {

constexpr const char* MAPVIEW_DIR = "mapview";
constexpr int POLL_MS = 300;
constexpr float MAX_ZOOM = 8.0f;

const ImVec4 ERROR_RED(1.0f, 0.45f, 0.4f, 1.0f), WARNING_YELLOW(1.0f, 0.85f, 0.4f, 1.0f);

bool SaveBackBuffer(const std::string& path) {
    std::string error;
    if (ToolWindow::SaveFrame(path, error)) return true;
    std::cerr << "map-view: " << error << '\n';
    return false;
}

}  // namespace

int MapViewer::Run(const std::string& map, const Shot& shot, bool edit, bool editCopy, bool named) {
    const bool hidden = !shot.file.empty();
    m_Model = MapViewerModel(ResourcePaths::Root(), MAPVIEW_DIR);
    m_Model.options.legend = false;   // it takes half the window, and hovering says the same

    m_Model.editCopy = editCopy;
    if (!hidden && !m_Model.ClaimLock(MapViewerModel::CurrentProcessId(), MapViewerModel::CurrentProcessName(),
                                      MapViewerModel::ViewerProcessAlive)) {
        m_Model.WriteRequest(named ? map : "");
        // The open viewer looks every 300 ms, but may be busy drawing a big map.
        for (int waited = 0; waited < 5000 && m_Model.RequestPending(); waited += 50)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        if (!m_Model.RequestPending()) {
            std::cout << "map-view: " << (named ? "switched the open viewer to " + map : "it is open already, in the window that came to the front")
                      << std::endl;
            return 0;
        }
        m_Model.TakeRequest();
        std::cerr << "map-view: the open viewer doesn't answer; close it and try again" << std::endl;
        return 1;
    }

    m_Rules = std::make_unique<LiveRules>(ResourcePaths::Root());
    UseRules();
    const auto context = Core::Context::GetInstance();
    SDL_Window* window = ToolWindow::Prepare(hidden);
    if (!window) {
        std::cerr << "map-view: can't open a window" << std::endl;
        m_Model.ReleaseLock();
        return 1;
    }
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &m_MaxTexture);
    glGenTextures(1, &m_Texture);
    m_Context.root = ResourcePaths::Root();
    m_Context.model = &m_Model;
    m_Context.show = [this](const MapPlace& place) { ShowPlace(place); };
    m_Context.play = [this](const std::string& where, glm::ivec2 cell) {
        if (where != m_Map) Show(where);
        if (where == m_Map) PlayFrom(cell.x, cell.y);
    };
    m_Shell.KeepLayoutIn(hidden ? "" : std::string(MAPVIEW_DIR) + "/studio.ini");   // a screenshot: the default layout
    m_Shell.AddHelp("Show the guide", [this] {
        m_Guide = 0;
        m_GuideWanted = true;
    });
    m_Shell.AddHelp("Keys", [this] { m_KeysOpen = true; });
    m_Shell.AddSwitch("Simple mode", "simple",
                      "Plain words everywhere: no ids, file names or field names, and problems said as what they are about");
    if (m_Model.HasGame())
        m_Shell.AddItem("Game", "Title and menu...", [this] { m_Panel.OpenGame(m_Model); },
                        [this] { return m_Editing ? std::string() : std::string("Turn EDIT on to change them"); });
    if (m_Model.HasGame())
        m_Shell.AddItem("Game", "Endings...", [this] {   // they are in the Story panel, which says why if they can't be changed
            m_Story->OpenEndings();
            m_Shell.Focus("Story");
        });
    AddPanels();
    Show(map);
    m_PinnedX = shot.x;
    m_PinnedY = shot.y;
    m_Model.showCamera = shot.camera;
    if (edit) SetEditing(true);
    m_Story->AllowBuildCopy(editCopy);
    if (edit) m_Story->SetEditing(true);   // the Story panel's EDIT too
    if (shot.state) SetStory(shot.state);
    if (shot.person && m_PinnedX >= 0) {
        const int id = MapGrid::CellAt(m_Model.CurrentScene().props, m_PinnedX, m_PinnedY, -1);
        const CatalogEntry* e = m_Model.Catalog().Find(id, false);
        if (e && e->kind == EntryKind::NPC) m_Panel.OpenPerson(id);
    }
    if (!shot.import.empty()) {
        if (!edit) {
            std::cerr << "map-view: --import opens a form that writes files: add --edit" << std::endl;
            m_Model.ReleaseLock();
            return 2;
        }   // opened at frame 2 (below): a form opened before the panels settle is closed by them
    }
    if (shot.prop != 0) m_Panel.Hold(shot.prop);
    if (shot.tile >= 0) m_Panel.HoldTile(shot.tile);
    if (!shot.tool.empty()) {
        using T = MapEditPanel::Tool;
        const std::pair<const char*, T> tools[] = {{"select", T::SELECT}, {"place", T::PLACE}, {"ground", T::GROUND},
                                                   {"walls", T::WALLS},   {"warp", T::WARP},   {"zone", T::ZONE}};
        for (const auto& [name, tool] : tools)
            if (shot.tool == name) m_Panel.SetTool(tool);
        if (shot.tool == "zone" && m_PinnedX >= 0) m_Panel.SelectZoneAt(m_Model, {m_PinnedX, m_PinnedY});
    }
    // Its menu opens once every panel has appeared: a window appearing closes open menus.
    const bool playMenu = shot.play && m_PinnedX >= 0;
    std::pair<int, int> from, to;
    if (!shot.select.empty() && ParseCellRect(shot.select, from, to)) {   // a rectangle of the map
        if (!edit) {
            std::cerr << "map-view: --select " << shot.select << " selects on the map while editing: add --edit" << std::endl;
            m_Model.ReleaseLock();
            return 2;
        }
        m_Panel.SetTool(MapEditPanel::Tool::SELECT);
        m_Panel.SelectRect(m_Model, {from.first, from.second}, {to.first, to.second});
    } else if (!shot.select.empty()) {
        if (!m_Story->Select(shot.select)) {
            std::cerr << "map-view: nothing in the story is called " << shot.select << std::endl;
            m_Model.ReleaseLock();
            return 2;
        }
        m_Shell.Focus("Story");
    }
    if (!shot.reveal.empty()) {
        const auto ref = StoryRef::Parse(shot.reveal);
        std::string why = ref ? "" : "not a place: kind:id or kind:id#/pointer";
        if (!ref || !m_Context.Reveal(*ref, why)) {
            std::cerr << "map-view: --reveal " << shot.reveal << ": " << why << std::endl;
            m_Model.ReleaseLock();
            return 2;
        }
    }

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
                if (event.type == SDL_TEXTINPUT) m_Typed += event.text.text;   // into whichever box
                if (event.type == SDL_DROPFILE && event.drop.file) {   // pictures for a person's look
                    m_DroppedFiles.push_back(event.drop.file);
                    SDL_free(event.drop.file);
                }
            } while (SDL_PollEvent(&event) != 0);
        }
        if (quit) break;
        if (!m_DroppedFiles.empty()) {
            if (m_Editing) m_Panel.DropPictures(m_Model, m_DroppedFiles);
            else m_Model.statusLine = "to import pictures, turn EDIT on and drop them again";
            m_DroppedFiles.clear();
        }

        if (SDL_GetTicks() - lastPoll >= POLL_MS) {
            lastPoll = SDL_GetTicks();
            if (m_Rules->Poll()) {
                UseRules();
                framesToDraw = 4;
            }
            if (const auto requested = m_Model.TakeRequest()) {
                if (!requested->empty()) Show(*requested);
                if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) SDL_RestoreWindow(window);
                SDL_RaiseWindow(window);
                framesToDraw = 4;
            } else if (m_Model.Poll()) {
                m_Panel.ForgetTextures();   // perhaps of an image that changed
                Upload();
                framesToDraw = 4;
            }
        }
        if (!hidden && m_Story && m_Story->Poll()) {
            m_LettersOf = -1;
            framesToDraw = 4;
        }

        if (!hidden && framesToDraw-- <= 0) {
            framesToDraw = 0;
            continue;
        }
        if (playMenu && frame == 2) {
            m_PlayX = m_PinnedX;
            m_PlayY = m_PinnedY;
            m_PlayWanted = true;
        }
        if (frame == 2 && !shot.form.empty()) m_Panel.OpenGame(m_Model);
        if (frame == 2 && !shot.import.empty()) m_Panel.DropPictures(m_Model, {shot.import});
        // The guide, the first time the studio opens (the layout's file says; it has been read by now).
        if (frame == 1 && shot.simple) m_Shell.Set("simple", true);   // over what the layout's file says
        if (frame == 1 && (hidden ? shot.guide : m_Shell.Remembered("guide") != "seen")) {
            m_Guide = 0;
            m_GuideWanted = true;
        }
        AddLetters();
        context->Setup();
        DrawFrame();
        ImGui::Render();
        glClearColor(0.12f, 0.12f, 0.12f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (hidden && frame == 4) {   // the docked panels and an open menu have settled by then
            code = SaveBackBuffer(shot.file) ? 0 : 1;
            break;
        }
        SDL_GL_SwapWindow(window);
    }
    m_Panel.ForgetTextures();
    glDeleteTextures(1, &m_Texture);
    m_Model.ReleaseLock();
    return code;
}

void MapViewer::Show(const std::string& map) {
    if (!m_Model.Open(map)) return;   // the status line says why
    m_Map = map;
    m_Fit = true;
    m_MarkedX = m_MarkedY = m_PinnedX = m_PinnedY = -1;
    m_Revealed.clear();
    m_Panel.NewMap();
    Upload();
    TitleWindow();
}

void MapViewer::AddLetters() {
    if (m_LettersOf != m_Model.Generation()) {   // people's names, what they say, the story's titles...
        m_LettersOf = m_Model.Generation();
        m_Typed += ToolWindow::DataText(m_Context.root);
    }
    m_Letters.Add(m_Typed + m_Model.Game().title + m_Panel.TitleTyped() + m_Model.statusLine);
    m_Typed.clear();
}

void MapViewer::TitleWindow() {
    const std::string title = m_Model.WindowTitle();
    if (title == m_WindowTitle) return;
    m_WindowTitle = title;
    SDL_SetWindowTitle(SDL_GL_GetCurrentWindow(), title.c_str());
}

void MapViewer::ShowPlace(const MapPlace& place) {
    if (place.map != m_Map) Show(place.map);
    if (place.map != m_Map) return;   // the status line says why
    m_Revealed = place.cells;
    if (place.cells.empty()) {
        m_Fit = true;
    } else {   // the middle of the cells
        glm::ivec2 low = place.cells[0], high = place.cells[0];
        for (const auto& c : place.cells) {
            low = glm::min(low, c);
            high = glm::max(high, c);
        }
        m_CentreX = (low.x + high.x) / 2;
        m_CentreY = (low.y + high.y) / 2;
    }
    m_Shell.Focus("Map");
}

void MapViewer::AddPanels() {
    using Dock = EditorPanel::Dock;
    m_Shell.Add(std::make_unique<FunctionPanel>("Map", Dock::CENTRE, [this](EditorContext&) { DrawMapPanel(); }));
    auto story = std::make_unique<StoryPanel>(m_Context.root);
    m_Story = story.get();
    m_Shell.Add(std::move(story));
    m_Shell.Add(std::make_unique<FunctionPanel>("Palette", Dock::LEFT, [this](EditorContext&) { DrawPalette(); }));
    m_Shell.Add(std::make_unique<FunctionPanel>("Inspector", Dock::RIGHT, [this](EditorContext&) { DrawInspector(); }));
    m_Shell.Add(std::make_unique<FunctionPanel>("Problems", Dock::BOTTOM, [this](EditorContext&) { DrawProblems(); }));
    m_Shell.Add(std::make_unique<FunctionPanel>("History", Dock::BOTTOM, [this](EditorContext&) { DrawHistory(); }));
}

void MapViewer::UseRules() {
    m_Panel.UseGame(&m_Rules->Get());
    m_Context.game = &m_Rules->Get();
    if (m_State) SetStory(m_State->Flags());   // the same moment
}

void MapViewer::SetStory(std::optional<std::set<std::string>> flags) {
    m_State = flags && m_Rules ? std::make_unique<StoryState>(m_Rules->Get().Get(), *flags) : nullptr;
    StoryState* state = m_State.get();
    m_Model.SetStory(state ? MapPreview::StoryHolds([state](const nlohmann::json& c) { return state->Holds(c); })
                           : MapPreview::StoryHolds());
    m_Panel.ForgetTextures();
    Upload();
}

void MapViewer::DrawStory() {
    std::string label = "story: " + (m_State ? m_State->Label() : std::string("everyone"));
    if (label.size() > 40) label = label.substr(0, 37) + "...";
    ToolWindow::SameLineIfFits(ToolWindow::ButtonWidth(label.c_str()), 24);
    if (ImGui::Button(label.c_str())) ImGui::OpenPopup("story");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Show the map at a moment of the story: who is there then, and how they look");
    if (!ImGui::BeginPopup("story")) return;
    if (ImGui::RadioButton("everyone, as their picture (conditions not checked)", !m_State)) SetStory(std::nullopt);
    if (ImGui::RadioButton("at a moment of the story, with these flags set:", m_State != nullptr) && !m_State) SetStory(std::set<std::string>());
    ImGui::BeginDisabled(!m_State);
    ImGui::BeginChild("flags", ImVec2(360, 320));
    for (const auto& flag : m_Panel.Flags(m_Model)) {
        bool on = m_State && m_State->Flags().count(flag) > 0;
        if (!ImGui::Checkbox(flag.c_str(), &on)) continue;
        std::set<std::string> flags = m_State ? m_State->Flags() : std::set<std::string>();
        if (on) flags.insert(flag);
        else flags.erase(flag);
        SetStory(flags);
    }
    ImGui::EndChild();
    ImGui::EndDisabled();
    ImGui::TextDisabled("Items and clues count as not had.");
    ImGui::EndPopup();
}

void MapViewer::DrawPlayMenu() {
    if (m_PlayWanted) {
        ImGui::OpenPopup("play here");
        m_PlayWanted = false;
        ImGui::SetNextWindowPos(ImVec2(m_PlayAtX, m_PlayAtY));
        m_PlayAtX = m_PlayAtY = -1;
    }
    if (!ImGui::BeginPopup("play here")) return;
    PlayStart start;
    start.map = m_Map;
    start.x = m_PlayX;
    start.y = m_PlayY;
    if (m_State) start.flags = m_State->Flags();
    const std::string problem = PlayFromHere::Problem(start, m_Model.CurrentScene());
    ImGui::TextDisabled("%s %d,%d", m_Map.c_str(), m_PlayX, m_PlayY);
    if (ImGui::MenuItem("Play from here", nullptr, false, problem.empty())) PlayFrom(m_PlayX, m_PlayY);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Starts the game in its own window: a new game, with the story moment's flags set,\n"
                          "on this cell, and the keyboard yours. Its saves go to mapview/play/run/user.");
    std::string whyNotStart;
    if (m_Editing && m_Model.HasGame()) {
        whyNotStart = m_Model.WhyNotStart(m_PlayX, m_PlayY);
        const bool here = m_Model.StartHere() == glm::ivec2(m_PlayX, m_PlayY);
        if (ImGui::MenuItem("The game starts here", nullptr, here, whyNotStart.empty() && !here))
            m_Changed |= m_Model.SetStart(m_PlayX, m_PlayY);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", m_Model.StartHint(m_PlayX, m_PlayY).c_str());
        if (whyNotStart == problem) whyNotStart.clear();   // said once
    }
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22);
    if (!whyNotStart.empty()) ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "%s", whyNotStart.c_str());
    if (!problem.empty()) ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "%s", problem.c_str());
    else if (start.flags.empty()) ImGui::TextDisabled("at the start of the story (story: picks a moment)");
    else ImGui::TextDisabled("with %s", m_State->Label().c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndPopup();
}

void MapViewer::PlayFrom(int x, int y) {
    namespace fs = std::filesystem;
    PlayStart start;
    start.map = m_Map;
    start.x = x;
    start.y = y;
    if (m_State) start.flags = m_State->Flags();
    std::error_code ec;
    const fs::path dir = fs::absolute(fs::u8path(MAPVIEW_DIR) / "play", ec);
    fs::create_directories(dir, ec);
    const fs::path script = dir / fs::u8path(PlayFromHere::FileName(start));
    {
        std::ofstream f(script, std::ios::binary);
        f << PlayFromHere::Script(start);
        if (!f) {
            m_Model.statusLine = "Play from here: cannot write " + script.u8string();
            return;
        }
    }
    const std::string error =
        ProcessLauncher::LaunchSelf({"--script", script.u8string(), "--out", (dir / "run").u8string()}, (dir / "run.log").u8string());
    m_Model.statusLine = error.empty() ? "Playing from " + start.map + " " + std::to_string(x) + "," + std::to_string(y) +
                                             " in the game's window (a new game; its saves are in mapview/play/run/user)"
                                       : "Play from here: " + error;
}

void MapViewer::SetEditing(bool on) {
    m_Editing = on;
    if (on) {
        m_WallsBefore = m_Model.options.walls;
        m_Panel.Select(m_Model, {m_PinnedX, m_PinnedY});
    }
    const bool walls = on || m_WallsBefore;
    if (m_Model.options.walls == walls) return;
    m_Model.options.walls = walls;
    m_Model.Redraw();
    Upload();
}

void MapViewer::Upload() {
    if (const glm::ivec2 by = m_Model.TakeShift(); by != glm::ivec2(0, 0)) {   // keep the same cells in view
        const float cell = GameConfig::EFFECTIVE_TILE_SIZE / GameConfig::SCALE * static_cast<float>(m_Model.options.scale) * m_Zoom;
        m_PanX -= static_cast<float>(by.x) * cell;
        m_PanY -= static_cast<float>(by.y) * cell;
        m_Panel.Shift(by);
        m_MarkedX = m_MarkedY = m_PinnedX = m_PinnedY = -1;
    }
    const std::optional<MapPreview::PixelRect> redrawn = m_Model.TakeRedrawn();
    const Rgba& picture = m_Model.Picture();
    if (picture.w <= 0 || picture.w > m_MaxTexture || picture.h > m_MaxTexture) {
        m_TextureW = m_TextureH = 0;
        return;
    }
    glBindTexture(GL_TEXTURE_2D, m_Texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (redrawn && m_TextureW == picture.w && m_TextureH == picture.h) {   // only the part that was drawn again
        if (redrawn->w > 0 && redrawn->h > 0) {
            glPixelStorei(GL_UNPACK_ROW_LENGTH, picture.w);
            glTexSubImage2D(GL_TEXTURE_2D, 0, redrawn->x, redrawn->y, redrawn->w, redrawn->h, GL_BGRA,
                            GL_UNSIGNED_INT_8_8_8_8_REV,
                            picture.px.data() + static_cast<size_t>(redrawn->y) * picture.w + redrawn->x);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        }
        return;
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, picture.w, picture.h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV,
                 picture.px.data());
    m_TextureW = picture.w;
    m_TextureH = picture.h;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);    // shrunk to fit
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);   // crisp pixels
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void MapViewer::DrawFrame() {
    m_Changed = false;
    m_Model.simple = m_Context.simple = m_Shell.On("simple");
    if (m_Editing) m_Panel.Prune(m_Model);
    const std::string status = m_Model.simple ? MapEditor::Plainly(m_Model.statusLine, m_Model.Catalog()) : m_Model.statusLine;
    m_Shell.Draw(m_Context, status, [this] {
        if (m_Editing) m_Changed |= m_Panel.DrawForms(m_Model);   // whichever tabs are in front
        DrawGuide();
    });
    DrawKeys();
    // The editor's keys (EditorKeys): the map's, unless the story view has the keyboard.
    if (m_Editing && m_Shell.FocusedPanel() != "Story") m_Changed |= m_Panel.Keys(m_Model);
    if (const auto frame = m_Panel.TakeFrame()) Frame(frame->first, frame->second);
    if (m_Changed) Upload();
    TitleWindow();
    if (const std::string made = m_Panel.TakeMapToOpen(); !made.empty()) {
        const std::string status = m_Model.statusLine;
        Show(made);
        m_Model.statusLine = status;
    }
    if (const std::string talk = m_Panel.TakeConversation(); !talk.empty()) {   // from the person window
        m_Story->OpenConversation(talk);
        m_Shell.Focus("Story");
        m_LettersOf = -1;
    }
}

void MapViewer::DrawMapPanel() {
    DrawToolbar();
    if (m_Editing) m_Changed |= m_Panel.DrawTools(m_Model);
    const ImVec2 room = ImGui::GetContentRegionAvail();
    DrawMap(std::max(room.x, 100.0f), std::max(room.y, 100.0f));
    DrawPlayMenu();
}

void MapViewer::DrawPalette() {
    if (m_Editing) {
        m_Panel.DrawList(m_Model);
        return;
    }
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("While editing, the props, people, items and ground tiles to place are listed here.");
    ImGui::PopTextWrapPos();
    if (ImGui::Button("Start editing", ImVec2(-1, 0))) SetEditing(true);
}

void MapViewer::DrawInspector() {
    if (m_Editing) {
        m_Changed |= m_Panel.DrawSelection(m_Model);
        return;
    }
    const std::string pinned = m_Model.HoverText(m_PinnedX, m_PinnedY);
    ImGui::PushTextWrapPos(0);
    if (pinned.empty()) ImGui::TextDisabled("Click a cell of the map to see what is there.");
    else ImGui::TextUnformatted(pinned.c_str());
    ImGui::PopTextWrapPos();
}

void MapViewer::DrawHistory() {
    const auto steps = m_Model.History();
    ImGui::PushTextWrapPos(0);
    if (steps.empty()) {
        ImGui::TextDisabled("No changes to %s yet. Each change made here is a step of this list; "
                            "click one to go back to just after it.", m_Map.c_str());
        ImGui::PopTextWrapPos();
        return;
    }
    if (!m_Editing) ImGui::TextDisabled("Turn on EDIT to go back to a step.");
    ImGui::PopTextWrapPos();
    size_t done = 0;
    for (const auto& s : steps) done += s.done ? 1 : 0;
    std::optional<size_t> to;
    ImGui::BeginDisabled(!m_Editing);
    if (ImGui::Selectable("0. the map as it was read", done == 0)) to = 0;
    for (size_t i = 0; i < steps.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (!steps[i].done) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        const std::string label = std::to_string(i + 1) + ". " + steps[i].what + (steps[i].done ? "" : "  (undone)");
        if (ImGui::Selectable(label.c_str(), done == i + 1)) to = i + 1;
        if (!steps[i].done) ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    if (!to || *to == done) return;
    m_Model.StepTo(*to);   // the status line says what was undone or redone, or why not
    m_Changed = true;
}

void MapViewer::DrawToolbar() {
    using ToolWindow::CheckWidth;
    using ToolWindow::SameLineIfFits;
    ImGui::SetNextItemWidth(180);
    std::string chosen;
    if (ImGui::BeginCombo("##map", m_Map.c_str(), ImGuiComboFlags_HeightLarge)) {
        if (ImGui::IsWindowAppearing()) m_Maps = m_Model.Maps();   // maps may have been added
        for (const auto& name : m_Maps)
            if (ImGui::Selectable(name.c_str(), name == m_Map)) chosen = name;
        ImGui::EndCombo();
    }
    if (!chosen.empty()) Show(chosen);
    SameLineIfFits(CheckWidth("fit"));
    if (ImGui::RadioButton("fit", m_Fit)) m_Fit = true;
    for (int zoom = 1; zoom <= 4; ++zoom) {
        const std::string label = std::to_string(zoom) + "x";
        SameLineIfFits(CheckWidth(label.c_str()));
        if (!ImGui::RadioButton(label.c_str(), !m_Fit && m_Zoom == static_cast<float>(zoom))) continue;
        m_Fit = false;
        m_Zoom = static_cast<float>(zoom);
    }
    SameLineIfFits(CheckWidth("EDIT"), 24);
    bool editing = m_Editing;
    if (ImGui::Checkbox("EDIT", &editing)) SetEditing(editing);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Place props and walls; every change is saved in the map's CSV");
    bool changed = false;
    auto toggle = [&](const char* label, bool& value, float gap = -1.0f) {
        SameLineIfFits(CheckWidth(label), gap);
        changed |= ImGui::Checkbox(label, &value);
    };
    toggle("grid", m_Model.options.grid, 24);
    ImGui::BeginDisabled(m_Editing);   // always shown then
    toggle("walls", m_Model.options.walls);
    ImGui::EndDisabled();
    toggle("warps", m_Model.options.warps);
    toggle("legend", m_Model.options.legend);
    toggle("noir grade", m_Model.options.grade);
    SameLineIfFits(CheckWidth("screen"));
    ImGui::Checkbox("screen", &m_Model.showCamera);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Outline what the game's screen shows with the player in the cell you point at");
    SameLineIfFits(CheckWidth("problems"));
    ImGui::Checkbox("problems", &m_ShowProblems);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Mark the cells that have a problem: red for errors, yellow for warnings (see Problems)");
    DrawStory();
    if (!changed) return;
    m_Panel.ForgetTextures();   // the grade
    m_Model.Redraw();
    Upload();
}

void MapViewer::DrawMap(float width, float height) {
    const Rgba& picture = m_Model.Picture();
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("picture", ImVec2(width, height),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    // A palette entry dragged over the map (the palette holds the mouse), and perhaps dropped.
    m_Drag.reset();
    if (const ImGuiPayload* payload = ImGui::GetDragDropPayload();
        m_Editing && payload && payload->IsDataType(MapEditPanel::DRAG_TYPE) && payload->DataSize == sizeof(int) * 2) {
        int entry[2];
        std::memcpy(entry, payload->Data, sizeof(entry));
        m_Drag = std::pair{entry[0], entry[1] != 0};
    }
    const bool dragOver = m_Drag && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    if (m_Editing && ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(MapEditPanel::DRAG_TYPE, ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
            p && p->DataSize == sizeof(int) * 2) {
            int entry[2];
            std::memcpy(entry, p->Data, sizeof(entry));
            m_Dropped = std::pair{entry[0], entry[1] != 0};
        }
        ImGui::EndDragDropTarget();
    }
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
    const float cell = GameConfig::EFFECTIVE_TILE_SIZE / GameConfig::SCALE * static_cast<float>(m_Model.options.scale);
    // Room around the map for the ground brush, which makes it bigger there.
    const float around = m_Editing && m_Panel.CurrentTool() == MapEditPanel::Tool::GROUND ? 3 * cell : 0;
    if (m_Fit) m_Zoom = std::min({width / (w + 2 * around), height / (h + 2 * around), 4.0f});
    if (hovered && io.MouseWheel != 0) {   // zoom towards the mouse
        const float before = m_Zoom, mx = io.MousePos.x - corner.x, my = io.MousePos.y - corner.y;
        m_Fit = false;
        m_Zoom = std::clamp(m_Zoom * std::pow(1.2f, io.MouseWheel), 0.1f, MAX_ZOOM);
        m_PanX = mx - (mx - m_PanX) * m_Zoom / before;
        m_PanY = my - (my - m_PanY) * m_Zoom / before;
    }
    if (ImGui::IsItemActivated()) {
        m_Dragged = false;
        m_Revealed.clear();   // a click on the map: it has been seen
    }
    for (int button = m_Editing ? 1 : 0; button < 3; ++button) m_Dragged |= ImGui::IsItemActive() && ImGui::IsMouseDragging(button);
    const bool clicked = !m_Editing && ImGui::IsItemDeactivated() && !m_Dragged && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    if (ImGui::IsItemActive() && m_Dragged && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        m_Fit = false;
        m_PanX += io.MouseDelta.x;
        m_PanY += io.MouseDelta.y;
    }
    if (m_CentreX >= 0) {
        const auto p = MapPreview::CellToPixel(m_Model.CurrentScene(), m_Model.options, m_CentreX, m_CentreY);
        m_Fit = false;
        m_Zoom = std::max(m_Zoom, 2.0f);
        m_PanX = width / 2 - (static_cast<float>(p.x) + cell / 2) * m_Zoom;
        m_PanY = height / 2 - (static_cast<float>(p.y) + cell / 2) * m_Zoom;
        m_CentreX = -1;
    }
    if (m_FrameLow.x >= 0) {   // F: the selection as big as fits, in the middle
        const auto a = MapPreview::CellToPixel(m_Model.CurrentScene(), m_Model.options, m_FrameLow.x, m_FrameLow.y);
        const auto b = MapPreview::CellToPixel(m_Model.CurrentScene(), m_Model.options, m_FrameHigh.x, m_FrameHigh.y);
        const float rw = static_cast<float>(b.x - a.x) + cell, rh = static_cast<float>(b.y - a.y) + cell;
        m_Fit = false;
        m_Zoom = std::clamp(std::min(width * 0.8f / rw, height * 0.8f / rh), 0.1f, MAX_ZOOM);
        m_PanX = width / 2 - (static_cast<float>(a.x) + rw / 2) * m_Zoom;
        m_PanY = height / 2 - (static_cast<float>(a.y) + rh / 2) * m_Zoom;
        m_FrameLow = {-1, -1};
    }
    // A picture smaller than the view is centred; a bigger one always fills it.
    auto keep = [&](float pan, float size, float view) {
        const float room = around * m_Zoom;
        return size + 2 * room <= view ? (view - size) / 2 : std::clamp(pan, view - size - room, room);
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
    DrawStartMark(origin.x, origin.y);
    if (m_ShowProblems) DrawProblemMarks(origin.x, origin.y);
    if (m_MarkedX >= 0) outline(m_MarkedX, m_MarkedY, IM_COL32(255, 80, 60, 255));
    for (const auto& c : m_Revealed) outline(c.x, c.y, IM_COL32(90, 200, 230, 255));   // what a panel asked to see
    // (Outside the window ImGui's mouse position isn't a real one.)
    const auto mouse = hovered || dragOver
                           ? m_Model.CellAtPixel((io.MousePos.x - origin.x) / m_Zoom, (io.MousePos.y - origin.y) / m_Zoom)
                           : glm::ivec2(-1, -1);
    const glm::vec2 point = m_Model.PointAtPixel((io.MousePos.x - origin.x) / m_Zoom, (io.MousePos.y - origin.y) / m_Zoom);
    if (hovered || dragOver) m_Panel.at = point;   // (before the press: the Zones tool reads it)
    const bool panning = ImGui::IsItemActive() && m_Dragged;
    const Scene& scene = m_Model.CurrentScene();
    const bool onMap = mouse.x >= 0 && mouse.y >= 0 && mouse.x < scene.w && mouse.y < scene.h;
    if (hovered && onMap && !m_Dragged && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
        m_PlayX = mouse.x;
        m_PlayY = mouse.y;
        m_PlayWanted = true;
        m_PlayAtX = io.MousePos.x;
        m_PlayAtY = io.MousePos.y;
    } else if (m_PlayWanted && m_PlayAtX < 0) {   // (a screenshot's: no mouse) beside the cell
        const auto p = MapPreview::CellToPixel(scene, m_Model.options, m_PlayX, m_PlayY);
        m_PlayAtX = origin.x + (static_cast<float>(p.x) + cell) * m_Zoom + 4;
        m_PlayAtY = origin.y + static_cast<float>(p.y) * m_Zoom;
    }
    if (m_PlayX >= 0 && (m_PlayWanted || ImGui::IsPopupOpen("play here"))) outline(m_PlayX, m_PlayY, IM_COL32(90, 220, 120, 255));
    if (m_Editing) {
        bool changed = false;
        if (m_Model.WhyNotEditable().empty() || m_Panel.CurrentTool() == MapEditPanel::Tool::SELECT) {
            if (ImGui::IsItemActivated() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) changed = m_Panel.Press(m_Model, mouse);
            else if (hovered && ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) m_Panel.Drag(mouse);
        }
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) changed |= m_Panel.Release(m_Model);
        if (m_Dropped) {
            changed |= m_Panel.Drop(m_Model, m_Dropped->first, m_Dropped->second, mouse);
            m_Dropped.reset();
        }
        if (changed) Upload();
        m_Panel.under = hovered ? mouse : glm::ivec2(m_PinnedX, m_PinnedY);
        m_Panel.at = hovered || dragOver ? point : glm::vec2(static_cast<float>(m_PinnedX) + 0.5f, static_cast<float>(m_PinnedY) + 0.5f);
        if ((hovered || dragOver) && !panning) DrawEditing(origin.x, origin.y, mouse.x, mouse.y);
        else DrawEditing(origin.x, origin.y, m_PinnedX, m_PinnedY);   // (pinned: by a screenshot)
        draw->PopClipRect();
        draw->AddRect(corner, end, IM_COL32(255, 150, 0, 255), 0, 0, 2.0f);
        return;
    }
    const std::string hoverText = hovered && !panning ? m_Model.HoverText(mouse.x, mouse.y) : "";
    if (clicked) {   // pins the cell; the same cell again, or outside the map, lets go
        const bool letGo = hoverText.empty() || (mouse.x == m_PinnedX && mouse.y == m_PinnedY);
        m_PinnedX = letGo ? -1 : mouse.x;
        m_PinnedY = letGo ? -1 : mouse.y;
    }
    const std::string pinnedText = m_Model.HoverText(m_PinnedX, m_PinnedY);
    if (!pinnedText.empty()) outline(m_PinnedX, m_PinnedY, IM_COL32(255, 216, 0, 160));
    if (!hoverText.empty()) {
        DrawPointer(origin.x, origin.y, mouse.x, mouse.y);
        ImGui::SetTooltip("%s", hoverText.c_str());
    } else if (!pinnedText.empty()) {
        DrawPointer(origin.x, origin.y, m_PinnedX, m_PinnedY);
        const float wrap = std::max(width - 24.0f, 100.0f);
        const ImVec2 size = ImGui::CalcTextSize(pinnedText.c_str(), nullptr, false, wrap);
        const ImVec2 at(corner.x + 8, end.y - size.y - 12);
        draw->AddRectFilled(ImVec2(at.x - 6, at.y - 4), ImVec2(at.x + size.x + 6, at.y + size.y + 4), IM_COL32(0, 0, 0, 215));
        draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(), at, IM_COL32_WHITE, pinnedText.c_str(), nullptr, wrap);
    }
    draw->PopClipRect();
}

void MapViewer::DrawFootprint(float originX, float originY, const Footprint& art, bool quiet) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    // The pixel of cell (0, 0); asking for every cell would measure the whole map each time.
    const auto zero = MapPreview::CellToPixel(m_Model.CurrentScene(), m_Model.options, 0, 0);
    const float pitch = GameConfig::EFFECTIVE_TILE_SIZE / GameConfig::SCALE * static_cast<float>(m_Model.options.scale);
    auto corner = [&](int cx, int cy) {
        return ImVec2(originX + (static_cast<float>(zero.x) + static_cast<float>(cx) * pitch) * m_Zoom,
                      originY + (static_cast<float>(zero.y) + static_cast<float>(cy) * pitch) * m_Zoom);
    };
    auto covered = [&](int cx, int cy) {
        return std::find(art.cells.begin(), art.cells.end(), glm::ivec2(cx, cy)) != art.cells.end();
    };
    if (!quiet)
        for (const auto& c : art.walkable) draw->AddRectFilled(corner(c.x, c.y), corner(c.x + 1, c.y + 1), IM_COL32(60, 255, 130, 90));
    const float wide = quiet ? 3.0f : 5.0f, narrow = quiet ? 1.5f : 2.5f;
    for (const auto& [thickness, colour] : {std::pair{wide, IM_COL32(0, 0, 0, 200)}, std::pair{narrow, IM_COL32(255, 150, 0, 255)}})
        for (const auto& c : art.cells) {
            const ImVec2 a = corner(c.x, c.y), b = corner(c.x + 1, c.y + 1);
            if (!covered(c.x, c.y - 1)) draw->AddLine(a, ImVec2(b.x, a.y), colour, thickness);
            if (!covered(c.x, c.y + 1)) draw->AddLine(ImVec2(a.x, b.y), b, colour, thickness);
            if (!covered(c.x - 1, c.y)) draw->AddLine(a, ImVec2(a.x, b.y), colour, thickness);
            if (!covered(c.x + 1, c.y)) draw->AddLine(ImVec2(b.x, a.y), b, colour, thickness);
        }
    if (art.id != 0) {   // the cell its id is typed into
        const ImVec2 a = corner(art.placed.x, art.placed.y), b = corner(art.placed.x + 1, art.placed.y + 1);
        draw->AddCircleFilled(ImVec2((a.x + b.x) / 2, (a.y + b.y) / 2), std::max((b.x - a.x) / 6, 2.5f), IM_COL32(255, 150, 0, 255));
    }
}

void MapViewer::DrawEditing(float originX, float originY, int x, int y) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const Scene& scene = m_Model.CurrentScene();
    const auto zero = MapPreview::CellToPixel(scene, m_Model.options, 0, 0);
    const float pixel = static_cast<float>(m_Model.options.scale) * m_Zoom;   // of the window, per art pixel
    const float cell = GameConfig::EFFECTIVE_TILE_SIZE / GameConfig::SCALE * pixel;
    auto corner = [&](int cx, int cy) {
        return ImVec2(originX + static_cast<float>(zero.x) * m_Zoom + static_cast<float>(cx) * cell,
                      originY + static_cast<float>(zero.y) * m_Zoom + static_cast<float>(cy) * cell);
    };
    auto fill = [&](glm::ivec2 c, ImU32 colour) { draw->AddRectFilled(corner(c.x, c.y), corner(c.x + 1, c.y + 1), colour); };
    const bool onMap = x >= 0 && y >= 0 && x < scene.w && y < scene.h;
    // `e`'s art as it would stand in (gx, gy); red if it can't.
    auto picture = [&](const CatalogEntry& e, int gx, int gy, bool refused) {
        if (const auto art = m_Panel.Art(m_Model, e.id, false); art.id != 0) {
            const WorldRect r = MapLayout::Place(e, gx, gy, art.w, art.h);
            const glm::vec2 centre = MapLayout::CellCentre(gx, gy);
            const float unit = pixel / GameConfig::SCALE;
            const ImVec2 c = corner(gx, gy);
            const ImVec2 mid(c.x + cell / 2 + (r.cx - centre.x) * unit, c.y + cell / 2 - (r.cy - centre.y) * unit);
            const ImVec2 half(r.w * unit / 2, r.h * unit / 2);
            draw->AddImage(reinterpret_cast<ImTextureID>(static_cast<intptr_t>(art.id)), ImVec2(mid.x - half.x, mid.y - half.y),
                           ImVec2(mid.x + half.x, mid.y + half.y), ImVec2(0, 0), ImVec2(1, 1),
                           refused ? IM_COL32(255, 90, 80, 150) : IM_COL32(255, 255, 255, 215));
        }
    };
    // ... and what it would cover; red if `edit` is refused.
    auto ghost = [&](const CatalogEntry& e, int gx, int gy, const MapEdit& edit) {
        const bool refused = edit.cells.empty();
        picture(e, gx, gy, refused);
        Footprint covers = m_Model.IfPlaced(e.id, gx, gy);
        if (refused) covers.walkable.clear();   // green would look like a yes
        DrawFootprint(originX, originY, covers);
        if (refused && !edit.message.empty()) ImGui::SetTooltip("%s", edit.message.c_str());
    };
    auto tooltip = [&](const std::string& text) {   // wrapped: refusals can be long
        if (text.empty() || !ImGui::BeginTooltip()) return;
        ImGui::PushTextWrapPos(380.0f);
        ImGui::TextUnformatted(text.c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    };
    // Many things where they would go (`at` + each cell); red if `edit` is refused. Walls are cells filled in.
    auto ghosts = [&](const std::vector<CellChange>& things, glm::ivec2 at, const MapEdit& edit) {
        const bool refused = edit.cells.empty();
        for (const auto& t : things) {
            const glm::ivec2 c = at + glm::ivec2(t.x, t.y);
            if (t.id == GameConfig::PROP_INVISIBLE_WALL) fill(c, refused ? IM_COL32(255, 60, 40, 120) : IM_COL32(255, 150, 0, 110));
            else if (const CatalogEntry* e = m_Model.Catalog().Find(t.id, false)) picture(*e, c.x, c.y, refused);
            else fill(c, IM_COL32(255, 60, 40, 120));
        }
        if (refused) tooltip(edit.message);
    };
    auto rectangle = [&](glm::ivec2 low, glm::ivec2 high, bool filled) {
        if (filled) draw->AddRectFilled(corner(low.x, low.y), corner(high.x + 1, high.y + 1), IM_COL32(255, 150, 0, 40));
        draw->AddRect(corner(low.x, low.y), corner(high.x + 1, high.y + 1), IM_COL32(0, 0, 0, 200), 0, 0, 4.0f);
        draw->AddRect(corner(low.x, low.y), corner(high.x + 1, high.y + 1), IM_COL32(255, 150, 0, 255), 0, 0, 2.0f);
    };

    if (m_Drag) {   // a palette entry on its way to a cell
        if (!onMap) return;
        if (m_Drag->second) {
            if (const auto art = m_Panel.Art(m_Model, m_Drag->first, true); art.id != 0)
                draw->AddImage(reinterpret_cast<ImTextureID>(static_cast<intptr_t>(art.id)), corner(x, y), corner(x + 1, y + 1));
        } else if (const CatalogEntry* e = m_Model.Catalog().Find(m_Drag->first, false)) {
            ghost(*e, x, y, MapEditor::Place(scene, m_Model.Catalog(), e->id, x, y));
        }
        draw->AddRect(corner(x, y), corner(x + 1, y + 1), IM_COL32(255, 216, 0, 255), 0, 0, 2.0f);
        return;
    }

    glm::ivec2 low, high;
    if (m_Panel.CurrentTool() == MapEditPanel::Tool::SELECT && m_Panel.Rubber() && m_Panel.Rect(low, high)) {
        rectangle(low, high, true);   // being dragged out: what it holds is selected when the button is let go
        const size_t n = MapEditor::InRect(scene, low, high).size();
        ImGui::SetTooltip("%d,%d to %d,%d: %d thing%s", low.x, low.y, high.x, high.y, static_cast<int>(n), n == 1 ? "" : "s");
        return;
    }
    if (m_Panel.CurrentTool() == MapEditPanel::Tool::SELECT && !m_Panel.Group().empty()) {
        const auto& group = m_Panel.Group();
        if (m_Panel.MovingGroup()) {
            const MapEdit edit = MapEditor::MoveMany(scene, m_Model.Catalog(), group, m_Panel.GroupBy(), m_Panel.WithWalls());
            std::vector<CellChange> things;
            for (const auto& c : group) things.push_back({c.x, c.y, MapGrid::CellAt(scene.props, c.x, c.y, -1)});
            ghosts(things, m_Panel.GroupBy(), edit);
        } else {
            for (const auto& c : group) {
                if (MapGrid::CellAt(scene.props, c.x, c.y, -1) == GameConfig::PROP_INVISIBLE_WALL) fill(c, IM_COL32(255, 150, 0, 110));
                else DrawFootprint(originX, originY, MapEditor::FootprintIn(scene, c.x, c.y), true);
            }
            if (onMap && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", m_Model.HoverText(x, y).c_str());
        }
        if (m_Panel.Rect(low, high)) rectangle(low, high, false);
    } else if (m_Panel.CurrentTool() == MapEditPanel::Tool::SELECT) {
        const glm::ivec2 selected = m_Panel.Selected();
        if (m_Panel.Moving()) {
            const glm::ivec2 to = m_Panel.MoveTo();
            const MapEdit edit = MapEditor::Move(scene, m_Model.Catalog(), selected, to, m_Panel.WithWalls());
            const int id = MapGrid::CellAt(scene.props, selected.x, selected.y, -1);
            if (const CatalogEntry* e = m_Model.Catalog().Find(id, false)) ghost(*e, to.x, to.y, edit);
            else if (edit.cells.empty()) ImGui::SetTooltip("%s", edit.message.c_str());
            draw->AddRect(corner(to.x, to.y), corner(to.x + 1, to.y + 1), IM_COL32(255, 216, 0, 255), 0, 0, 2.0f);
            return;
        }
        DrawFootprint(originX, originY, MapEditor::FootprintIn(scene, selected.x, selected.y));
        for (const auto& c : MapEditor::WallsUnder(scene, selected.x, selected.y).own) fill(c, IM_COL32(255, 150, 0, 110));
        if (onMap && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", m_Model.HoverText(x, y).c_str());
    } else if (m_Panel.CurrentTool() == MapEditPanel::Tool::GROUND) {
        // The tile on the cells of the stroke and under the mouse, as it will be drawn.
        std::vector<glm::ivec2> cells = m_Panel.Stroke();
        if (m_Panel.Tile() >= MapEditor::NO_TILE) cells.push_back({x, y});
        const CatalogEntry* tile = m_Model.Catalog().Find(m_Panel.Tile(), true);
        const auto art = m_Panel.Art(m_Model, m_Panel.Tile(), true);
        const bool outside = tile && ImGui::IsItemHovered() && std::any_of(cells.begin(), cells.end(), [&](glm::ivec2 c) {
            return c.x < 0 || c.y < 0 || c.x >= scene.w || c.y >= scene.h;
        });
        const MapEdit edit = outside ? MapEditor::PaintGround(scene, m_Model.Catalog(), tile->id, cells, m_Model.NamedBy()) : MapEdit{};
        for (const auto& c : cells) {
            if (!edit.grow.Any() && (c.x < 0 || c.y < 0 || c.x >= scene.w || c.y >= scene.h)) continue;
            if (art.id == 0) fill(c, IM_COL32(0, 0, 0, 200));
            else draw->AddImage(reinterpret_cast<ImTextureID>(static_cast<intptr_t>(art.id)), corner(c.x, c.y), corner(c.x + 1, c.y + 1));
            if (tile && !tile->walkable) fill(c, IM_COL32(255, 60, 40, 70));
        }
        if (edit.grow.Any()) {   // how big the map will be
            const Margins& g = edit.grow;
            draw->AddRect(corner(-g.left, -g.top), corner(scene.w + g.right, scene.h + g.bottom), IM_COL32(60, 255, 130, 255), 0, 0, 2.0f);
            ImGui::SetTooltip("makes the map %d x %d cells", scene.w + g.left + g.right, scene.h + g.top + g.bottom);
        } else if (outside) {
            if (ImGui::BeginTooltip()) {
                ImGui::PushTextWrapPos(380.0f);
                ImGui::TextUnformatted(edit.message.c_str());
                ImGui::PopTextWrapPos();
                ImGui::EndTooltip();
            }
        }
    } else if (m_Panel.CurrentTool() == MapEditPanel::Tool::WARP) {
        const bool landing = !m_Model.WarpFrom().map.empty() && m_Panel.LandingOnly();
        if (onMap && ImGui::IsItemHovered()) {
            const WarpEnd end = m_Model.WarpEndAt({x, y}, landing);
            if (!end.problem.empty()) ImGui::SetTooltip("%s", end.problem.c_str());
            else {
                if (end.door.x >= 0) fill(end.door, IM_COL32(60, 120, 255, 150));
                fill(end.stand, IM_COL32(60, 255, 130, 130));
                ImGui::SetTooltip("%s", landing ? "the player lands here" : end.newDoor ? "a new door (blue); the player stands on green" : "this door (blue); the player stands on green");
            }
        }
        if (m_Model.WarpFrom().map == scene.map) fill(m_Model.WarpFrom().stand, IM_COL32(255, 216, 0, 130));
    } else if (m_Panel.CurrentTool() == MapEditPanel::Tool::ZONE) {
        DrawZoneTool(originX, originY, x, y);
    } else if (m_Panel.CurrentTool() == MapEditPanel::Tool::WALLS) {
        for (const auto& c : m_Panel.Stroke())
            if (c.x >= 0 && c.y >= 0 && c.x < scene.w && c.y < scene.h) fill(c, IM_COL32(255, 60, 40, 130));
    } else if (m_Panel.Pasting()) {
        if (onMap) {   // what was copied, its top-left corner on the mouse
            const MapEditor::Clip& clip = m_Panel.Clipboard();
            ghosts(clip.cells, {x, y}, MapEditor::Stamp(scene, m_Model.Catalog(), clip, {x, y}));
            draw->AddRect(corner(x, y), corner(x + clip.w, y + clip.h), IM_COL32(255, 216, 0, 200), 0, 0, 1.5f);
        }
    } else if (const CatalogEntry* e = m_Model.Catalog().Find(m_Panel.Prop(), false); e && onMap) {
        ghost(*e, x, y, MapEditor::Place(scene, m_Model.Catalog(), e->id, x, y));
    }
    if (onMap) draw->AddRect(corner(x, y), corner(x + 1, y + 1), IM_COL32(255, 216, 0, 255), 0, 0, 2.0f);
}

void MapViewer::DrawZoneTool(float originX, float originY, int x, int y) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const Scene& scene = m_Model.CurrentScene();
    const auto zero = MapPreview::CellToPixel(scene, m_Model.options, 0, 0);
    const float pitch = GameConfig::EFFECTIVE_TILE_SIZE / GameConfig::SCALE * static_cast<float>(m_Model.options.scale);
    auto corner = [&](int cx, int cy) {
        return ImVec2(originX + (static_cast<float>(zero.x) + static_cast<float>(cx) * pitch) * m_Zoom,
                      originY + (static_cast<float>(zero.y) + static_cast<float>(cy) * pitch) * m_Zoom);
    };
    const ImU32 PINK = IM_COL32(255, 128, 255, 255), SHADOW = IM_COL32(0, 0, 0, 200);
    auto box = [&](const Zone& z, ImU32 fill) {
        const ImVec2 a = corner(z.x, z.y), b = corner(z.x + z.w, z.y + z.h);
        draw->AddRectFilled(a, b, fill);
        draw->AddRect(a, b, SHADOW, 0, 0, 4.0f);
        draw->AddRect(a, b, PINK, 0, 0, 2.0f);
        return std::pair{a, b};
    };
    Zone dragged;
    bool drawing = false;
    if (m_Panel.ZoneDrag(m_Model, dragged, drawing)) {   // a new zone, or the selected one where it would go
        box(dragged, IM_COL32(255, 128, 255, 60));
        ImGui::SetTooltip("%s%d x %d cells at %d,%d", drawing ? "a new zone: " : "", dragged.w, dragged.h, dragged.x, dragged.y);
        return;
    }
    const Zone* selected = m_Panel.FindZone(m_Model);
    if (selected) {   // with handles on its corners and the middles of its edges
        const auto [a, b] = box(*selected, IM_COL32(255, 128, 255, 35));
        const float r = 4.0f;
        const float xs[] = {a.x, (a.x + b.x) / 2, b.x}, ys[] = {a.y, (a.y + b.y) / 2, b.y};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) {
                if (i == 1 && j == 1) continue;
                draw->AddRectFilled(ImVec2(xs[i] - r - 1, ys[j] - r - 1), ImVec2(xs[i] + r + 1, ys[j] + r + 1), SHADOW);
                draw->AddRectFilled(ImVec2(xs[i] - r, ys[j] - r), ImVec2(xs[i] + r, ys[j] + r), PINK);
            }
    }
    if (!ImGui::IsItemHovered() && x < 0) return;
    // What a press here would do, and the pointer to say so.
    const int grip = selected ? ZoneEditor::GripAt(*selected, m_Panel.at) : ZoneEditor::NONE;
    using G = ZoneEditor::Grip;
    if (ImGui::IsItemHovered() && grip != G::NONE) {
        const bool h = grip & (G::LEFT | G::RIGHT), v = grip & (G::TOP | G::BOTTOM);
        ImGui::SetMouseCursor(grip == G::MOVE ? ImGuiMouseCursor_ResizeAll
                              : h && v        ? (((grip & G::LEFT) != 0) == ((grip & G::TOP) != 0) ? ImGuiMouseCursor_ResizeNWSE
                                                                                                   : ImGuiMouseCursor_ResizeNESW)
                              : h             ? ImGuiMouseCursor_ResizeEW
                                              : ImGuiMouseCursor_ResizeNS);
    }
    const bool onMap = x >= 0 && y >= 0 && x < scene.w && y < scene.h;
    const Zone* there = onMap ? ZoneEditor::At(scene.zones, scene.map, {x, y}) : nullptr;
    if (selected && grip != G::NONE) {
        std::string text = selected->id + ": " + ZoneEditor::Where(*selected) + "\n" +
                           ZoneEditor::UsedByText(m_Panel.SelectedZoneUsers(m_Model));
        text += grip == G::MOVE ? "\ndrag to move it" : "\ndrag to resize it";
        ImGui::SetTooltip("%s", text.c_str());
    } else if (there) {
        draw->AddRect(corner(there->x, there->y), corner(there->x + there->w, there->y + there->h), PINK, 0, 0, 1.5f);
        ImGui::SetTooltip("%s: %s\nclick to select it", there->id.c_str(), ZoneEditor::Where(*there).c_str());
    } else if (onMap) {
        ImGui::SetTooltip("drag over cells to make a zone");
    }
}

void MapViewer::DrawPointer(float originX, float originY, int x, int y) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    DrawFootprint(originX, originY, m_Model.FootprintAt(x, y));
    const auto p = MapPreview::CellToPixel(m_Model.CurrentScene(), m_Model.options, x, y);
    const float cell = GameConfig::EFFECTIVE_TILE_SIZE / GameConfig::SCALE * static_cast<float>(m_Model.options.scale) * m_Zoom;
    const ImVec2 at(originX + static_cast<float>(p.x) * m_Zoom, originY + static_cast<float>(p.y) * m_Zoom);
    draw->AddRect(at, ImVec2(at.x + cell, at.y + cell), IM_COL32(255, 216, 0, 255), 0, 0, 2.0f);
    if (!m_Model.showCamera) return;
    const auto view = MapPreview::CameraView(m_Model.CurrentScene(), m_Model.options, x, y);
    const ImVec2 a(originX + static_cast<float>(view.x) * m_Zoom, originY + static_cast<float>(view.y) * m_Zoom);
    const ImVec2 b(a.x + static_cast<float>(view.w) * m_Zoom, a.y + static_cast<float>(view.h) * m_Zoom);
    draw->AddRect(a, b, IM_COL32(0, 0, 0, 255), 0, 0, 5.0f);
    draw->AddRect(a, b, IM_COL32_WHITE, 0, 0, 2.5f);
}

void MapViewer::DrawProblems() {
    const auto& problems = m_Model.Problems();
    const auto errors = std::count_if(problems.begin(), problems.end(), [](const Diagnostic& d) { return d.error; });
    ImGui::BeginChild("problems", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::Text("Problems: %d error(s), %d warning(s)", static_cast<int>(errors),
                static_cast<int>(problems.size()) - static_cast<int>(errors));
    const std::string cwd = std::filesystem::current_path().generic_u8string();
    if (m_Model.simple && m_PlainGeneration != m_Model.Generation()) {   // worded once per picture
        m_PlainGeneration = m_Model.Generation();
        m_Plain.clear();
        for (const Diagnostic& d : problems)
            m_Plain.push_back((d.x >= 0 ? "at " + std::to_string(d.x) + "," + std::to_string(d.y) + ": " : std::string()) +
                              m_Model.Plain(d));
    }
    for (size_t i = 0; i < problems.size(); ++i) {
        const Diagnostic& d = problems[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::PushStyleColor(ImGuiCol_Text, d.error ? ERROR_RED : WARNING_YELLOW);
        const std::string text = m_Model.simple && i < m_Plain.size() ? m_Plain[i] : d.Format(cwd);
        if (ImGui::Selectable(text.c_str(), d.x >= 0 && d.x == m_MarkedX && d.y == m_MarkedY) && d.x >= 0)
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

void MapViewer::Frame(glm::ivec2 low, glm::ivec2 high) {
    const Scene& scene = m_Model.CurrentScene();
    if (low == glm::ivec2(0, 0) && high == glm::ivec2(scene.w - 1, scene.h - 1)) {
        m_Fit = true;   // the whole map
        return;
    }
    m_FrameLow = low;
    m_FrameHigh = high;
}

void MapViewer::DrawProblemMarks(float originX, float originY) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const Scene& scene = m_Model.CurrentScene();
    const auto zero = MapPreview::CellToPixel(scene, m_Model.options, 0, 0);
    const float pitch = GameConfig::EFFECTIVE_TILE_SIZE / GameConfig::SCALE * static_cast<float>(m_Model.options.scale) * m_Zoom;
    for (const bool errors : {false, true})   // red over yellow
        for (const auto& d : m_Model.Problems()) {
            if (d.error != errors || d.x < 0 || d.y < 0 || d.x >= scene.w || d.y >= scene.h) continue;
            const ImVec2 a(originX + static_cast<float>(zero.x) * m_Zoom + static_cast<float>(d.x) * pitch,
                           originY + static_cast<float>(zero.y) * m_Zoom + static_cast<float>(d.y) * pitch);
            const ImVec2 b(a.x + pitch, a.y + pitch);
            const ImU32 colour = d.error ? IM_COL32(255, 70, 60, 255) : IM_COL32(255, 210, 60, 255);
            const float corner = std::max(pitch * 0.4f, 7.0f);
            draw->AddRect(a, b, colour, 0, 0, 1.5f);
            draw->AddTriangleFilled(ImVec2(b.x - corner, a.y), ImVec2(b.x, a.y), ImVec2(b.x, a.y + corner), colour);
        }
}

void MapViewer::DrawStartMark(float originX, float originY) {
    const glm::ivec2 at = m_Model.StartHere();
    const Scene& scene = m_Model.CurrentScene();
    if (at.x < 0 || at.y < 0 || at.x >= scene.w || at.y >= scene.h) return;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const auto p = MapPreview::CellToPixel(scene, m_Model.options, at.x, at.y);
    const float cell = GameConfig::EFFECTIVE_TILE_SIZE / GameConfig::SCALE * static_cast<float>(m_Model.options.scale) * m_Zoom;
    const ImVec2 a(originX + static_cast<float>(p.x) * m_Zoom, originY + static_cast<float>(p.y) * m_Zoom), b(a.x + cell, a.y + cell);
    const ImU32 GREEN = IM_COL32(90, 220, 120, 255), DARK = IM_COL32(0, 0, 0, 220);
    draw->AddRect(a, b, DARK, 0, 0, 4.0f);
    draw->AddRect(a, b, GREEN, 0, 0, 2.0f);
    // The tag stands on the cell, as wide as its word however small the cell is.
    const ImVec2 word = ImGui::CalcTextSize("start");
    const float left = std::round((a.x + b.x - word.x) / 2), top = std::round(a.y - word.y - 3);
    draw->AddRectFilled(ImVec2(left - 4, top - 1), ImVec2(left + word.x + 4, a.y + 1), DARK, 2.0f);
    draw->AddRectFilled(ImVec2(left - 3, top), ImVec2(left + word.x + 3, a.y), GREEN, 2.0f);
    draw->AddText(ImVec2(left, top + 1), IM_COL32(0, 0, 0, 255), "start");
}

void MapViewer::DrawGuide() {
    const auto cards = EditorKeys::Guide();
    constexpr const char* TITLE = "Welcome to the studio";
    if (m_GuideWanted) {
        ImGui::OpenPopup(TITLE);
        m_GuideWanted = false;
    }
    if (m_Guide < 0 || m_Guide >= static_cast<int>(cards.size())) return;
    const ImGuiViewport* view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(view->WorkPos.x + view->WorkSize.x / 2, view->WorkPos.y + view->WorkSize.y / 2),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(540, 0));
    bool open = true;
    bool done = false;
    if (ImGui::BeginPopupModal(TITLE, &open, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        const auto& card = cards[static_cast<size_t>(m_Guide)];
        ImGui::TextColored(WARNING_YELLOW, "%s", card.title.c_str());
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted(card.text.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextDisabled("%d of %d. Help > Show the guide shows it again.", m_Guide + 1, static_cast<int>(cards.size()));
        ImGui::BeginDisabled(m_Guide == 0);
        if (ImGui::Button("Back")) --m_Guide;
        ImGui::EndDisabled();
        ImGui::SameLine();
        const bool last = m_Guide + 1 == static_cast<int>(cards.size());
        if (ImGui::Button(last ? "Start" : "Next")) {
            if (last) done = true;
            else ++m_Guide;
        }
        ImGui::SameLine();
        if (!last && ImGui::Button("Skip")) done = true;
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) done = true;
        if (done) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (done || !open) {   // seen: it doesn't open by itself again
        m_Guide = -1;
        m_Shell.Remember("guide", "seen");
    }
}

void MapViewer::DrawKeys() {
    if (!m_KeysOpen) return;
    ImGui::SetNextWindowSize(ImVec2(620, 0), ImGuiCond_Appearing);
    if (ImGui::Begin("Keys", &m_KeysOpen, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse)) {
        ImGui::PushTextWrapPos(0);
        ImGui::TextDisabled("While EDIT is on, unless the Story panel has the keyboard (it has keys of its own) "
                            "or a box is being typed in:");
        ImGui::PopTextWrapPos();
        if (ImGui::BeginTable("keys", 2, ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("key", ImGuiTableColumnFlags_WidthFixed, 120);
            ImGui::TableSetupColumn("what");
            for (const auto& s : EditorKeys::Table()) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(EditorKeys::Written(s).c_str());
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", s.what.c_str());
            }
            ImGui::EndTable();
        }
    }
    ImGui::End();
}

int RunMapViewer(const std::string& target, const MapViewer::Shot& shot, bool edit, bool editCopy) {
    if (!shot.form.empty() && (shot.form != "game" || !GameFile::Exists(ResourcePaths::Root()))) {
        std::cerr << "map-view: --form " << shot.form
                  << (shot.form != "game" ? ": the only form here is game" : ": this game has no game.json; its title is in its code") << std::endl;
        return 2;
    }
    const auto names = ContentTools::MapNames();
    if (target.empty()) {   // whatever is wrong with game.json is said under Problems
        std::vector<std::string> ignored;
        const std::string first = GameEditor::MapToOpen(GameFile::Load(ResourcePaths::Root(), ignored).start, names);
        if (!first.empty()) return MapViewer().Run(first, shot, edit, editCopy, false);
        std::cerr << "map-view: this game has no maps yet (maps/ in " << ResourcePaths::Root() << ")" << std::endl;
        return 1;
    }
    const std::string map = ContentTools::MapTargetName(target, names);
    if (map.empty() || map.rfind("GENERATED_", 0) == 0) {
        std::cerr << "map-view: "
                  << (map.empty() ? ContentTools::NotAMap(target, names) : map + " is made by MapGenerator when you enter it")
                  << std::endl;
        return 2;
    }
    return MapViewer().Run(map, shot, edit, editCopy);
}
