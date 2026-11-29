#include "game/ContextBarData.h"
#include "game/AssetBinary.h"

namespace game {
    ContextBarData ContextBarData::readDefault(const std::filesystem::path& path) {
        return read(path, "DEFAULT");
    }

    ContextBarData ContextBarData::read(const std::filesystem::path& path,
                                        const std::string& name) {
        AssetBinary reader(path);
        if (reader.word() != 34)
            throw std::runtime_error("Unexpected context bar inventory");
        // Verified record starts in the 1.0.2 contextbar_def.bin.
        // Remaining context variants contain additional bar records.
        if (name == "DEFAULT")
            reader.seek(4);
        else if (name == "MONSTER")
            reader.seek(0x5c0);
        else if (name == "NURSERY_IDLE")
            reader.seek(0x155c);
        else if (name == "NURSERY_OCCUPIED")
            reader.seek(0x170c);
        else
            throw std::invalid_argument("Unsupported original context");
        ContextBarData data;
        data.name = reader.text();
        if (data.name != name)
            throw std::runtime_error("Original context record mismatch");
        // Title and unused field in the first record.
        data.title = reader.text();
        data.base = reader.text();
        reader.text(); // down sprite, empty in DEFAULT
        data.sheet = reader.text();
        data.onInit = reader.text();
        auto n = reader.word();
        if (n != (name == "DEFAULT" ? 4u : name == "MONSTER" ? 6u : 3u))
            throw std::runtime_error("Unexpected context button count");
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
