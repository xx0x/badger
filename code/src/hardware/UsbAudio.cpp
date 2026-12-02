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


#include "hardware/UsbAudio.hpp"

#include <algorithm>

#include "tusb.h"

extern "C" bool tud_audio_set_itf_cb(uint8_t rhport, tusb_control_request_t const *p_request)
{
    (void)rhport;
    // Alternate 1 of the streaming interface is the only one with an endpoint: the computer starts recording.
    // The control interface only ever gets alternate 0.
    if (tu_u16_low(p_request->wValue) != 0U)
    {
        badger::UsbAudio::HandleStreamStarted();
    }
    return true;
}

extern "C" bool tud_audio_set_itf_close_ep_cb(uint8_t rhport, tusb_control_request_t const *p_request)
{
    (void)rhport;
    (void)p_request;
    // The endpoint is closed: the computer stopped recording, or picked alternate 1 again.
    badger::UsbAudio::HandleStreamStopped();
    return true;
}

// A packet went out (the next one is already loaded), in the USB interrupt
extern "C" bool tud_audio_tx_done_isr(uint8_t rhport, uint16_t n_bytes_sent, uint8_t func_id, uint8_t ep_in,
                                      uint8_t cur_alt_setting)
{
    (void)rhport;
    (void)n_bytes_sent;
    (void)func_id;
    (void)ep_in;
    (void)cur_alt_setting;
    badger::UsbAudio::HandlePacketSent();
    return true;
}

// One sample rate only, but the computer may still set it, and ask for it.
extern "C" bool tud_audio_set_req_ep_cb(uint8_t rhport, tusb_control_request_t const *p_request, uint8_t *buffer)
{
    (void)rhport;
    if ((tu_u16_high(p_request->wValue) != AUDIO10_EP_CTRL_SAMPLING_FREQ) ||
        (p_request->bRequest != AUDIO10_CS_REQ_SET_CUR) || (p_request->wLength != 3U))
    {
        return false;
    }
    const uint32_t rate = static_cast<uint32_t>(buffer[0]) | (static_cast<uint32_t>(buffer[1]) << 8U) |
                          (static_cast<uint32_t>(buffer[2]) << 16U);
    return rate == badger::UsbAudio::kSampleRate;
}

extern "C" bool tud_audio_get_req_ep_cb(uint8_t rhport, tusb_control_request_t const *p_request)
{
    if (tu_u16_high(p_request->wValue) != AUDIO10_EP_CTRL_SAMPLING_FREQ)
    {
        return false;
    }
    uint8_t rate[3] = {static_cast<uint8_t>(badger::UsbAudio::kSampleRate),
                       static_cast<uint8_t>(badger::UsbAudio::kSampleRate >> 8U),
                       static_cast<uint8_t>(badger::UsbAudio::kSampleRate >> 16U)};
    return tud_audio_buffer_and_schedule_control_xfer(rhport, p_request, rate, sizeof(rate));
}

namespace badger
{
void UsbAudio::Init()
{
    instance_ = this;
}

void UsbAudio::WriteFrames(std::span<const uint32_t> frames)
{
    if (instance_ != nullptr)
    {
        instance_->Write(frames);
    }
}

void UsbAudio::Write(std::span<const uint32_t> frames)
{
    if (!(streaming_.load(std::memory_order_acquire) && primed_.load(std::memory_order_acquire)))
    {
        return;
    }

    tu_fifo_t *fifo = tud_audio_get_ep_in_ff();
    if (fifo == nullptr)
    {
        return;
    }

    // Only the free part, so the FIFO never overflows and its read index stays the reader's alone.
    // Every write and read is whole frames (the flow control's packets too), so both parts start word aligned.
    tu_fifo_buffer_info_t info;
    tu_fifo_get_write_info(fifo, &info);

    const uint32_t *src = frames.data();
    size_t left = frames.size();

    const size_t linear = std::min(left, static_cast<size_t>(info.linear.len) / kFrameBytes);
    uint32_t *dst = reinterpret_cast<uint32_t *>(info.linear.ptr);
    for (size_t i = 0; i < linear; ++i)
    {
        dst[i] = src[i];
    }
    src += linear;
    left -= linear;

    const size_t wrapped = std::min(left, static_cast<size_t>(info.wrapped.len) / kFrameBytes);
    dst = reinterpret_cast<uint32_t *>(info.wrapped.ptr);
    for (size_t i = 0; i < wrapped; ++i)
    {
        dst[i] = src[i];
    }
    left -= wrapped;

    tu_fifo_advance_write_pointer(fifo, static_cast<uint16_t>((linear + wrapped) * kFrameBytes));
    overflow_count_ += static_cast<uint32_t>(left);
}

void UsbAudio::HandleStreamStarted()
{
    if (instance_ != nullptr)
    {
        instance_->primed_.store(false, std::memory_order_release);
        instance_->streaming_.store(true, std::memory_order_release);
    }
}

void UsbAudio::HandlePacketSent()
{
    if ((instance_ == nullptr) || instance_->primed_.load(std::memory_order_relaxed) ||
        !instance_->streaming_.load(std::memory_order_acquire))
    {
        return;
    }

    // The computer has started taking packets: start with silence up to the level the flow control keeps,
    // so the packets go out at the nominal 48 frames from the first one, rather than empty until it fills.
    // Nothing writes meanwhile: the audio interrupt only does once primed_ is set, and can't preempt this one.
    tu_fifo_t *fifo = tud_audio_get_ep_in_ff();
    if (fifo != nullptr)
    {
        tu_fifo_clear(fifo);
        const size_t silence = tud_audio_get_ep_in_fifo_threshold() / kFrameBytes;
        tu_fifo_buffer_info_t info;
        tu_fifo_get_write_info(fifo, &info);
        const size_t count = std::min(silence, static_cast<size_t>(info.linear.len) / kFrameBytes);
        uint32_t *dst = reinterpret_cast<uint32_t *>(info.linear.ptr);
        for (size_t i = 0; i < count; ++i)
        {
            dst[i] = 0;
        }
        tu_fifo_advance_write_pointer(fifo, static_cast<uint16_t>(count * kFrameBytes));
    }

    instance_->primed_.store(true, std::memory_order_release);
}

void UsbAudio::HandleStreamStopped()
{
    if (instance_ == nullptr)
    {
        return;
    }

    instance_->streaming_.store(false, std::memory_order_release);

    // Without this, the next recording would start with the end of this one. The endpoint is closed, so nothing
    // reads, and nothing writes: this runs in tud_task() with all interrupts off (see UsbMidiHandler::Update()),
    // so no audio interrupt is halfway through a write, and the next one sees the flag.
    tu_fifo_t *fifo = tud_audio_get_ep_in_ff();
    if (fifo != nullptr)
    {
        tu_fifo_clear(fifo);
    }
}
} // namespace badger
