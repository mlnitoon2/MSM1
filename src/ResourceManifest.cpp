#include "game/ResourceManifest.h"
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace {
    class Reader {
      public:
        explicit Reader(const std::vector<std::uint8_t>& bytes) : bytes_(bytes) {}

        std::uint32_t word() {
            require(4);
            std::uint32_t n = 0;
            for (unsigned i = 0; i < 4; ++i)
                n |= std::uint32_t(bytes_[pos_++]) << (i * 8);
            return n;
        }

        std::string name() {
            const auto n = word();
            if (!n || n > 4096)
                throw std::runtime_error("Invalid manifest string size");
            require(n);
            const auto* data = bytes_.data() + pos_;
            if (data[n - 1] != 0)
                throw std::runtime_error("Unterminated manifest string");
            std::string result(reinterpret_cast<const char*>(data), n - 1);
            if (result.empty() || result.find('\0') != std::string::npos)
                throw std::runtime_error("Invalid manifest string");
            pos_ += n;
            align();
            return result;
        }

        void align() {
            const auto padding = (4 - pos_ % 4) % 4;
            require(padding);
            pos_ += padding;
        }

        std::size_t remaining() const {
            return bytes_.size() - pos_;
        }

      private:
        void require(std::size_t count) {
            if (count > remaining())
                throw std::runtime_error("Truncated resource manifest");
        }

        const std::vector<std::uint8_t>& bytes_;
        std::size_t pos_ = 0;
    };
} // namespace

ResourceManifest ResourceManifest::parse(const std::vector<std::uint8_t>& bytes) {
    Reader reader(bytes);
    ResourceManifest manifest;
    for (auto& group : manifest.groups) {
        const auto count = reader.word();
        if (count > 100000 || count > reader.remaining() / 12)
            throw std::runtime_error("Invalid manifest group count");
        group.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i) {
            auto name = reader.name();
            const auto flags = reader.word();
            group.push_back({std::move(name), flags});
        }
        reader.align();
    }
    if (reader.remaining())
        throw std::runtime_error("Trailing resource manifest bytes");
    return manifest;
}

ResourceManifest ResourceManifest::read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot open manifest: " + path.string());
    std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(in)),
                                   std::istreambuf_iterator<char>());
    return parse(data);
}

std::size_t ResourceManifest::size() const {
    std::size_t count = 0;
    for (const auto& group : groups)
        count += group.size();
    return count;
}
