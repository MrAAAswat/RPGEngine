#pragma once
// Images for the map viewer of a game whose Resources folder doesn't hold all
// of its pictures (the sample game uses the main game's; its build copies them
// in). `<root>/assets-from.txt` names that other folder on its first line,
// relative to the root or absolute (ResourcePaths::Detail::ReadAssetsFrom, which
// the running game uses too); an image missing under the root is read from
// there instead, read-only. Without the file, it is the images as they are.
#include "PngIO.hpp"

#include <memory>
#include <vector>
#include <string>

class FallbackImages : public ImageSource {
public:
    explicit FallbackImages(std::string root, std::unique_ptr<ImageSource> inner = std::make_unique<PngIO>());

    const LoadedImage& Load(const std::string& absPath) override;
    // The folder missing images come from; "" if there is none.
    const std::string& From() const { return m_From; }
    // That folder, then the one its own assets-from.txt names, and so on.
    const std::vector<std::string>& Chain() const { return m_Chain; }

private:
    std::string m_Root, m_From;
    std::vector<std::string> m_Chain;   // m_From, then the folder its assets-from.txt names, ...
    std::unique_ptr<ImageSource> m_Inner;
};
