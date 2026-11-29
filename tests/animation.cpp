#include "game/ResourceLoaders.h"
#include "game/IslandAnimation.h"
#include <cmath>
#include "sys/gfx/AnimationRenderer.h"
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

void check(bool value, const std::string& reason) {
    if (!value)
        throw std::runtime_error(reason);
}

int main(int argc, char** argv) {
    if (argc != 2)
        throw std::runtime_error("Provide staged original data");
    const auto root = fs::path(argv[1]) / "data";
    sys::res::ResourceManager resources;
    auto stickers = game::LoaderAEAnim::load(resources, root, "stickers.bin");
    check(stickers->comps.size() == 6, "Wrong sticker composition count");
    auto hud = game::LoaderSpriteSheet::load(resources, root, "hud01.xml");
    check(hud->findSpriteByName("collect_breeding") != nullptr, "Missing sticker sprite");
    check(stickers == game::LoaderAEAnim::load(resources, root, "stickers.bin"), "Cache miss");
    const auto* breeding = stickers->find("breeding");
    check(breeding && breeding->width == 90 && breeding->height == 200, "Wrong sticker dimensions");
    sys::gfx::AnimationRenderer renderer(root);
    sys::gfx::GfxManager manager;
    manager.Init();
    manager.SetActualResolution(90, 200);
    check(renderer.submit(manager, *stickers, *breeding, 0.f) > 0, "No sticker layers rendered");
    manager.Render();
    auto monster = game::LoaderAEAnim::load(resources, root, "monster_b.bin");
    check(monster->comps.size() == 7 && monster->find("Idle") && monster->find("Store"),
          "Missing original monster animations");
    auto castle = game::LoaderAEAnim::load(resources, root, "structure_castle_05.bin");
    check(castle->images.size() == 1 && castle->images[0].id == 4, "Source metadata id was lost");
    check(castle->comps[0].layers[0].imageIndex() == 0, "Source index must not use metadata id");

    const std::array<std::size_t, 3> layerCounts{{45, 28, 43}};
    for (unsigned id = 1; id <= 3; ++id) {
        game::IslandAnimation island(resources, root, id);
        const auto& comp = island.resource().comps.at(0);
        check(comp.layers.size() == layerCounts[id - 1], "Island layer count mismatch");
        check(comp.width == 3744 && comp.height == 1872, "Island dimensions mismatch");
        check(island.animation().duration() == 40.f, "Island duration mismatch");
        island.tick(41.f);
        const float time = island.animation().time();
        check(std::abs(time - (id == 3 ? 40.f : 1.f)) < 0.001f,
              "Original loop offset not respected");
    }
    std::size_t count = 0, frames = 0, compositions = 0;
    bool trailingFieldsMatch = true;
    for (const auto& item : fs::directory_iterator(root / "xml_bin")) {
        if (item.path().extension() != ".bin")
            continue;
        try {
            auto decoded = sys::res::ResourceAEAnim::Create(item.path(), sys::res::AEFormat::Rev1);
            if (!decoded.comps.empty()) {
                ++count;
                compositions += decoded.comps.size();
                for (const auto& comp : decoded.comps)
                    for (const auto& layer : comp.layers)
                        for (const auto& frame : layer.frames) {
                            ++frames;
                            trailingFieldsMatch &= frame.unk1.flag == -1 && frame.unk1.x == 0 &&
                                                   frame.unk1.y == 0 && frame.unk2.flag == 1 &&
                                                   frame.unk2.value == 0;
                        }
            }
        } catch (const std::runtime_error&) {
            // Other BIN types are not AE animations.
        }
    }
    std::cout << "Decoded " << count << " original AE files\n";
    check(count == 110 && compositions == 406 && frames == 75965,
          "Rev drive reference inventory mismatch");
    check(trailingFieldsMatch, "Rev 1 trailing channel values differ from reference");
}
