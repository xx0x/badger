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


#include "hardware/UsbMidiHandler.hpp"

#include "py32f0xx_hal.h"
#include "tusb.h"
#include "usb/usb_descriptors.h"
#include "utils/no_interrupts_block.hpp"

// The test mode's serial port was opened or closed by a terminal
extern "C" void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts)
{
    (void)itf;
    (void)rts;
    if (badger::UsbMidiHandler::instance_ != nullptr)
    {
        badger::UsbMidiHandler::instance_->HandleSerialLineState(dtr);
    }
}

namespace badger
{

extern "C" void USB_IRQHandler(void)
{
    tud_int_handler(BOARD_TUD_RHPORT);
}

// TinyUSB needs a millisecond time base when built without an RTOS; the HAL tick is already running.
extern "C" uint32_t tusb_time_millis_api(void)
{
    return HAL_GetTick();
}

bool UsbMidiHandler::Init(Mode mode)
{
    mode_ = mode;
    instance_ = this;
    if (mode_ == Mode::TEST_MODE_SERIAL)
    {
        usb_descriptors_select_test_mode();
    }

    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_RCC_USB_CLK_ENABLE();

    // Above the audio DMA (1): USB audio loads its next packet in this interrupt, and it has to be there by the
    // next frame's IN token, a millisecond on. An audio block takes over 1 ms in the heaviest presets, so held off
    // by it, packets went missing. What it does is short (~60 us a millisecond while recording, mostly the packet
    // copy) and the audio block has time to spare for it. Level with the MIDI UART (0): neither preempts the other,
    // and a byte there takes 320 us to arrive.
    HAL_NVIC_SetPriority(USB_IRQn, 0, 0);

    parser_.Reset();

    const tusb_rhport_init_t rhport_init = {
        .role = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_FULL,
    };

    if (!tusb_init(BOARD_TUD_RHPORT, &rhport_init))
    {
        return false;
    }

    initialized_ = true;
    return true;
}

void UsbMidiHandler::SetPassThroughCallback(PassThroughCallback callback)
{
    passthrough_callback_ = callback;
}

void UsbMidiHandler::Update()
{
    if (!initialized_)
    {
        return;
    }

    // Without an RTOS, TinyUSB guards its state against the USB interrupt by masking just that one. An audio
    // block preempting it there would hold the USB interrupt off for its whole length, over a millisecond in
    // the heaviest presets, and USB audio misses a packet. So every call into TinyUSB from here runs with all
    // interrupts off (none takes long), and tud_task() only when it has something to do.
    if (tud_task_event_ready())
    {
        no_interrupts_block([]() { tud_task(); });
    }

    if (mode_ == Mode::TEST_MODE_SERIAL)
    {
        // Nothing is expected from the host, whatever it sends is dropped
        tud_cdc_read_flush();
        // Send out what's queued right away, rather than once a whole packet has gathered
        tud_cdc_write_flush();
        return;
    }

    uint8_t buffer[kReadBufferSize];
    while (true)
    {
        const uint32_t count = no_interrupts_block([&]() { return tud_midi_stream_read(buffer, sizeof(buffer)); });
        if (count == 0)
        {
            break;
        }

        // USB IN -> TRS OUT passthrough. Forwarded as a raw stream so sysex survives.
        // Deliberately not echoed back to USB OUT, which would loop back into the host.
        if (passthrough_callback_ != nullptr)
        {
            passthrough_callback_(buffer, count);
        }

        for (uint32_t i = 0; i < count; ++i)
        {
            parser_.ParseByte(buffer[i]);
        }
    }
}

void UsbMidiHandler::SendNoteOn(uint8_t note, uint8_t velocity)
{
    Midi::Message message = {Midi::Type::NOTE_ON, GetChannel(), note, velocity};
    Send(message);
}

void UsbMidiHandler::SendNoteOff(uint8_t note, uint8_t velocity)
{
    Midi::Message message = {Midi::Type::NOTE_OFF, GetChannel(), note, velocity};
    Send(message);
}

void UsbMidiHandler::SendRealTime(Midi::Type type)
{
    Midi::Message message = {type, 0, 0, 0};
    Send(message);
}

void UsbMidiHandler::Send(Midi::Message message)
{
    uint8_t bytes[MidiParser::kMaxMessageBytes] = {};
    const size_t total = MidiParser::Encode(message, bytes);

    SendRaw(bytes, total);
}

void UsbMidiHandler::SendRaw(const uint8_t *data, size_t length)
{
    if (data == nullptr || length == 0 || !IsConnected())
    {
        return;
    }

    // Bytes that don't fit the TX FIFO are dropped, same as the TRS ring buffer does.
    // All interrupts off, see Update()
    no_interrupts_block([&]() { tud_midi_stream_write(kCableNumber, data, static_cast<uint32_t>(length)); });
}

void UsbMidiHandler::SetRealTimeMessageCallback(RealTimeMessageCallback callback)
{
    parser_.SetRealTimeMessageCallback(callback);
}

void UsbMidiHandler::SetChannelMessageCallback(ChannelMessageCallback callback)
{
    parser_.SetChannelMessageCallback(callback);
}

void UsbMidiHandler::SetChannel(uint8_t channel)
{
    parser_.SetChannel(channel);
}

uint8_t UsbMidiHandler::GetChannel() const
{
    return parser_.GetChannel();
}

bool UsbMidiHandler::IsConnected() const
{
    return initialized_ && mode_ == Mode::MIDI && tud_midi_mounted();
}

size_t UsbMidiHandler::WriteSerial(const char *data, size_t length)
{
    if (data == nullptr || length == 0 || !IsSerialOpen())
    {
        return 0;
    }

    return tud_cdc_write(data, static_cast<uint32_t>(length));
}

bool UsbMidiHandler::IsSerialOpen() const
{
    return initialized_ && mode_ == Mode::TEST_MODE_SERIAL && tud_cdc_connected();
}

bool UsbMidiHandler::TakeSerialOpened()
{
    const bool opened = serial_opened_;
    serial_opened_ = false;
    return opened;
}

void UsbMidiHandler::HandleSerialLineState(bool dtr)
{
    // Whatever is left in the TX FIFO from a terminal that closed stays there: emptying the FIFO
    // under an armed transfer is asking for trouble. The report starts with a header line anyway.
    if (dtr && !serial_dtr_)
    {
        serial_opened_ = true;
    }
    serial_dtr_ = dtr;
}

} // namespace badger
