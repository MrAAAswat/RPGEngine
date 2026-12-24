#include "FallbackImages.hpp"

#include "ResourcePaths.hpp"

#include <algorithm>

FallbackImages::FallbackImages(std::string root, std::unique_ptr<ImageSource> inner)
    : m_Root(std::move(root)), m_Inner(std::move(inner)) {
    // A folder that takes files from another, which takes them from a third (the
    // editor's bench copies a game's data next to its pictures): each in turn.
    for (std::string from = ResourcePaths::Detail::ReadAssetsFrom(m_Root);
         !from.empty() && from != m_Root && std::find(m_Chain.begin(), m_Chain.end(), from) == m_Chain.end() && m_Chain.size() < 4;
         from = ResourcePaths::Detail::ReadAssetsFrom(from))
        m_Chain.push_back(from);
    if (!m_Chain.empty()) m_From = m_Chain.front();
}

const LoadedImage& FallbackImages::Load(const std::string& absPath) {
    const LoadedImage& own = m_Inner->Load(absPath);
    const std::string prefix = m_Root + "/";
    if (!own.missing || m_Chain.empty() || absPath.compare(0, prefix.size(), prefix) != 0) return own;
    const std::string relative = absPath.substr(prefix.size());
    for (const auto& from : m_Chain) {
        const LoadedImage& other = m_Inner->Load(from + "/" + relative);
        if (!other.missing || &from == &m_Chain.back()) return other;
    }
    return own;
}
