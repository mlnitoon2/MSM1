#pragma once
#include "sys/gfx/AnimationRenderer.h"
#include "sys/gfx/AEAnim.h"

namespace game {
    // Portable island animation holder. The names and timing come from the
    // original compositions; this is not a recovered native class layout.
    class IslandAnimation {
      public:
        IslandAnimation(sys::res::ResourceManager& resources, const std::filesystem::path& root,
                        unsigned island);
        void tick(float dt);
        int submit(sys::gfx::GfxManager& manager, const sys::gfx::Matrix& transform = {});
        int submitBackground(sys::gfx::GfxManager&, const sys::gfx::Matrix&);
        int submitForeground(sys::gfx::GfxManager&, const sys::gfx::Matrix&);

        const sys::gfx::AEAnim& animation() const {
            return animation_;
        }

        const sys::res::ResourceAEAnim& resource() const {
            return *resource_;
        }

      private:
        std::shared_ptr<const sys::res::ResourceAEAnim> resource_;
        sys::gfx::AEAnim animation_;
        sys::gfx::AnimationRenderer renderer_;
        sys::res::AEComp background_, foreground_;
        bool split_ = false;
    };
} // namespace game
