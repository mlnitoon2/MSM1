#include "game/Game.h"
#include <filesystem>
#include <stdexcept>

int main(int argc, char** argv) {
    if (argc != 2)
        throw std::runtime_error("Provide staged original assets");
    msm::Game game(argv[1], std::filesystem::temp_directory_path() / "msm1-startup-test");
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
    const auto& frame = game.renderIsland();
    if (frame.width != 640 || frame.height != 320)
        throw std::runtime_error("Island frame dimensions incorrect");
}
