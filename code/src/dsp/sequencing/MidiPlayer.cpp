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

#include "dsp/sequencing/MidiPlayer.hpp"

#include <algorithm>

namespace badger
{

void MidiPlayer::Init(float sample_rate)
{
    sample_rate_ = sample_rate;
    song_ = nullptr;
}

void MidiPlayer::Play(const MidiSong &song, uint32_t repetitions)
{
    const float ticks_per_sample = song.tempo_bpm * static_cast<float>(song.ticks_per_beat) / (60.0f * sample_rate_);
    tick_increment_ = static_cast<uint32_t>(
        std::min(ticks_per_sample * static_cast<float>(1ULL << kFractionBits), 4294967040.0f));

    track_count_ = std::min(song.tracks.size(), kMaxTracks);
    tracks_ = {};
    repetitions_left_ = repetitions > 0 ? repetitions - 1U : 0U;
    position_ = 0;
    song_ = &song;
}

void MidiPlayer::Stop(Listener &listener)
{
    if (song_ == nullptr)
    {
        return;
    }
    for (size_t track = 0; track < track_count_; ++track)
    {
        EndNotes(track, 0, true, listener);
    }
    song_ = nullptr;
}

void MidiPlayer::Process(size_t samples, Listener &listener)
{
    if (song_ == nullptr)
    {
        return;
    }

    if (repetitions_left_ > 0 && (position_ >> kFractionBits) >= song_->loop_length)
    {
        StartNextRepetition();
    }

    const auto tick = static_cast<uint32_t>(position_ >> kFractionBits);
    bool finished = repetitions_left_ == 0;

    for (size_t track = 0; track < track_count_; ++track)
    {
        // Ends first, so a note can start again right where it ended
        const bool held = EndNotes(track, tick, false, listener);
        const bool started = StartNotes(track, tick, listener);
        finished = finished && !held && !started && tracks_[track].next >= song_->tracks[track].notes.size();
    }

    if (finished)
    {
        song_ = nullptr;
        return;
    }

    position_ += static_cast<uint64_t>(tick_increment_) * samples;
}

bool MidiPlayer::StartNotes(size_t track, uint32_t tick, Listener &listener)
{
    bool started = false;
    const auto notes = song_->tracks[track].notes;
    auto &state = tracks_[track];

    while (state.next < notes.size())
    {
        const MidiSong::Note &note = notes[state.next];
        // Before the last repetition, the ending waits
        if (note.start > tick || (repetitions_left_ > 0 && note.start >= song_->loop_length))
        {
            break;
        }
        ++state.next;
        started = true;

        listener.NoteOn(track, note.note, note.velocity);

        const auto slot = std::find_if(state.held.begin(), state.held.end(), [](const HeldNote &held) {
            return !held.held;
        });
        if (slot != state.held.end())
        {
            *slot = {note.note, static_cast<uint16_t>(note.start + note.length), true};
        }
    }
    return started;
}

bool MidiPlayer::EndNotes(size_t track, uint32_t tick, bool all, Listener &listener)
{
    bool still_held = false;
    for (auto &held : tracks_[track].held)
    {
        if (!held.held)
        {
            continue;
        }
        if (all || held.end <= tick)
        {
            held.held = false;
            listener.NoteOff(track, held.note);
        }
        else
        {
            still_held = true;
        }
    }
    return still_held;
}

void MidiPlayer::StartNextRepetition()
{
    const uint16_t loop_length = song_->loop_length;
    position_ -= static_cast<uint64_t>(loop_length) << kFractionBits;
    --repetitions_left_;

    for (size_t track = 0; track < track_count_; ++track)
    {
        auto &state = tracks_[track];
        state.next = 0;
        // A note held over the loop end keeps its length, the rest of it falls into the new repetition
        for (auto &held : state.held)
        {
            held.end = held.end > loop_length ? static_cast<uint16_t>(held.end - loop_length) : 0U;
        }
    }
}

} // namespace badger
