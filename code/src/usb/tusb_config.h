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

/**
 * @file tusb_config.h
 * @brief TinyUSB configuration for the Badger: USB MIDI plus a USB audio input (the Badger's output
 *        recorded by the computer), or, in the test mode, a single CDC serial port.
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* The PY32F071 has a single full-speed device controller on root hub port 0. */
#define BOARD_TUD_RHPORT 0
#define BOARD_TUD_MAX_SPEED OPT_MODE_FULL_SPEED

#define CFG_TUSB_MCU OPT_MCU_PY32F0
#define CFG_TUSB_OS OPT_OS_NONE
#define CFG_TUSB_DEBUG 0

#define CFG_TUD_ENABLED 1
#define CFG_TUD_MAX_SPEED BOARD_TUD_MAX_SPEED

#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN __attribute__((aligned(4)))

#define CFG_TUD_ENDPOINT0_SIZE 64

/* MIDI and audio in normal operation, CDC only in the test mode (see usb_descriptors.c). */
#define CFG_TUD_CDC 1
#define CFG_TUD_AUDIO 1
#define CFG_TUD_MSC 0
#define CFG_TUD_HID 0
#define CFG_TUD_MIDI 1
#define CFG_TUD_VENDOR 0

/* One full-speed bulk packet worth of buffering in each direction. */
#define CFG_TUD_MIDI_RX_BUFSIZE 64
#define CFG_TUD_MIDI_TX_BUFSIZE 64

/* The test mode report is streamed into the TX FIFO piece by piece, it doesn't have to fit whole.
 * Nothing is ever read from the host, the RX side stays minimal. */
#define CFG_TUD_CDC_RX_BUFSIZE 64
#define CFG_TUD_CDC_TX_BUFSIZE 512
#define CFG_TUD_CDC_EP_BUFSIZE 64

/* USB audio, UAC1: the Badger's output streamed to the computer, which sees it as a stereo input.
 * Recording only, so just the IN endpoint, and no feedback endpoint (that one is for playback). */
#define CFG_TUD_AUDIO_ENABLE_EP_IN 1
#define CFG_TUD_AUDIO_ENABLE_EP_OUT 0
#define CFG_TUD_AUDIO_ENABLE_FEEDBACK_EP 0
#define CFG_TUD_AUDIO_ENABLE_INTERRUPT_EP 0

/* The DAC rate: the stream carries exactly the samples the DAC converts. */
#define BADGER_USB_AUDIO_SAMPLE_RATE 48000
#define BADGER_USB_AUDIO_CHANNELS 2
#define BADGER_USB_AUDIO_BYTES_PER_SAMPLE 2
#define BADGER_USB_AUDIO_RESOLUTION 16

/* 49 frames: the 48 of a millisecond, plus one the flow control adds when the Badger's clock runs ahead. */
#define BADGER_USB_AUDIO_EP_SIZE                                                                               \
    TUD_AUDIO_EP_SIZE(false, BADGER_USB_AUDIO_SAMPLE_RATE, BADGER_USB_AUDIO_BYTES_PER_SAMPLE, BADGER_USB_AUDIO_CHANNELS)

/* The IN flow control keeps this FIFO half full (it needs at least 4 packets), adding or dropping a frame in a
 * packet to make up for the Badger's and the computer's clocks running apart. 6 packets, as the audio interrupt
 * drops its 64 frames in anywhere from 0.7 to 1.3 ms into a block in the heaviest presets: with 4, the FIFO ran
 * dry (an empty packet, which macOS fills with stale audio) or overflowed now and then. ~3 ms of latency. */
#define CFG_TUD_AUDIO_FUNC_1_EP_IN_SZ_MAX BADGER_USB_AUDIO_EP_SIZE
#define CFG_TUD_AUDIO_FUNC_1_EP_IN_SW_BUF_SZ (6 * BADGER_USB_AUDIO_EP_SIZE)

#ifdef __cplusplus
}
#endif
