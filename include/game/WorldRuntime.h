#pragma once
#include "game/IslandAnimation.h"
#include "game/LocalSFS.h"
#include "game/MidiSong.h"
#include "game/TileGrid.h"
#include "game/ContextBarData.h"
#include "game/Database.h"
#include "sys/localization/LocalizationManager.h"
#include "sys/gfx/ResourceSpriteFont.h"
#include "sys/menu_redux/MenuRuntime.h"
#include "sys/script/LuaScript2.h"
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

        bool ambianceOff() const {
            return ambianceOff_;
        }

        void back();

        const std::string& activeMenu() const {
            return popupName_;
        }

        const std::string& nurseryEgg() const {
            return egg_;
        }

        int coins() const {
            return coins_;
        }

        std::pair<float, float> menuButtonCenter(const std::string& owner) const;

        size_t marketCardCount() const {
            return storeCards_.size();
        }

        // Native command entry points also used by regression tests.
        void selectMarketMonster(const std::string& type) {
            selectStoreItem(type);
        }

        void purchaseSelectedEgg() {
            buyEgg();
        }

        void nurseryAction(const std::string& action) {
            eggAction(action);
        }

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
            int level = 1, coins = 0;
            bool muted = false;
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
        std::unique_ptr<sys::script::LuaScript2> hudLua_;
        ContextBarData context_, monsterContext_, nurseryIdle_, nurseryOccupied_;
        const ContextBarData& activeContext() const;
        bool nurserySelected_ = false;
        std::string confirmationAction_, confirmationText_;
        std::unique_ptr<sys::gfx::ResourceSpriteFont> contextFont_;
        void confirm(const std::string&, const std::string&);
        void handleContext(const std::string& action);
        std::shared_ptr<sys::res::ResourceSpriteSheet> buttons_;
        std::shared_ptr<sys::gfx::Image> buttonImage_;
        std::unique_ptr<sys::menu_redux::MenuRuntime> popup_;
        std::unique_ptr<sys::script::LuaScript2> popupLua_;
        std::string popupName_, pendingMenu_;
        float popupTransition_ = 1.f;
        void updatePopupTransition(float dt);
        bool viewMode_ = false;
        int contextTouch_ = -1;
        int coins_ = 0, diamonds_ = 0, food_ = 0, level_ = 1, xp_ = 0, eggId_ = 0,
            selectedMonster_ = 0;
        int64_t eggHatches_ = 0;
        std::string egg_, storeSelection_;
        bool placingEgg_ = false;
        std::shared_ptr<const sys::res::ResourceAEAnim> nurseryResource_;
        std::unique_ptr<sys::gfx::AEAnim> nursery_;
        std::string nurseryClip_;
        std::pair<int, int> nurseryPos_{};
        std::map<unsigned, std::string> storeCards_;
        float marketScroll_ = 0, marketTouchX_ = 0, marketStart_ = 0;
        bool marketDrag_ = false;
        void populateMarket(sys::menu_redux::MenuRuntime& menu);
        void layoutMarket(sys::menu_redux::MenuRuntime& menu);
        void selectStoreItem(const std::string& type);
        void updateHud(sys::menu_redux::MenuRuntime& menu);
        void buyEgg();
        void nurseryTap();
        void eggAction(const std::string& action);
        void monsterAction(const std::string& action);
        void submitNursery(sys::gfx::GfxManager&, const sys::gfx::Matrix&, float);
        void setText(sys::menu_redux::MenuRuntime&, unsigned, const std::string&,
                     const std::string&);
        void updateNursery();
        int monsterId(const std::string&) const;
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
        void initMenu(sys::menu_redux::MenuRuntime& menu, const std::string& name,
                      std::unique_ptr<sys::script::LuaScript2>& interpreter);
        void closePopup();
        void queueSound(const std::string& path);
        bool ambianceOff_ = false;
        void submitContext(sys::gfx::GfxManager& manager);
        int contextHit(float x, float y) const;
    };
} // namespace game
