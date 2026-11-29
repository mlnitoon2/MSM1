#include "game/OriginalAssets.h"

namespace msm {
    const std::vector<std::string>& requiredAssets() {
        static const std::vector<std::string> paths{
            "data/xml_bin/game_manifest.bin",
            "data/audio/music/world01.mid",
            "data/audio/music/world02.mid",
            "data/audio/music/world03.mid",
            "data/gfx/menu/logging_in.png",
            "data/text/en.utf8",
        };
        return paths;
    }

    std::vector<std::string> missingAssets(const std::filesystem::path& root) {
        std::vector<std::string> missing;
        for (const auto& path : requiredAssets()) {
            std::error_code ec;
            const auto file = root / path;
            if (!std::filesystem::is_regular_file(file, ec) || ec ||
                std::filesystem::file_size(file, ec) == 0 || ec)
                missing.push_back(path);
        }
        return missing;
    }
} // namespace msm
