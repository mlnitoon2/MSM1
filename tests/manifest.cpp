#include "game/ResourceManifest.h"
#include "game/LoadContext.h"
#include <stdexcept>
#include <filesystem>
#include <iostream>

void check(bool value) {
    if (!value)
        throw std::runtime_error("Manifest regression failed");
}

int main(int argc, char** argv) {
    std::vector<std::uint8_t> empty(24, 0);
    check(ResourceManifest::parse(empty).size() == 0);
    for (std::size_t i = 0; i < empty.size(); ++i) {
        bool rejected = false;
        try {
            ResourceManifest::parse(std::vector<std::uint8_t>(empty.begin(), empty.begin() + i));
        } catch (const std::runtime_error&) {
            rejected = true;
        }
        check(rejected);
    }
    if (argc != 2)
        return 0;
    auto dir = std::filesystem::path(argv[1]) / "data/xml_bin";
    if (!std::filesystem::is_directory(dir)) {
        std::cout << "Original data not staged; synthetic tests passed\n";
        return 0;
    }
    auto gameManifest = ResourceManifest::read(dir / "game_manifest.bin");
    check(gameManifest.groups[0].size() == 6 && gameManifest.groups[1].size() == 1);
    check(gameManifest.groups[0][0].name == "gfx/hud01" &&
          gameManifest.groups[1][0].name == "stickers.bin");
    auto market = ResourceManifest::read(dir / "market_manifest.bin");
    check(market.groups[0].size() == 8 && market.groups[1].size() == 27);
    for (auto name : {"world_player_manifest.bin", "world_friend_manifest.bin"}) {
        auto world = ResourceManifest::read(dir / name);
        check(world.groups[4].size() == 1 && world.groups[5].size() == 1);
        check(world.groups[5][0].name == "game_manifest.bin");
        game::LoadContext queue;
        queue.prepare(dir, name);
        check(queue.count() == 8);
        int loaded = 0;
        while (queue.load([&](auto, const auto&) { ++loaded; })) {
        }
        check(loaded == 8 && queue.completion() == 1.f);
    }
}
