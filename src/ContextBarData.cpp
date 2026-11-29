#include "game/ContextBarData.h"
#include "game/AssetBinary.h"

namespace game {
    ContextBarData ContextBarData::readDefault(const std::filesystem::path& path) {
        AssetBinary reader(path);
        if (reader.word() != 34)
            throw std::runtime_error("Unexpected context bar inventory");
        ContextBarData data;
        data.name = reader.text();
        if (data.name != "DEFAULT")
            throw std::runtime_error("Missing DEFAULT context");
        // Title and unused field in the first record.
        data.title = reader.text();
        data.base = reader.text();
        reader.text(); // down sprite, empty in DEFAULT
        data.sheet = reader.text();
        data.onInit = reader.text();
        auto n = reader.word();
        if (n != 4)
            throw std::runtime_error("Unexpected default buttons");
        for (unsigned i = 0; i < n; ++i) {
            ContextButton b;
            b.name = reader.text();
            b.image = reader.text();
            b.label = reader.text();
            b.scale = reader.number();
            b.padding = int(reader.word());
            b.attached = reader.text();
            b.action = reader.text();
            b.onInit = reader.text();
            reader.word();
            data.buttons.push_back(std::move(b));
        }
        return data;
    }
} // namespace game
