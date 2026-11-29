#include "game/Game.h"
#include "game/OriginalAssets.h"
#include "sys/File.h"
#include <cmath>
#include <stdexcept>

namespace msm {
    Game::Game(const std::filesystem::path& assets, const std::filesystem::path& saves)
        : startup_(assets / "data"), root_(assets / "data") {
        const auto missing = missingAssets(assets);
        if (!missing.empty())
            throw std::runtime_error("Missing original asset: " + missing.front());
        std::filesystem::create_directories(saves);
        sys::File::setAssetDir(assets.string());
        sys::File::setSaveDir(saves.string());
        engine_.InitEngine(0); // portable platform identifier; original MSM enum not recovered
        const auto midi = sys::File::readAll(assets / "data/audio/music/world01.mid");
        if (midi.size() < 14 || std::string(midi.begin(), midi.begin() + 4) != "MThd")
            throw std::runtime_error("Invalid original island MIDI header");
    }

    Game::~Game() {
        engine_.ShutDown();
    }

    void Game::resize(int width, int height) {
        if (width > 0 && height > 0)
            engine_.SetupOpenGl(width, height, width, height);
    }

    void Game::tick(float dt) {
        if (!paused_ && std::isfinite(dt) && dt >= 0) {
            engine_.Tick(dt > 0.1f ? 0.1f : dt);
            startup_.tickStartup(engine_.resources());
            if (island_)
                island_->tick(std::min(dt, 0.1f));
        }
    }

    void Game::authComplete(const std::string& bbbId, const std::string& session) {
        if (!startup_.ready() || bbbId.empty() || session.empty())
            throw std::runtime_error("Invalid local auth completion");
        if (island_)
            return;
        auto island = std::make_unique<game::IslandAnimation>(engine_.resources(), root_, 1);
        islandGfx_.Init();
        islandGfx_.SetActualResolution(640, 320);
        bbbId_ = bbbId;
        session_ = session;
        island_ = std::move(island);
    }

    const sys::gfx::Image& Game::renderIsland() {
        if (!island_)
            throw std::runtime_error("Local authentication required");
        const float scale = 640.f / island_->animation().width();
        auto matrix = sys::gfx::Matrix::scale(scale, scale);
        if (island_->animation().centered())
            matrix = sys::gfx::Matrix::translation(320.f, 160.f) * matrix;
        island_->submit(islandGfx_, matrix);
        islandGfx_.Render();
        return islandGfx_.ScreenImage();
    }

    void Game::pause() {
        paused_ = true;
    }

    void Game::resume() {
        engine_.ClearTickTime();
        paused_ = false;
    }
} // namespace msm
