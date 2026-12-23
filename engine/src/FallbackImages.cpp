#include "FallbackImages.hpp"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

FallbackImages::FallbackImages(std::string root, std::unique_ptr<ImageSource> inner)
    : m_Root(std::move(root)), m_Inner(std::move(inner)) {
    std::ifstream in(fs::u8path(m_Root) / "assets-from.txt");
    std::string line;
    if (!in || !std::getline(in, line)) return;
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    if (line.empty()) return;
    fs::path from = fs::u8path(line);
    if (from.is_relative()) from = fs::u8path(m_Root) / from;
    std::error_code ec;
    if (!fs::is_directory(from, ec)) return;
    m_From = from.lexically_normal().generic_u8string();
    while (m_From.size() > 1 && m_From.back() == '/') m_From.pop_back();
}

const LoadedImage& FallbackImages::Load(const std::string& absPath) {
    const LoadedImage& own = m_Inner->Load(absPath);
    const std::string prefix = m_Root + "/";
    if (!own.missing || m_From.empty() || absPath.compare(0, prefix.size(), prefix) != 0) return own;
    return m_Inner->Load(m_From + "/" + absPath.substr(prefix.size()));
}
