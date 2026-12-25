#ifndef RESOURCE_MANAGER_HPP
#define RESOURCE_MANAGER_HPP

#include "Util/AssetStore.hpp"
#include "Util/Image.hpp"
#include "ResourcePaths.hpp"
#include <memory>
#include <string>
#include <unordered_map>

class ResourceManager {
public:
    // This function returns our global, shared Image Store
    static Util::AssetStore<std::shared_ptr<Util::Image>>& GetImageStore() {
        
        // We define the 'loader' function right here! 
        // When the store needs a missing image, it runs this code.
        static Util::AssetStore<std::shared_ptr<Util::Image>> store(
            [](const std::string& path) { 
                const std::string file = ResourcePaths::Fallback(path);
                auto image = std::make_shared<Util::Image>(file);
                Paths()[image.get()] = file;   // the map's batch reads its pixels again from it
                return image;
            }
        );
        
        return store;
    }

    // The file an image of the store was read from ("" for an image made any other way).
    static std::string PathOf(const Util::Image* image) {
        const auto it = Paths().find(image);
        return it == Paths().end() ? std::string() : it->second;
    }

private:
    static std::unordered_map<const Util::Image*, std::string>& Paths() {
        static std::unordered_map<const Util::Image*, std::string> paths;
        return paths;
    }
};

#endif