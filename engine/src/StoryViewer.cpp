#include "StoryViewer.hpp"

#include "Core/Context.hpp"
#include "EditorContext.hpp"
#include "ResourcePaths.hpp"
#include "StoryPanel.hpp"
#include "SystemFont.hpp"
#include "ToolWindow.hpp"
#include "pch.hpp"   // SDL, GLEW, ImGui

#include <iostream>

int StoryViewer::Run(const Shot& shot) {
    const bool hidden = !shot.file.empty();
    const auto context = Core::Context::GetInstance();   // the window and ImGui
    SDL_Window* window = ToolWindow::Prepare(hidden);
    if (!window) {
        std::cerr << "story-view: can't open a window" << std::endl;
        return 1;
    }
    if (shot.width > 0) SDL_SetWindowSize(window, shot.width, shot.height);
    StoryPanel panel(ResourcePaths::Root());
    if (!shot.select.empty() && !panel.Select(shot.select)) {
        std::cerr << "story-view: nothing in the story is called " << shot.select << std::endl;
        return 2;
    }
    panel.AllowBuildCopy(shot.editCopy);
    panel.SetEditing(shot.edit);
    if (!shot.form.empty() && !panel.OpenForm(shot.form)) {
        const std::string why = panel.WhyNotEditable();
        std::cerr << "story-view: --form " << shot.form << ": "
                  << (why.empty() ? "no such form, or nothing selected it is for" : "can't change the story here: " + why)
                  << std::endl;
        return 2;
    }
    SDL_SetWindowTitle(window, ("Story: " + panel.GameTitle()).c_str());
    EditorContext editor;   // no map here
    editor.simple = shot.simple;
    editor.root = ResourcePaths::Root();

    SystemFont letters;   // those ImGui's font and the blocks' lack
    std::string shown = ToolWindow::DataText(editor.root);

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
                if (event.type == SDL_TEXTINPUT) shown += event.text.text;
            } while (SDL_PollEvent(&event) != 0);
        }
        if (quit) break;
        if (!hidden && panel.Poll()) {
            shown += ToolWindow::DataText(editor.root);
            framesToDraw = 4;
        }
        if (!hidden && framesToDraw-- <= 0) {
            framesToDraw = 0;
            continue;
        }
        if (!shown.empty()) letters.Add(shown);
        shown.clear();
        context->Setup();
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->Pos);
        ImGui::SetNextWindowSize(viewport->Size);
        ImGui::Begin("story view", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus);
        panel.Draw(editor);
        ImGui::End();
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

int RunStoryViewer(const StoryViewer::Shot& shot) { return StoryViewer().Run(shot); }
