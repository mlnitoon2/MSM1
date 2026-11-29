#include "game/Game.h"
#include "game/OriginalAssets.h"
#include "sys/File.h"
#include <cmath>
#include <stdexcept>

namespace msm {
    Game::Game(const std::filesystem::path& assets, const std::filesystem::path& saves)
        : startup_(assets / "data"), root_(assets / "data"), saves_(saves) {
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
        world_.reset();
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
            if (world_)
                world_->tick(std::min(dt, 0.1f));
        }
    }

    void Game::authComplete(const std::string& bbbId, const std::string& session) {
        if (!startup_.ready() || bbbId.empty() || session.empty())
            throw std::runtime_error("Invalid local auth completion");
        if (world_)
            return;
        if (bbbId != "1")
            throw std::runtime_error("Unknown local account");
        auto world =
            std::make_unique<game::WorldRuntime>(engine_.resources(), root_, saves_, session);
        islandGfx_.Init();
        islandGfx_.SetActualResolution(640, 320);
        bbbId_ = bbbId;
        session_ = session;
        world_ = std::move(world);
    }

#ifdef HYDRA_HAS_GLES2
    void Game::renderIslandGLES(sys::gfx::ProgrammableBatchRenderer& renderer) {
        world().submit(islandGfx_);
        islandGfx_.RenderScreenGLES2(renderer, 640, 320);
    }
#endif
    const sys::gfx::Image& Game::renderIsland() {
        world().submit(islandGfx_);
        islandGfx_.Render();
        return islandGfx_.ScreenImage();
    }

    game::WorldRuntime& Game::world() {
        if (!world_)
            throw std::runtime_error("Local authentication required");
        return *world_;
    }

    void Game::pause() {
        paused_ = true;
    }

    void Game::resume() {
        engine_.ClearTickTime();
        paused_ = false;
    }
} // namespace msm
