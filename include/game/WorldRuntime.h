#pragma once
#include "game/IslandAnimation.h"
#include "game/LocalSFS.h"
#include "game/MidiSong.h"
#include "game/TileGrid.h"
#include "game/ContextBarData.h"
#include "game/Database.h"
#include "sys/localization/LocalizationManager.h"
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
        void back();

        size_t tileCount() const {
            return grid_.count();
        }

        size_t contextCount() const {
            return context_.buttons.size();
        }

        std::pair<int, int> firstPlacement() const {
            return *grid_.placementPixels().begin();
        }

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
        TileGrid grid_;
        sfs::SFSObjectWrapper libraries_;
        std::set<std::string> catalog_;
        network::LocalSFS sfs_;
        IslandAnimation island_;
        sys::gfx::AnimationRenderer renderer_;
        sys::menu_redux::MenuRuntime hud_;
        sys::localization::LocalizationManager strings_;
        ContextBarData context_;
        std::shared_ptr<sys::res::ResourceSpriteSheet> buttons_;
        std::shared_ptr<sys::gfx::Image> buttonImage_;
        std::unique_ptr<sys::menu_redux::MenuRuntime> popup_;
        std::string popupName_, pendingMenu_;
        bool viewMode_ = false;
        int contextTouch_ = -1;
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
        void openMenu(const std::string& name);
        void initMenu(sys::menu_redux::MenuRuntime& menu, const std::string& name);
        void submitContext(sys::gfx::GfxManager& manager);
        int contextHit(float x, float y) const;
    };
} // namespace game
