#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace msm {
    const std::vector<std::string>& requiredAssets();
    std::vector<std::string> missingAssets(const std::filesystem::path& root);
} // namespace msm
