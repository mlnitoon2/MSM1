#pragma once
#include "sfs/SFSObjectWrapper.h"
#include <filesystem>
#include <set>

namespace game::db {
    sfs::SFSObjectWrapper buildLibraries(const std::filesystem::path& data);
    std::set<std::string> islandCatalog(const sfs::SFSObjectWrapper& libs, unsigned island);
} // namespace game::db
