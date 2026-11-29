#include "game/TileGrid.h"
#include "game/AssetBinary.h"
#include "sys/gfx/AssetImage.h"
#include <cmath>
#include <limits>
#include <map>

namespace game {
    TileGrid::TileGrid(const std::filesystem::path& root) {
        AssetBinary grid(root / "xml_bin/main_grid.bin");
        for (auto& field : header_)
            field = grid.shortInt();
        if (header_[0] != 39 || header_[1] != 39 || header_[2] != 96 || header_[3] != 48)
            throw std::runtime_error("Unexpected original grid dimensions");
        auto sets = grid.word();
        if (sets > 64)
            throw std::runtime_error("Invalid grid tilesets");
        for (unsigned i = 0; i < sets; ++i)
            grid.text();
        auto count = grid.word();
        if (count > uint32_t(header_[0] * header_[1]))
            throw std::runtime_error("Invalid grid size");
        std::set<std::pair<int, int>> seen;
        for (unsigned i = 0; i < count; ++i) {
            GridTile t;
            t.sprite = grid.text();
            t.x = grid.shortInt();
            t.y = grid.shortInt();
            t.depth = grid.number();
            t.flags = grid.word();
            t.overlay = grid.text();
            t.overlayFlags = grid.word();
            if (t.x < 0 || t.x >= header_[0] || t.y < 0 || t.y >= header_[1] ||
                !seen.emplace(t.x, t.y).second)
                throw std::runtime_error("Invalid original tile coordinates");
            tiles_.push_back(std::move(t));
        }
        if (!grid.end())
            throw std::runtime_error("Trailing grid bytes");
        AssetBinary atlas(root / "xml_bin/island01_grass.bin");
        auto imagePath = atlas.text() + ".png";
        auto texture =
            std::make_shared<sys::gfx::Image>(sys::gfx::loadAssetImage(root / imagePath));
        std::map<std::string, sys::res::SpriteCell> cells;
        auto size = atlas.word();
        if (size > 256)
            throw std::runtime_error("Invalid tileset size");
        for (unsigned i = 0; i < size; ++i) {
            auto name = atlas.text();
            int x = atlas.shortInt(), y = atlas.shortInt(), w = atlas.shortInt(),
                h = atlas.shortInt();
            if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > texture->width ||
                y + h > texture->height)
                throw std::runtime_error("Tile outside original atlas");
            cells.emplace(name, sys::res::SpriteCell{name, x, y, w, h, 0, 0, w, h, false});
        }
        if (!atlas.end())
            throw std::runtime_error("Trailing tileset bytes");
        // Cache at half source resolution. The original cells are 96x48,
        // a diamond lattice, not square screen-space placement bounds.
        surface_ = std::make_shared<sys::gfx::Image>(1872, 936);
        for (const auto& tile : tiles_) {
            auto cell = cells.find(tile.sprite);
            if (cell == cells.end())
                throw std::runtime_error("Missing grid sprite " + tile.sprite);
            auto p = position(tile.x, tile.y);
            sys::gfx::GfxSprite sprite;
            sprite.image = texture;
            sprite.cell = cell->second;
            sprite.SetTransform(sys::gfx::Matrix::translation(p.x * .5f - cell->second.ow * .25f,
                                                              p.y * .5f - cell->second.oh * .25f) *
                                sys::gfx::Matrix::scale(.5f, .5f));
            sys::gfx::drawSprite(*surface_, sprite);
        }
    }

    sys::gfx::Vec2 TileGrid::position(int x, int y) const {
        // ARM grid initialization 0x80578–0x805dc computes sum and
        // height + difference, then multiplies by half-cell dimensions.
        return {float(x + y + 1) * header_[2] * .5f, float(header_[1] + y - x) * header_[3] * .5f};
    }

    std::optional<sys::gfx::Vec2> TileGrid::nearest(float x, float y, bool onlyPlaceable) const {
        float best = std::numeric_limits<float>::infinity();
        std::optional<sys::gfx::Vec2> result;
        for (const auto& tile : tiles_) {
            if (onlyPlaceable && !(tile.flags & 1))
                continue;
            auto p = position(tile.x, tile.y);
            auto distance =
                std::abs(x - p.x) / (header_[2] * .5f) + std::abs(y - p.y) / (header_[3] * .5f);
            if (distance < best && distance <= 1.01f) {
                best = distance;
                result = p;
            }
        }
        return result;
    }

    std::set<std::pair<int, int>> TileGrid::placementPixels() const {
        std::set<std::pair<int, int>> result;
        for (const auto& tile : tiles_)
            if (tile.flags & 1) {
                auto p = position(tile.x, tile.y);
                result.emplace(int(std::lround(p.x * 640 / 3744)),
                               int(std::lround(p.y * 320 / 1872)));
            }
        return result;
    }

    void TileGrid::submit(sys::gfx::GfxManager& manager, const sys::gfx::Matrix& transform) const {
        sys::gfx::GfxSprite sprite;
        sprite.init(surface_);
        sprite.SetTransform(transform * sys::gfx::Matrix::scale(2, 2));
        manager.submit(sprite);
    }
} // namespace game
