#include "game/MidiSong.h"
#include <cmath>
#include <stdexcept>

int main(int argc, char** argv) {
    if (argc != 2)
        throw std::runtime_error("Missing staged data");
    const auto root = std::filesystem::path(argv[1]) / "data/audio/music";
    const unsigned tracks[] = {48, 33, 33};
    const double durations[] = {109.714176, 95.999904, 82.285632};
    for (unsigned i = 0; i < 3; ++i) {
        game::MidiSong song(root / ("world0" + std::to_string(i + 1) + ".mid"));
        if (song.tracks() != tracks[i] || song.division() != 480 ||
            std::abs(song.duration() - durations[i]) > 0.001 || song.monsters().empty())
            throw std::runtime_error("Original MIDI inventory mismatch");
        auto first = song.advance(0);
        if (first.empty())
            throw std::runtime_error("Missing time-zero notes");
    }
    game::MidiNote note{0, "C_Monster", 72, 100};
    if (game::sampleName(1, note) != "01-C_Monster_01")
        throw std::runtime_error("Incorrect sample filename");
}
