#pragma once
#include "game/ResourceManifest.h"
#include <filesystem>
#include <functional>
#include <vector>

namespace game {
    // Source-level loading queue. Native Loader subclasses are evidenced by symbols;
    // the portable dispatch callback is not an original ABI.
    class LoadContext {
      public:
        using Load = std::function<void(std::size_t, const ResourceManifest::Entry&)>;
        void prepare(const std::filesystem::path& directory, const std::string& manifest);
        bool load(const Load& callback);
        float completion() const;

        bool complete() const {
            return next_ == jobs_.size();
        }

        std::size_t count() const {
            return jobs_.size();
        }

      private:
        struct Job {
            std::size_t group;
            ResourceManifest::Entry entry;
        };

        std::vector<Job> jobs_;
        std::size_t next_ = 0;
    };
} // namespace game
