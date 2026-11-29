#pragma once
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace game {
    // FS::ReaderFile little-endian, four-byte-aligned strings.
    class AssetBinary {
      public:
        explicit AssetBinary(const std::filesystem::path& path) {
            std::ifstream in(path, std::ios::binary);
            if (!in)
                throw std::runtime_error("Cannot open " + path.string());
            bytes_.assign(std::istreambuf_iterator<char>(in), {});
        }

        uint32_t word(unsigned n = 4) {
            if (n > 4 || n > bytes_.size() - pos_)
                throw std::runtime_error("Truncated asset");
            uint32_t v = 0;
            for (unsigned i = 0; i < n; ++i)
                v |= uint32_t(bytes_[pos_++]) << (i * 8);
            return v;
        }

        int16_t shortInt() {
            return static_cast<int16_t>(word(2));
        }

        float number() {
            auto v = word();
            float f;
            std::memcpy(&f, &v, 4);
            return f;
        }

        void align() {
            while (pos_ % 4)
                word(1);
        }

        std::string text() {
            auto n = word();
            if (!n || n > 4096 || n > bytes_.size() - pos_ || bytes_[pos_ + n - 1] != 0)
                throw std::runtime_error("Invalid asset string");
            std::string s(reinterpret_cast<const char*>(bytes_.data() + pos_), n - 1);
            pos_ += n;
            align();
            return s;
        }

        void seek(size_t offset) {
            if (offset > bytes_.size())
                throw std::runtime_error("Invalid asset offset");
            pos_ = offset;
        }

        bool end() const {
            return pos_ == bytes_.size();
        }

      private:
        std::vector<uint8_t> bytes_;
        size_t pos_ = 0;
    };
} // namespace game
