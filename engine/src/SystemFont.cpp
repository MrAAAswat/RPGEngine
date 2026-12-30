#include "SystemFont.hpp"

#include "pch.hpp"   // ImGui
#include <imgui_internal.h>   // ImTextCharFromUtf8

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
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

// Read once: the atlas is made again for each new letter, and these files are big.
std::vector<char>& Bytes(const std::string& file) {
    static std::map<std::string, std::vector<char>> read;
    const auto [it, isNew] = read.try_emplace(file);
    if (isNew) {
        std::ifstream in(std::filesystem::u8path(file), std::ios::binary);
        it->second.assign(std::istreambuf_iterator<char>(in), {});
    }
    return it->second;
}

// The letters of `text` that aren't plain ASCII. (ImGui knows none past FFFF.)
std::set<unsigned int> LettersOf(const std::string& text) {
    std::set<unsigned int> letters;
    for (const char *at = text.c_str(), *end = at + text.size(); at < end;) {
        if (static_cast<unsigned char>(*at) < 0x80) {
            ++at;
            continue;
        }
        unsigned int letter = 0;
        const int bytes = ImTextCharFromUtf8(&letter, at, end);
        at += bytes > 0 ? bytes : 1;
        if (letter >= 0x80 && letter <= IM_UNICODE_CODEPOINT_MAX && letter != IM_UNICODE_CODEPOINT_INVALID) letters.insert(letter);
    }
    return letters;
}

bool Lacks(const ImFont& font, const std::set<unsigned int>& letters) {
    return std::any_of(letters.begin(), letters.end(), [&](unsigned int l) { return !font.FindGlyphNoFallback(static_cast<ImWchar>(l)); });
}

}  // namespace

bool SystemFont::Add(const std::string& shown) {
    std::set<unsigned int> letters = LettersOf(shown);
    for (const unsigned int known : m_Letters) letters.erase(known);   // there already, or in no font
    if (letters.empty()) return false;
    ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
    if (!atlas.IsBuilt()) atlas.Build();
    const std::vector<ImFont*> fonts(atlas.Fonts.begin(), atlas.Fonts.end());
    const auto lacking = [&] { return std::any_of(fonts.begin(), fonts.end(), [&](const ImFont* f) { return Lacks(*f, letters); }); };
    m_Letters.insert(letters.begin(), letters.end());
    if (!lacking()) return false;

    const ImWchar* before = m_Ranges.data();
    const bool open = m_Used > 0;
    std::vector<unsigned short> ranges;
    for (const unsigned int letter : m_Letters) ranges.insert(ranges.end(), 2, static_cast<unsigned short>(letter));
    ranges.push_back(0);
    if (open)
        for (ImFontConfig& config : atlas.ConfigData)
            if (config.GlyphRanges == before) config.GlyphRanges = ranges.data();
    m_Ranges = std::move(ranges);   // (the same place in memory)
    if (open) {
        atlas.ClearTexData();
        atlas.Build();
    }
    // The next of the system's fonts only if letters are still missing: these files are big.
    for (const std::vector<std::string> files = Fonts(true); m_Used < files.size() && lacking(); ++m_Used) {
        for (ImFont* font : fonts) {
            ImFontConfig config;
            config.MergeMode = true;   // what the font has already stays
            config.DstFont = font;
            config.OversampleH = 2;
            // The system's fonts leave more room above and below their letters than the editor's.
            atlas.AddFontFromFileTTF(files[m_Used].c_str(), std::round(font->FontSize * 1.25f), &config, m_Ranges.data());
        }
        atlas.Build();
    }
    if (atlas.TexID) {   // drawn with already: a new picture for the graphics card
        ImGui_ImplOpenGL3_DestroyFontsTexture();
        ImGui_ImplOpenGL3_CreateFontsTexture();
    }
    return true;
}

ImFont* SystemFont::Make(float size, const ImWchar* ranges) {
    ImGuiIO& io = ImGui::GetIO();
    ImFont* font = nullptr;
    for (const auto& file : Fonts(!m_Letters.empty())) {
        ImFontConfig config;
        config.MergeMode = font != nullptr;
        config.OversampleH = 2;
        config.FontDataOwnedByAtlas = false;
        std::vector<char>& bytes = Bytes(file);
        if (bytes.empty()) continue;
        ImFont* added = io.Fonts->AddFontFromMemoryTTF(bytes.data(), static_cast<int>(bytes.size()), size, &config, ranges);
        if (!font) font = added;
    }
    return font ? font : io.Fonts->AddFontDefault();
}

void SystemFont::Prepare(const std::string& shown, float text, float heading) {
    bool more = m_Text == nullptr || text != m_TextSize || heading != m_HeadingSize;   // (another screen)
    m_TextSize = text;
    m_HeadingSize = heading;
    for (const char *at = shown.c_str(), *end = at + shown.size(); at < end;) {
        unsigned int letter = 0;
        const int bytes = ImTextCharFromUtf8(&letter, at, end);
        at += bytes > 0 ? bytes : 1;
        if (letter >= 0x0250 && (letter < 0x0370 || letter > 0x04FF) && letter <= IM_UNICODE_CODEPOINT_MAX && letter != IM_UNICODE_CODEPOINT_INVALID)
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
