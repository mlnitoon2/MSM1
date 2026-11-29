#include "game/LoadContext.h"
#include <set>
#include <stdexcept>

namespace game {
    void LoadContext::prepare(const std::filesystem::path& directory,
                              const std::string& manifest) {
        std::vector<Job> jobs;
        std::set<std::string> active, visited;
        std::function<void(const std::string&)> visit = [&](const std::string& name) {
            if (name.empty() || name.find_first_of("/\\:") != std::string::npos ||
                name == "." || name == "..")
                throw std::runtime_error("Unsafe manifest dependency: " + name);
            if (active.count(name))
                throw std::runtime_error("Cyclic manifest dependency: " + name);
            if (visited.count(name))
                return;
            if (active.size() >= 64)
                throw std::runtime_error("Manifest nesting limit");
            active.insert(name);
            const auto resource = ResourceManifest::read(directory / name);
            for (std::size_t group = 0; group < resource.groups.size(); ++group) {
                for (const auto& entry : resource.groups[group]) {
                    if (group == 5)
                        visit(entry.name);
                    else
                        jobs.push_back({group, entry});
                }
            }
            active.erase(name);
            visited.insert(name);
        };
        visit(manifest);
        jobs_ = std::move(jobs);
        next_ = 0;
    }

    bool LoadContext::load(const Load& callback) {
        if (complete())
            return false;
        const auto& job = jobs_[next_];
        callback(job.group, job.entry);
        ++next_;
        return true;
    }

    float LoadContext::completion() const {
        return jobs_.empty() ? 1.f : float(next_) / float(jobs_.size());
    }
}
