#pragma once
#include "game/IslandAnimation.h"
#include "game/LocalSFS.h"
#include "game/MidiSong.h"
#include "sys/menu_redux/MenuRuntime.h"
#include <map>

namespace game {
    // Asset-derived catalog, local world and first interaction pass.
    // Original network database IDs and collision grid remain unrecovered.
    class WorldRuntime {
      public:
        WorldRuntime(sys::res::ResourceManager& resources, std::filesystem::path root,
                     const std::filesystem::path& save, const std::string& session);
        void tick(float dt);
        void submit(sys::gfx::GfxManager& manager);
        std::string catalog() const;
        std::string takeAudio();
        void select(std::string type);
        void zoom(float factor);
        void touch(int phase, float x, float y);

        size_t monsterCount() const {
            return monsters_.size();
        }

        std::string takeNotice();

      private:
        struct Monster {
            int id, x, y;
            std::string type;
            std::shared_ptr<const sys::res::ResourceAEAnim> resource;
            std::unique_ptr<sys::gfx::AEAnim> animation;
        };

        sys::res::ResourceManager& resources_;
        std::filesystem::path root_;
        MidiSong song_;
        std::set<std::string> catalog_;
        network::LocalSFS sfs_;
        IslandAnimation island_;
        sys::gfx::AnimationRenderer renderer_;
        sys::menu_redux::MenuRuntime hud_;
        std::map<int, Monster> monsters_;
        std::vector<std::string> audio_;
        std::string selected_, notice_;
        float zoom_ = 1, panX_ = 0, panY_ = 0, touchX_ = 0, touchY_ = 0;
        bool touching_ = false, dragged_ = false, hudTouch_ = false;
        int moving_ = 0;
        float previewX_ = 0, previewY_ = 0;
        void update(const sfs::SFSObjectWrapper& state);
        void clampCamera();
        void initHud();
        void cue(const MidiNote& note);
    };
} // namespace game
