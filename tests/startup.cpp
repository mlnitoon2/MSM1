#include "game/Game.h"
#include <filesystem>
#include <stdexcept>

int main(int argc, char** argv) {
    if (argc != 2)
        throw std::runtime_error("Provide staged original assets");
    auto save = std::filesystem::temp_directory_path() / "msm1-startup-test";
    std::filesystem::remove_all(save);
    msm::Game game(argv[1], save);
    game.resize(960, 640);
    game.tick(1.f / 60);
    if (game.loadingProgress() != 0.25f)
        throw std::runtime_error("Manifest loading phase failed");
    game.pause();
    game.tick(1.f / 60);
    if (game.loadingProgress() != 0.25f)
        throw std::runtime_error("Loading advanced while paused");
    game.resume();
    for (int i = 0; i < 8; ++i)
        game.tick(1.f / 60);
    if (game.loadingProgress() != 1.f)
        throw std::runtime_error("Native game preload did not finish");
    game.authComplete("1", "test-local-session");
    if (!game.authenticated())
        throw std::runtime_error("Local auth transition failed");
    if (game.world().catalog().find("C") == std::string::npos)
        throw std::runtime_error("Missing original monster C");
    if (game.world().tileCount() != 950 || game.world().contextCount() != 4)
        throw std::runtime_error("Original grid/context inventory mismatch");
    auto point = game.world().firstPlacement();
    game.world().touch(0, 472, 286);
    game.world().touch(2, 472, 286);
    if (game.world().activeMenu() != "options")
        throw std::runtime_error("Original options button not routed");
    auto offscreen = game.world().menuButtonCenter("Frame");
    if (offscreen.first >= 0)
        throw std::runtime_error("Options did not start offscreen");
    for (int i = 0; i < 24; ++i)
        game.tick(1.f / 60);
    auto centered = game.world().menuButtonCenter("Frame");
    if (centered.first < 319 || centered.first > 321)
        throw std::runtime_error("Options entrance did not center original frame");
    game.renderIsland();
    auto mute = game.world().menuButtonCenter("MuteAmbianceBox");
    if (game.world().ambianceOff())
        throw std::runtime_error("Unexpected initial ambience state");
    game.world().touch(0, mute.first, mute.second);
    game.world().touch(2, mute.first, mute.second);
    if (!game.world().ambianceOff())
        throw std::runtime_error("Original ambience checkbox not routed");
    game.world().back();
    game.world().touch(0, 520, 286);
    game.world().touch(2, 520, 286);
    if (game.world().activeMenu() != "store_categoryselect")
        throw std::runtime_error("Original market button not routed");
    auto market = game.world().menuButtonCenter("MonstersButton");
    game.world().touch(0, market.first, market.second);
    game.world().touch(2, market.first, market.second);
    game.tick(1.f / 60);
    if (game.world().activeMenu() != "store" || game.world().marketCardCount() == 0)
        throw std::runtime_error("Original monster market not populated");
    const auto& marketFrame = game.renderIsland();
    if (marketFrame.pixels.empty())
        throw std::runtime_error("Empty original market frame");
    game.world().selectMarketMonster("C");
    game.world().purchaseSelectedEgg();
    if (game.world().nurseryEgg() != "C" || game.world().coins() != 900)
        throw std::runtime_error("Market purchase failed");
    game.world().nurseryAction("gs_speed_up_hatching");
    game.world().nurseryAction("place");
    game.tick(1.f / 60);
    game.world().touch(0, point.first, point.second);
    game.world().touch(2, point.first, point.second);
    if (game.world().monsterCount() != 1)
        throw std::runtime_error("Local placement failed");
    game.tick(1.f / 60);
    const auto& frame = game.renderIsland();
    if (frame.width != 640 || frame.height != 320)
        throw std::runtime_error("Island frame dimensions incorrect");
}
