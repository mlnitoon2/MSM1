#pragma once
#include <algorithm>
#include <cstdint>
#include <string>

namespace game::localBalance {
    // Local balancing only; original production DB rows were not preserved.
    constexpr int32_t startingCoins = 1000, startingDiamonds = 5, startingFood = 100;

    inline int32_t eggCost(const std::string& genes) {
        return genes.size() == 1 ? 100 : genes.size() == 2 ? 250 : genes.size() == 3 ? 500 : 1000;
    }

    inline int64_t hatchSeconds(const std::string& genes) {
        return genes.size() == 1 ? 10 : genes.size() == 2 ? 30 : genes.size() == 3 ? 60 : 120;
    }

    inline int32_t feedCost(int level) {
        return 5 << std::clamp(level - 1, 0, 10);
    }

    inline int32_t coinRate(int level) {
        return 2 * level;
    }

    inline int32_t coinCapacity(int level) {
        return 100 * level;
    }

    inline const char* name(const std::string& genes) {
        // Single element mapping follows the original sprite sheets.
        if (genes == "B")
            return "Noggin";
        if (genes == "C")
            return "Potbelly";
        if (genes == "D")
            return "Toe Jammer";
        if (genes == "E")
            return "Mammott";
        if (genes == "A")
            return "Tweedle";
        if (genes == "BC")
            return "Shrubb";
        if (genes == "BD")
            return "Fwog";
        if (genes == "BE")
            return "Drumpler";
        if (genes == "CD")
            return "Oaktopus";
        if (genes == "CE")
            return "Furcorn";
        if (genes == "DE")
            return "Maw";
        if (genes == "BCD")
            return "Pummel";
        if (genes == "BCE")
            return "Clamble";
        if (genes == "BDE")
            return "T-Rox";
        if (genes == "CDE")
            return "Bowgart";
        if (genes == "BCDE")
            return "Entbrat";
        return nullptr;
    }
} // namespace game::localBalance
