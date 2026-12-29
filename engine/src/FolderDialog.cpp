#include "FolderDialog.hpp"

#include "pch.hpp"   // SDL

#include <filesystem>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <SDL_syswm.h>
#include <shobjidl.h>
#include <windows.h>
#else
#include <array>
#include <cstdio>
#include <cstdlib>
#endif

namespace fs = std::filesystem;

namespace FolderDialog {

namespace {
fs::path Nearest(const std::string& at) {
    std::error_code ec;
    fs::path folder = fs::u8path(at);
    while (!folder.empty() && !fs::is_directory(folder, ec) && folder != folder.parent_path()) folder = folder.parent_path();
    return folder;
}
}  // namespace

#ifdef _WIN32

bool Available() { return true; }

std::string Choose(SDL_Window* owner, const std::string& title, const std::string& at) {
    HWND window = nullptr;
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (owner && SDL_GetWindowWMInfo(owner, &info)) window = info.info.win.window;

    std::string chosen;
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
    IFileOpenDialog* dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
        dialog->SetTitle(fs::u8path(title).wstring().c_str());
        IShellItem* start = nullptr;
        if (const fs::path folder = Nearest(at).make_preferred();
            !folder.empty() && SUCCEEDED(SHCreateItemFromParsingName(folder.wstring().c_str(), nullptr, IID_PPV_ARGS(&start)))) {
            dialog->SetFolder(start);
            start->Release();
        }
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->Show(window)) && SUCCEEDED(dialog->GetResult(&item))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                chosen = fs::path(path).generic_u8string();
                CoTaskMemFree(path);
            }
            item->Release();
        }
        dialog->Release();
    }
    if (com) CoUninitialize();
    return chosen;
}

#else

namespace {
bool Has(const char* program) { return std::system(("command -v " + std::string(program) + " > /dev/null 2>&1").c_str()) == 0; }

std::string Quoted(const std::string& text) {   // for sh
    std::string out = "'";
    for (const char c : text) out += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}
}  // namespace

bool Available() {
    static const bool available = Has("zenity") || Has("kdialog");
    return available;
}

std::string Choose(SDL_Window*, const std::string& title, const std::string& at) {
    const std::string folder = Nearest(at).u8string() + "/";
    const std::string command = Has("zenity")
                                    ? "zenity --file-selection --directory --title=" + Quoted(title) + " --filename=" + Quoted(folder)
                                    : "kdialog --title " + Quoted(title) + " --getexistingdirectory " + Quoted(folder);
    FILE* out = popen((command + " 2>/dev/null").c_str(), "r");
    if (!out) return "";
    std::string chosen;
    std::array<char, 512> part{};
    while (std::fgets(part.data(), static_cast<int>(part.size()), out)) chosen += part.data();
    pclose(out);
    while (!chosen.empty() && (chosen.back() == '\n' || chosen.back() == '/')) chosen.pop_back();
    return chosen;
}

#endif

}  // namespace FolderDialog
