#include "game/OriginalAssets.h"
#include <algorithm>
#include <stdexcept>
#include <filesystem>

int main() {
    const auto& paths = msm::requiredAssets();
    if (paths.size() != 6 || std::find(paths.begin(), paths.end(),
        "data/audio/music/world01.mid") == paths.end())
        throw std::runtime_error("Incorrect original asset inventory");
    const auto missing = msm::missingAssets(std::filesystem::temp_directory_path() /
                                            "msm1-nonexistent-asset-test");
    if (missing != paths)
        throw std::runtime_error("Missing asset detection failed");
}
