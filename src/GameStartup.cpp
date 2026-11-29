#include "game/GameStartup.h"
#include "game/ResourceLoaders.h"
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
            auto animation = game::LoaderAEAnim::load(resources, root_, entry.name);
            for (const auto& image : animation->images)
                if (std::filesystem::path(image.path).extension() == ".xml")
                    retained_.push_back(
                        game::LoaderSpriteSheet::load(resources, root_, image.path));
            retained_.push_back(std::move(animation));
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
