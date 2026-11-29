#pragma once
#include "sfs/SFSWire.h"
#include <filesystem>
#include <memory>
#include <set>

namespace network {
    // Embedded, single-player SFS2X wire-compatible subset. Only this
    // installation's HTTP auth session is accepted; no public listener.
    class LocalSFS {
      public:
        LocalSFS(const std::filesystem::path& save, std::string session,
                 std::set<std::string> catalog);
        ~LocalSFS();
        LocalSFS(const LocalSFS&) = delete;
        LocalSFS& operator=(const LocalSFS&) = delete;
        sfs::SFSObjectWrapper request(const std::string& command,
                                      const sfs::SFSObjectWrapper& params = {});

      private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };
} // namespace network
