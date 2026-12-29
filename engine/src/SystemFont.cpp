#include "SystemFont.hpp"

#include "pch.hpp"   // ImGui
#include <imgui_internal.h>   // ImTextCharFromUtf8

#include <cstdlib>
#include <filesystem>
#include <vector>

namespace {

// The first is the text's; the others fill in what it lacks (big files, so only if it lacks something).
std::vector<std::string> Fonts(bool all) {
#ifdef _WIN32
    const char* windows = std::getenv("WINDIR");
    const std::string folder = std::string(windows ? windows : "C:/Windows") + "/Fonts/";
    const std::vector<std::string> names = {"segoeui.ttf", "msjh.ttc", "msyh.ttc", "YuGothM.ttc", "malgun.ttf", "seguisym.ttf"};
#else
    const std::string folder = "/usr/share/fonts/";
    const std::vector<std::string> names = {"truetype/dejavu/DejaVuSans.ttf",        "dejavu-sans-fonts/DejaVuSans.ttf",
                                            "TTF/DejaVuSans.ttf",                    "truetype/noto/NotoSans-Regular.ttf",
                                            "truetype/liberation/LiberationSans-Regular.ttf",
                                            "opentype/noto/NotoSansCJK-Regular.ttc", "noto-cjk/NotoSansCJK-Regular.ttc",
                                            "google-noto-cjk/NotoSansCJK-Regular.ttc", "truetype/wqy/wqy-microhei.ttc"};
#endif
    std::vector<std::string> found;
    std::error_code ec;
    for (const auto& name : names)
        if (std::filesystem::exists(std::filesystem::u8path(folder + name), ec) && (all || found.empty())) found.push_back(folder + name);
    return found;
}

}  // namespace

ImFont* SystemFont::Make(float size, const ImWchar* ranges) {
    ImGuiIO& io = ImGui::GetIO();
    ImFont* font = nullptr;
    for (const auto& file : Fonts(!m_Letters.empty())) {
        ImFontConfig config;
        config.MergeMode = font != nullptr;
        config.OversampleH = 2;
        ImFont* added = io.Fonts->AddFontFromFileTTF(file.c_str(), size, &config, ranges);
        if (!font) font = added;
    }
    return font ? font : io.Fonts->AddFontDefault();
}

void SystemFont::Prepare(const std::string& shown, float text, float heading) {
    bool more = m_Text == nullptr;
    for (const char *at = shown.c_str(), *end = at + shown.size(); at < end;) {
        unsigned int letter = 0;
        const int bytes = ImTextCharFromUtf8(&letter, at, end);
        at += bytes > 0 ? bytes : 1;
        if (letter >= 0x0500 && letter <= IM_UNICODE_CODEPOINT_MAX && letter != IM_UNICODE_CODEPOINT_INVALID)
            more |= m_Letters.insert(letter).second;
    }
    if (!more) return;
    ImGuiIO& io = ImGui::GetIO();
    static ImVector<ImWchar> ranges;   // ImGui reads it when the picture is made
    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
    static const ImWchar others[] = {0x0100, 0x024F, 0x0370, 0x03FF, 0x0400, 0x04FF, 0x2010, 0x2026, 0};   // Latin, Greek, Cyrillic, dashes
    builder.AddRanges(others);
    for (const unsigned int letter : m_Letters) builder.AddChar(static_cast<ImWchar>(letter));
    ranges.clear();
    builder.BuildRanges(&ranges);

    const bool drawn = io.Fonts->IsBuilt();
    io.Fonts->Clear();
    m_Text = Make(text, ranges.Data);
    m_Heading = Make(heading, ranges.Data);
    io.FontDefault = m_Text;
    io.Fonts->Build();
    if (drawn) ImGui_ImplOpenGL3_DestroyFontsTexture();
    ImGui_ImplOpenGL3_CreateFontsTexture();
}
