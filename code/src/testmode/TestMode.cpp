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

#include "testmode/TestMode.hpp"

#include <algorithm>
#include <iterator>

#include "Badger.hpp"
#include "dsp/math/math_utils.hpp"
#include "dsp/math/qmath.hpp"
#include "songs/test_song.hpp"

namespace badger
{

namespace
{

/// Wrap-safe check whether the HAL tick reached the target.
bool TimeReached(uint32_t now, uint32_t target)
{
    return static_cast<int32_t>(now - target) >= 0;
}

/// Bit patterns that toggle every bit of a 7-bit MIDI data byte between messages.
constexpr uint8_t kMidiPatterns[] = {0x55, 0x2A, 0x7F, 0x00, 0x33, 0x4C, 0x0F, 0x70};

} // namespace

bool TestMode::Hold::Update(bool condition, uint32_t now, uint32_t hold_ms)
{
    if (!condition)
    {
        active = false;
        return false;
    }
    if (!active)
    {
        active = true;
        since_ms = now;
    }
    return TimeReached(now, since_ms + hold_ms);
}

bool TestMode::RangeCheck::Update(bool is_low, bool is_high, uint32_t now)
{
    bool reached = false;
    if (!low && low_hold.Update(is_low, now, kAnalogHoldMs))
    {
        low = true;
        reached = true;
    }
    if (!high && high_hold.Update(is_high, now, kAnalogHoldMs))
    {
        high = true;
        reached = true;
    }
    return reached;
}

bool TestMode::Init()
{
    const uint32_t now = HAL_GetTick();
    start_ms_ = now;
    stage_ = Stage::LED_TEST;
    next_report_ms_ = now;

    sine_left_.Init(Badger::audio.GetSampleRate());
    sine_left_.SetWaveform(Oscillator::Waveform::SINE);
    sine_left_.SetFrequency(kSineLeftHz);
    sine_right_.Init(Badger::audio.GetSampleRate());
    sine_right_.SetWaveform(Oscillator::Waveform::SINE);
    sine_right_.SetFrequency(kSineRightHz);
    fade_ = 0;
    fade_step_ = static_cast<uint32_t>(Q31_MAX) /
                 static_cast<uint32_t>(kFadeInSeconds * Badger::audio.GetSampleRate());

    ding_osc_.Init(Badger::audio.GetSampleRate());
    ding_osc_.SetWaveform(Oscillator::Waveform::SINE);
    ding_envelope_ = 0;
    ding_attack_ = false;
    ding_request_ = Ding::NONE;
    ding_volume_ = kDingVolume;

    song_player_.Init(Badger::audio.GetSampleRate());
    bass_osc_.Init(Badger::audio.GetSampleRate());
    bass_osc_.SetWaveform(Oscillator::Waveform::SINE);
    bass_envelope_ = 0;
    bass_gate_ = false;
    song_scheduled_ = false;
    sines_off_request_ = false;
    song_request_ = false;

    // MIDI goes straight to the checks, no passthrough (the Application would set that up, it isn't running)
    Badger::midi.EnablePassThrough(false);
    Badger::midi.SetChannel(Midi::OMNI_CHANNEL);
    Badger::midi.SetChannelMessageCallback([this](const Midi::Message &message) {
        HandleMidiMessage(message);
    });

    Badger::connectivity.SetClockOut(false);

    for (size_t led = 0; led < Leds::kLedCount; ++led)
    {
        Badger::leds.Set(led, Color::BLACK);
    }

    return true;
}

void TestMode::UiLoop()
{
    const uint32_t now = HAL_GetTick();

    if (stage_ == Stage::LED_TEST)
    {
        UpdateLedTest(now);
    }
    else
    {
        UpdateButtons(now);
        UpdatePots(now);
        UpdateLightSensors(now);
        UpdateMidi(now);
        UpdateClock(now);
        UpdateCvIn(now);
        UpdateLeds(now);
    }

    UpdateSong(now);
    UpdateReport(now);
}

void TestMode::AudioLoop(AudioInterface::Buffer output_buffer)
{
    // Nothing can interrupt this between reading and clearing the request, the UI loop only ever sets it
    if (const Ding ding = ding_request_; ding != Ding::NONE)
    {
        ding_request_ = Ding::NONE;
        ding_osc_.SetFrequency(ding == Ding::PASS ? kDingPassHz : kDingStepHz);
        ding_volume_ = kDingVolume;
        ding_attack_ = true;
    }

    // Same here, the UI loop only ever sets it
    if (song_request_)
    {
        song_request_ = false;
        song_player_.Play(kTestSong, kSongRepetitions);
    }
    song_player_.Process(output_buffer.size(), *this);

    static constexpr int32_t kAttackStep = Q15_MAX / static_cast<int32_t>(kDingAttackSamples);
    static constexpr int32_t kBassAttackStep = Q15_MAX / static_cast<int32_t>(kBassAttackSamples);
    static constexpr int32_t kBassReleaseStep = Q15_MAX / static_cast<int32_t>(kBassReleaseSamples);
    const bool sines_off = sines_off_request_;

    for (auto &[left, right] : output_buffer)
    {
        // Fade in after startup, out once everything has passed (at the same rate)
        if (sines_off)
        {
            fade_ = fade_ > fade_step_ ? fade_ - fade_step_ : 0U;
        }
        else if (fade_ < static_cast<uint32_t>(Q31_MAX) - fade_step_)
        {
            fade_ += fade_step_;
        }
        else
        {
            fade_ = static_cast<uint32_t>(Q31_MAX);
        }
        const q15_t sine_gain = q15_mult(kSineVolume, static_cast<q15_t>(fade_ >> 16));

        // Ding envelope
        if (ding_attack_)
        {
            ding_envelope_ += kAttackStep;
            if (ding_envelope_ >= Q15_MAX)
            {
                ding_envelope_ = Q15_MAX;
                ding_attack_ = false;
            }
        }
        else if (ding_envelope_ > 0)
        {
            // Truncation makes it lose at least 1 each sample, so it always reaches zero
            ding_envelope_ = q15_mult(static_cast<q15_t>(ding_envelope_), kDingDecay);
        }

        q15_t ding = 0;
        if (ding_envelope_ > 0)
        {
            ding = q15_mult(q15_mult(ding_osc_.Process(), static_cast<q15_t>(ding_envelope_)), ding_volume_);
        }

        // Song bass
        if (bass_gate_)
        {
            bass_envelope_ = std::min<int32_t>(bass_envelope_ + kBassAttackStep, Q15_MAX);
        }
        else
        {
            bass_envelope_ = std::max<int32_t>(bass_envelope_ - kBassReleaseStep, 0);
        }

        q15_t voices = ding;
        if (bass_envelope_ > 0)
        {
            const q15_t bass = q15_mult(q15_mult(bass_osc_.Process(), static_cast<q15_t>(bass_envelope_)), kBassVolume);
            voices = q15_add(voices, bass);
        }

        // The sines are silent once faded out, no need to run them
        if (fade_ == 0U)
        {
            left = static_cast<int16_t>(voices);
            right = static_cast<int16_t>(voices);
            continue;
        }
        left = q15_add(q15_mult(sine_left_.Process(), sine_gain), voices);
        right = q15_add(q15_mult(sine_right_.Process(), sine_gain), voices);
    }
}

// ----- Song -----

void TestMode::UpdateSong(uint32_t now)
{
    // Once everything has passed: the sines fade out and the song follows the last ding
    if (!sines_off_request_ && (kDebugPlaySongAtOnce || CountPassed() == CountTotal()))
    {
        sines_off_request_ = true;
        song_scheduled_ = true;
        song_start_ms_ = now + kSongDelayMs;
    }

    if (song_scheduled_ && TimeReached(now, song_start_ms_))
    {
        song_scheduled_ = false;
        song_request_ = true;
    }
}

void TestMode::NoteOn(size_t track, uint8_t note, uint8_t velocity)
{
    const float frequency = midi_note_to_freq(static_cast<float>(note));

    if (track == kLeadTrack)
    {
        // Rises from wherever the previous note has decayed to, so a fast repeat doesn't click
        ding_osc_.SetFrequency(frequency);
        ding_volume_ = static_cast<q15_t>(kDingVolume * velocity / 127);
        ding_attack_ = true;
    }
    else if (track == kBassTrack)
    {
        // Back to back notes keep the oscillator running: the pitch changes without a click
        bass_osc_.SetFrequency(frequency);
        bass_note_ = note;
        bass_gate_ = true;
    }
}

void TestMode::NoteOff(size_t track, uint8_t note)
{
    // The lead (ding) simply decays. The bass ends unless a newer note took over the voice.
    if (track == kBassTrack && note == bass_note_)
    {
        bass_gate_ = false;
    }
}

// ----- LED test -----

void TestMode::UpdateLedTest(uint32_t now)
{
    static constexpr Color kColors[] = {Color::RED, Color::GREEN, Color::BLUE};
    static constexpr size_t kSteps = std::size(kColors) * Leds::kLedCount;

    // One LED channel at a time: red on each LED left to right, then green, then blue
    const size_t step = (now - start_ms_) / kLedTestStepMs;
    if (step >= kSteps)
    {
        StartTesting(now);
        return;
    }

    for (size_t led = 0; led < Leds::kLedCount; ++led)
    {
        Badger::leds.Set(led, led == step % Leds::kLedCount ? kColors[step / Leds::kLedCount] : Color::BLACK);
    }
}

void TestMode::StartTesting(uint32_t now)
{
    stage_ = Stage::TESTING;

    clock_changed_ms_ = now;
    next_report_ms_ = now;
}

// ----- Controls -----

void TestMode::UpdateButtons(uint32_t now)
{
    for (auto button : EnumRange<Button>())
    {
        auto &check = buttons_[button];
        if (check.passed)
        {
            continue;
        }

        if (Badger::buttons.JustPressed(button))
        {
            check.pressed = true;
        }
        else if (check.pressed && Badger::buttons.JustReleased(button))
        {
            check.passed = true;
            StepDone(Group::CONTROLS, now);
        }
    }
}

void TestMode::UpdatePots(uint32_t now)
{
    for (auto pot : EnumRange<Pot>())
    {
        const uint16_t value = Badger::analog_inputs.GetPotRawValue(pot);
        if (pots_[pot].Update(value <= kPotLow, value >= kPotHigh, now))
        {
            StepDone(Group::CONTROLS, now);
        }
    }
}

// ----- Light sensors -----

void TestMode::UpdateLightSensors(uint32_t now)
{
    for (auto light_sensor : EnumRange<LightSensor>())
    {
        const uint16_t value = Badger::analog_inputs.GetLightSensorRawValue(light_sensor);
        if (light_sensors_[light_sensor].Update(value <= kLightDark, value >= kLightBright, now))
        {
            StepDone(Group::LIGHT_SENSORS, now);
        }
    }
}

// ----- Connections -----

Midi::Message TestMode::MakeMidiMessage(uint32_t index)
{
    // Every channel and plenty of different data bits, so a flaky bit or a swapped byte can't slip through
    constexpr size_t kPatternCount = std::size(kMidiPatterns);
    return {Midi::Type::CONTROL_CHANGE,
            static_cast<uint8_t>(index % 16U),
            kMidiPatterns[index % kPatternCount],
            kMidiPatterns[(index + 3U) % kPatternCount]};
}

void TestMode::UpdateMidi(uint32_t now)
{
    if (connections_[Connection::MIDI])
    {
        return;
    }

    if (midi_waiting_)
    {
        if (!TimeReached(now, midi_sent_ms_ + kMidiTimeoutMs))
        {
            return;
        }
        // Lost, start counting again
        midi_count_ = 0;
        midi_waiting_ = false;
    }

    midi_expected_ = MakeMidiMessage(midi_index_++);
    Badger::midi.Send(midi_expected_);
    midi_waiting_ = true;
    midi_sent_ms_ = now;
}

void TestMode::HandleMidiMessage(const Midi::Message &message)
{
    if (connections_[Connection::MIDI] || !midi_waiting_)
    {
        return;
    }

    const bool same = message.type == midi_expected_.type &&
                      message.channel == midi_expected_.channel &&
                      message.data1 == midi_expected_.data1 &&
                      message.data2 == midi_expected_.data2;

    midi_count_ = same ? midi_count_ + 1U : 0U;
    midi_waiting_ = false;

    if (midi_count_ >= kMidiMessagesToPass)
    {
        connections_[Connection::MIDI] = true;
        StepDone(Group::CONNECTIONS, HAL_GetTick());
    }
}

void TestMode::UpdateClock(uint32_t now)
{
    if (connections_[Connection::CLOCK] || !TimeReached(now, clock_changed_ms_ + kClockSettleMs))
    {
        return;
    }

    // The input should follow the output through the patch cable
    clock_count_ = Badger::connectivity.GetClockIn() == clock_out_ ? clock_count_ + 1U : 0U;

    if (clock_count_ >= kClockLevelsToPass)
    {
        connections_[Connection::CLOCK] = true;
        Badger::connectivity.SetClockOut(false);
        StepDone(Group::CONNECTIONS, now);
        return;
    }

    clock_out_ = !clock_out_;
    Badger::connectivity.SetClockOut(clock_out_);
    clock_changed_ms_ = now;
}

void TestMode::UpdateCvIn(uint32_t now)
{
    if (connections_[Connection::CV_IN])
    {
        return;
    }

    if (cv_hold_.Update(Badger::analog_inputs.GetCvInValue() >= kCvTrueThreshold, now, kCvHoldMs))
    {
        connections_[Connection::CV_IN] = true;
        StepDone(Group::CONNECTIONS, now);
    }
}

// ----- Progress and LEDs -----

void TestMode::StepDone(Group group, uint32_t now)
{
    blink_until_ms_[group] = now + kBlinkMs;
    next_report_ms_ = now;
    ding_request_ = CountPassed() == CountTotal() ? Ding::PASS : Ding::STEP;
}

TestMode::Progress TestMode::GetProgress(Group group) const
{
    // Two halves for each group, the LED goes yellow with one of them and green with both
    bool first = true;
    bool second = true;

    switch (group)
    {
    case Group::CONTROLS:
        for (const auto &button : buttons_)
        {
            first = first && button.passed;
        }
        for (const auto &pot : pots_)
        {
            second = second && pot.Passed();
        }
        break;

    case Group::LIGHT_SENSORS:
        for (const auto &light_sensor : light_sensors_)
        {
            first = first && light_sensor.low;
            second = second && light_sensor.high;
        }
        break;

    case Group::CONNECTIONS:
    default: {
        // No halves here: yellow with any of them
        size_t passed = 0;
        for (const bool connection : connections_)
        {
            passed += connection ? 1U : 0U;
        }
        if (passed == static_cast<size_t>(Connection::COUNT))
        {
            return Progress::DONE;
        }
        return passed > 0 ? Progress::PARTIAL : Progress::NONE;
    }
    }

    if (first && second)
    {
        return Progress::DONE;
    }
    return (first || second) ? Progress::PARTIAL : Progress::NONE;
}

size_t TestMode::CountPassed() const
{
    size_t passed = 0;
    for (const auto &button : buttons_)
    {
        passed += button.passed ? 1U : 0U;
    }
    for (const auto &pot : pots_)
    {
        passed += pot.Passed() ? 1U : 0U;
    }
    for (const auto &light_sensor : light_sensors_)
    {
        passed += light_sensor.Passed() ? 1U : 0U;
    }
    for (const bool connection : connections_)
    {
        passed += connection ? 1U : 0U;
    }
    return passed;
}

size_t TestMode::CountTotal()
{
    return static_cast<size_t>(Button::COUNT) + static_cast<size_t>(Pot::COUNT) +
           static_cast<size_t>(LightSensor::COUNT) + static_cast<size_t>(Connection::COUNT);
}

Color TestMode::ProgressColor(Progress progress)
{
    switch (progress)
    {
    case Progress::DONE:
        return Color::GREEN;
    case Progress::PARTIAL:
        return Color::YELLOW;
    case Progress::NONE:
    default:
        return Color::RED;
    }
}

const char *TestMode::ProgressName(Progress progress)
{
    switch (progress)
    {
    case Progress::DONE:
        return "GREEN";
    case Progress::PARTIAL:
        return "YELLOW";
    case Progress::NONE:
    default:
        return "RED";
    }
}

void TestMode::UpdateLeds(uint32_t now)
{
    for (auto group : EnumRange<Group>())
    {
        const bool blink = !TimeReached(now, blink_until_ms_[group]);
        Badger::leds.Set(static_cast<size_t>(group), blink ? Color::WHITE : ProgressColor(GetProgress(group)));
    }
}

// ----- Serial report -----

void TestMode::UpdateReport(uint32_t now)
{
    // A terminal that just opened the port gets a fresh report (almost) right away
    if (Badger::usb_midi.TakeSerialOpened())
    {
        report_pending_ = false;
        next_report_ms_ = now + kOpenedReportDelayMs;
    }

    if (!Badger::usb_midi.IsSerialOpen())
    {
        report_pending_ = false;
        return;
    }

    if (!report_pending_ && TimeReached(now, next_report_ms_))
    {
        BuildReport(now);
        report_sent_ = 0;
        report_pending_ = true;
        next_report_ms_ = now + kReportIntervalMs;
    }

    if (report_pending_)
    {
        report_sent_ += Badger::usb_midi.WriteSerial(report_.Data() + report_sent_, report_.Size() - report_sent_);
        report_pending_ = report_sent_ < report_.Size();
    }
}

void TestMode::AppendStatus(const char *name, bool passed)
{
    report_.AppendPadded(name, kNameWidth).Append(passed ? "OK  " : "--  ");
}

void TestMode::AppendRange(const char *low_name, const char *high_name, const RangeCheck &range)
{
    report_.Append("  ").Append(low_name).Append(range.low ? " OK" : " --");
    report_.Append("  ").Append(high_name).Append(range.high ? " OK" : " --");
}

void TestMode::BuildReport(uint32_t now)
{
    auto &r = report_;
    r.Clear();

    // ----- Info -----
    r.Append("BADGER Test Mode Results:").NewLine();
    r.Append("= INFO =").NewLine();
    r.Append("Version: ").Append(Badger::version.GetVersionString()).NewLine();

    // Same as the USB serial number: the 96-bit unique ID in hex
    static constexpr char kHexDigits[] = "0123456789ABCDEF";
    const volatile uint32_t *uid = reinterpret_cast<const volatile uint32_t *>(UID_BASE);
    r.Append("Serial: ");
    for (size_t word = 0; word < 3U; ++word)
    {
        const uint32_t value = uid[word];
        for (int shift = 28; shift >= 0; shift -= 4)
        {
            r.Append(kHexDigits[(value >> shift) & 0x0FU]);
        }
    }
    r.NewLine();

    r.Append("Uptime: ").Append(static_cast<uint32_t>((now - start_ms_) / 1000U)).Append(" s").NewLine();

    const size_t passed = CountPassed();
    const size_t total = CountTotal();
    if (stage_ == Stage::LED_TEST)
    {
        r.Append("Stage: LED TEST").NewLine();
    }
    else
    {
        r.Append("Stage: TESTING").NewLine();
    }
    r.Append("Result: ").Append(passed == total ? "PASS" : "PENDING");
    r.Append(", ").Append(static_cast<uint32_t>(passed)).Append(" of ").Append(static_cast<uint32_t>(total));
    r.Append(" passed").NewLine();

    // ----- Controls -----
    r.NewLine().Append(kGroupTitles[Group::CONTROLS]).Append(ProgressName(GetProgress(Group::CONTROLS))).Append(')');
    r.NewLine();
    for (auto button : EnumRange<Button>())
    {
        AppendStatus(kButtonNames[button], buttons_[button].passed);
        r.Append(Badger::buttons.Pressed(button) ? "pressed" : "released").NewLine();
    }
    for (auto pot : EnumRange<Pot>())
    {
        AppendStatus(kPotNames[pot], pots_[pot].Passed());
        r.Append("value ").AppendPadded(Badger::analog_inputs.GetPotRawValue(pot), 4);
        AppendRange("low", "high", pots_[pot]);
        r.NewLine();
    }

    // ----- Connections -----
    r.NewLine().Append(kGroupTitles[Group::CONNECTIONS]);
    r.Append(ProgressName(GetProgress(Group::CONNECTIONS))).Append(')').NewLine();

    AppendStatus(kConnectionNames[Connection::MIDI], connections_[Connection::MIDI]);
    r.Append("messages ").Append(connections_[Connection::MIDI] ? kMidiMessagesToPass : midi_count_);
    r.Append('/').Append(kMidiMessagesToPass).Append("  (MIDI OUT -> MIDI IN)").NewLine();

    AppendStatus(kConnectionNames[Connection::CLOCK], connections_[Connection::CLOCK]);
    r.Append("levels ").Append(connections_[Connection::CLOCK] ? kClockLevelsToPass : clock_count_);
    r.Append('/').Append(kClockLevelsToPass).Append("  (CLOCK OUT -> CLOCK IN)").NewLine();

    AppendStatus(kConnectionNames[Connection::CV_IN], connections_[Connection::CV_IN]);
    r.Append("value ").AppendPadded(Badger::analog_inputs.GetCvInValue(), 4);
    r.Append("  (TRUE -> CV IN)").NewLine();

    // ----- Light sensors -----
    r.NewLine().Append(kGroupTitles[Group::LIGHT_SENSORS]);
    r.Append(ProgressName(GetProgress(Group::LIGHT_SENSORS))).Append(')').NewLine();
    for (auto light_sensor : EnumRange<LightSensor>())
    {
        AppendStatus(kLightSensorNames[light_sensor], light_sensors_[light_sensor].Passed());
        r.Append("value ").AppendPadded(Badger::analog_inputs.GetLightSensorRawValue(light_sensor), 4);
        AppendRange("dark", "bright", light_sensors_[light_sensor]);
        r.NewLine();
    }

    r.Append("= END =").NewLine();
}

} // namespace badger
