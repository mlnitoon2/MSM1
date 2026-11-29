#include "game/WorldRuntime.h"
#include "game/ResourceLoaders.h"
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
          catalog_(available(root_, song_)), sfs_(save / "world.sfs", session, catalog_),
          island_(resources_, root_, 1), renderer_(root_), hud_(root_) {
        update(sfs_.request("gs_player"));
        initHud();
    }

    void WorldRuntime::initHud() {
        // Read original Menu Redux definitions, not a replacement HUD image.
        // Only passive initial-state components are enabled until the game
        // SWIG message handlers, economy and menus are implemented.
        auto xml = sys::res::loadXML(root_ / "menus/hud.xml");
        const std::set<std::string> supported{"XpBarBacking", "XpBar", "CoinCounter",
                                              "DiamondCounter", "FoodCounter"};
        xml.children.erase(
            std::remove_if(xml.children.begin(), xml.children.end(),
                           [&](const auto& n) { return !supported.count(n.attr("name")); }),
            xml.children.end());
        // Evaluate known original expressions using the 640-wide preview.
        auto normalize = [&](auto&& self, sys::res::XmlNode& n) -> void {
            for (auto& field : n.attributes) {
                auto& s = field.second;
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
            }
            for (auto& c : n.children)
                self(self, c);
        };
        normalize(normalize, xml);
        hud_.load(xml);
        hud_.resize(640, 320);
        hud_.nativeEvent = [&](auto& menu, unsigned id, const std::string& event) {
            if (event != "onInit")
                return true;
            menu.applyLiteralProperties(id);
            auto& n = menu.node(id);
            if (n.type == "textComponent") {
                n.set("font", std::string("font_main_MSM"));
                n.set("text", std::string(menu.node(menu.owner(id)).name == "XpBar" ? "1" : "0"));
            }
            if (n.type == "spriteSheetComponent" && n.name == "Icon")
                n.set("size", 0.5 * 640.0 / 960.0);
            return true;
        };
        hud_.initialize();
        hud_.reuseUnchangedLayout = true;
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
    }

    void WorldRuntime::submit(sys::gfx::GfxManager& manager) {
        using sys::gfx::Matrix;
        auto camera = Matrix::translation(320 + panX_, 160 + panY_) * Matrix::scale(zoom_, zoom_) *
                      Matrix::translation(-320, -160);
        const float scale = 640.f / island_.animation().width();
        auto map = Matrix::scale(scale, scale);
        if (island_.animation().centered())
            map = Matrix::translation(320, 160) * map;
        island_.submit(manager, camera * map);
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
            if (!m->animation->centered())
                matrix = matrix *
                         Matrix::translation(-m->animation->width() / 2, -m->animation->height());
            renderer_.submit(manager, *m->animation, matrix);
        }
        manager.setLayerOffset(128);
        hud_.submit(manager);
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
        auto worldX = [&] { return (x - 320 - panX_) / zoom_ + 320; };
        auto worldY = [&] { return (y - 160 - panY_) / zoom_ + 160; };
        if (phase == 0) {
            touching_ = true;
            dragged_ = false;
            touchX_ = x;
            touchY_ = y;
            moving_ = 0;
            hudTouch_ = y < 30;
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
            p.put("pos_x", int32_t(std::round(worldX())));
            p.put("pos_y", int32_t(std::round(worldY())));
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
