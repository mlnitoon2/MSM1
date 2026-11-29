#include "game/MidiSong.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace game {
    namespace {
        struct Reader {
            const std::vector<uint8_t>& bytes;
            size_t pos, end;

            uint8_t byte() {
                if (pos >= end)
                    throw std::runtime_error("Truncated MIDI");
                return bytes[pos++];
            }

            uint32_t big(unsigned n) {
                uint32_t result = 0;
                while (n--)
                    result = (result << 8) | byte();
                return result;
            }

            uint32_t vlq() {
                uint32_t v = 0;
                for (int i = 0; i < 4; ++i) {
                    auto b = byte();
                    v = (v << 7) | (b & 127);
                    if (!(b & 128))
                        return v;
                }
                throw std::runtime_error("Invalid MIDI variable length");
            }

            void skip(size_t n) {
                if (n > end - pos)
                    throw std::runtime_error("Truncated MIDI data");
                pos += n;
            }

            std::string string(size_t n) {
                auto start = pos;
                skip(n);
                return std::string(bytes.begin() + start, bytes.begin() + pos);
            }
        };

        struct RawNote {
            uint64_t tick;
            std::string track;
            uint8_t note, velocity;
        };

        struct Tempo {
            uint64_t tick;
            uint32_t micros;
        };

        bool suffix(const std::string& text, const std::string& ending) {
            return text.size() >= ending.size() &&
                   text.compare(text.size() - ending.size(), ending.size(), ending) == 0;
        }
    } // namespace

    MidiSong::MidiSong(const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        if (!in)
            throw std::runtime_error("Cannot open original MIDI");
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
        Reader r{bytes, 0, bytes.size()};
        if (r.string(4) != "MThd" || r.big(4) != 6)
            throw std::runtime_error("Invalid MIDI header");
        unsigned format = r.big(2);
        tracks_ = r.big(2);
        division_ = r.big(2);
        if (format > 1 || !tracks_ || tracks_ > 256 || !division_ || division_ & 0x8000)
            throw std::runtime_error("Unsupported MIDI format");
        std::vector<RawNote> raw;
        std::vector<Tempo> tempos{{0, 500000}};
        uint64_t last = 0;
        for (unsigned i = 0; i < tracks_; ++i) {
            if (r.string(4) != "MTrk")
                throw std::runtime_error("Missing MIDI track");
            const auto size = r.big(4);
            if (size > r.end - r.pos)
                throw std::runtime_error("Truncated MIDI track");
            Reader track{bytes, r.pos, r.pos + size};
            r.skip(size);
            uint64_t tick = 0;
            uint8_t running = 0;
            std::string name;
            std::vector<RawNote> trackNotes;
            while (track.pos < track.end) {
                tick += track.vlq();
                auto status = track.byte();
                if (status < 0x80) {
                    if (!running)
                        throw std::runtime_error("Missing MIDI running status");
                    --track.pos;
                    status = running;
                } else if (status < 0xf0)
                    running = status;
                if (status == 0xff) {
                    auto type = track.byte();
                    auto length = track.vlq();
                    if (type == 3)
                        name = track.string(length);
                    else if (type == 0x51 && length == 3) {
                        auto tempo = track.big(3);
                        if (!tempo)
                            throw std::runtime_error("Invalid MIDI tempo");
                        tempos.push_back({tick, tempo});
                    } else {
                        track.skip(length);
                        if (type == 0x2f)
                            break;
                    }
                } else if (status == 0xf0 || status == 0xf7) {
                    auto length = track.vlq();
                    track.skip(length);
                } else if (status >= 0x80 && status < 0xf0) {
                    auto key = track.byte();
                    auto kind = status >> 4;
                    uint8_t value = (kind == 0xc || kind == 0xd) ? 0 : track.byte();
                    if (key > 127 || value > 127)
                        throw std::runtime_error("Invalid MIDI channel data");
                    if (kind == 9 && value)
                        trackNotes.push_back({tick, {}, key, value});
                } else
                    throw std::runtime_error("Unsupported MIDI event");
            }
            if (suffix(name, "_Monster"))
                monsters_.insert(name.substr(0, name.size() - 8));
            for (auto& n : trackNotes) {
                n.track = name;
                raw.push_back(std::move(n));
            }
            last = std::max(last, tick);
        }
        std::stable_sort(tempos.begin(), tempos.end(),
                         [](auto a, auto b) { return a.tick < b.tick; });
        std::stable_sort(raw.begin(), raw.end(),
                         [](const auto& a, const auto& b) { return a.tick < b.tick; });
        uint64_t tick = 0;
        double elapsed = 0;
        size_t tempoIndex = 0;
        auto seconds = [&](uint64_t to) {
            while (tempoIndex + 1 < tempos.size() && tempos[tempoIndex + 1].tick <= to) {
                elapsed += double(tempos[tempoIndex + 1].tick - tick) * tempos[tempoIndex].micros /
                           (division_ * 1e6);
                tick = tempos[++tempoIndex].tick;
            }
            elapsed += double(to - tick) * tempos[tempoIndex].micros / (division_ * 1e6);
            tick = to;
            return elapsed;
        };
        for (const auto& n : raw)
            notes_.push_back({seconds(n.tick), n.track, n.note, n.velocity});
        duration_ = seconds(last);
        if (!(duration_ > 0))
            throw std::runtime_error("Empty MIDI timeline");
    }

    std::vector<MidiNote> MidiSong::advance(double dt) {
        if (!std::isfinite(dt) || dt < 0 || dt > duration_)
            throw std::invalid_argument("Invalid MIDI time step");
        std::vector<MidiNote> result;
        double end = position_ + dt;
        auto collect = [&](double until) {
            while (cursor_ < notes_.size() && notes_[cursor_].seconds <= until)
                result.push_back(notes_[cursor_++]);
        };
        if (end >= duration_) {
            collect(duration_);
            end -= duration_;
            cursor_ = 0;
        }
        collect(end);
        position_ = end;
        return result;
    }

    std::string sampleName(unsigned island, const MidiNote& note) {
        if (note.note < 72 || note.note > 99 ||
            !(suffix(note.track, "_Monster") || note.track == "Bass"))
            return {};
        std::ostringstream name;
        name << std::setfill('0') << std::setw(2) << island << "-" << note.track << "_"
             << std::setw(2) << unsigned(note.note - 71);
        return name.str();
    }
} // namespace game
