#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

class ResourceManifest {
  public:
    struct Entry {
        std::string name;
        std::uint32_t flags;
    };

    using Group = std::vector<Entry>;
    // Native read contains six vectors. Group labels remain provisional.
    std::array<Group, 6> groups;
    static ResourceManifest read(const std::filesystem::path& path);
    static ResourceManifest parse(const std::vector<std::uint8_t>& bytes);
    std::size_t size() const;
};
