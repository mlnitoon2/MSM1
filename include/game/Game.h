#pragma once
#include "sys/EngineAndroid.h"
#include "game/GameStartup.h"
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

        float loadingProgress() const {
            return startup_.completion();
        }

      private:
        sys::EngineAndroid engine_;
        GameStartup startup_;
        bool paused_ = false;
    };
} // namespace msm
