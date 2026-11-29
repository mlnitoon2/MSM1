#pragma once
#include "sys/gfx/Gfx.h"
#include <array>
#include <filesystem>
#include <optional>
#include <set>

namespace game {
    struct GridTile {
        std::string sprite, overlay;
        int x, y;
        float depth;
        uint32_t flags, overlayFlags;
    };

    class TileGrid {
      public:
        explicit TileGrid(const std::filesystem::path& root);
        sys::gfx::Vec2 position(int x, int y) const;
        std::optional<sys::gfx::Vec2> nearest(float x, float y, bool onlyPlaceable) const;
        std::set<std::pair<int, int>> placementPixels() const;
        void submit(sys::gfx::GfxManager& manager, const sys::gfx::Matrix& transform) const;

        size_t count() const {
            return tiles_.size();
        }

        const std::vector<GridTile>& tiles() const {
            return tiles_;
        }

      private:
        std::array<int16_t, 12> header_{};
        std::vector<GridTile> tiles_;
        std::vector<sys::gfx::GfxSprite> sprites_;
    };
} // namespace game
