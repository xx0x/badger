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

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

#include "tusb_config.h"

namespace badger
{
/**
 * @brief USB audio input: streams the Badger's output to the computer, which sees it as a stereo line input.
 *
 * - Format: UAC1, 48 kHz, 16-bit stereo - exactly the frames the DAC converts, handed over by
 *   AudioInterface's output tap (WriteFrames()), so what is recorded is what the headphones get.
 * - Clocks: the endpoint is asynchronous. The Badger's crystal sets the sample rate and TinyUSB's IN flow
 *   control sends a frame more or less in a packet now and then to keep its FIFO half full.
 * - Buffering: the audio DMA interrupt writes straight into TinyUSB's endpoint FIFO and the USB interrupt
 *   sends packets out of it. One writer and one reader, and the writer never overfills it, so each side
 *   only ever moves its own index and neither has to wait. Copying the frames as whole words keeps it
 *   cheap: TinyUSB's own byte-wise copy cost ~5% of the CPU.
 * - Nothing is written while the computer isn't recording, and the FIFO is emptied when it stops. Nor before the
 *   first packet has gone out: the computer selects the stream a while before it starts taking packets, and the
 *   FIFO would overflow meanwhile. Starting full, the flow control drains it with big packets for a few hundred ms,
 *   which macOS takes for a fast clock and then reads ahead into stale audio.
 *
 * @author Vaclav Mach
 * @date 2026-12-02
 */
class UsbAudio
{
public:
    static constexpr uint32_t kSampleRate = BADGER_USB_AUDIO_SAMPLE_RATE;
    static constexpr size_t kChannels = BADGER_USB_AUDIO_CHANNELS;
    static constexpr size_t kBytesPerSample = BADGER_USB_AUDIO_BYTES_PER_SAMPLE;
    static constexpr size_t kFrameBytes = kChannels * kBytesPerSample;

    static_assert(kFrameBytes == sizeof(uint32_t), "A frame is packed into one 32-bit word");

    /**
     * @brief Make this the instance the TinyUSB callbacks talk to. Call before the USB stack starts.
     */
    void Init();

    /**
     * @brief Queue frames for the computer, packed as AudioInterface::OutputTap describes.
     * @details Meant to be the audio interface's output tap, so it runs in the audio DMA interrupt.
     *          Frames that do not fit are dropped.
     */
    static void WriteFrames(std::span<const uint32_t> frames);

    /**
     * @brief Whether the computer is recording, i.e. has the streaming interface's alternate 1 selected.
     */
    bool IsStreaming() const
    {
        return streaming_.load(std::memory_order_relaxed);
    }

    /**
     * @brief Number of frames dropped since the start because the FIFO was full, for diagnostics.
     */
    uint32_t GetOverflowCount() const
    {
        return overflow_count_;
    }

    /**
     * @name For TinyUSB's callbacks in UsbAudio.cpp only
     * @{
     */
    /** @brief The computer selected the streaming alternate: it starts recording. */
    static void HandleStreamStarted();
    /** @brief The streaming endpoint was closed: the computer stopped recording. */
    static void HandleStreamStopped();
    /** @brief A packet went out, in the USB interrupt. */
    static void HandlePacketSent();
    /** @} */

private:
    void Write(std::span<const uint32_t> frames);

    static inline UsbAudio *instance_ = nullptr;

    std::atomic<bool> streaming_{false};
    // The computer has started taking packets since the stream started, see the class description.
    std::atomic<bool> primed_{false};
    uint32_t overflow_count_ = 0;
};
} // namespace badger
