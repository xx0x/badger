#!/usr/bin/env python3
"""
Live monitor for The Badger's test mode.

Hold NEXT while turning The Badger on: it shows up as a USB serial port and sends its
test report a few times a second. This script finds the port, redraws the screen with
every report it receives and reconnects when the Badger is unplugged or restarted.

Quit with Esc, q or Ctrl-C.

Requires pyserial:  pip install pyserial  (or just run ./badger_test_mode.sh, which sets it all up)
Usage:              python3 badger_test_mode.py [--port /dev/ttyACM0]

MIT License, Copyright (c) 2026 Vaclav Mach
"""

import argparse
import os
import re
import sys
import time

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    sys.exit("pyserial is missing, install it with:  pip install pyserial")

# USB IDs of The Badger in the test mode (see code/src/usb/usb_descriptors.c)
USB_VID = 0xCAFE
USB_PID_TEST_MODE = 0x4015

HEADER = "BADGER Test Mode Results:"
FOOTER = "= END ="

# ANSI escapes
RESET = "\033[0m"
BOLD = "\033[1m"
DIM = "\033[2m"
RED = "\033[31m"
GREEN = "\033[32m"
YELLOW = "\033[33m"
CLEAR = "\033[H\033[J"  # cursor home, clear to the end of the screen
ALT_SCREEN_ON = "\033[?1049h\033[?25l"  # alternate screen, cursor hidden
ALT_SCREEN_OFF = "\033[?25h\033[?1049l"

COLORS = {"RED": RED, "YELLOW": YELLOW, "GREEN": GREEN}


# ----- Keyboard (Esc / q to quit), without blocking -----

if os.name == "nt":
    import msvcrt

    class Keyboard:
        def __enter__(self):
            os.system("")  # enables ANSI escapes in the Windows console
            return self

        def __exit__(self, *args):
            pass

        @staticmethod
        def quit_pressed():
            while msvcrt.kbhit():
                if msvcrt.getwch() in ("\x1b", "q", "Q"):
                    return True
            return False

else:
    import select
    import termios
    import tty

    class Keyboard:
        def __enter__(self):
            self.fd = sys.stdin.fileno()
            self.saved = termios.tcgetattr(self.fd) if os.isatty(self.fd) else None
            if self.saved is not None:
                tty.setcbreak(self.fd)  # keys arrive one by one, Ctrl-C still works
            return self

        def __exit__(self, *args):
            if self.saved is not None:
                termios.tcsetattr(self.fd, termios.TCSADRAIN, self.saved)

        def quit_pressed(self):
            if self.saved is None:
                return False
            while select.select([sys.stdin], [], [], 0)[0]:
                if os.read(self.fd, 1) in (b"\x1b", b"q", b"Q"):
                    return True
            return False


# ----- Serial port -----

def find_port():
    for port in serial.tools.list_ports.comports():
        if port.vid == USB_VID and port.pid == USB_PID_TEST_MODE:
            return port.device
        if port.product and "Badger Test Mode" in port.product:
            return port.device
    return None


def open_port(requested):
    device = requested or find_port()
    if device is None:
        return None
    try:
        # A CDC port ignores the baudrate, pyserial wants one anyway. DTR (on by default) tells the Badger to send.
        return serial.Serial(device, 115200, timeout=0)
    except (serial.SerialException, OSError):
        return None


# ----- Drawing -----

def colorize(line):
    if line.startswith("= ") and "LED:" in line:
        # Group title, e.g. "= CONTROLS = (left LED: YELLOW)"
        match = re.search(r"LED: (\w+)", line)
        color = COLORS.get(match.group(1), "") if match else ""
        return BOLD + line.replace(match.group(1), color + match.group(1) + RESET + BOLD) + RESET
    if line.startswith("= "):
        return BOLD + line + RESET
    if line.startswith("Result:"):
        color = GREEN if "PASS" in line else YELLOW
        return BOLD + color + line + RESET
    # Item lines: "NAME              OK  details", status in columns 18-19
    status = line[18:20]
    if status == "OK":
        line = line[:18] + GREEN + "OK" + RESET + line[20:]
    elif status == "--":
        line = line[:18] + RED + "--" + RESET + line[20:]
    # Sub-steps, e.g. "low OK  high --"
    line = re.sub(r"(\w+) OK\b", lambda m: m.group(1) + " " + GREEN + "OK" + RESET, line)
    line = re.sub(r"(\w+) --", lambda m: m.group(1) + " " + RED + "--" + RESET, line)
    return line


def draw(text):
    sys.stdout.write(CLEAR + text)
    sys.stdout.flush()


def render_frame(lines, port):
    body = "\n".join(colorize(line) for line in lines)
    return f"{body}\n\n{DIM}{port}  -  Esc / q / Ctrl-C to quit{RESET}\n"


def render_waiting(requested):
    where = requested or f"USB {USB_VID:04X}:{USB_PID_TEST_MODE:04X}"
    return (
        f"{BOLD}The Badger: Test Mode Monitor{RESET}\n\n"
        f"Waiting for The Badger in the test mode ({where})...\n\n"
        f"Connect it over USB, hold {BOLD}NEXT{RESET} and turn it on.\n\n"
        f"{DIM}Esc / q / Ctrl-C to quit{RESET}\n"
    )


# ----- Main loop -----

def run(requested_port, keyboard, state):
    port = None
    pending = ""  # bytes received but not yet a whole line
    lines = []  # lines of the frame being received
    shown = None

    while True:
        if keyboard.quit_pressed():
            return

        if port is None:
            port = open_port(requested_port)
            if port is None:
                if shown != "waiting":
                    draw(render_waiting(requested_port))
                    shown = "waiting"
                time.sleep(0.2)
                continue
            pending, lines = "", []
            draw(f"Connected to {port.port}, waiting for the first report...\n")
            shown = "connected"

        try:
            data = port.read(4096)
        except (serial.SerialException, OSError):
            port.close()
            port = None
            continue

        if not data:
            time.sleep(0.02)
            continue

        pending += data.decode("utf-8", errors="replace")
        *complete, pending = pending.split("\n")
        for line in complete:
            line = line.rstrip("\r")
            if line == HEADER:
                lines = [line]  # a new frame starts, drop anything half received
            elif lines:
                lines.append(line)
                if line == FOOTER:
                    state["last_frame"] = lines[:-1]
                    draw(render_frame(state["last_frame"], port.port))
                    shown = "frame"
                    lines = []


def main():
    parser = argparse.ArgumentParser(description="Live monitor for The Badger's test mode.")
    parser.add_argument("--port", help="serial port to use (found automatically by default)")
    args = parser.parse_args()

    state = {"last_frame": None}
    sys.stdout.write(ALT_SCREEN_ON)
    try:
        with Keyboard() as keyboard:
            run(args.port, keyboard, state)
    except KeyboardInterrupt:
        pass
    finally:
        sys.stdout.write(ALT_SCREEN_OFF)
        sys.stdout.flush()

    # Leave the last report on the screen
    if state["last_frame"]:
        print("\n".join(colorize(line) for line in state["last_frame"]))


if __name__ == "__main__":
    main()
