#include "game/IslandAnimation.h"
#include "game/ResourceLoaders.h"
#include <array>
#include <cmath>
#include <stdexcept>

namespace game {
    namespace {
        struct IslandDefinition {
            const char* file;
            const char* composition;
        };

        const IslandDefinition& definition(unsigned island) {
            static constexpr std::array<IslandDefinition, 3> islands{{
                {"island01.bin", "island01_loop01"},
                {"island02.bin", "Comp 1"},
                {"island03.bin", "Comp 1"},
            }};
            if (island < 1 || island > islands.size())
                throw std::out_of_range("Unknown original island");
            return islands[island - 1];
        }
    } // namespace

    IslandAnimation::IslandAnimation(sys::res::ResourceManager& resources,
                                     const std::filesystem::path& root, unsigned island)
        : resource_(LoaderAEAnim::load(resources, root, definition(island).file)),
          animation_(resource_), renderer_(root) {
        animation_.setAnimation(definition(island).composition);
        if (island == 1) {
            const auto& comp = *resource_->find(definition(island).composition);
            background_ = comp;
            foreground_ = comp;
            background_.layers.clear();
            foreground_.layers.clear();
            for (const auto& layer : comp.layers) {
                if (layer.name == "cloud 5" || layer.name == "cloud 6" || layer.name == "cloud 7")
                    background_.layers.push_back(layer);
                else
                    foreground_.layers.push_back(layer);
            }
            split_ = background_.layers.size() == 3 && foreground_.layers.size() == 42;
        }
        // No forced looping: use the original composition's loop_offset.
    }

    void IslandAnimation::tick(float dt) {
        if (!std::isfinite(dt) || dt < 0)
            throw std::invalid_argument("Invalid island animation timestep");
        animation_.tick(dt);
    }

    int IslandAnimation::submit(sys::gfx::GfxManager& manager, const sys::gfx::Matrix& transform) {
        return renderer_.submit(manager, animation_, transform);
    }

    int IslandAnimation::submitBackground(sys::gfx::GfxManager& manager,
                                          const sys::gfx::Matrix& transform) {
        return split_ ? renderer_.submit(manager, *resource_, background_, animation_.time(),
                                         transform)
                      : 0;
    }

    int IslandAnimation::submitForeground(sys::gfx::GfxManager& manager,
                                          const sys::gfx::Matrix& transform) {
        return split_ ? renderer_.submit(manager, *resource_, foreground_, animation_.time(),
                                         transform)
                      : submit(manager, transform);
    }
} // namespace game
