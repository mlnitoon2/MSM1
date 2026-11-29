#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace game {
    struct ContextButton {
        std::string name, image, label, attached, action, onInit;
        float scale;
        int padding;
    };

    struct ContextBarData {
        std::string name, title, base, sheet, onInit;
        std::vector<ContextButton> buttons;
        static ContextBarData readDefault(const std::filesystem::path& path);
    };
} // namespace game
