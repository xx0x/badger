/*
MIT License

Copyright (c) 2026 Vaclav Mach

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#pragma once

#include <cstdint>
#include <span>

namespace badger
{

/**
 * @brief A song stored as constant note data in flash, played by MidiPlayer.
 * @details Written by hand (or converted from a MIDI file) into a header, like the samples, see songs/.
 *          Not related to the MIDI ports (common/Midi.hpp), only the note numbers follow the MIDI convention.
 *
 *          The tracks play together, each one by its own instrument. The part before loop_length can be repeated
 *          (see MidiPlayer::Play()), notes starting at or after it are the ending, played once after the last
 *          repetition.
 */
struct MidiSong
{
    /**
     * @brief Pitch classes, for writing notes readably, see NoteNumber().
     */
    enum class PitchClass : uint8_t
    {
        C,
        Cs,
        D,
        Ds,
        E,
        F,
        Fs,
        G,
        Gs,
        A,
        As,
        B,
    };

    /**
     * @brief One note of a Track.
     */
    struct Note
    {
        uint16_t start;   ///< In ticks from the start of the song
        uint16_t length;  ///< In ticks
        uint8_t note;     ///< MIDI note number, 69 is A4 (440 Hz), see NoteNumber()
        uint8_t velocity; ///< 1 - 127
    };

    /**
     * @brief The notes of one instrument, sorted by start. They may overlap (chords).
     */
    struct Track
    {
        std::span<const Note> notes;
    };

    /**
     * @brief MIDI note number of a pitch in a given octave, e.g. NoteNumber(PitchClass::A, 4) is 69 (440 Hz).
     */
    static constexpr uint8_t NoteNumber(PitchClass pitch_class, int octave)
    {
        return static_cast<uint8_t>(static_cast<int>(pitch_class) + 12 * (octave + 1));
    }

    float tempo_bpm;
    uint16_t ticks_per_beat;
    uint16_t loop_length; ///< In ticks
    std::span<const Track> tracks;
};

} // namespace badger
