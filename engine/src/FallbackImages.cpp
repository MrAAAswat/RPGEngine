#include "FallbackImages.hpp"

#include "ResourcePaths.hpp"

FallbackImages::FallbackImages(std::string root, std::unique_ptr<ImageSource> inner)
    : m_Root(std::move(root)), m_From(ResourcePaths::Detail::ReadAssetsFrom(m_Root)), m_Inner(std::move(inner)) {}

const LoadedImage& FallbackImages::Load(const std::string& absPath) {
    const LoadedImage& own = m_Inner->Load(absPath);
    const std::string prefix = m_Root + "/";
    if (!own.missing || m_From.empty() || absPath.compare(0, prefix.size(), prefix) != 0) return own;
    return m_Inner->Load(m_From + "/" + absPath.substr(prefix.size()));
}
