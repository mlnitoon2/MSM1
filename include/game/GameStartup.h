#pragma once
#include "game/LoadContext.h"
#include "sys/res/Resources.h"
#include <filesystem>
#include <memory>

class GameStartup {
  public:
    explicit GameStartup(std::filesystem::path root);
    void tickStartup(sys::res::ResourceManager& resources);
    float completion() const;

    bool ready() const {
        return phase_ == Phase::Login;
    }

  private:
    enum class Phase { Manifest, Loading, Login };
    std::filesystem::path root_;
    game::LoadContext context_;
    Phase phase_ = Phase::Manifest;
    std::vector<std::shared_ptr<void>> retained_;
};
