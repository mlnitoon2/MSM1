#include "game/Database.h"
#include "game/MidiSong.h"
#include "game/LocalBalance.h"
#include <algorithm>
#include <stdexcept>
#include <cctype>
#include <chrono>

namespace game::db {
    namespace {
        using Object = sfs::SFSObjectWrapper;
        using Array = sfs::SFSArrayWrapper;

        std::shared_ptr<Array> array() {
            return std::make_shared<Array>();
        }

        std::shared_ptr<Object> object() {
            return std::make_shared<Object>();
        }

        std::shared_ptr<Object> graphic(const std::string& file, const std::string& anim,
                                        const std::string& store = {}) {
            auto g = object();
            g->put("file", file);
            g->put("anim", anim);
            if (!store.empty())
                g->put("storeAnim", store);
            return g;
        }

        std::string upper(std::string s) {
            for (char& c : s)
                c = char(std::toupper(static_cast<unsigned char>(c)));
            return s;
        }
    } // namespace

    sfs::SFSObjectWrapper buildLibraries(const std::filesystem::path& root) {
        Object result;
        result.put("last_updated", int64_t(1));
        result.put("server_time", int64_t(std::chrono::duration_cast<std::chrono::seconds>(
                                              std::chrono::system_clock::now().time_since_epoch())
                                              .count()));
        auto monsters = array(), islands = array(), structures = array(), items = array();
        for (const auto& item : std::filesystem::directory_iterator(root / "xml_bin")) {
            auto name = item.path().stem().string();
            if (item.path().extension() != ".bin")
                continue;
            if (name.rfind("monster_", 0) == 0) {
                auto row = object();
                auto genes = upper(name.substr(8));
                row->put("genes", genes);
                int32_t id = 0;
                for (char c : genes)
                    if (c >= 'A' && c <= 'E')
                        id |= 1 << (c - 'A');
                row->put("monster_id", id);
                row->put("name", localBalance::name(genes) ? localBalance::name(genes) : genes);
                row->put("cost_coins", localBalance::eggCost(genes));
                row->put("local_hatch_seconds", localBalance::hatchSeconds(genes));
                auto item = object();
                item->put("monster_id", id);
                item->put("genes", genes);
                item->put("cost_coins", localBalance::eggCost(genes));
                item->put("local_hatch_seconds", localBalance::hatchSeconds(genes));
                items->add(item);
                row->put("graphic", graphic(name + ".bin", "Idle", "Store"));
                monsters->add(row);
            } else if (name.rfind("structure_", 0) == 0 || name.rfind("decoration_", 0) == 0) {
                auto row = object();
                row->put("entity_type",
                         name.rfind("decoration_", 0) == 0 ? "decoration" : name.substr(10));
                row->put("graphic", graphic(name + ".bin", ""));
                structures->add(row);
            }
        }
        for (int i = 1; i <= 3; ++i) {
            auto row = object();
            row->put("island_id", int32_t(i));
            auto number = "0" + std::to_string(i);
            row->put("graphic",
                     graphic("island" + number + ".bin", i == 1 ? "island01_loop01" : "Comp 1"));
            row->put("midi", "audio/music/world" + number + ".mid");
            row->put("tileset", "island" + number +
                                    (i == 1   ? "_grass.bin"
                                     : i == 2 ? "_snow.bin"
                                              : "_sand.bin"));
            MidiSong song(root / "audio/music" / ("world" + number + ".mid"));
            auto available = array();
            for (const auto& code : song.monsters())
                available->add(code);
            row->put("local_monsters", available);
            islands->add(row);
        }
        result.put("monsters_data", monsters);
        result.put("islands_data", islands);
        result.put("structures_data", structures);
        result.put("store_item_data", items);
        for (const auto* table :
             {"level_data", "breedingcombo_data", "store_currency_data", "store_group_data"})
            result.put(table, array()); // original keys, unknown production rows
        return result;
    }

    std::set<std::string> islandCatalog(const Object& libs, unsigned id) {
        auto monsters = libs.getSFSArray("monsters_data"),
             islands = libs.getSFSArray("islands_data");
        if (!monsters || !islands)
            throw std::runtime_error("Missing original library tables");
        std::set<std::string> existing, result;
        for (const auto& item : monsters->values) {
            auto m = std::get<std::shared_ptr<Object>>(item);
            existing.insert(m->getString("genes"));
        }
        for (const auto& item : islands->values) {
            auto i = std::get<std::shared_ptr<Object>>(item);
            if (i->getInt("island_id") != int(id))
                continue;
            auto entries = i->getSFSArray("local_monsters");
            if (!entries)
                throw std::runtime_error("Missing island MIDI catalog");
            for (const auto& v : entries->values) {
                auto type = std::get<std::string>(v);
                if (existing.count(type))
                    result.insert(type);
            }
        }
        return result;
    }
} // namespace game::db
