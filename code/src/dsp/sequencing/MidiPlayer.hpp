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

#include <array>
#include <cstddef>
#include <cstdint>

#include "dsp/sequencing/MidiSong.hpp"

namespace badger
{

/**
 * @brief Plays a MidiSong: tells a Listener when each note of each track starts and ends.
 * @details Makes no sound itself, the Listener plays the notes on whatever voices it has. Call Process() once per
 *          audio block: the notes start and end on block boundaries (1.3 ms at the Badger's block size), while the
 *          tempo stays exact over any length.
 * @author Vaclav Mach
 * @date 2026-12-02
 */
class MidiPlayer
{
public:
    /**
     * @brief Receives the notes of the song being played.
     */
    class Listener
    {
    public:
        virtual void NoteOn(size_t track, uint8_t note, uint8_t velocity) = 0;
        virtual void NoteOff(size_t track, uint8_t note) = 0;

    protected:
        ~Listener() = default;
    };

    /// Most tracks a song can have, more are ignored.
    static constexpr size_t kMaxTracks = 4;

    /// Most notes one track can hold at the same time, more start without ever getting a NoteOff.
    static constexpr size_t kMaxHeldNotes = 4;

    /**
     * @param sample_rate Rate of the samples counted by Process().
     */
    void Init(float sample_rate);

    /**
     * @brief Start playing a song from its beginning, replacing what was playing.
     * @param song The song, must stay valid while it plays (it is meant to be constant data).
     * @param repetitions How many times the part before the song's loop_length plays, before the ending.
     * @note Notes still held from the previous song get no NoteOff, call Stop() first if that matters.
     */
    void Play(const MidiSong &song, uint32_t repetitions = 1);

    /**
     * @brief Stop playing, ending every held note.
     */
    void Stop(Listener &listener);

    /**
     * @return True from Play() until the last note of the song has ended.
     */
    bool IsPlaying() const
    {
        return song_ != nullptr;
    }

    /**
     * @brief Start and end the notes due now, then move on by one block.
     * @param samples Number of samples in the block.
     */
    void Process(size_t samples, Listener &listener);

private:
    struct HeldNote
    {
        uint8_t note = 0;
        uint16_t end = 0; ///< Tick, in the current repetition
        bool held = false;
    };

    struct TrackState
    {
        size_t next = 0; ///< Index of the next note to start
        std::array<HeldNote, kMaxHeldNotes> held{};
    };

    /// Position of the fractional part of position_ and tick_increment_.
    static constexpr uint32_t kFractionBits = 32;

    /// @return True when a note started (it still has to end).
    bool StartNotes(size_t track, uint32_t tick, Listener &listener);
    /// @return True when a note is still held afterwards.
    bool EndNotes(size_t track, uint32_t tick, bool all, Listener &listener);
    void StartNextRepetition();

    float sample_rate_ = 48000.0f;
    const MidiSong *song_ = nullptr;
    size_t track_count_ = 0;
    uint32_t repetitions_left_ = 0; ///< After the current one
    uint64_t position_ = 0;         ///< Ticks since the start of the current repetition, kFractionBits fixed point
    uint32_t tick_increment_ = 0;   ///< Ticks per sample, kFractionBits fixed point
    std::array<TrackState, kMaxTracks> tracks_{};
};

} // namespace badger
