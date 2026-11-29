#pragma once
#include "sys/EngineAndroid.h"
#include "game/GameStartup.h"
#include "game/WorldRuntime.h"
#include <filesystem>

namespace msm {
    // Portable startup harness, not a recovered original class layout.
    class Game {
      public:
        Game(const std::filesystem::path& assets, const std::filesystem::path& saves);
        ~Game();
        void resize(int width, int height);
        void tick(float dt);
        void pause();
        void resume();
        void authComplete(const std::string& bbbId, const std::string& session);
        const sys::gfx::Image& renderIsland();
#ifdef HYDRA_HAS_GLES2
        void renderIslandGLES(sys::gfx::ProgrammableBatchRenderer& renderer);
#endif
        game::WorldRuntime& world();

        bool authenticated() const {
            return bool(world_);
        }

        float loadingProgress() const {
            return startup_.completion();
        }

      private:
        sys::EngineAndroid engine_;
        GameStartup startup_;
        std::filesystem::path root_, saves_;
        std::string bbbId_, session_;
        std::unique_ptr<game::WorldRuntime> world_;
        sys::gfx::GfxManager islandGfx_;
        bool paused_ = false;
    };
} // namespace msm
