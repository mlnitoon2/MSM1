#include "game/LocalSFS.h"
#include <chrono>
#include <stdexcept>

void check(bool value) {
    if (!value)
        throw std::runtime_error("Local SFS regression");
}

int main() {
    auto path =
        std::filesystem::temp_directory_path() /
        ("msm-sfs-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    {
        network::LocalSFS server(path, "test-local-session", {"C", "E"});
        sfs::SFSObjectWrapper libRequest;
        libRequest.put("last_updated", int64_t(0));
        check(server.request("libs", libRequest).getBool("ok"));
        auto initial = server.request("gs_player");
        check(initial.getBool("ok") && initial.getSFSArray("monsters")->size() == 0);
        sfs::SFSObjectWrapper p;
        p.put("monster_id", int32_t(4)); // C
        auto bought = server.request("gs_buy_egg", p);
        check(bought.getBool("ok") && bought.getInt("coins") == 900);
        auto egg = bought.getSFSObj("nursery");
        check(bool(egg));
        check(!server.request("gs_buy_egg", p).getBool("ok"));
        p.put("user_egg_id", egg->getInt("user_egg_id"));
        p.put("pos_x", int32_t(320));
        p.put("pos_y", int32_t(200));
        check(!server.request("gs_hatch_egg", p).getBool("ok"));
        check(server.request("gs_speed_up_hatching", p).getBool("ok"));
        auto hatched = server.request("gs_hatch_egg", p);
        check(hatched.getBool("ok") && !hatched.getSFSObj("nursery"));
        auto monster = std::get<std::shared_ptr<sfs::SFSObjectWrapper>>(
            hatched.getSFSArray("monsters")->at(0));
        p.put("user_monster_id", monster->getInt("user_monster_id"));
        p.put("pos_x", int32_t(350));
        check(server.request("gs_move_monster", p).getBool("ok"));
        for (int i = 0; i < 4; ++i)
            check(server.request("gs_feed_monster", p).getBool("ok"));
        p.put("muted", true);
        check(server.request("gs_mute_monster", p).getBool("ok"));
    }
    {
        network::LocalSFS server(path, "second-local-session", {"C", "E"});
        auto result = server.request("gs_player");
        auto list = result.getSFSArray("monsters");
        check(list && list->size() == 1);
        auto monster = std::get<std::shared_ptr<sfs::SFSObjectWrapper>>(list->at(0));
        check(monster->getString("type") == "C" && monster->getInt("pos_x") == 350);
        check(monster->getInt("level") == 2 && monster->getBool("muted") &&
              result.getInt("food") == 80 && result.getInt("diamonds") == 4);
    }
    std::filesystem::remove(path);
}
