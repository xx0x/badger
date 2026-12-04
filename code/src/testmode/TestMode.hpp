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

#include <cstddef>
#include <cstdint>

#include "app/SaveFile.hpp"
#include "common/Color.hpp"
#include "common/Midi.hpp"
#include "dsp/sequencing/MidiPlayer.hpp"
#include "dsp/synthesis/OscillatorQ15.hpp"
#include "hardware/AnalogInputs.hpp"
#include "hardware/AudioInterface.hpp"
#include "hardware/Buttons.hpp"
#include "utils/EnumTools.hpp"
#include "utils/TextBuffer.hpp"

namespace badger
{

/**
 * @brief The production / DIY self-test, runs in place of the Application (which is never set up then).
 * @details Entered by holding NEXT while turning the Badger on, left only by turning it off.
 *
 *          First every LED channel lights up on its own (red, green, blue, LED by LED), then the checks run,
 *          in any order, each LED showing one group:
 *          - Left: controls (every button pressed and released, every pot turned fully both ways)
 *          - Center: connections (MIDI OUT -> MIDI IN, CLOCK OUT -> CLOCK IN, TRUE -> CV IN patched)
 *          - Right: light sensors (every sensor covered, then lit up with a flashlight)
 *
 *          A group is RED until something in it is done, YELLOW halfway (all buttons or all pots; all sensors dark
 *          or all bright; some of the connections) and GREEN once complete. Every single step done blinks its LED
 *          white, so the progress can be followed without a computer. Nothing ever fails, a check just waits.
 *
 *          Meanwhile the audio plays a sine on each channel (C#2 = 69.3 Hz left, C#4 = 277.2 Hz right) at half the default volume,
 *          faded in over the first second. Every step done also dings (an octave higher when everything has passed).
 *          Once everything has passed, the sines fade out and a second after the last ding Test Song plays
 *          (see songs/test_song.hpp), the lead on the ding voice and the bass on a sine. The USB is a serial port (instead of USB MIDI) which gets the full report, one line per item:
 * ```
 * BADGER Test Mode Results:
 * = INFO =
 * Version: 0.1.0
 * ...
 * = CONTROLS = (left LED: YELLOW)
 * BUTTON_PREV       OK  released
 * POT_RHYTHM        --  value  2048  low OK  high --
 * ...
 * = END =
 * ```
 * @author Vaclav Mach
 * @date 2026-12-02
 */
class TestMode : private MidiPlayer::Listener
{
public:
    /**
     * @brief Enter the test mode on every startup, no button needed. For debugging only, never in a release.
     */
    static constexpr bool kDebugAlwaysEnter = false;

    /**
     * @brief Play the song right away, as if everything had passed. For trying out songs only, never in a release.
     */
    static constexpr bool kDebugPlaySongAtOnce = false;

    /**
     * @brief Whether the test mode was asked for: NEXT held while turning the Badger on.
     * @note Call after Buttons::Init().
     */
    static bool IsRequested(const Buttons &buttons)
    {
        return kDebugAlwaysEnter || buttons.PressedRaw(Buttons::Button::Z);
    }

    /**
     * @brief Sets up the test mode. Call after the hardware is initialized and before the audio starts.
     * @return Always true.
     */
    bool Init();

    /**
     * @brief Runs the checks, LEDs and the serial report. Call from the main loop, after the inputs are updated.
     */
    void UiLoop();

    /**
     * @brief Generates the test tones, called from the audio interrupt.
     */
    void AudioLoop(AudioInterface::Buffer output_buffer);

private:
    // ----- Timing -----

    /// How long each LED channel stays lit in the LED test.
    static constexpr uint32_t kLedTestStepMs = 250;

    /// How long an LED blinks white when a step in its group gets done.
    static constexpr uint32_t kBlinkMs = 150;

    /// How often the serial report goes out (it also goes out right after a step gets done).
    static constexpr uint32_t kReportIntervalMs = 250;

    /// Delay after a terminal opens the port, some (pyserial) drop what arrives while they are opening.
    static constexpr uint32_t kOpenedReportDelayMs = 100;

    // ----- Thresholds -----

    /// Every analog threshold (pots, light sensors) has to stay reached for this long to count, so a momentary
    /// spike can't pass a check (the ADC used to have those, see AnalogInputs::InitDma()); a hand on a knob or
    /// over a sensor is far slower.
    static constexpr uint32_t kAnalogHoldMs = 50;

    /// A pot counts as turned fully down / up below / above these raw values (5% from each end).
    static constexpr uint16_t kPotLow = AnalogInputs::kMaxValue / 20U;
    static constexpr uint16_t kPotHigh = AnalogInputs::kMaxValue - kPotLow;

    /// A light sensor counts as dark at or below this raw value, and as bright at or above the other one.
    /// Deliberately loose, the point is only to catch a shorted, open or damaged sensor: room light reads ~80,
    /// a covered sensor close to zero, a flashlight thousands. Q2 sits right next to the center LED, so relative
    /// thresholds (multiples of the ambient light) were too much affected by it.
    static constexpr uint16_t kLightDark = 200;
    static constexpr uint16_t kLightBright = 1200;

    /// MIDI: consecutive messages that have to come back unchanged.
    static constexpr uint32_t kMidiMessagesToPass = 16;

    /// MIDI: a message not back by then counts as lost (it takes ~1 ms on the wire).
    static constexpr uint32_t kMidiTimeoutMs = 20;

    /// Clock: consecutive levels that have to come back through the patch cable.
    static constexpr uint32_t kClockLevelsToPass = 16;

    /// Clock: how long each output level is given to reach the input before it is read.
    static constexpr uint32_t kClockSettleMs = 3;

    /// CV IN: raw reading that counts as the 5V from TRUE. TRUE (4.8V) reads ~3610, this is about 4.3V.
    static constexpr uint16_t kCvTrueThreshold = 3200;

    /// CV IN: how long the reading has to stay above the threshold (a plugged patch cable stays).
    static constexpr uint32_t kCvHoldMs = 200;

    // ----- Audio -----

    /// C#2 and C#4, in the key of the song (see songs/test_song.hpp).
    static constexpr float kSineLeftHz = 69.2957f;
    static constexpr float kSineRightHz = 277.1826f;

    /// The sines play at half the default volume, so the dings stand out.
    static constexpr q15_t kSineVolume = SaveFile::kDefaultVolume / 2;

    /// The sines fade in over this long after startup.
    static constexpr float kFadeInSeconds = 1.0f;

    /// Ding for a step done (C#6), and for the whole test passed (C#7).
    static constexpr float kDingStepHz = 1108.7305f;
    static constexpr float kDingPassHz = 2217.4610f;

    /// Peak volume of the ding (on both channels, on top of the sines).
    static constexpr q15_t kDingVolume = SaveFile::kDefaultVolume;

    /// Ding envelope: a short linear attack (no click), then an exponential decay with a ~120 ms time constant.
    static constexpr uint32_t kDingAttackSamples = AudioInterface::kSampleRateHz * 2U / 1000U;
    static constexpr q15_t kDingDecay = q15(1.0f - 1.0f / (0.12f * static_cast<float>(AudioInterface::kSampleRateHz)));

    // ----- Song -----

    /// The song starts this long after everything has passed (after the last ding).
    static constexpr uint32_t kSongDelayMs = 1000;

    /// How many times the song's loop plays before its ending.
    static constexpr uint32_t kSongRepetitions = 4;

    /// Which song track plays on which voice.
    static constexpr size_t kLeadTrack = 0;
    static constexpr size_t kBassTrack = 1;

    /// Level of the bass sine. The lead uses the ding's level, scaled by the note velocity.
    static constexpr q15_t kBassVolume = SaveFile::kDefaultVolume;

    /// Bass envelope: linear ramps, just long enough not to click.
    static constexpr uint32_t kBassAttackSamples = AudioInterface::kSampleRateHz * 5U / 1000U;
    static constexpr uint32_t kBassReleaseSamples = AudioInterface::kSampleRateHz * 40U / 1000U;

    // ----- State -----

    enum class Stage
    {
        LED_TEST,
        TESTING,
    };

    enum class Ding : uint8_t
    {
        NONE,
        STEP,
        PASS,
    };

    /// The groups of checks, each shown on its own LED (in this order, left to right).
    enum class Group
    {
        CONTROLS,
        CONNECTIONS,
        LIGHT_SENSORS,
        COUNT
    };

    enum class Progress
    {
        NONE,    ///< Red
        PARTIAL, ///< Yellow
        DONE,    ///< Green
    };

    enum class Connection
    {
        MIDI,
        CLOCK,
        CV_IN,
        COUNT
    };

    struct ButtonCheck
    {
        bool pressed = false; ///< A fresh press was seen (the NEXT press that entered the test mode doesn't count)
        bool passed = false;  ///< ...and then the release
    };

    /// A condition that has to hold for a while before it counts.
    struct Hold
    {
        bool active = false;
        uint32_t since_ms = 0;

        /// @return True once the condition has held for at least hold_ms.
        bool Update(bool condition, uint32_t now, uint32_t hold_ms);
    };

    /// For checks that need to reach both ends of a range: pots and light sensors.
    struct RangeCheck
    {
        bool low = false;
        bool high = false;
        Hold low_hold;
        Hold high_hold;

        bool Passed() const
        {
            return low && high;
        }

        /// Latches low / high once the conditions held long enough. @return True when either just got reached.
        bool Update(bool is_low, bool is_high, uint32_t now);
    };

    using Button = Buttons::Button;
    using Pot = AnalogInputs::Pot;
    using LightSensor = AnalogInputs::LightSensor;

    static constexpr EnumArray<Button, const char *> kButtonNames = {"BUTTON_PREV", "BUTTON_RAND", "BUTTON_NEXT"};
    static constexpr EnumArray<Pot, const char *> kPotNames = {"POT_RHYTHM", "POT_SOUND", "POT_MELODY"};
    static constexpr EnumArray<LightSensor, const char *> kLightSensorNames = {"LIGHT_Q1", "LIGHT_Q2", "LIGHT_Q3"};
    static constexpr EnumArray<Connection, const char *> kConnectionNames = {"MIDI_SELF_PATCH", "CLOCK_SELF_PATCH",
                                                                             "CV_IN_TRUE_5V"};
    static constexpr EnumArray<Group, const char *> kGroupTitles = {"= CONTROLS = (left LED: ",
                                                                    "= CONNECTIONS = (center LED: ",
                                                                    "= LIGHT SENSORS = (right LED: "};

    /// Width of the name column in the report.
    static constexpr size_t kNameWidth = 18;

    void UpdateLedTest(uint32_t now);
    void StartTesting(uint32_t now);

    void UpdateButtons(uint32_t now);
    void UpdatePots(uint32_t now);
    void UpdateLightSensors(uint32_t now);
    void UpdateMidi(uint32_t now);
    void UpdateClock(uint32_t now);
    void UpdateCvIn(uint32_t now);
    void HandleMidiMessage(const Midi::Message &message);

    /// Called whenever a step gets done: blinks the group's LED and sends the report soon.
    void StepDone(Group group, uint32_t now);

    static Midi::Message MakeMidiMessage(uint32_t index);

    Progress GetProgress(Group group) const;
    size_t CountPassed() const;
    static size_t CountTotal();

    void UpdateLeds(uint32_t now);
    static Color ProgressColor(Progress progress);
    static const char *ProgressName(Progress progress);

    void UpdateSong(uint32_t now);

    // MidiPlayer::Listener, called from the audio interrupt
    void NoteOn(size_t track, uint8_t note, uint8_t velocity) override;
    void NoteOff(size_t track, uint8_t note) override;

    void UpdateReport(uint32_t now);
    void BuildReport(uint32_t now);
    void AppendStatus(const char *name, bool passed);
    void AppendRange(const char *low_name, const char *high_name, const RangeCheck &range);

    Stage stage_ = Stage::LED_TEST;
    uint32_t start_ms_ = 0;

    EnumArray<Button, ButtonCheck> buttons_{};
    EnumArray<Pot, RangeCheck> pots_{};
    EnumArray<LightSensor, RangeCheck> light_sensors_{};
    EnumArray<Connection, bool> connections_{};

    // MIDI self patch
    uint32_t midi_index_ = 0;
    uint32_t midi_count_ = 0;
    bool midi_waiting_ = false;
    uint32_t midi_sent_ms_ = 0;
    Midi::Message midi_expected_{};

    // Clock self patch
    bool clock_out_ = false;
    uint32_t clock_count_ = 0;
    uint32_t clock_changed_ms_ = 0;

    // CV IN
    Hold cv_hold_;

    EnumArray<Group, uint32_t> blink_until_ms_{};

    // Serial report, streamed out over as many loops as it takes
    TextBuffer<1536> report_;
    size_t report_sent_ = 0;
    bool report_pending_ = false;
    uint32_t next_report_ms_ = 0;

    // Song, owned by the UI loop
    bool song_scheduled_ = false; ///< Everything has passed, the song is waiting for song_start_ms_
    uint32_t song_start_ms_ = 0;

    // Audio, owned by the audio interrupt except for the volatile requests set by the UI loop
    volatile bool sines_off_request_ = false; ///< Fade the sines out (everything has passed)
    volatile bool song_request_ = false;      ///< Start the song
    OscillatorQ15 sine_left_;
    OscillatorQ15 sine_right_;
    uint32_t fade_ = 0;      ///< Fade-in gain, Q31 (0 to Q31_MAX)
    uint32_t fade_step_ = 0; ///< Added to fade_ every sample
    OscillatorQ15 ding_osc_;
    int32_t ding_envelope_ = 0; ///< Q15
    bool ding_attack_ = false;
    q15_t ding_volume_ = kDingVolume; ///< Peak level of the current ding
    volatile Ding ding_request_ = Ding::NONE; ///< Set by the UI loop, taken by the audio interrupt
    MidiPlayer song_player_;
    OscillatorQ15 bass_osc_;
    int32_t bass_envelope_ = 0; ///< Q15
    bool bass_gate_ = false;
    uint8_t bass_note_ = 0;
};

} // namespace badger
