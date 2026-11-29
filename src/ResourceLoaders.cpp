#include "game/ResourceLoaders.h"
#include "sys/gfx/AssetImage.h"
#include <stdexcept>

namespace game {
    namespace {
        std::filesystem::path relative(const std::string& name) {
            std::filesystem::path path(name);
            if (name.empty() || path.is_absolute() ||
                name.find_first_of("\\:") != std::string::npos)
                throw std::runtime_error("Invalid resource path: " + name);
            for (const auto& part : path)
                if (part == "..")
                    throw std::runtime_error("Invalid resource path: " + name);
            return path;
        }
    } // namespace

    std::shared_ptr<sys::res::ResourceSpriteSheet>
    LoaderSpriteSheet::load(sys::res::ResourceManager& resources, const std::filesystem::path& root,
                            const std::string& name) {
        auto path = relative(name);
        if (path.parent_path().empty())
            path = "xml_resources" / path;
        return resources.acquire<sys::res::ResourceSpriteSheet>(path.generic_string(), [&] {
            return sys::res::ResourceSpriteSheet::Create(root / path);
        });
    }

    std::shared_ptr<sys::res::ResourceAEAnim>
    LoaderAEAnim::load(sys::res::ResourceManager& resources, const std::filesystem::path& root,
                       const std::string& name) {
        auto path = relative(name);
        if (path.parent_path().empty())
            path = "xml_bin" / path;
        return resources.acquire<sys::res::ResourceAEAnim>(path.generic_string(), [&] {
            return sys::res::ResourceAEAnim::Create(root / path, sys::res::AEFormat::MSM2012);
        });
    }
} // namespace game
