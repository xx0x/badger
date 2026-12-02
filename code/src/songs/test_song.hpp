// SPDX-License-Identifier: CC0-1.0

#pragma once

#include "dsp/sequencing/MidiSong.hpp"

/**
 * @file test_song.hpp
 * @brief "Test Song", played when the test mode has passed.
 */

namespace badger::test_song
{

using PitchClass = MidiSong::PitchClass;
using Note = MidiSong::Note;

// The notes the song uses
inline constexpr uint8_t kB4 = MidiSong::NoteNumber(PitchClass::B, 4);
inline constexpr uint8_t kCs5 = MidiSong::NoteNumber(PitchClass::Cs, 5);
inline constexpr uint8_t kDs5 = MidiSong::NoteNumber(PitchClass::Ds, 5);
inline constexpr uint8_t kE5 = MidiSong::NoteNumber(PitchClass::E, 5);
inline constexpr uint8_t kFs5 = MidiSong::NoteNumber(PitchClass::Fs, 5);
inline constexpr uint8_t kGs5 = MidiSong::NoteNumber(PitchClass::Gs, 5);
inline constexpr uint8_t kB5 = MidiSong::NoteNumber(PitchClass::B, 5);
inline constexpr uint8_t kCs6 = MidiSong::NoteNumber(PitchClass::Cs, 6);

inline constexpr uint8_t kA1 = MidiSong::NoteNumber(PitchClass::A, 1);
inline constexpr uint8_t kB1 = MidiSong::NoteNumber(PitchClass::B, 1);
inline constexpr uint8_t kCs2 = MidiSong::NoteNumber(PitchClass::Cs, 2);
inline constexpr uint8_t kE2 = MidiSong::NoteNumber(PitchClass::E, 2);

/// One repetition: 4 bars of 16 ticks.
inline constexpr uint16_t kLoopLength = 64;

// {start, length, note, velocity}
inline constexpr Note kLead[] = {
    {0, 2, kFs5, 127},
    {2, 2, kE5, 118},
    {4, 2, kE5, 119},
    {8, 2, kE5, 125},
    {10, 2, kE5, 119},
    {12, 2, kE5, 118},
    {14, 2, kE5, 116},
    {16, 2, kDs5, 119},
    {18, 2, kDs5, 119},
    {20, 2, kE5, 113},
    {22, 2, kE5, 111},
    {26, 2, kCs6, 127},
    {28, 2, kB5, 119},
    {30, 2, kGs5, 125},
    {32, 2, kFs5, 127},
    {34, 2, kE5, 101},
    {36, 2, kE5, 116},
    {40, 2, kE5, 119},
    {42, 2, kE5, 111},
    {44, 2, kE5, 109},
    {46, 2, kE5, 87},
    {48, 2, kCs5, 127},
    {50, 2, kCs5, 127},
    {52, 2, kB4, 113},
    {54, 2, kB4, 122},
    {58, 2, kCs6, 127},
    {60, 2, kB5, 119},
    {62, 2, kGs5, 127},
    {64, 2, kFs5, 127},
    {66, 14, kE5, 120},
};

inline constexpr Note kBass[] = {
    {2, 2, kCs2, 100},
    {10, 2, kE2, 100},
    {14, 2, kE2, 100},
    {18, 2, kB1, 100},
    {22, 2, kA1, 100},
    {26, 2, kA1, 100},
    {30, 2, kA1, 100},
    {34, 2, kCs2, 100},
    {42, 2, kE2, 100},
    {46, 2, kE2, 100},
    {50, 2, kB1, 100},
    {54, 2, kA1, 100},
    {58, 2, kA1, 100},
    {62, 2, kA1, 100},
    {66, 14, kCs2, 100},
};

inline constexpr MidiSong::Track kTracks[] = {{kLead}, {kBass}};

} // namespace badger::test_song

namespace badger
{

inline constexpr MidiSong kTestSong = {
    .tempo_bpm = 126.0f,
    .ticks_per_beat = 4,
    .loop_length = test_song::kLoopLength,
    .tracks = test_song::kTracks,
};

} // namespace badger
