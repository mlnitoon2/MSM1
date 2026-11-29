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
        p.put("type", "C");
        p.put("pos_x", int32_t(320));
        p.put("pos_y", int32_t(200));
        check(server.request("local_place_monster", p).getBool("ok"));
        check(!server.request("local_place_monster", p).getBool("ok"));
        p.put("user_monster_id", int32_t(1));
        p.put("pos_x", int32_t(350));
        check(server.request("gs_move_monster", p).getBool("ok"));
        check(!server.request("gs_buy_egg", p).getBool("ok"));
    }
    {
        network::LocalSFS server(path, "second-local-session", {"C", "E"});
        auto result = server.request("gs_player");
        auto list = result.getSFSArray("monsters");
        check(list && list->size() == 1);
        auto monster = std::get<std::shared_ptr<sfs::SFSObjectWrapper>>(list->at(0));
        check(monster->getString("type") == "C" && monster->getInt("pos_x") == 350);
    }
    std::filesystem::remove(path);
}
