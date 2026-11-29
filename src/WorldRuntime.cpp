#include "game/WorldRuntime.h"
#include "game/ResourceLoaders.h"
#include "game/LocalBalance.h"
#include "sys/script/LuaScript2.h"
#include <chrono>
#include "sys/gfx/AssetImage.h"
#include "sys/gfx/ResourceSpriteFont.h"
#include <regex>
#include "sys/localization/LocalizationManager.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <sstream>

namespace game {
    namespace {
        std::string lower(std::string s) {
            for (char& c : s)
                if (c >= 'A' && c <= 'Z')
                    c = char(c - 'A' + 'a');
            return s;
        }

        std::string fileFor(const std::string& type) {
            return "monster_" + lower(type) + ".bin";
        }

        std::set<std::string> available(const std::filesystem::path& root, const MidiSong& song) {
            std::set<std::string> result;
            for (const auto& type : song.monsters())
                if (std::filesystem::is_regular_file(root / "xml_bin" / fileFor(type)))
                    result.insert(type);
            if (result.empty())
                throw std::runtime_error("Original monster catalog empty");
            return result;
        }

        std::string trackType(const std::string& name, const std::string& kind) {
            if (name.size() <= kind.size() ||
                name.compare(name.size() - kind.size(), kind.size(), kind))
                return {};
            return name.substr(0, name.size() - kind.size());
        }
    } // namespace

    WorldRuntime::WorldRuntime(sys::res::ResourceManager& resources, std::filesystem::path root,
                               const std::filesystem::path& save, const std::string& session)
        : resources_(resources), root_(std::move(root)), song_(root_ / "audio/music/world01.mid"),
          grid_(root_), libraries_(db::buildLibraries(root_)),
          catalog_(db::islandCatalog(libraries_, 1)),
          sfs_(save / "world.sfs", session, catalog_, libraries_, grid_.placementPixels()),
          island_(resources_, root_, 1), renderer_(root_), hud_(root_),
          context_(ContextBarData::readDefault(root_ / "xml_bin/contextbar_def.bin")),
          monsterContext_(ContextBarData::read(root_ / "xml_bin/contextbar_def.bin", "MONSTER")),
          nurseryIdle_(ContextBarData::read(root_ / "xml_bin/contextbar_def.bin", "NURSERY_IDLE")),
          nurseryOccupied_(
              ContextBarData::read(root_ / "xml_bin/contextbar_def.bin", "NURSERY_OCCUPIED")) {
        contextFont_ = std::make_unique<sys::gfx::ResourceSpriteFont>(
            sys::gfx::ResourceSpriteFont::Create(root_, "font_main_MSM"));
        sfs::SFSObjectWrapper query;
        query.put("last_updated", int64_t(0));
        query.put("client_version", "1.0.2");
        libraries_ = sfs_.request("libs", query);
        catalog_ = db::islandCatalog(libraries_, 1);
        if (catalog_.empty())
            throw std::runtime_error("Empty SFS monster library");
        strings_.loadFile(root_ / "text/en.utf8");
        buttons_ = LoaderSpriteSheet::load(resources_, root_, context_.sheet);
        buttonImage_ = resources_.acquire<sys::gfx::Image>(buttons_->imagePath, [&] {
            return sys::gfx::loadAssetImage(root_ / buttons_->imagePath);
        });
        // Use an original nursery animation on a real cell; starter placement
        // is local until the original new-player server record is recovered.
        auto cells = grid_.placementPixels();
        float best = 1e9f;
        for (auto p : cells) {
            float d = (p.first - 390) * (p.first - 390) + (p.second - 142) * (p.second - 142);
            if (d < best) {
                best = d;
                nurseryPos_ = p;
            }
        }
        nurseryResource_ = LoaderAEAnim::load(resources_, root_, "structure_nursery.bin");
        nursery_ = std::make_unique<sys::gfx::AEAnim>(nurseryResource_);
        nursery_->setAnimation("structure_nursery");
        update(sfs_.request("gs_player"));
        initHud();
    }

    void WorldRuntime::initMenu(sys::menu_redux::MenuRuntime& menu, const std::string& name) {
        auto xml = sys::res::loadXML(root_ / "menus" / (name + ".xml"));
        // Original assets were authored in 960-pixel coordinates. Normalize
        // both layout attributes and event expressions to our 640x320 surface.
        auto normalizeText = [](std::string& s) {
            for (const auto& pair :
                 {std::pair<std::string, std::string>{"lua_sys.screenWidth()", "screenWidth()"},
                  {"lua_sys.screenHeight()", "screenHeight()"},
                  {"game.hudScale()", "(screenWidth()/960.0)"}}) {
                size_t p = 0;
                while ((p = s.find(pair.first, p)) != std::string::npos) {
                    s.replace(p, pair.first.size(), pair.second);
                    p += pair.second.size();
                }
            }
        };
        auto normalize = [&](auto&& self, sys::res::XmlNode& n) -> void {
            for (auto& field : n.attributes)
                normalizeText(field.second);
            normalizeText(n.text);
            for (auto& c : n.children)
                self(self, c);
        };
        menu.templateDefaults["template_spritesheetbutton"]["$text"] = "";
        xml = menu.createTemplates(xml);
        normalize(normalize, xml);
        if (name == "hud") {
            const std::set<std::string> supported{"XpBarBacking",   "XpBar",       "CoinCounter",
                                                  "DiamondCounter", "FoodCounter", "GoalsButton",
                                                  "ViewButton"};
            xml.children.erase(
                std::remove_if(xml.children.begin(), xml.children.end(),
                               [&](const auto& n) { return !supported.count(n.attr("name")); }),
                xml.children.end());
        }
        menu.scaledNineSliceBorders = true;
        menu.animationFormat = sys::res::AEFormat::Rev1;
        menu.setLayerOrder("HUD", 1);
        menu.setLayerOrder("PopUps", 2);
        menu.setLayerOrder("MidPopUps", 3);
        menu.setLayerOrder("FrontPopUps", 4);
        menu.load(xml);
        menu.resize(640, 320);
        sys::script::LuaScript2 lua(menu);
        lua.setLocalization(&strings_);
        using Property = sys::menu_redux::Property;
        lua.bindGameFunction("msmHudScale", [](const auto&) -> Property { return 640.0 / 960.0; });
        lua.bindGameFunction("msmPlayerCoins",
                             [this](const auto&) -> Property { return double(coins_); });
        lua.bindGameFunction("msmPlayerDiamonds",
                             [this](const auto&) -> Property { return double(diamonds_); });
        lua.bindGameFunction("msmPlayerFood",
                             [this](const auto&) -> Property { return double(food_); });
        lua.bindGameFunction("msmPlayerLevel",
                             [this](const auto&) -> Property { return double(level_); });
        lua.bindGameFunction("msmPlayerXP",
                             [this](const auto&) -> Property { return double(xp_ % 100); });
        lua.run(R"lua(
            game.hudScale=lua_sys.msmHudScale
            game.playerCoins=lua_sys.msmPlayerCoins
            game.playerDiamonds=lua_sys.msmPlayerDiamonds
            game.playerFood=lua_sys.msmPlayerFood
            game.playerLevel=lua_sys.msmPlayerLevel
            game.playerCurrentXp=lua_sys.msmPlayerXP
            game.playerXpForLevel=function() return 100 end
            game.getTitleFont=function() return "font_Cooper_70" end
            game.getTextFont=function() return "font_main_MSM" end
            store={Category=function() return 1 end}
        )lua");
        menu.localizeText = [this](const auto& key) {
            auto value = strings_.getText(key);
            return value.empty() ? key : value;
        };
        menu.nativeEvent =
            [this, name](auto& m, unsigned id, const std::string& event) {
                auto& n = m.node(id);
                auto owner = m.node(m.owner(id)).name;
                if (event == "onTouchUp") {
                    if (name == "store") {
                        for (auto p = m.owner(id); p; p = m.node(p).parent)
                            if (auto card = storeCards_.find(p); card != storeCards_.end()) {
                                if (!marketDrag_)
                                    selectStoreItem(card->second);
                                return true;
                            }
                        if (owner == "BuyButton") {
                            buyEgg();
                            return true;
                        }
                        if (owner == "QuitButton") {
                            pendingMenu_ = "world";
                            return true;
                        }
                    }
                    if (name == "popup_confirmation") {
                        if (owner == "YesButton") {
                            if (confirmationAction_ == "gs_speed_up_hatching")
                                eggAction(confirmationAction_);
                            else if (confirmationAction_ == "gs_sell_monster")
                                monsterAction(confirmationAction_);
                            else if (confirmationAction_ == "gs_sell_egg")
                                eggAction(confirmationAction_);
                            confirmationAction_.clear();
                            pendingMenu_ = "world";
                            return true;
                        }
                        if (owner == "NoButton") {
                            confirmationAction_.clear();
                            pendingMenu_ = "world";
                            return true;
                        }
                    }
                    if (name == "popup_hatch_monster") {
                        if (owner == "PlaceButton") {
                            eggAction("place");
                            return true;
                        }
                        if (owner == "SellButton") {
                            eggAction("gs_sell_egg");
                            return true;
                        }
                        if (owner == "CloseButton") {
                            pendingMenu_ = "world";
                            return true;
                        }
                    }
                    if (owner == "ViewButton") {
                        viewMode_ = !viewMode_;
                        if (auto sprite = m.find(m.owner(id), "Sprite"))
                            m.node(sprite).set(
                                "spriteName",
                                std::string(viewMode_ ? "button_show_hud" : "button_hide_hud"));
                    } else if (owner == "GoalsButton")
                        pendingMenu_ = "goals";
                    else if (owner == "BackButton")
                        pendingMenu_ = "close";
                    else if (owner == "MonstersButton" && name == "store_categoryselect")
                        pendingMenu_ = "store";
                    return true;
                }
                if (event == "onTouchDown" || event == "onTouchRelease" ||
                    event == "onTouchCancel") {
                    const bool down = event == "onTouchDown";
                    auto parent = m.owner(id);
                    for (auto name : {"UpSprite", "Sprite"})
                        if (auto visual = m.find(parent, name)) {
                            auto& p = m.node(visual);
                            for (auto color : {"red", "green", "blue"})
                                p.set(color, down ? .75 : 1.0);
                        }
                    return true;
                }
                if (event != "onInit")
                    return true;
                // The portable literal adapter does not evaluate nested game expressions.
                // Use the original expressions from onInit, including arithmetic scale.
                m.applyLiteralProperties(id);
                auto it = n.events.find("onInit");
                if (it != n.events.end()) {
                    auto source = it->second.source;
                    for (const auto& pair : {std::pair<std::string, std::string>{
                                                 "lua_sys.screenWidth()", "screenWidth()"},
                                             {"lua_sys.screenHeight()", "screenHeight()"},
                                             {"game.hudScale()", "(screenWidth()/960.0)"}}) {
                        size_t p = 0;
                        while ((p = source.find(pair.first, p)) != std::string::npos) {
                            source.replace(p, pair.first.size(), pair.second);
                            p += pair.second.size();
                        }
                    }
                    const std::regex number(
                        R"rx(component\("(size|scaleX|scaleY)"\):SetFloat\(([^\n;]+)\))rx");
                    std::smatch match;
                    if (std::regex_search(source, match, number)) {
                        auto value = m.evaluateExpression(match[2].str(), id, -1);
                        if (value > 0)
                            n.set(match[1].str(), value);
                    }
                    if (m.script)
                        try {
                            m.script(m, id, it->second);
                        } catch (const std::exception&) {
                        }
                    if (n.type == "textComponent" && n.text("font").empty())
                        n.set("font", std::string(source.find("getTitleFont") != std::string::npos
                                                      ? "font_Cooper_70"
                                                      : "font_main_MSM"));
                    for (auto key : {"spriteName", "sheetName", "animationName", "composition",
                                     "layer", "text"}) {
                        auto value = n.text(key);
                        if (value.size() >= 2 && value.front() == '\'' && value.back() == '\'')
                            n.set(key, value.substr(1, value.size() - 2));
                    else if(!value.empty()&&value.front()=='
                    }
                    if (n.type == "ninesliceComponent" &&
                        (owner == "CoinCounter" || owner == "DiamondCounter" ||
                         owner == "FoodCounter")) {
                        // Explicit original scaled content bounds. Do not add the raw
                        // 50/30 texel borders as 50/30 screen pixels.
                        n.set("includeBorder", 0.0);
                        n.set("width", 100. * 640 / 960);
                        n.set("height", 31. * 640 / 960);
                        n.set("size", .25 * 640 / 960);
                    }
                    if (name == "hud") {
                        if (n.type == "textComponent" &&
                            (owner == "CoinCounter" || owner == "DiamondCounter" ||
                             owner == "FoodCounter")) {
                            n.set("text", std::string("0"));
                            n.set("size", .25 * 640 / 960);
                            n.set("width", 55.0);
                            n.set("height", 20.0);
                            n.set("xOffset", 5.0);
                        }
                        if (n.type == "textComponent" && owner == "XpBar") {
                            n.set("text", std::string("1"));
                            n.set("size", .3 * 640 / 960);
                        }
                        if (n.type == "spriteSheetComponent" &&
                            (owner == "XpBar" || owner == "XpBarBacking" || owner == "ViewButton"))
                            n.set("size", .5 * 640 / 960);
                        if (n.type == "spriteSheetComponent" && n.name == "Icon")
                            n.set("size", .5 * 640 / 960);
                        if (owner == "ViewButton" && n.name == "Sprite")
                            n.set("spriteName", std::string("button_hide_hud"));
                        if (owner == "XpBar" && n.name == "Sprite")
                            n.set("barFraction", 0.0);
                        if (owner == "GoalsButton") {
                            if (n.name == "UpSprite") {
                                n.set("spriteName", std::string("button_base_grey"));
                                n.set("sheetName", context_.sheet);
                                n.set("size", .5 * 640 / 960);
                            }
                            if (n.name == "NewNotification" || n.name == "CompletedNotification" ||
                                n.name == "NumCompleted" || n.name == "Overlay" ||
                                n.name == "DownSprite")
                                n.set("visible", 0.0);
                        }
                    }
                    // Root background uses the shipped texture at screen dimensions.
                    if (n.type == "spriteComponent" && n.name == "Sprite" && owner == "bg") {
                        n.set("width", 640.0);
                        n.set("height", 320.0);
                        n.set("scaleX", 1.0);
                        n.set("scaleY", 1.0);
                    }
                    return true;
                };
                menu.initialize();
                if (name == "store") {
                    populateMarket(menu);
                    if (auto title = menu.find(menu.root(), "StoreTitle"))
                        setText(menu, title, "Text", "Monsters");
                    for (auto label : {"LeftEnd", "RightEnd"})
                        if (auto title = menu.find(menu.root(), "StoreTitle"))
                            if (auto id = menu.find(title, label))
                                menu.node(id).set("spriteName", std::string("bookend_monsters"));
                    for (auto label : {"CoinsFilter", "DiamondFilter", "FoodFilter", "FadeLayer"})
                        if (auto id = menu.find(menu.root(), label))
                            menu.node(id).set("visible", 0.0);
                } else if (name == "popup_confirmation") {
                    if (auto bg = menu.find(menu.root(), "bg"))
                        menu.node(bg).set("xOffset", 0.0);
                    if (auto title = menu.find(menu.root(), "TitleLabel"))
                        setText(menu, title, "Text", "CONFIRMATION_TITLE");
                    if (auto notification = menu.find(menu.root(), "Notification"))
                        setText(menu, notification, "Text", confirmationText_);
                    if (auto fade = menu.find(menu.root(), "FadedBG"))
                        if (auto sprite = menu.find(fade, "Sprite"))
                            menu.node(sprite).set("alpha", .5);
                    for (auto button : {"YesButton", "NoButton"})
                        if (auto id = menu.find(menu.root(), button)) {
                            if (auto touch = menu.find(id, "Touch"))
                                menu.node(touch).set("enabled", 1.0);
                            for (auto sprite : {"UpSprite", "DownSprite", "Overlay"})
                                if (auto sp = menu.find(id, sprite))
                                    menu.node(sp).set("size", .35);
                            if (auto sp = menu.find(id, "DownSprite"))
                                menu.node(sp).set("visible", 0.0);
                        }
                } else if (name == "popup_hatch_monster") {
                    if (auto id = menu.find(menu.root(), "MonsterName"))
                        setText(menu, id, "Text",
                                localBalance::name(egg_) ? localBalance::name(egg_) : egg_);
                    if (auto id = menu.find(menu.root(), "MonsterAnim"))
                        if (auto sprite = menu.find(id, "Sprite")) {
                            auto& n = menu.node(sprite);
                            n.set("animationName", fileFor(egg_));
                            n.set("composition", std::string("Store"));
                            n.set("size", .65);
                        }
                    if (auto id = menu.find(menu.root(), "ShareButton"))
                        menu.node(id).set("visible", 0.0);
                }
                for (const auto& node : menu.nodes()) {
                    if (node.type != "touchComponent")
                        continue;
                    auto owner = menu.owner(node.id);
                    auto& touch = menu.node(node.id);
                    for (auto name : {"UpSprite", "Sprite", "Text", "ButtonLabel"}) {
                        if (auto visual = menu.find(owner, name)) {
                            auto layer = menu.layerOrder(visual);
                            if (layer) {
                                touch.set("layer", double(layer));
                                break;
                            }
                        }
                    }
                }
                updateHud(menu);
                menu.solve();
                menu.reuseUnchangedLayout = true;
            }

        void
        WorldRuntime::initHud() {
            initMenu(hud_, "hud");
        }

        void WorldRuntime::openMenu(const std::string& name) {
            if (name == "world") {
                popup_.reset();
                popupName_.clear();
                return;
            }
            if (name == "close") {
                back();
                return;
            }
            if (name != "store_categoryselect" && name != "store" && name != "options" &&
                name != "friends" && name != "island_select" && name != "goals" &&
                name != "popup_hatch_monster" && name != "popup_confirmation")
                return;
            auto menu = std::make_unique<sys::menu_redux::MenuRuntime>(root_);
            initMenu(*menu, name);
            popupName_ = name;
            popup_ = std::move(menu);
        }

        void WorldRuntime::back() {
            if (popupName_ == "store") {
                openMenu("store_categoryselect");
                return;
            }
            popup_.reset();
            popupName_.clear();
            selected_.clear();
            placingEgg_ = false;
            selectedMonster_ = 0;
            nurserySelected_ = false;
        }

        const ContextBarData& WorldRuntime::activeContext() const {
            if (nurserySelected_)
                return egg_.empty() ? nurseryIdle_ : nurseryOccupied_;
            if (selectedMonster_ && monsters_.count(selectedMonster_))
                return monsterContext_;
            return context_;
        }

        int WorldRuntime::contextHit(float x, float y) const {
            if (viewMode_ || popup_ || y < 269 || y > 320)
                return -1;
            const auto& ctx = activeContext();
            for (size_t i = 0; i < ctx.buttons.size(); ++i) {
                float left = 640.f - float(ctx.buttons.size()) * 48.f + float(i) * 48.f;
                if (x >= left && x < left + 48)
                    return int(i);
            }
            return -1;
        }

        void WorldRuntime::submitContext(sys::gfx::GfxManager & manager) {
            if (viewMode_ || popup_)
                return;
            const auto& ctx = activeContext();
            for (size_t i = 0; i < ctx.buttons.size(); ++i) {
                const auto& b = ctx.buttons[i];
                float x = 640.f - float(ctx.buttons.size()) * 48.f + float(i) * 48.f + 24.f;
                auto draw = [&](const std::string& name, float scale, float y) {
                    auto cell = buttons_->findSpriteByName(name);
                    if (!cell)
                        return;
                    sys::gfx::GfxSprite sprite;
                    sprite.image = buttonImage_;
                    sprite.cell = *cell;
                    if (contextTouch_ == int(i))
                        sprite.SetColor(180, 180, 180, 255);
                    sprite.SetTransform(sys::gfx::Matrix::translation(x - cell->ow * scale / 2,
                                                                      y - cell->oh * scale / 2) *
                                        sys::gfx::Matrix::scale(scale, scale));
                    manager.submit(sprite);
                };
                draw(ctx.base, .32f, 286);
                auto image = b.image;
                auto label = b.label;
                if (b.action == "mute_object" && selectedMonster_ &&
                    monsters_.at(selectedMonster_).muted) {
                    image = "button_unmute";
                    label = "CONTEXTBAR_UNMUTE_LABEL";
                }
                if (b.action == "hatch_monster") {
                    auto now = std::chrono::duration_cast<std::chrono::seconds>(
                                   std::chrono::system_clock::now().time_since_epoch())
                                   .count();
                    if (now >= eggHatches_)
                        label = "PLACE";
                }
                draw(image, .29f * b.scale, 286);
                if (contextFont_) {
                    auto text = strings_.getText(label);
                    if (text != label && !text.empty()) {
                        auto layout = contextFont_->layout(text, .16f, 46, false, true, 1, 12);
                        contextFont_->submit(manager, layout, x - 23, 305, {255, 255, 255, 255},
                                             -2);
                    }
                }
            }
        }

        void WorldRuntime::update(const sfs::SFSObjectWrapper& state) {
            if (!state.getBool("ok")) {
                notice_ = state.getString("message", "Local request rejected");
                return;
            }
            coins_ = state.getInt("coins");
            diamonds_ = state.getInt("diamonds");
            food_ = state.getInt("food");
            xp_ = state.getInt("xp");
            level_ = state.getInt("level", 1);
            egg_.clear();
            eggId_ = 0;
            eggHatches_ = 0;
            if (auto egg = state.getSFSObj("nursery")) {
                egg_ = egg->getString("type");
                eggId_ = egg->getInt("user_egg_id");
                eggHatches_ = egg->getLong("hatches_on");
            }
            updateNursery();
            auto list = state.getSFSArray("monsters");
            if (!list)
                throw std::runtime_error("Local world lacks monsters");
            std::set<int> seen;
            for (const auto& v : list->values) {
                auto p = std::get<std::shared_ptr<sfs::SFSObjectWrapper>>(v);
                int id = p->getInt("user_monster_id");
                auto type = p->getString("type");
                if (!catalog_.count(type))
                    throw std::runtime_error("Unknown local monster");
                seen.insert(id);
                auto it = monsters_.find(id);
                if (it == monsters_.end()) {
                    auto res = LoaderAEAnim::load(resources_, root_, fileFor(type));
                    auto animation = std::make_unique<sys::gfx::AEAnim>(res);
                    animation->setAnimation("Idle");
                    it = monsters_
                             .emplace(id, Monster{id, 0, 0, type, 1, 0, false, std::move(res),
                                                  std::move(animation)})
                             .first;
                }
                it->second.x = p->getInt("pos_x");
                it->second.y = p->getInt("pos_y");
                it->second.level = p->getInt("level", 1);
                it->second.coins = p->getInt("collected_coins");
                it->second.muted = p->getBool("muted");
            }
            for (auto it = monsters_.begin(); it != monsters_.end();)
                if (!seen.count(it->first))
                    it = monsters_.erase(it);
                else
                    ++it;
        }

        void WorldRuntime::cue(const MidiNote& note) {
            auto type = trackType(note.track, "_Monster");
            auto dance = trackType(note.track, "_Dance");
            auto animationTrack = trackType(note.track, "_Animation");
            auto name = sampleName(1, note);
            bool audible = note.track == "Bass";
            for (auto& pair : monsters_) {
                auto& m = pair.second;
                if (m.muted)
                    continue;
                if (m.type == type) {
                    audible = true;
                    if (m.animation->hasAnimation(name))
                        m.animation->setAnimation(name);
                } else if (m.type == animationTrack && note.note == 72) {
                    // Note 72 coincides with the first performance sample. Prefer
                    // an existing performance composition rather than synthesize it.
                    std::string performance = "01-" + m.type + "_Monster_01";
                    if (m.animation->hasAnimation(performance))
                        m.animation->setAnimation(performance);
                } else if (m.type == dance && !m.animation->playing()) {
                    auto clip = "01-" + m.type + "_Dance_01";
                    if (m.animation->hasAnimation(clip))
                        m.animation->setAnimation(clip);
                }
            }
            if (audible && !name.empty() && audio_.size() < 64 &&
                std::filesystem::is_regular_file(root_ / "audio/music" / (name + ".ogg")))
                audio_.push_back(name);
        }

        void WorldRuntime::tick(float dt) {
            island_.tick(dt);
            for (auto& p : monsters_) {
                auto& animation = *p.second.animation;
                animation.tick(dt);
                if (!animation.playing())
                    animation.setAnimation("Idle");
            }
            for (const auto& note : song_.advance(dt))
                cue(note);
            if (nursery_)
                nursery_->tick(dt);
            updateNursery();
            updateHud(hud_);
            hud_.tick(dt);
            if (popup_)
                popup_->tick(dt);
            if (!pendingMenu_.empty()) {
                auto name = std::move(pendingMenu_);
                pendingMenu_.clear();
                openMenu(name);
            }
        }

        void WorldRuntime::submit(sys::gfx::GfxManager & manager) {
            using sys::gfx::Matrix;
            auto camera = Matrix::translation(320 + panX_, 160 + panY_) *
                          Matrix::scale(zoom_, zoom_) * Matrix::translation(-320, -160);
            const float scale = 640.f / island_.animation().width();
            auto map = Matrix::scale(scale, scale);
            // Rev 1 composition positions already use the 3744x1872 canvas.
            // The centered flag does not authorize an extra half-canvas translation.
            manager.setLayerOffset(0);
            island_.submitBackground(manager, camera * map);
            manager.setLayerOffset(4);
            grid_.submit(manager, camera * map);
            manager.setLayerOffset(8);
            island_.submitForeground(manager, camera * map);
            std::vector<const Monster*> sorted;
            for (const auto& p : monsters_)
                sorted.push_back(&p.second);
            std::stable_sort(sorted.begin(), sorted.end(),
                             [](auto a, auto b) { return a->y < b->y; });
            manager.setLayerOffset(16);
            submitNursery(manager, camera, scale);
            for (auto m : sorted) {
                const bool preview = touching_ && moving_ == m->id && dragged_;
                const float x = preview ? previewX_ : float(m->x);
                const float y = preview ? previewY_ : float(m->y);
                auto matrix = camera * Matrix::translation(x, y) * Matrix::scale(scale, scale);
                matrix = matrix *
                         Matrix::translation(-m->animation->width() / 2, -m->animation->height());
                renderer_.submit(manager, *m->animation, matrix);
            }
            manager.setLayerOffset(128);
            for (const auto& n : hud_.nodes())
                if (n.parent == hud_.root() && n.name != "ViewButton")
                    hud_.node(n.id).set("visible", viewMode_ ? 0.0 : 1.0);
            hud_.submit(manager);
            submitContext(manager);
            if (popup_) {
                manager.setLayerOffset(256);
                popup_->submit(manager);
            }
            manager.setLayerOffset(0);
        }

        std::string WorldRuntime::catalog() const {
            std::string result;
            for (const auto& type : catalog_) {
                if (!result.empty())
                    result += '\n';
                result += type;
            }
            return result;
        }

        std::string WorldRuntime::takeAudio() {
            std::string result;
            for (const auto& clip : audio_) {
                if (!result.empty())
                    result += '\n';
                result += clip;
            }
            audio_.clear();
            return result;
        }

        std::string WorldRuntime::takeNotice() {
            std::string result;
            result.swap(notice_);
            return result;
        }

        void WorldRuntime::select(std::string type) {
            if (!type.empty() && !catalog_.count(type))
                throw std::invalid_argument("Unknown monster");
            selected_ = std::move(type);
        }

        void WorldRuntime::clampCamera() {
            panX_ = std::clamp(panX_, -320.f * (zoom_ - 1), 320.f * (zoom_ - 1));
            panY_ = std::clamp(panY_, -160.f * (zoom_ - 1), 160.f * (zoom_ - 1));
        }

        void WorldRuntime::zoom(float factor) {
            if (!std::isfinite(factor) || factor <= 0)
                return;
            zoom_ = std::clamp(zoom_ * factor, 1.f, 3.f);
            clampCamera();
        }

        void WorldRuntime::touch(int phase, float x, float y) {
            if (!std::isfinite(x) || !std::isfinite(y))
                return;
            if (popup_) {
                if (phase == 0) {
                    marketTouchX_ = x;
                    marketStart_ = marketScroll_;
                    marketDrag_ = false;
                    popup_->touchDown(x, y);
                } else if (phase == 1) {
                    if (popupName_ == "store" && (marketDrag_ || std::abs(x - marketTouchX_) > 6)) {
                        if (!marketDrag_)
                            popup_->touchCancel();
                        marketDrag_ = true;
                        marketScroll_ =
                            std::clamp(marketStart_ + marketTouchX_ - x, 0.f,
                                       std::max(0.f, float(storeCards_.size()) * 166.f - 610.f));
                        layoutMarket(*popup_);
                    } else
                        popup_->touchDrag(x, y);
                } else if (phase == 2) {
                    if (!marketDrag_)
                        popup_->touchUp(x, y);
                } else if (phase == 3)
                    popup_->touchCancel();
                return;
            }
            if (phase == 0) {
                contextTouch_ = contextHit(x, y);
                if (contextTouch_ >= 0)
                    return;
            } else if (contextTouch_ >= 0) {
                if (phase == 2) {
                    int hit = contextHit(x, y), old = contextTouch_;
                    contextTouch_ = -1;
                    if (hit == old) {
                        auto action = activeContext().buttons.at(hit).action;
                        handleContext(action);
                    }
                } else if (phase == 3)
                    contextTouch_ = -1;
                return;
            }
            auto worldX = [&] { return (x - 320 - panX_) / zoom_ + 320; };
            auto worldY = [&] { return (y - 160 - panY_) / zoom_ + 160; };
            if (phase == 0) {
                touching_ = true;
                dragged_ = false;
                touchX_ = x;
                touchY_ = y;
                moving_ = 0;
                hudTouch_ = hud_.hitTest(x, y) != 0;
                if (hudTouch_) {
                    hud_.touchDown(x, y);
                    return;
                }
                if (selected_.empty()) {
                    float nearest = 22.f * 22.f;
                    for (const auto& p : monsters_) {
                        auto& m = p.second;
                        float d = (worldX() - m.x) * (worldX() - m.x) +
                                  (worldY() - m.y) * (worldY() - m.y);
                        if (d < nearest) {
                            nearest = d;
                            moving_ = m.id;
                        }
                    }
                }
                previewX_ = worldX();
                previewY_ = worldY();
            } else if (phase == 1 && touching_) {
                if (hudTouch_) {
                    hud_.touchDrag(x, y);
                    return;
                }
                const auto dx = x - touchX_, dy = y - touchY_;
                if (dragged_ || std::abs(dx) + std::abs(dy) > 3) {
                    dragged_ = true;
                    if (moving_) {
                        previewX_ = worldX();
                        previewY_ = worldY();
                    } else if (selected_.empty()) {
                        panX_ += dx;
                        panY_ += dy;
                        clampCamera();
                    }
                    touchX_ = x;
                    touchY_ = y;
                }
            } else if (phase == 2 && touching_) {
                touching_ = false;
                if (hudTouch_) {
                    hud_.touchUp(x, y);
                    return;
                }
                sfs::SFSObjectWrapper p;
                if (!dragged_ && !placingEgg_ && selected_.empty()) {
                    if (std::abs(worldX() - nurseryPos_.first) < 24 &&
                        std::abs(worldY() - nurseryPos_.second) < 35) {
                        nurserySelected_ = true;
                        selectedMonster_ = 0;
                        nurseryTap();
                        moving_ = 0;
                        return;
                    }
                    if (moving_) {
                        selectedMonster_ = moving_;
                        nurserySelected_ = false;
                        moving_ = 0;
                        return;
                    }
                }
                if (!dragged_ && !placingEgg_ && selected_.empty()) {
                    selectedMonster_ = 0;
                    nurserySelected_ = false;
                }
                auto tile = grid_.nearest(worldX() * 3744 / 640, worldY() * 1872 / 320, true);
                if (!tile) {
                    moving_ = 0;
                    return;
                }
                p.put("pos_x", int32_t(std::lround(tile->x * 640 / 3744)));
                p.put("pos_y", int32_t(std::lround(tile->y * 320 / 1872)));
                if (placingEgg_ && !dragged_) {
                    p.put("user_egg_id", eggId_);
                    auto state = sfs_.request("gs_hatch_egg", p);
                    if (state.getBool("ok")) {
                        placingEgg_ = false;
                        selected_.clear();
                    }
                    update(state);
                } else if (!selected_.empty() && !dragged_) {
                    p.put("type", selected_);
                    // No direct monster creation: purchase and hatch must precede placement.
                    auto state = sfs_.request("gs_hatch_egg", p);
                    if (state.getBool("ok"))
                        selected_.clear();
                    update(state);
                } else if (moving_ && dragged_) {
                    p.put("user_monster_id", int32_t(moving_));
                    update(sfs_.request("gs_move_monster", p));
                }
                moving_ = 0;
            } else if (phase == 3) {
                if (hudTouch_)
                    hud_.touchCancel();
                touching_ = false;
                moving_ = 0;
            }
        }

        void WorldRuntime::setText(sys::menu_redux::MenuRuntime & menu, unsigned parent,
                                   const std::string& child, const std::string& value) {
            if (auto id = menu.find(parent, child)) {
                auto& n = menu.node(id);
                n.set("text", value);
                n.set("font", std::string("font_main_MSM"));
                n.set("autoScale", 1.0);
                n.set("visible", 1.0);
            }
        }

        void WorldRuntime::updateHud(sys::menu_redux::MenuRuntime & menu) {
            for (auto value : {std::pair<const char*, int>{"CoinCounter", coins_},
                               {"DiamondCounter", diamonds_},
                               {"FoodCounter", food_},
                               {"XpBar", level_}})
                if (auto id = menu.find(menu.root(), value.first))
                    setText(menu, id, "Text", std::to_string(value.second));
        }

        int WorldRuntime::monsterId(const std::string& type) const {
            if (auto list = libraries_.getSFSArray("monsters_data"))
                for (const auto& v : list->values) {
                    auto p = std::get<std::shared_ptr<sfs::SFSObjectWrapper>>(v);
                    if (p->getString("genes") == type)
                        return p->getInt("monster_id");
                }
            return 0;
        }

        void WorldRuntime::populateMarket(sys::menu_redux::MenuRuntime & menu) {
            storeCards_.clear();
            marketScroll_ = 0;
            storeSelection_.clear();
            auto parent = menu.find(menu.root(), "StoreItems");
            if (!parent)
                throw std::runtime_error("Original StoreItems missing");
            auto rows = libraries_.getSFSArray("store_item_data");
            if (!rows)
                throw std::runtime_error("Missing store library");
            std::vector<std::string> types;
            for (const auto& v : rows->values) {
                auto row = std::get<std::shared_ptr<sfs::SFSObjectWrapper>>(v);
                auto type = row->getString("genes");
                if (catalog_.count(type))
                    types.push_back(type);
            }
            std::sort(types.begin(), types.end(), [](auto& a, auto& b) {
                return a.size() != b.size() ? a.size() < b.size() : a < b;
            });
            for (const auto& type : types) {
                sys::res::XmlNode def;
                def.name = "template";
                def.attributes["type"] = "template_storeitem";
                def.attributes["name"] = "storeItem" + std::to_string(storeCards_.size());
                auto expanded = menu.createTemplates(def);
                auto normalizeCard = [&](auto&& self, sys::res::XmlNode& n) -> void {
                    auto fix = [](std::string& value) {
                        for (const auto& pair : {std::pair<std::string, std::string>{
                                                     "lua_sys.screenWidth()", "screenWidth()"},
                                                 {"lua_sys.screenHeight()", "screenHeight()"},
                                                 {"game.hudScale()", "(screenWidth()/960.0)"}}) {
                            size_t p = 0;
                            while ((p = value.find(pair.first, p)) != std::string::npos) {
                                value.replace(p, pair.first.size(), pair.second);
                                p += pair.second.size();
                            }
                        }
                    };
                    for (auto& attr : n.attributes)
                        fix(attr.second);
                    fix(n.text);
                    for (auto& child : n.children)
                        self(self, child);
                };
                normalizeCard(normalizeCard, expanded);
                auto card = menu.appendTemplate(parent, expanded);
                storeCards_[card] = type;
                auto& n = menu.node(card);
                n.set("width", 150.0);
                n.set("height", 205.0);
                n.set("priority", -18.0);
                n.set("absoluteY", 65.0);
                if (auto id = menu.find(card, "Sprite")) {
                    auto& p = menu.node(id);
                    p.set("width", 150.0);
                    p.set("height", 205.0);
                }
                for (auto name : {"NewLabel", "SaleLabel", "CurrencyAmount", "CurrencyCost",
                                  "DiamondCost", "FoodCost", "OtherCost", "LevelReq", "maxAmount",
                                  "monsterCount", "RemixButton"})
                    if (auto id = menu.find(card, name))
                        menu.node(id).set("visible", 0.0);
                if (auto id = menu.find(card, "TitleFrame")) {
                    auto& p = menu.node(id);
                    p.set("width", 135.0);
                    p.set("height", 30.0);
                    setText(menu, id, "Text",
                            localBalance::name(type) ? localBalance::name(type) : type);
                }
                if (auto id = menu.find(card, "CoinCost"))
                    setText(menu, id, "Text", std::to_string(localBalance::eggCost(type)));
                if (auto id = menu.find(card, "MonsterAnim"))
                    if (auto sprite = menu.find(id, "Sprite")) {
                        auto& p = menu.node(sprite);
                        p.set("animationName", fileFor(type));
                        p.set("composition", std::string("Store"));
                        p.set("size", .65);
                        p.set("visible", 1.0);
                    }
                if (auto id = menu.find(card, "Touch")) {
                    auto& p = menu.node(id);
                    p.set("enabled", 1.0);
                    p.set("touchEnabled", 1.0);
                }
            }
            if (auto info = menu.find(menu.root(), "InfoPane"))
                menu.node(info).set("visible", 0.0);
            layoutMarket(menu);
        }

        void WorldRuntime::layoutMarket(sys::menu_redux::MenuRuntime & menu) {
            size_t i = 0;
            for (auto& entry : storeCards_) {
                float x = 16.f + 166.f * float(i++) - marketScroll_;
                menu.node(entry.first).set("absoluteX", double(x));
                menu.node(entry.first).set("visible", (x + 150 > 0 && x < 640) ? 1.0 : 0.0);
            }
            menu.solve();
        }

        void WorldRuntime::selectStoreItem(const std::string& type) {
            if (!catalog_.count(type))
                return;
            storeSelection_ = type;
            if (!popup_ || popupName_ != "store")
                return;
            auto& menu = *popup_;
            auto info = menu.find(menu.root(), "InfoPane");
            if (!info)
                return;
            auto& n = menu.node(info);
            n.set("visible", 1.0);
            // Original info pane starts hidden and its BuyButton is enabled on selection.
            n.set("absoluteX", 135.0);
            n.set("absoluteY", 82.0);
            n.set("priority", -70.0);
            if (auto id = menu.find(info, "bg")) {
                auto& p = menu.node(id);
                p.set("alpha", 1.0);
                p.set("includeBorder", 0.0);
            }
            if (auto id = menu.find(info, "ObjectDesc")) {
                setText(menu, id, "Text",
                        std::string(localBalance::name(type) ? localBalance::name(type) : type) +
                            "  -  " + std::to_string(localBalance::eggCost(type)) + " coins");
                if (auto text = menu.find(id, "Text"))
                    menu.node(text).set("alpha", 1.0);
            }
            if (auto id = menu.find(info, "BuyButton")) {
                setText(menu, id, "Text", "BUY_BUTTON");
                if (auto touch = menu.find(id, "Touch"))
                    menu.node(touch).set("enabled", 1.0);
            }
            menu.solve();
        }

        void WorldRuntime::buyEgg() {
            if (storeSelection_.empty())
                return;
            sfs::SFSObjectWrapper p;
            p.put("monster_id", int32_t(monsterId(storeSelection_)));
            auto state = sfs_.request("gs_buy_egg", p);
            if (state.getBool("ok")) {
                pendingMenu_ = "world";
                storeSelection_.clear();
            }
            update(state);
            if (popup_)
                updateHud(*popup_);
        }

        void WorldRuntime::updateNursery() {
            if (!nursery_)
                return;
            auto now = std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::system_clock::now().time_since_epoch())
                           .count();
            const std::string wanted = egg_.empty()         ? "structure_nursery"
                                       : now >= eggHatches_ ? "structure_nursery_finished"
                                                            : "structure_nursery_lit";
            if (nurseryClip_ != wanted) {
                nursery_->setAnimation(wanted);
                nurseryClip_ = wanted;
            }
        }

        void WorldRuntime::submitNursery(sys::gfx::GfxManager & manager,
                                         const sys::gfx::Matrix& camera, float scale) {
            if (!nursery_)
                return;
            auto matrix =
                camera * sys::gfx::Matrix::translation(nurseryPos_.first, nurseryPos_.second) *
                sys::gfx::Matrix::scale(scale, scale) *
                sys::gfx::Matrix::translation(-nursery_->width() / 2, -nursery_->height() / 2);
            renderer_.submit(manager, *nursery_, matrix);
        }

        void WorldRuntime::nurseryTap() {
            update(sfs_.request("gs_player"));
            if (egg_.empty())
                return;
            auto now = std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::system_clock::now().time_since_epoch())
                           .count();
            if (now >= eggHatches_)
                openMenu("popup_hatch_monster");
            // Occupied nursery context exposes the original speed-up button.
        }

        void WorldRuntime::eggAction(const std::string& action) {
            if (egg_.empty())
                return;
            if (action == "place") {
                auto now = std::chrono::duration_cast<std::chrono::seconds>(
                               std::chrono::system_clock::now().time_since_epoch())
                               .count();
                if (now < eggHatches_)
                    return;
                placingEgg_ = true;
                selected_ = egg_;
                pendingMenu_ = "world";
                return;
            }
            sfs::SFSObjectWrapper p;
            p.put("user_egg_id", eggId_);
            auto state = sfs_.request(action, p);
            if (state.getBool("ok"))
                pendingMenu_ = "world";
            update(state);
        }

        void WorldRuntime::monsterAction(const std::string& action) {
            if (!selectedMonster_)
                return;
            sfs::SFSObjectWrapper p;
            p.put("user_monster_id", int32_t(selectedMonster_));
            if (action == "gs_mute_monster")
                p.put("muted", !monsters_.at(selectedMonster_).muted);
            auto state = sfs_.request(action, p);
            if (state.getBool("ok") && action == "gs_sell_monster")
                selectedMonster_ = 0;
            update(state);
        }

        void WorldRuntime::confirm(const std::string& action, const std::string& text) {
            confirmationAction_ = action;
            confirmationText_ = text;
            openMenu("popup_confirmation");
        }

        void WorldRuntime::handleContext(const std::string& action) {
            if (action == "show_market")
                openMenu("store_categoryselect");
            else if (action == "show_options")
                openMenu("options");
            else if (action == "show_friends")
                openMenu("friends");
            else if (action == "show_map")
                openMenu("island_select");
            else if (action == "buy_spore")
                openMenu("store");
            else if (action == "hatch_monster") {
                auto now = std::chrono::duration_cast<std::chrono::seconds>(
                               std::chrono::system_clock::now().time_since_epoch())
                               .count();
                if (!egg_.empty() && now >= eggHatches_)
                    openMenu("popup_hatch_monster");
                else if (!egg_.empty())
                    confirm("gs_speed_up_hatching", "Finish hatching for 1 diamond? (" +
                                                        std::to_string(eggHatches_ - now) + "s)");
            } else if (action == "collect_currency")
                monsterAction("gs_collect_monster");
            else if (action == "feed_monster")
                monsterAction("gs_feed_monster");
            else if (action == "mute_object")
                monsterAction("gs_mute_monster");
            else if (action == "sell_object" && selectedMonster_)
                confirm("gs_sell_monster", "Sell this monster?");
            // Original Move is performed by dragging the selected monster.
            // Info and structure moving are not bound until their data is recovered.
        }

        std::pair<float, float> WorldRuntime::menuButtonCenter(const std::string& owner) const {
            if (!popup_)
                throw std::runtime_error("No active menu");
            auto id = popup_->find(popup_->root(), owner);
            if (!id)
                throw std::runtime_error("Missing menu element " + owner);
            if (auto t = popup_->find(id, "Touch"))
                id = t;
            auto b = popup_->node(id).bounds;
            if (b.w <= 0 || b.h <= 0)
                throw std::runtime_error("Empty menu button " + owner);
            return {b.x + b.w * .5f, b.y + b.h * .5f};
        }
    } // namespace game
)n.set(key,std::string());
}
}
if (n.type == "ninesliceComponent" &&
    (owner == "CoinCounter" || owner == "DiamondCounter" || owner == "FoodCounter")) {
    // Explicit original scaled content bounds. Do not add the raw
    // 50/30 texel borders as 50/30 screen pixels.
    n.set("includeBorder", 0.0);
    n.set("width", 100. * 640 / 960);
    n.set("height", 31. * 640 / 960);
    n.set("size", .25 * 640 / 960);
}
if (name == "hud") {
    if (n.type == "textComponent" &&
        (owner == "CoinCounter" || owner == "DiamondCounter" || owner == "FoodCounter")) {
        n.set("text", std::string("0"));
        n.set("size", .25 * 640 / 960);
        n.set("width", 55.0);
        n.set("height", 20.0);
        n.set("xOffset", 5.0);
    }
    if (n.type == "textComponent" && owner == "XpBar") {
        n.set("text", std::string("1"));
        n.set("size", .3 * 640 / 960);
    }
    if (n.type == "spriteSheetComponent" &&
        (owner == "XpBar" || owner == "XpBarBacking" || owner == "ViewButton"))
        n.set("size", .5 * 640 / 960);
    if (n.type == "spriteSheetComponent" && n.name == "Icon")
        n.set("size", .5 * 640 / 960);
    if (owner == "ViewButton" && n.name == "Sprite")
        n.set("spriteName", std::string("button_hide_hud"));
    if (owner == "XpBar" && n.name == "Sprite")
        n.set("barFraction", 0.0);
    if (owner == "GoalsButton") {
        if (n.name == "UpSprite") {
            n.set("spriteName", std::string("button_base_grey"));
            n.set("sheetName", context_.sheet);
            n.set("size", .5 * 640 / 960);
        }
        if (n.name == "NewNotification" || n.name == "CompletedNotification" ||
            n.name == "NumCompleted" || n.name == "Overlay" || n.name == "DownSprite")
            n.set("visible", 0.0);
    }
}
// Root background uses the shipped texture at screen dimensions.
if (n.type == "spriteComponent" && n.name == "Sprite" && owner == "bg") {
    n.set("width", 640.0);
    n.set("height", 320.0);
}
return true;
}
;
menu.initialize();
if (name == "store") {
    populateMarket(menu);
    if (auto title = menu.find(menu.root(), "StoreTitle"))
        setText(menu, title, "Text", "Monsters");
    for (auto label : {"LeftEnd", "RightEnd"})
        if (auto title = menu.find(menu.root(), "StoreTitle"))
            if (auto id = menu.find(title, label))
                menu.node(id).set("spriteName", std::string("bookend_monsters"));
    for (auto label : {"CoinsFilter", "DiamondFilter", "FoodFilter", "FadeLayer"})
        if (auto id = menu.find(menu.root(), label))
            menu.node(id).set("visible", 0.0);
} else if (name == "popup_confirmation") {
    if (auto bg = menu.find(menu.root(), "bg"))
        menu.node(bg).set("xOffset", 0.0);
    if (auto title = menu.find(menu.root(), "TitleLabel"))
        setText(menu, title, "Text", "CONFIRMATION_TITLE");
    if (auto notification = menu.find(menu.root(), "Notification"))
        setText(menu, notification, "Text", confirmationText_);
    if (auto fade = menu.find(menu.root(), "FadedBG"))
        if (auto sprite = menu.find(fade, "Sprite"))
            menu.node(sprite).set("alpha", .5);
    for (auto button : {"YesButton", "NoButton"})
        if (auto id = menu.find(menu.root(), button)) {
            if (auto touch = menu.find(id, "Touch"))
                menu.node(touch).set("enabled", 1.0);
            for (auto sprite : {"UpSprite", "DownSprite", "Overlay"})
                if (auto sp = menu.find(id, sprite))
                    menu.node(sp).set("size", .35);
            if (auto sp = menu.find(id, "DownSprite"))
                menu.node(sp).set("visible", 0.0);
        }
} else if (name == "popup_hatch_monster") {
    if (auto id = menu.find(menu.root(), "MonsterName"))
        setText(menu, id, "Text", localBalance::name(egg_) ? localBalance::name(egg_) : egg_);
    if (auto id = menu.find(menu.root(), "MonsterAnim"))
        if (auto sprite = menu.find(id, "Sprite")) {
            auto& n = menu.node(sprite);
            n.set("animationName", fileFor(egg_));
            n.set("composition", std::string("Store"));
            n.set("size", .65);
        }
    if (auto id = menu.find(menu.root(), "ShareButton"))
        menu.node(id).set("visible", 0.0);
}
updateHud(menu);
menu.solve();
menu.reuseUnchangedLayout = true;
}

void WorldRuntime::initHud() {
    initMenu(hud_, "hud");
}

void WorldRuntime::openMenu(const std::string& name) {
    if (name == "world") {
        popup_.reset();
        popupName_.clear();
        return;
    }
    if (name == "close") {
        back();
        return;
    }
    if (name != "store_categoryselect" && name != "store" && name != "options" &&
        name != "friends" && name != "island_select" && name != "goals" &&
        name != "popup_hatch_monster" && name != "popup_confirmation")
        return;
    auto menu = std::make_unique<sys::menu_redux::MenuRuntime>(root_);
    initMenu(*menu, name);
    popupName_ = name;
    popup_ = std::move(menu);
}

void WorldRuntime::back() {
    if (popupName_ == "store") {
        openMenu("store_categoryselect");
        return;
    }
    popup_.reset();
    popupName_.clear();
    selected_.clear();
    placingEgg_ = false;
    selectedMonster_ = 0;
    nurserySelected_ = false;
}

const ContextBarData& WorldRuntime::activeContext() const {
    if (nurserySelected_)
        return egg_.empty() ? nurseryIdle_ : nurseryOccupied_;
    if (selectedMonster_ && monsters_.count(selectedMonster_))
        return monsterContext_;
    return context_;
}

int WorldRuntime::contextHit(float x, float y) const {
    if (viewMode_ || popup_ || y < 269 || y > 320)
        return -1;
    const auto& ctx = activeContext();
    for (size_t i = 0; i < ctx.buttons.size(); ++i) {
        float left = 640.f - float(ctx.buttons.size()) * 48.f + float(i) * 48.f;
        if (x >= left && x < left + 48)
            return int(i);
    }
    return -1;
}

void WorldRuntime::submitContext(sys::gfx::GfxManager& manager) {
    if (viewMode_ || popup_)
        return;
    const auto& ctx = activeContext();
    for (size_t i = 0; i < ctx.buttons.size(); ++i) {
        const auto& b = ctx.buttons[i];
        float x = 640.f - float(ctx.buttons.size()) * 48.f + float(i) * 48.f + 24.f;
        auto draw = [&](const std::string& name, float scale, float y) {
            auto cell = buttons_->findSpriteByName(name);
            if (!cell)
                return;
            sys::gfx::GfxSprite sprite;
            sprite.image = buttonImage_;
            sprite.cell = *cell;
            if (contextTouch_ == int(i))
                sprite.SetColor(180, 180, 180, 255);
            sprite.SetTransform(
                sys::gfx::Matrix::translation(x - cell->ow * scale / 2, y - cell->oh * scale / 2) *
                sys::gfx::Matrix::scale(scale, scale));
            manager.submit(sprite);
        };
        draw(ctx.base, .32f, 286);
        auto image = b.image;
        auto label = b.label;
        if (b.action == "mute_object" && selectedMonster_ && monsters_.at(selectedMonster_).muted) {
            image = "button_unmute";
            label = "CONTEXTBAR_UNMUTE_LABEL";
        }
        if (b.action == "hatch_monster") {
            auto now = std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::system_clock::now().time_since_epoch())
                           .count();
            if (now >= eggHatches_)
                label = "PLACE";
        }
        draw(image, .29f * b.scale, 286);
        if (contextFont_) {
            auto text = strings_.getText(label);
            if (text != label && !text.empty()) {
                auto layout = contextFont_->layout(text, .16f, 46, false, true, 1, 12);
                contextFont_->submit(manager, layout, x - 23, 305, {255, 255, 255, 255}, -2);
            }
        }
    }
}

void WorldRuntime::update(const sfs::SFSObjectWrapper& state) {
    if (!state.getBool("ok")) {
        notice_ = state.getString("message", "Local request rejected");
        return;
    }
    coins_ = state.getInt("coins");
    diamonds_ = state.getInt("diamonds");
    food_ = state.getInt("food");
    xp_ = state.getInt("xp");
    level_ = state.getInt("level", 1);
    egg_.clear();
    eggId_ = 0;
    eggHatches_ = 0;
    if (auto egg = state.getSFSObj("nursery")) {
        egg_ = egg->getString("type");
        eggId_ = egg->getInt("user_egg_id");
        eggHatches_ = egg->getLong("hatches_on");
    }
    updateNursery();
    auto list = state.getSFSArray("monsters");
    if (!list)
        throw std::runtime_error("Local world lacks monsters");
    std::set<int> seen;
    for (const auto& v : list->values) {
        auto p = std::get<std::shared_ptr<sfs::SFSObjectWrapper>>(v);
        int id = p->getInt("user_monster_id");
        auto type = p->getString("type");
        if (!catalog_.count(type))
            throw std::runtime_error("Unknown local monster");
        seen.insert(id);
        auto it = monsters_.find(id);
        if (it == monsters_.end()) {
            auto res = LoaderAEAnim::load(resources_, root_, fileFor(type));
            auto animation = std::make_unique<sys::gfx::AEAnim>(res);
            animation->setAnimation("Idle");
            it = monsters_
                     .emplace(id, Monster{id, 0, 0, type, 1, 0, false, std::move(res),
                                          std::move(animation)})
                     .first;
        }
        it->second.x = p->getInt("pos_x");
        it->second.y = p->getInt("pos_y");
        it->second.level = p->getInt("level", 1);
        it->second.coins = p->getInt("collected_coins");
        it->second.muted = p->getBool("muted");
    }
    for (auto it = monsters_.begin(); it != monsters_.end();)
        if (!seen.count(it->first))
            it = monsters_.erase(it);
        else
            ++it;
}

void WorldRuntime::cue(const MidiNote& note) {
    auto type = trackType(note.track, "_Monster");
    auto dance = trackType(note.track, "_Dance");
    auto animationTrack = trackType(note.track, "_Animation");
    auto name = sampleName(1, note);
    bool audible = note.track == "Bass";
    for (auto& pair : monsters_) {
        auto& m = pair.second;
        if (m.muted)
            continue;
        if (m.type == type) {
            audible = true;
            if (m.animation->hasAnimation(name))
                m.animation->setAnimation(name);
        } else if (m.type == animationTrack && note.note == 72) {
            // Note 72 coincides with the first performance sample. Prefer
            // an existing performance composition rather than synthesize it.
            std::string performance = "01-" + m.type + "_Monster_01";
            if (m.animation->hasAnimation(performance))
                m.animation->setAnimation(performance);
        } else if (m.type == dance && !m.animation->playing()) {
            auto clip = "01-" + m.type + "_Dance_01";
            if (m.animation->hasAnimation(clip))
                m.animation->setAnimation(clip);
        }
    }
    if (audible && !name.empty() && audio_.size() < 64 &&
        std::filesystem::is_regular_file(root_ / "audio/music" / (name + ".ogg")))
        audio_.push_back(name);
}

void WorldRuntime::tick(float dt) {
    island_.tick(dt);
    for (auto& p : monsters_) {
        auto& animation = *p.second.animation;
        animation.tick(dt);
        if (!animation.playing())
            animation.setAnimation("Idle");
    }
    for (const auto& note : song_.advance(dt))
        cue(note);
    if (nursery_)
        nursery_->tick(dt);
    updateNursery();
    updateHud(hud_);
    hud_.tick(dt);
    if (popup_)
        popup_->tick(dt);
    if (!pendingMenu_.empty()) {
        auto name = std::move(pendingMenu_);
        pendingMenu_.clear();
        openMenu(name);
    }
}

void WorldRuntime::submit(sys::gfx::GfxManager& manager) {
    using sys::gfx::Matrix;
    auto camera = Matrix::translation(320 + panX_, 160 + panY_) * Matrix::scale(zoom_, zoom_) *
                  Matrix::translation(-320, -160);
    const float scale = 640.f / island_.animation().width();
    auto map = Matrix::scale(scale, scale);
    // Rev 1 composition positions already use the 3744x1872 canvas.
    // The centered flag does not authorize an extra half-canvas translation.
    manager.setLayerOffset(0);
    island_.submitBackground(manager, camera * map);
    manager.setLayerOffset(4);
    grid_.submit(manager, camera * map);
    manager.setLayerOffset(8);
    island_.submitForeground(manager, camera * map);
    std::vector<const Monster*> sorted;
    for (const auto& p : monsters_)
        sorted.push_back(&p.second);
    std::stable_sort(sorted.begin(), sorted.end(), [](auto a, auto b) { return a->y < b->y; });
    manager.setLayerOffset(16);
    submitNursery(manager, camera, scale);
    for (auto m : sorted) {
        const bool preview = touching_ && moving_ == m->id && dragged_;
        const float x = preview ? previewX_ : float(m->x);
        const float y = preview ? previewY_ : float(m->y);
        auto matrix = camera * Matrix::translation(x, y) * Matrix::scale(scale, scale);
        matrix = matrix * Matrix::translation(-m->animation->width() / 2, -m->animation->height());
        renderer_.submit(manager, *m->animation, matrix);
    }
    manager.setLayerOffset(128);
    for (const auto& n : hud_.nodes())
        if (n.parent == hud_.root() && n.name != "ViewButton")
            hud_.node(n.id).set("visible", viewMode_ ? 0.0 : 1.0);
    hud_.submit(manager);
    submitContext(manager);
    if (popup_) {
        manager.setLayerOffset(256);
        popup_->submit(manager);
    }
    manager.setLayerOffset(0);
}

std::string WorldRuntime::catalog() const {
    std::string result;
    for (const auto& type : catalog_) {
        if (!result.empty())
            result += '\n';
        result += type;
    }
    return result;
}

std::string WorldRuntime::takeAudio() {
    std::string result;
    for (const auto& clip : audio_) {
        if (!result.empty())
            result += '\n';
        result += clip;
    }
    audio_.clear();
    return result;
}

std::string WorldRuntime::takeNotice() {
    std::string result;
    result.swap(notice_);
    return result;
}

void WorldRuntime::select(std::string type) {
    if (!type.empty() && !catalog_.count(type))
        throw std::invalid_argument("Unknown monster");
    selected_ = std::move(type);
}

void WorldRuntime::clampCamera() {
    panX_ = std::clamp(panX_, -320.f * (zoom_ - 1), 320.f * (zoom_ - 1));
    panY_ = std::clamp(panY_, -160.f * (zoom_ - 1), 160.f * (zoom_ - 1));
}

void WorldRuntime::zoom(float factor) {
    if (!std::isfinite(factor) || factor <= 0)
        return;
    zoom_ = std::clamp(zoom_ * factor, 1.f, 3.f);
    clampCamera();
}

void WorldRuntime::touch(int phase, float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y))
        return;
    if (popup_) {
        if (phase == 0) {
            marketTouchX_ = x;
            marketStart_ = marketScroll_;
            marketDrag_ = false;
            popup_->touchDown(x, y);
        } else if (phase == 1) {
            if (popupName_ == "store" && (marketDrag_ || std::abs(x - marketTouchX_) > 6)) {
                if (!marketDrag_)
                    popup_->touchCancel();
                marketDrag_ = true;
                marketScroll_ =
                    std::clamp(marketStart_ + marketTouchX_ - x, 0.f,
                               std::max(0.f, float(storeCards_.size()) * 166.f - 610.f));
                layoutMarket(*popup_);
            } else
                popup_->touchDrag(x, y);
        } else if (phase == 2) {
            if (!marketDrag_)
                popup_->touchUp(x, y);
        } else if (phase == 3)
            popup_->touchCancel();
        return;
    }
    if (phase == 0) {
        contextTouch_ = contextHit(x, y);
        if (contextTouch_ >= 0)
            return;
    } else if (contextTouch_ >= 0) {
        if (phase == 2) {
            int hit = contextHit(x, y), old = contextTouch_;
            contextTouch_ = -1;
            if (hit == old) {
                auto action = activeContext().buttons.at(hit).action;
                handleContext(action);
            }
        } else if (phase == 3)
            contextTouch_ = -1;
        return;
    }
    auto worldX = [&] { return (x - 320 - panX_) / zoom_ + 320; };
    auto worldY = [&] { return (y - 160 - panY_) / zoom_ + 160; };
    if (phase == 0) {
        touching_ = true;
        dragged_ = false;
        touchX_ = x;
        touchY_ = y;
        moving_ = 0;
        hudTouch_ = hud_.hitTest(x, y) != 0;
        if (hudTouch_) {
            hud_.touchDown(x, y);
            return;
        }
        if (selected_.empty()) {
            float nearest = 22.f * 22.f;
            for (const auto& p : monsters_) {
                auto& m = p.second;
                float d = (worldX() - m.x) * (worldX() - m.x) + (worldY() - m.y) * (worldY() - m.y);
                if (d < nearest) {
                    nearest = d;
                    moving_ = m.id;
                }
            }
        }
        previewX_ = worldX();
        previewY_ = worldY();
    } else if (phase == 1 && touching_) {
        if (hudTouch_) {
            hud_.touchDrag(x, y);
            return;
        }
        const auto dx = x - touchX_, dy = y - touchY_;
        if (dragged_ || std::abs(dx) + std::abs(dy) > 3) {
            dragged_ = true;
            if (moving_) {
                previewX_ = worldX();
                previewY_ = worldY();
            } else if (selected_.empty()) {
                panX_ += dx;
                panY_ += dy;
                clampCamera();
            }
            touchX_ = x;
            touchY_ = y;
        }
    } else if (phase == 2 && touching_) {
        touching_ = false;
        if (hudTouch_) {
            hud_.touchUp(x, y);
            return;
        }
        sfs::SFSObjectWrapper p;
        if (!dragged_ && !placingEgg_ && selected_.empty()) {
            if (std::abs(worldX() - nurseryPos_.first) < 24 &&
                std::abs(worldY() - nurseryPos_.second) < 35) {
                nurserySelected_ = true;
                selectedMonster_ = 0;
                nurseryTap();
                moving_ = 0;
                return;
            }
            if (moving_) {
                selectedMonster_ = moving_;
                nurserySelected_ = false;
                moving_ = 0;
                return;
            }
        }
        if (!dragged_ && !placingEgg_ && selected_.empty()) {
            selectedMonster_ = 0;
            nurserySelected_ = false;
        }
        auto tile = grid_.nearest(worldX() * 3744 / 640, worldY() * 1872 / 320, true);
        if (!tile) {
            moving_ = 0;
            return;
        }
        p.put("pos_x", int32_t(std::lround(tile->x * 640 / 3744)));
        p.put("pos_y", int32_t(std::lround(tile->y * 320 / 1872)));
        if (placingEgg_ && !dragged_) {
            p.put("user_egg_id", eggId_);
            auto state = sfs_.request("gs_hatch_egg", p);
            if (state.getBool("ok")) {
                placingEgg_ = false;
                selected_.clear();
            }
            update(state);
        } else if (!selected_.empty() && !dragged_) {
            p.put("type", selected_);
            // No direct monster creation: purchase and hatch must precede placement.
            auto state = sfs_.request("gs_hatch_egg", p);
            if (state.getBool("ok"))
                selected_.clear();
            update(state);
        } else if (moving_ && dragged_) {
            p.put("user_monster_id", int32_t(moving_));
            update(sfs_.request("gs_move_monster", p));
        }
        moving_ = 0;
    } else if (phase == 3) {
        if (hudTouch_)
            hud_.touchCancel();
        touching_ = false;
        moving_ = 0;
    }
}

void WorldRuntime::setText(sys::menu_redux::MenuRuntime& menu, unsigned parent,
                           const std::string& child, const std::string& value) {
    if (auto id = menu.find(parent, child)) {
        auto& n = menu.node(id);
        n.set("text", value);
        n.set("font", std::string("font_main_MSM"));
        n.set("autoScale", 1.0);
        n.set("visible", 1.0);
    }
}

void WorldRuntime::updateHud(sys::menu_redux::MenuRuntime& menu) {
    for (auto value : {std::pair<const char*, int>{"CoinCounter", coins_},
                       {"DiamondCounter", diamonds_},
                       {"FoodCounter", food_},
                       {"XpBar", level_}})
        if (auto id = menu.find(menu.root(), value.first))
            setText(menu, id, "Text", std::to_string(value.second));
}

int WorldRuntime::monsterId(const std::string& type) const {
    if (auto list = libraries_.getSFSArray("monsters_data"))
        for (const auto& v : list->values) {
            auto p = std::get<std::shared_ptr<sfs::SFSObjectWrapper>>(v);
            if (p->getString("genes") == type)
                return p->getInt("monster_id");
        }
    return 0;
}

void WorldRuntime::populateMarket(sys::menu_redux::MenuRuntime& menu) {
    storeCards_.clear();
    marketScroll_ = 0;
    storeSelection_.clear();
    auto parent = menu.find(menu.root(), "StoreItems");
    if (!parent)
        throw std::runtime_error("Original StoreItems missing");
    auto rows = libraries_.getSFSArray("store_item_data");
    if (!rows)
        throw std::runtime_error("Missing store library");
    std::vector<std::string> types;
    for (const auto& v : rows->values) {
        auto row = std::get<std::shared_ptr<sfs::SFSObjectWrapper>>(v);
        auto type = row->getString("genes");
        if (catalog_.count(type))
            types.push_back(type);
    }
    std::sort(types.begin(), types.end(),
              [](auto& a, auto& b) { return a.size() != b.size() ? a.size() < b.size() : a < b; });
    for (const auto& type : types) {
        sys::res::XmlNode def;
        def.name = "template";
        def.attributes["type"] = "template_storeitem";
        def.attributes["name"] = "storeItem" + std::to_string(storeCards_.size());
        auto card = menu.appendTemplate(parent, def);
        storeCards_[card] = type;
        auto& n = menu.node(card);
        n.set("width", 150.0);
        n.set("height", 205.0);
        n.set("priority", -18.0);
        n.set("absoluteY", 65.0);
        if (auto id = menu.find(card, "Sprite")) {
            auto& p = menu.node(id);
            p.set("width", 150.0);
            p.set("height", 205.0);
        }
        for (auto name :
             {"NewLabel", "SaleLabel", "CurrencyAmount", "CurrencyCost", "DiamondCost", "FoodCost",
              "OtherCost", "LevelReq", "maxAmount", "monsterCount", "RemixButton"})
            if (auto id = menu.find(card, name))
                menu.node(id).set("visible", 0.0);
        if (auto id = menu.find(card, "TitleFrame")) {
            auto& p = menu.node(id);
            p.set("width", 135.0);
            p.set("height", 30.0);
            setText(menu, id, "Text", localBalance::name(type) ? localBalance::name(type) : type);
        }
        if (auto id = menu.find(card, "CoinCost"))
            setText(menu, id, "Text", std::to_string(localBalance::eggCost(type)));
        if (auto id = menu.find(card, "MonsterAnim"))
            if (auto sprite = menu.find(id, "Sprite")) {
                auto& p = menu.node(sprite);
                p.set("animationName", fileFor(type));
                p.set("composition", std::string("Store"));
                p.set("size", .65);
                p.set("visible", 1.0);
            }
        if (auto id = menu.find(card, "Touch")) {
            auto& p = menu.node(id);
            p.set("enabled", 1.0);
            p.set("touchEnabled", 1.0);
        }
    }
    if (auto info = menu.find(menu.root(), "InfoPane"))
        menu.node(info).set("visible", 0.0);
    layoutMarket(menu);
}

void WorldRuntime::layoutMarket(sys::menu_redux::MenuRuntime& menu) {
    size_t i = 0;
    for (auto& entry : storeCards_) {
        float x = 16.f + 166.f * float(i++) - marketScroll_;
        menu.node(entry.first).set("absoluteX", double(x));
        menu.node(entry.first).set("visible", (x + 150 > 0 && x < 640) ? 1.0 : 0.0);
    }
    menu.solve();
}

void WorldRuntime::selectStoreItem(const std::string& type) {
    if (!catalog_.count(type))
        return;
    storeSelection_ = type;
    if (!popup_ || popupName_ != "store")
        return;
    auto& menu = *popup_;
    auto info = menu.find(menu.root(), "InfoPane");
    if (!info)
        return;
    auto& n = menu.node(info);
    n.set("visible", 1.0);
    // Original info pane starts hidden and its BuyButton is enabled on selection.
    n.set("absoluteX", 135.0);
    n.set("absoluteY", 82.0);
    n.set("priority", -70.0);
    if (auto id = menu.find(info, "bg")) {
        auto& p = menu.node(id);
        p.set("alpha", 1.0);
        p.set("includeBorder", 0.0);
    }
    if (auto id = menu.find(info, "ObjectDesc")) {
        setText(menu, id, "Text",
                std::string(localBalance::name(type) ? localBalance::name(type) : type) + "  -  " +
                    std::to_string(localBalance::eggCost(type)) + " coins");
        if (auto text = menu.find(id, "Text"))
            menu.node(text).set("alpha", 1.0);
    }
    if (auto id = menu.find(info, "BuyButton")) {
        setText(menu, id, "Text", "BUY_BUTTON");
        if (auto touch = menu.find(id, "Touch"))
            menu.node(touch).set("enabled", 1.0);
    }
    menu.solve();
}

void WorldRuntime::buyEgg() {
    if (storeSelection_.empty())
        return;
    sfs::SFSObjectWrapper p;
    p.put("monster_id", int32_t(monsterId(storeSelection_)));
    auto state = sfs_.request("gs_buy_egg", p);
    if (state.getBool("ok")) {
        pendingMenu_ = "world";
        storeSelection_.clear();
    }
    update(state);
    if (popup_)
        updateHud(*popup_);
}

void WorldRuntime::updateNursery() {
    if (!nursery_)
        return;
    auto now = std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
                   .count();
    const std::string wanted = egg_.empty()         ? "structure_nursery"
                               : now >= eggHatches_ ? "structure_nursery_finished"
                                                    : "structure_nursery_lit";
    if (nurseryClip_ != wanted) {
        nursery_->setAnimation(wanted);
        nurseryClip_ = wanted;
    }
}

void WorldRuntime::submitNursery(sys::gfx::GfxManager& manager, const sys::gfx::Matrix& camera,
                                 float scale) {
    if (!nursery_)
        return;
    auto matrix = camera * sys::gfx::Matrix::translation(nurseryPos_.first, nurseryPos_.second) *
                  sys::gfx::Matrix::scale(scale, scale) *
                  sys::gfx::Matrix::translation(-nursery_->width() / 2, -nursery_->height() / 2);
    renderer_.submit(manager, *nursery_, matrix);
}

void WorldRuntime::nurseryTap() {
    update(sfs_.request("gs_player"));
    if (egg_.empty())
        return;
    auto now = std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
                   .count();
    if (now >= eggHatches_)
        openMenu("popup_hatch_monster");
    // Occupied nursery context exposes the original speed-up button.
}

void WorldRuntime::eggAction(const std::string& action) {
    if (egg_.empty())
        return;
    if (action == "place") {
        auto now = std::chrono::duration_cast<std::chrono::seconds>(
                       std::chrono::system_clock::now().time_since_epoch())
                       .count();
        if (now < eggHatches_)
            return;
        placingEgg_ = true;
        selected_ = egg_;
        pendingMenu_ = "world";
        return;
    }
    sfs::SFSObjectWrapper p;
    p.put("user_egg_id", eggId_);
    auto state = sfs_.request(action, p);
    if (state.getBool("ok"))
        pendingMenu_ = "world";
    update(state);
}

void WorldRuntime::monsterAction(const std::string& action) {
    if (!selectedMonster_)
        return;
    sfs::SFSObjectWrapper p;
    p.put("user_monster_id", int32_t(selectedMonster_));
    if (action == "gs_mute_monster")
        p.put("muted", !monsters_.at(selectedMonster_).muted);
    auto state = sfs_.request(action, p);
    if (state.getBool("ok") && action == "gs_sell_monster")
        selectedMonster_ = 0;
    update(state);
}

void WorldRuntime::confirm(const std::string& action, const std::string& text) {
    confirmationAction_ = action;
    confirmationText_ = text;
    openMenu("popup_confirmation");
}

void WorldRuntime::handleContext(const std::string& action) {
    if (action == "show_market")
        openMenu("store_categoryselect");
    else if (action == "show_options")
        openMenu("options");
    else if (action == "show_friends")
        openMenu("friends");
    else if (action == "show_map")
        openMenu("island_select");
    else if (action == "buy_spore")
        openMenu("store");
    else if (action == "hatch_monster") {
        auto now = std::chrono::duration_cast<std::chrono::seconds>(
                       std::chrono::system_clock::now().time_since_epoch())
                       .count();
        if (!egg_.empty() && now >= eggHatches_)
            openMenu("popup_hatch_monster");
        else if (!egg_.empty())
            confirm("gs_speed_up_hatching",
                    "Finish hatching for 1 diamond? (" + std::to_string(eggHatches_ - now) + "s)");
    } else if (action == "collect_currency")
        monsterAction("gs_collect_monster");
    else if (action == "feed_monster")
        monsterAction("gs_feed_monster");
    else if (action == "mute_object")
        monsterAction("gs_mute_monster");
    else if (action == "sell_object" && selectedMonster_)
        confirm("gs_sell_monster", "Sell this monster?");
    // Original Move is performed by dragging the selected monster.
    // Info and structure moving are not bound until their data is recovered.
}

std::pair<float, float> WorldRuntime::menuButtonCenter(const std::string& owner) const {
    if (!popup_)
        throw std::runtime_error("No active menu");
    auto id = popup_->find(popup_->root(), owner);
    if (!id)
        throw std::runtime_error("Missing menu element " + owner);
    if (auto t = popup_->find(id, "Touch"))
        id = t;
    auto b = popup_->node(id).bounds;
    if (b.w <= 0 || b.h <= 0)
        throw std::runtime_error("Empty menu button " + owner);
    return {b.x + b.w * .5f, b.y + b.h * .5f};
}
} // namespace game
