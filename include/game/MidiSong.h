#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include <set>

namespace game {
    struct MidiNote {
        double seconds;
        std::string track;
        uint8_t note, velocity;
    };

    // Standard MIDI format 0/1, named tracks and tempo changes. Only note-ons
    // dispatch game cues; original note-off and skip-point semantics are TBD.
    class MidiSong {
      public:
        explicit MidiSong(const std::filesystem::path& file);

        const std::vector<MidiNote>& notes() const {
            return notes_;
        }

        const std::set<std::string>& monsters() const {
            return monsters_;
        }

        double duration() const {
            return duration_;
        }

        unsigned tracks() const {
            return tracks_;
        }

        unsigned division() const {
            return division_;
        }

        std::vector<MidiNote> advance(double seconds);

      private:
        std::vector<MidiNote> notes_;
        std::set<std::string> monsters_;
        double duration_ = 0, position_ = 0;
        unsigned tracks_ = 0, division_ = 0;
        size_t cursor_ = 0;
    };

    std::string sampleName(unsigned island, const MidiNote& note);
} // namespace game
