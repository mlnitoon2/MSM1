#pragma once
#include "sys/res/ResourceAEAnim.h"
#include "sys/res/Resources.h"
#include "sys/gfx/Gfx.h"
#include <filesystem>

namespace game {
    // Recovered loader class names; portable signatures, not original class ABI.
    class LoaderSpriteSheet {
      public:
        static std::shared_ptr<sys::res::ResourceSpriteSheet>
        load(sys::res::ResourceManager& resources, const std::filesystem::path& root,
             const std::string& name);
    };

    class LoaderAEAnim {
      public:
        static std::shared_ptr<sys::res::ResourceAEAnim> load(sys::res::ResourceManager& resources,
                                                              const std::filesystem::path& root,
                                                              const std::string& name);
    };
} // namespace game
