#include "game/ResourceLoaders.h"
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
    std::size_t count = 0;
    for (const auto& item : fs::directory_iterator(root / "xml_bin")) {
        if (item.path().extension() != ".bin")
            continue;
        try {
            auto decoded =
                sys::res::ResourceAEAnim::Create(item.path(), sys::res::AEFormat::MSM2012);
            if (!decoded.comps.empty())
                ++count;
        } catch (const std::runtime_error&) {
            // Other BIN types are not AE animations.
        }
    }
    std::cout << "Decoded " << count << " original AE files\n";
    check(count == 110, "Unexpected early AE inventory");
}
