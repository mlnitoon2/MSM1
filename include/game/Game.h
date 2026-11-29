#pragma once
#include "sys/EngineAndroid.h"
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

      private:
        sys::EngineAndroid engine_;
        bool paused_ = false;
    };
} // namespace msm
