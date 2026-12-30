#include "ToolWindow.hpp"

#include "PngIO.hpp"
#include "SafeFile.hpp"
#include "pch.hpp"   // SDL, GLEW, ImGui

#include <filesystem>

namespace ToolWindow {

SDL_Window* Prepare(bool hidden) {
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    if (!window) return nullptr;
    if (hidden) SDL_HideWindow(window);
    SDL_SetWindowResizable(window, SDL_TRUE);
    SDL_SetWindowMinimumSize(window, 640, 400);
    ImGui::GetIO().IniFilename = nullptr;   // don't leave an imgui.ini in the project
    return window;
}

bool SaveFrame(const std::string& path, std::string& error) {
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
    return PngIO::SavePng(flipped, path, error);
}

void SameLineIfFits(float width, float gap) {
    const float spacing = gap < 0 ? ImGui::GetStyle().ItemSpacing.x : gap;
    const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    if (ImGui::GetItemRectMax().x + spacing + width <= right) ImGui::SameLine(0, spacing);
}

float CheckWidth(const char* label) {
    return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(label, nullptr, true).x;
}

float ButtonWidth(const char* label) {
    return ImGui::CalcTextSize(label, nullptr, true).x + 2 * ImGui::GetStyle().FramePadding.x;
}

bool Input(const char* label, std::string& text, int flags) {
    const auto grow = [](ImGuiInputTextCallbackData* data) {
        if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
            auto* string = static_cast<std::string*>(data->UserData);
            string->resize(static_cast<size_t>(data->BufTextLen));
            data->Buf = string->data();
        }
        return 0;
    };
    return ImGui::InputText(label, text.data(), text.capacity() + 1, flags | ImGuiInputTextFlags_CallbackResize, grow, &text);
}

std::string DataText(const std::string& resources) {
    std::string all;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(std::filesystem::u8path(resources) / "data", ec)) {
        std::string text;
        if (e.path().extension() == ".json" && SafeFile::Read(e.path().generic_u8string(), text)) all += text;
    }
    return all;
}

}  // namespace ToolWindow
