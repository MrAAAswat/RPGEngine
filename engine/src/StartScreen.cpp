#include "StartScreen.hpp"

#include "Core/Context.hpp"
#include "FolderDialog.hpp"
#include "GameFolder.hpp"
#include "GameWindow.hpp"
#include "ProcessLauncher.hpp"
#include "ResourcePaths.hpp"
#include "StartScreenModel.hpp"
#include "SystemFont.hpp"
#include "ToolWindow.hpp"
#include "pch.hpp"   // SDL, GLEW, ImGui

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <iostream>
#include <random>

namespace {

constexpr float TEXT = 20.0f, HEADING = 30.0f;
constexpr float MARGIN = 28.0f;
constexpr float LONGEST_LINE = 900.0f;   // the page doesn't grow wider than this

// One accent, for the one thing to do first; red only for what went wrong.
const ImVec4 PAGE(0.11f, 0.115f, 0.13f, 1.0f), PANEL(0.155f, 0.165f, 0.185f, 1.0f);
const ImVec4 INK(0.93f, 0.93f, 0.91f, 1.0f), DIM(0.66f, 0.68f, 0.71f, 1.0f);
const ImVec4 ACCENT(0.98f, 0.76f, 0.36f, 1.0f), ON_ACCENT(0.12f, 0.10f, 0.06f, 1.0f);
const ImVec4 BAD(1.0f, 0.55f, 0.50f, 1.0f);

unsigned Random() { return std::random_device{}(); }

ImVec4 Lighter(const ImVec4& c, float by) { return {c.x + by, c.y + by, c.z + by, c.w}; }

bool MainButton(const char* label) {
    ImGui::PushStyleColor(ImGuiCol_Button, ACCENT);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Lighter(ACCENT, 0.06f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, Lighter(ACCENT, -0.10f));
    ImGui::PushStyleColor(ImGuiCol_Text, ON_ACCENT);
    const bool pressed = ImGui::Button(label);
    ImGui::PopStyleColor(4);
    return pressed;
}

using ToolWindow::Input;

void Dim(const std::string& text) {
    ImGui::PushStyleColor(ImGuiCol_Text, DIM);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopStyleColor();
}

void Wrapped(const std::string& text, const ImVec4& color) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

// The end of a path that fits in `width`, or the start of a title: whole characters, "..." for the rest.
std::string Fit(const std::string& text, float width, bool keepEnd) {
    if (ImGui::CalcTextSize(text.c_str()).x <= width) return text;
    std::string kept = text;
    const auto inside = [](char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; };
    while (!kept.empty() && ImGui::CalcTextSize((kept + "...").c_str()).x > width) {
        if (keepEnd) {
            do kept.erase(0, 1);
            while (!kept.empty() && inside(kept[0]));
        } else {
            while (inside(kept.back())) kept.pop_back();
            kept.pop_back();
        }
    }
    return keepEnd ? "..." + kept : kept + "...";
}

// How much bigger than on an ordinary screen things are drawn: what Windows is set to on the window's
// screen (125%, ...). Elsewhere the system enlarges the window itself, or SDL can't say.
float s_Scale = 1.0f;

float ScaleOf(SDL_Window* window) {
#ifdef _WIN32
    float dpi = 0;
    if (SDL_GetDisplayDPI(SDL_GetWindowDisplayIndex(window), nullptr, &dpi, nullptr) == 0 && dpi > 0) return std::clamp(dpi / 96.0f, 1.0f, 4.0f);
#else
    (void)window;
#endif
    return 1.0f;
}

void Style() {
    ImGui::GetStyle() = ImGuiStyle();
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.FramePadding = {14, 8};
    style.ItemSpacing = {10, 10};
    style.FrameRounding = 5;
    style.ChildRounding = 7;
    style.PopupRounding = 5;
    style.WindowPadding = {MARGIN, 22};
    style.WindowBorderSize = 0;
    style.ScrollbarSize = 14;
    ImVec4* color = style.Colors;
    color[ImGuiCol_Text] = INK;
    color[ImGuiCol_WindowBg] = PAGE;
    color[ImGuiCol_ChildBg] = {0, 0, 0, 0};
    color[ImGuiCol_PopupBg] = PANEL;
    color[ImGuiCol_Button] = {0.25f, 0.27f, 0.31f, 1.0f};
    color[ImGuiCol_ButtonHovered] = {0.33f, 0.35f, 0.40f, 1.0f};
    color[ImGuiCol_ButtonActive] = {0.20f, 0.22f, 0.25f, 1.0f};
    color[ImGuiCol_FrameBg] = {0.08f, 0.085f, 0.10f, 1.0f};
    color[ImGuiCol_NavHighlight] = ACCENT;
    color[ImGuiCol_Separator] = {0.27f, 0.29f, 0.33f, 1.0f};
    style.ScaleAllSizes(s_Scale);
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;   // Tab, arrows, Space, Enter
}

class StartScreen {
public:
    StartScreen(StartScreenModel model, SDL_Window* window) : m_Model(std::move(model)), m_Window(window) {}
    StartScreenModel& Model() { return m_Model; }
    // Everything the next frame can show, for its letters.
    std::string Shown() const;
    void Draw();

private:
    void DrawNew();
    void DrawExport();
    void DrawMessage();
    void DrawGames();
    void DrawGame(const RecentGame& game);
    // A box for a folder and, where the system has a window for it, Browse...
    void FolderBox(const char* label, std::string& folder, const char* title);
    bool BeginPanel(const char* id);

    StartScreenModel m_Model;
    SDL_Window* m_Window;
    StartScreenModel::Form m_Was = StartScreenModel::Form::NONE;
    bool m_WasBusy = false;
    std::string m_Typed;            // the path in the popup without a system window
    std::function<void()> m_Then;   // what a button asked for, done after the frame: it may change the list
};

std::string StartScreen::Shown() const {
    std::string all = m_Model.title + m_Model.place + m_Model.exportTo + m_Typed + m_Model.Said().text + m_Model.Said().folder;
    for (const auto& line : m_Model.Said().lines) all += line;
    for (const auto& game : m_Model.Games()) all += game.folder + game.title + game.problem;
    return all;
}

bool StartScreen::BeginPanel(const char* id) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, PANEL);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20 * s_Scale, 16 * s_Scale));
    const bool open = ImGui::BeginChild(id, ImVec2(0, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    return open;
}

void StartScreen::FolderBox(const char* label, std::string& folder, const char* title) {
    ImGui::TextUnformatted(label);
    const bool browse = FolderDialog::Available();
    ImGui::PushID(label);
    ImGui::SetNextItemWidth(browse ? -ToolWindow::ButtonWidth("Browse...") - ImGui::GetStyle().ItemSpacing.x : -1.0f);
    Input("##folder", folder);
    if (browse) {
        ImGui::SameLine();
        if (ImGui::Button("Browse..."))
            m_Then = [this, &folder, title] {
                if (const std::string chosen = FolderDialog::Choose(m_Window, title, folder); !chosen.empty()) folder = chosen;
            };
    }
    ImGui::PopID();
}

void StartScreen::DrawNew() {
    if (BeginPanel("new")) {
        ImGui::TextUnformatted("What is your game called?");
        ImGui::SetNextItemWidth(-1);
        if (m_Was != StartScreenModel::Form::NEW) ImGui::SetKeyboardFocusHere();
        const bool enter = Input("##title", m_Model.title, ImGuiInputTextFlags_EnterReturnsTrue);
        FolderBox("The folder it goes in", m_Model.place, "The folder your game goes in");
        const std::string problem = m_Model.NewProblem();
        if (problem.empty()) Dim("Makes the folder " + Fit(m_Model.NewFolder(), ImGui::GetContentRegionAvail().x - 170 * s_Scale, true));
        else Wrapped(problem, m_Model.title.empty() ? DIM : BAD);
        ImGui::BeginDisabled(!problem.empty());
        const bool make = MainButton("Make the game");
        ImGui::EndDisabled();
        if ((make || enter) && problem.empty()) m_Then = [this] { m_Model.Make(); };
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) m_Then = [this] { m_Model.Close(); };
    }
    ImGui::EndChild();
}

void StartScreen::DrawExport() {
    if (BeginPanel("export")) {
        ImGui::TextUnformatted(Fit("Export " + m_Model.Exporting().title, ImGui::GetContentRegionAvail().x, false).c_str());
        Wrapped("Makes a folder with your game in it that runs without RPGEngine Studio. Send a friend the whole folder.", DIM);
        ImGui::BeginDisabled(m_Model.Busy());
        FolderBox("Put that folder in", m_Model.exportTo, "Where the exported game goes");
        // The keyboard starts on the main button (the place is usually fine), and again when the check has ended.
        const bool focus = !m_Model.Busy() && (m_WasBusy || m_Was != StartScreenModel::Form::EXPORT);
        m_WasBusy = m_Model.Busy();
        if (m_Model.MayAnyway()) {
            if (ImGui::Button("Export anyway")) m_Then = [this] { m_Model.Export(true); };
            ImGui::SameLine();
            if (focus) ImGui::SetKeyboardFocusHere();
            if (MainButton("Check again and export")) m_Then = [this] { m_Model.Export(false); };
        } else {
            if (focus) ImGui::SetKeyboardFocusHere();
            if (MainButton(m_Model.Busy() ? "Checking and exporting..." : "Export")) m_Then = [this] { m_Model.Export(false); };
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) m_Then = [this] { m_Model.Close(); };
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
}

void StartScreen::DrawMessage() {
    const auto& said = m_Model.Said();
    if (said.text.empty()) return;
    if (BeginPanel("said")) {
        const float close = ToolWindow::ButtonWidth("OK");
        ImGui::PushStyleColor(ImGuiCol_Text, said.bad ? BAD : INK);
        ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - close - 20 * s_Scale);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(said.text.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::SameLine(ImGui::GetContentRegionMax().x - close);
        if (ImGui::Button("OK")) m_Then = [this] { m_Model.Forget(); };
        constexpr size_t MOST = 5;   // the list of games stays in sight
        for (size_t i = 0; i < std::min(said.lines.size(), MOST); ++i) Wrapped(said.lines[i], INK);
        if (said.lines.size() > MOST)
            Dim("and " + std::to_string(said.lines.size() - MOST) + " more: Edit the game and look at its Problems.");
        if (!said.folder.empty()) {
            Dim(Fit(said.folder, ImGui::GetContentRegionAvail().x, true));
            if (ImGui::Button("Show the folder")) SDL_OpenURL(said.folder.c_str());
        }
    }
    ImGui::EndChild();
}

void StartScreen::DrawGame(const RecentGame& game) {
    ImGui::PushID(game.folder.c_str());
    const std::string folder = game.folder;
    const float gap = ImGui::GetStyle().ItemSpacing.x, line = ImGui::GetTextLineHeightWithSpacing();
    std::vector<std::pair<const char*, std::function<void()>>> buttons;
    if (game.problem.empty())
        buttons = {{"Edit", [this, folder] { m_Model.Edit(folder); }},
                   {"Play", [this, folder] { m_Model.Play(folder); }},
                   {"Export...", [this, folder] { m_Model.AskExport(folder); }},
                   {"More", nullptr}};
    else if (game.canMend)
        buttons = {{"Mend", [this, folder] { m_Model.Mend(folder); }}, {"Take off the list", [this, folder] { m_Model.TakeOff(folder); }}};
    else
        buttons = {{"Take off the list", [this, folder] { m_Model.TakeOff(folder); }}};
    float width = -gap;
    for (const auto& [label, action] : buttons) width += ToolWindow::ButtonWidth(label) + gap;

    // Title and folder on the left; the buttons beside them, or below in a narrow window.
    const float full = ImGui::GetContentRegionAvail().x - 6 * s_Scale;   // off the scrollbar
    const bool beside = full - width > 260 * s_Scale;
    const float words = beside ? full - width - 24 * s_Scale : full;
    const ImVec2 start = ImGui::GetCursorPos();
    ImGui::BeginGroup();
    ImGui::TextUnformatted(Fit(game.title, words, false).c_str());
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 6 * s_Scale);
    Dim(Fit(game.folder, words, true));
    ImGui::EndGroup();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\n%s", game.title.c_str(), game.folder.c_str());
    ImGui::OpenPopupOnItemClick("more");
    const float below = ImGui::GetCursorPosY();
    if (beside) ImGui::SetCursorPos({start.x + full - width, start.y + (2 * line - 6 * s_Scale - ImGui::GetFrameHeight()) / 2 - 2 * s_Scale});
    ImGui::BeginDisabled(m_Model.Busy());
    for (size_t i = 0; i < buttons.size(); ++i) {
        if (i > 0) ImGui::SameLine();
        if (!ImGui::Button(buttons[i].first)) continue;
        if (buttons[i].second) m_Then = buttons[i].second;
        else ImGui::OpenPopup("more");
    }
    ImGui::EndDisabled();
    if (ImGui::BeginPopup("more")) {
        if (ImGui::MenuItem("Show the folder")) SDL_OpenURL(folder.c_str());
        if (ImGui::MenuItem("Take off the list")) m_Then = [this, folder] { m_Model.TakeOff(folder); };
        ImGui::TextDisabled("Its files stay where they are.");
        ImGui::EndPopup();
    }
    if (beside) ImGui::SetCursorPosY(std::max(below, ImGui::GetCursorPosY()));
    if (!game.problem.empty()) Wrapped("This game " + game.problem + ".", BAD);
    if (game.canMend) Wrapped(game.noFile ? "Mend writes a new one from the game's maps." : "Mend writes a new one from what is left, and keeps the old one in mapview/backup.", DIM);
    if (const std::string other = game.problem.empty() ? m_Model.CopyOf(folder) : ""; !other.empty()) {
        Wrapped("It shares its saves with " + other + ". If this one is the copy, give it saves of its own, so that somebody can play both. (Friends who have this one already would begin again.)", DIM);
        if (ImGui::Button("Give this one saves of its own")) m_Then = [this, folder] { m_Model.OwnSaves(folder); };
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::PopID();
}

void StartScreen::DrawGames() {
    ImGui::Spacing();
    if (m_Model.Games().empty()) {
        Wrapped("Your games will be listed here.", INK);
        Wrapped("New game... makes one that already runs: two rooms, and somebody to talk to. Change it as you like.", DIM);
        return;
    }
    Dim("Your games");
    ImGui::Separator();
    if (ImGui::BeginChild("games", ImVec2(0, std::max(120.0f * s_Scale, ImGui::GetContentRegionAvail().y)), ImGuiChildFlags_None, ImGuiWindowFlags_NavFlattened)) {
        ImGui::Spacing();
        const std::vector<RecentGame> games = m_Model.Games();
        for (const auto& game : games) DrawGame(game);
    }
    ImGui::EndChild();
}

void StartScreen::Draw() {
    using Form = StartScreenModel::Form;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::Begin("start", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus);
    const float room = ImGui::GetContentRegionAvail().x, width = std::min(room, LONGEST_LINE * s_Scale);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (room - width) / 2);
    if (ImGui::BeginChild("page", ImVec2(width, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NavFlattened)) {
        ImGui::PushFont(ImGui::GetIO().Fonts->Fonts.back());   // SystemFont's heading
        ImGui::TextUnformatted("RPGEngine Studio");
        ImGui::PopFont();
        ImGui::Spacing();
        const Form form = m_Model.Open();
        if (form == Form::NONE) {
            if (MainButton("New game...")) m_Then = [this] { m_Model.AskNew(); };
            ImGui::SameLine();
            if (ImGui::Button("Open a folder..."))
                m_Then = [this] {
                    if (!FolderDialog::Available()) ImGui::OpenPopup("open");
                    else if (const std::string folder = FolderDialog::Choose(m_Window, "Open a game's folder", GameFolder::Documents());
                             !folder.empty())
                        m_Model.OpenFolder(folder);
                };
        } else if (form == Form::NEW) {
            DrawNew();
        } else {
            DrawExport();
        }
        if (form != Form::NONE && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) m_Then = [this] { m_Model.Close(); };
        m_Was = form;
        DrawMessage();
        DrawGames();
    }
    ImGui::EndChild();
    if (m_Then) {
        const auto then = std::move(m_Then);
        m_Then = nullptr;
        then();
    }
    // Without a system window for folders, the path is typed.
    ImGui::SetNextWindowSize(ImVec2(std::min(viewport->Size.x - 40, 620.0f * s_Scale), 0));
    if (ImGui::BeginPopup("open")) {
        ImGui::TextUnformatted("The game's folder (or drop it on this window)");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        const bool enter = Input("##path", m_Typed, ImGuiInputTextFlags_EnterReturnsTrue);
        if ((ImGui::Button("Open") || enter) && !m_Typed.empty()) {
            m_Model.OpenFolder(m_Typed);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::End();
}

StartScreenWork RealWork(const std::string& starter) {
    StartScreenWork work;
    work.documents = [] { return GameFolder::Documents(); };
    work.problem = [](const std::string& folder, const std::string& title) { return GameFolder::Problem(folder, title); };
    work.make = [starter](const std::string& folder, const std::string& title) { return GameFolder::New(starter, folder, title, Random()); };
    work.newSaves = [](const std::string& title) { return GameFolder::NewSaves(title, Random()); };
    work.start = [count = 0](const std::vector<std::string>& args, std::string& error) mutable -> std::unique_ptr<Job> {
        const std::string self = ProcessLauncher::SelfPath();
        if (self.empty()) {
            error = "can't find this program's file";
            return nullptr;
        }
        // A file for each, since several run at once; this Studio's number, since two may be open.
        static const std::string mine = std::to_string(Random() % 100000);
        const std::string log = ResourcePaths::UserDir() + "/logs";
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::u8path(log), ec);
        return ProcessLauncher::Run(self, args, log + "/" + mine + "_" + std::to_string(++count) + ".txt", error);
    };
    return work;
}

// The logs of the runs before, which nothing reads any more. Those of a program still running stay (Windows), or
// are only unlinked (Linux).
void ForgetOldLogs() {
    std::error_code ec;
    const auto old = std::filesystem::file_time_type::clock::now() - std::chrono::hours(24 * 7);
    std::filesystem::directory_iterator file(std::filesystem::u8path(ResourcePaths::UserDir()) / "logs", ec), end;
    for (; !ec && file != end; file.increment(ec)) {
        std::error_code unknown;
        const auto written = file->last_write_time(unknown);
        if (!unknown && written < old) std::filesystem::remove(file->path(), unknown);
    }
}

}  // namespace

int RunStartScreen(const std::string& starter, const StartScreenShot& shot) {
    const bool hidden = !shot.file.empty();
    GameWindow::PrepareDpi();   // before the window
    const auto context = Core::Context::GetInstance();   // the window and ImGui
    SDL_Window* window = ToolWindow::Prepare(hidden);
    if (!window) {
        std::cerr << "RPGEngine Studio can't open a window" << std::endl;
        return 1;
    }
    SDL_SetWindowTitle(window, "RPGEngine Studio");
    if (!hidden) s_Scale = ScaleOf(window);   // a picture is the same on every computer
    SDL_SetWindowSize(window, shot.width > 0 ? shot.width : static_cast<int>(960 * s_Scale),
                      shot.height > 0 ? shot.height : static_cast<int>(640 * s_Scale));
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_GL_SetSwapInterval(1);
    Style();
    if (!hidden) ForgetOldLogs();

    SystemFont font;
    StartScreen screen(StartScreenModel(RecentGames(ResourcePaths::UserFile("studio.json"), false), RealWork(starter)), window);
    StartScreenModel& model = screen.Model();
    model.Refresh();
    while (hidden && model.Looking()) {   // a picture shows the games as they are
        model.Poll();
        SDL_Delay(5);
    }
    if (shot.form == "new") model.AskNew();
    if (shot.form == "export" && !model.Games().empty()) model.AskExport(model.Games()[0].folder);

    int framesToDraw = 4;   // ImGui needs a few frames to settle after a change; then nothing is drawn
    for (int frame = 0;; ++frame) {
        bool quit = false;
        SDL_Event event;
        if (!hidden && SDL_WaitEventTimeout(&event, 50)) {
            framesToDraw = 4;
            do {
                ImGui_ImplSDL2_ProcessEvent(&event);
                quit |= event.type == SDL_QUIT;
                if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) model.Refresh();
                if (event.type == SDL_DROPFILE && event.drop.file) {
                    model.OpenFolder(std::filesystem::u8path(event.drop.file).generic_u8string());
                    SDL_free(event.drop.file);
                }
            } while (SDL_PollEvent(&event) != 0);
        }
        if (quit && model.MayClose()) return 0;   // games and editors that are open go on
        if (model.Poll()) framesToDraw = 4;
        if (!hidden && framesToDraw-- <= 0) {
            framesToDraw = 0;
            continue;
        }
        if (const float scale = hidden ? 1.0f : ScaleOf(window); scale != s_Scale) {   // moved to another screen
            s_Scale = scale;
            Style();
        }
        font.Prepare(screen.Shown(), std::round(TEXT * s_Scale), std::round(HEADING * s_Scale));
        context->Setup();
        screen.Draw();
        ImGui::Render();
        int width = 0, height = 0;
        SDL_GL_GetDrawableSize(window, &width, &height);
        glViewport(0, 0, width, height);
        glClearColor(PAGE.x, PAGE.y, PAGE.z, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (hidden && frame == 4) {
            std::string error;
            if (ToolWindow::SaveFrame(shot.file, error)) return 0;
            std::cerr << "RPGEngine Studio: " << error << std::endl;
            return 1;
        }
        SDL_GL_SwapWindow(window);
    }
}
