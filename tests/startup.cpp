#include "game/Game.h"
#include <filesystem>
#include <stdexcept>

int main(int argc, char** argv) {
    if (argc != 2)
        throw std::runtime_error("Provide staged original assets");
    msm::Game game(argv[1], std::filesystem::temp_directory_path() / "msm1-startup-test");
    game.resize(960, 640);
    game.tick(1.f / 60);
    game.pause();
    game.tick(1.f / 60);
    game.resume();
    game.tick(1.f / 60);
}
