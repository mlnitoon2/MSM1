#include "game/WorldRuntime.h"
#include "game/ResourceLoaders.h"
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
          context_(ContextBarData::readDefault(root_ / "xml_bin/contextbar_def.bin")) {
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
        menu.load(xml);
        menu.resize(640, 320);
        menu.localizeText = [this](const auto& key) {
            auto value = strings_.getText(key);
            return value.empty() ? key : value;
        };
        menu.nativeEvent = [this, name](auto& m, unsigned id, const std::string& event) {
            auto& n = m.node(id);
            auto owner = m.node(m.owner(id)).name;
            if (event == "onTouchUp") {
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
            if (event != "onInit")
                return true;
            // The portable literal adapter does not evaluate nested game expressions.
            // Use the original expressions from onInit, including arithmetic scale.
            m.applyLiteralProperties(id);
            auto it = n.events.find("onInit");
            if (it != n.events.end()) {
                auto source = it->second.source;
                for (const auto& pair :
                     {std::pair<std::string, std::string>{"lua_sys.screenWidth()", "screenWidth()"},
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
                if (n.type == "textComponent") {
                    n.set("font", std::string(source.find("getTitleFont") != std::string::npos
                                                  ? "font_Cooper_70"
                                                  : "font_main_MSM"));
                    if (n.text("text") == "$text")
                        n.set("text", std::string());
                    n.set("alignment", 1.0);
                }
            }
            if (n.type == "ninesliceComponent" && name == "hud") {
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
        };
        menu.initialize();
        menu.reuseUnchangedLayout = true;
    }

    void WorldRuntime::initHud() {
        initMenu(hud_, "hud");
    }

    void WorldRuntime::openMenu(const std::string& name) {
        if (name == "close") {
            back();
            return;
        }
        if (name != "store_categoryselect" && name != "store" && name != "options" &&
            name != "friends" && name != "island_select" && name != "goals")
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
    }

    int WorldRuntime::contextHit(float x, float y) const {
        if (viewMode_ || popup_ || y < 269 || y > 320)
            return -1;
        for (size_t i = 0; i < context_.buttons.size(); ++i) {
            float left = 640.f - 4 * 48.f + float(i) * 48.f;
            if (x >= left && x < left + 48)
                return int(i);
        }
        return -1;
    }

    void WorldRuntime::submitContext(sys::gfx::GfxManager& manager) {
        if (viewMode_ || popup_)
            return;
        for (size_t i = 0; i < context_.buttons.size(); ++i) {
            const auto& b = context_.buttons[i];
            float x = 640.f - 4 * 48.f + float(i) * 48.f + 24.f;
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
            draw(context_.base, .32f, 291);
            draw(b.image, .29f * b.scale, 291);
        }
    }

    void WorldRuntime::update(const sfs::SFSObjectWrapper& state) {
        if (!state.getBool("ok")) {
            notice_ = state.getString("message", "Local request rejected");
            return;
        }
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
                         .emplace(id, Monster{id, 0, 0, type, std::move(res), std::move(animation)})
                         .first;
            }
            it->second.x = p->getInt("pos_x");
            it->second.y = p->getInt("pos_y");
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
        island_.submit(manager, camera * map);
        manager.setLayerOffset(8);
        grid_.submit(manager, camera * map);
        std::vector<const Monster*> sorted;
        for (const auto& p : monsters_)
            sorted.push_back(&p.second);
        std::stable_sort(sorted.begin(), sorted.end(), [](auto a, auto b) { return a->y < b->y; });
        manager.setLayerOffset(16);
        for (auto m : sorted) {
            const bool preview = touching_ && moving_ == m->id && dragged_;
            const float x = preview ? previewX_ : float(m->x);
            const float y = preview ? previewY_ : float(m->y);
            auto matrix = camera * Matrix::translation(x, y) * Matrix::scale(scale, scale);
            matrix =
                matrix * Matrix::translation(-m->animation->width() / 2, -m->animation->height());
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
            if (phase == 0)
                popup_->touchDown(x, y);
            else if (phase == 1)
                popup_->touchDrag(x, y);
            else if (phase == 2)
                popup_->touchUp(x, y);
            else if (phase == 3)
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
                    const auto& action = context_.buttons[hit].action;
                    if (action == "show_market")
                        openMenu("store_categoryselect");
                    else if (action == "show_options")
                        openMenu("options");
                    else if (action == "show_friends")
                        openMenu("friends");
                    else if (action == "show_map")
                        openMenu("island_select");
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
                    float d =
                        (worldX() - m.x) * (worldX() - m.x) + (worldY() - m.y) * (worldY() - m.y);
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
            auto tile = grid_.nearest(worldX() * 3744 / 640, worldY() * 1872 / 320, true);
            if (!tile) {
                moving_ = 0;
                return;
            }
            p.put("pos_x", int32_t(std::lround(tile->x * 640 / 3744)));
            p.put("pos_y", int32_t(std::lround(tile->y * 320 / 1872)));
            if (!selected_.empty() && !dragged_) {
                p.put("type", selected_);
                auto state = sfs_.request("local_place_monster", p);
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
} // namespace game
