#include "game/GameStartup.h"
#include "sys/File.h"
#include "sys/gfx/AssetImage.h"
#include <stdexcept>

GameStartup::GameStartup(std::filesystem::path root) : root_(std::move(root)) {}

void GameStartup::tickStartup(sys::res::ResourceManager& resources) {
    if (phase_ == Phase::Manifest) {
        context_.prepare(root_ / "xml_bin", "game_manifest.bin");
        phase_ = Phase::Loading;
        return;
    }
    if (phase_ != Phase::Loading)
        return;
    context_.load([&](std::size_t group, const ResourceManifest::Entry& entry) {
        const std::filesystem::path name(entry.name);
        if (name.is_absolute() || entry.name.find('\\') != std::string::npos ||
            entry.name.find(':') != std::string::npos)
            throw std::runtime_error("Unsafe resource name");
        for (const auto& part : name)
            if (part == "..")
                throw std::runtime_error("Unsafe resource name");
        if (group == 0) {
            auto image = resources.acquire<sys::gfx::Image>(entry.name, [&] {
                return sys::gfx::loadAssetImage(root_ / (entry.name + ".png"));
            });
            retained_.push_back(std::move(image));
        } else if (group == 1) {
            // Retain original AE bytes until the early MSM animation layout is recovered.
            auto data = resources.acquire<std::vector<std::uint8_t>>(entry.name, [&] {
                auto bytes = sys::File::readAll(root_ / "xml_bin" / name);
                if (bytes.empty())
                    throw std::runtime_error("Empty animation: " + entry.name);
                return bytes;
            });
            retained_.push_back(std::move(data));
        } else {
            throw std::runtime_error("Unimplemented startup resource group");
        }
    });
    if (context_.complete())
        phase_ = Phase::Login;
}

float GameStartup::completion() const {
    if (phase_ == Phase::Manifest)
        return 0.f;
    if (phase_ == Phase::Login)
        return 1.f;
    return 0.25f + 0.75f * context_.completion();
}
