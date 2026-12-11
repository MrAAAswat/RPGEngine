#include "App.hpp"
#include "ColorGradePass.hpp"
#include "Core/Context.hpp"
#include "GameInput.hpp"
#include "Playtest.hpp"
#include "ResourcePaths.hpp"

#include <SDL.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>

namespace fs = std::filesystem;

namespace {

void Usage() {
    std::cerr << "usage: RPGEngine [--no-grade] [--script FILE.play [--out DIR] [--hidden]]\n"
                 "  --no-grade  draw without the colour grade in data/display.json\n"
                 "  --script  play the script instead of reading the keyboard (see include/PlayScript.hpp)\n"
                 "  --out     where dumps and report.txt go (default: playtest/<script name>)\n"
                 "  --hidden  hide the window during the run\n";
}

void SetUserDir(const fs::path& dir) {
#ifdef _WIN32
    _putenv_s("RPGENGINE_USER_DIR", dir.u8string().c_str());
#else
    setenv("RPGENGINE_USER_DIR", dir.u8string().c_str(), 1);
#endif
}

// Prepares the run's folders; saves and settings go to <out>/user, starting empty.
bool PrepareOutDir(const fs::path& out) {
    std::error_code ec;
    fs::create_directories(out / "user", ec);
    if (ec) {
        std::cerr << "cannot create " << out.u8string() << ": " << ec.message() << "\n";
        return false;
    }
    for (const auto& entry : fs::directory_iterator(out / "user")) {
        const std::string name = entry.path().filename().u8string();
        if (name == "settings.json" || name.rfind("save_slot_", 0) == 0) fs::remove(entry.path(), ec);
    }
    SetUserDir(fs::absolute(out / "user"));
    return true;
}

void WriteReport(const Playtest& playtest, const fs::path& out, const std::string& scriptFile) {
    std::ofstream report(out / "report.txt");
    for (const auto& line : playtest.Report()) report << line << '\n';
    const std::string summary = playtest.Failures() == 0
                                    ? "PASSED " + scriptFile + " (" + std::to_string(playtest.Frame()) + " frames)"
                                    : "FAILED " + scriptFile + ": " + std::to_string(playtest.Failures()) +
                                          " problem(s), see " + (out / "report.txt").u8string();
    report << summary << '\n';
    std::cout << summary << std::endl;
}

}  // namespace

int main(int argc, char** argv) {
    std::string scriptPath, outArg;
    bool hidden = false, noGrade = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--script" && i + 1 < argc) scriptPath = argv[++i];
        else if (arg == "--out" && i + 1 < argc) outArg = argv[++i];
        else if (arg == "--hidden") hidden = true;
        else if (arg == "--no-grade") noGrade = true;
        else { Usage(); return 2; }
    }

    std::unique_ptr<Playtest> playtest;
    fs::path out;
    if (!scriptPath.empty()) {
        PlayScript script = LoadPlayScript(scriptPath);
        if (!script.errors.empty()) {
            for (const auto& error : script.errors) std::cerr << error << '\n';
            return 2;
        }
        out = outArg.empty() ? fs::path("playtest") / fs::u8path(scriptPath).stem() : fs::u8path(outArg);
        if (!PrepareOutDir(out)) return 2;
        playtest = std::make_unique<Playtest>(std::move(script), out.u8string());
        GameInput::SetSource(playtest.get());
    } else if (!outArg.empty() || hidden) {
        Usage();
        return 2;
    }

    auto context = Core::Context::GetInstance();
    // PTSD shows its window on creation; hide it at once (it may flash).
    // Drawing and screenshots still happen in the hidden window.
    if (hidden) SDL_HideWindow(SDL_GL_GetCurrentWindow());
    Util::Logger::Init();
    Util::Logger::SetLevel(Util::Logger::Level::INFO);
    App app;

    // The whole-screen colour grade (data/display.json), drawn after the game.
    std::vector<std::string> gradeErrors;
    ColorGrade grade = ColorGrade::Load(ResourcePath("/data/display.json"), gradeErrors);
    for (const auto& error : gradeErrors) LOG_ERROR("{}", error);
    if (noGrade) grade.mode = ColorGrade::Mode::NONE;
    ColorGradePass gradePass(grade);
    app.SetColorGradePass(&gradePass);

    while (!context->GetExit()) {
        switch (app.GetCurrentState()) {
            case App::State::START:
                app.Start();
                break;

            case App::State::UPDATE:
            case App::State::DIALOGUE:
            case App::State::START_MENU:
            case App::State::INVENTORY_MENU:
            case App::State::SHOP:
            case App::State::SETTINGS:
            case App::State::TITLE:
                app.Update();
                break;

            case App::State::END:
                app.End();
                context->SetExit(true);
                break;
        }
        gradePass.Apply(static_cast<int>(context->GetWindowWidth()), static_cast<int>(context->GetWindowHeight()));
        // After drawing, before the frame is shown: the script checks this
        // frame and picks the next frame's keys.
        if (playtest && !context->GetExit()) {
            playtest->EndFrame(app.GetPlaytestHost());
            if (playtest->Finished()) context->SetExit(true);
        }
        context->Update();
    }

    if (!playtest) return 0;
    GameInput::SetSource(nullptr);
    WriteReport(*playtest, out, scriptPath);
    if (!playtest->Finished()) {   // the window was closed
        std::cout << "STOPPED before the script ended" << std::endl;
        return 1;
    }
    return playtest->Failures() == 0 ? 0 : 1;
}
