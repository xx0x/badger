#!/usr/bin/env bash
# Batch flashing of Badger boards with a J-Link: erases the whole chip and flashes the bootloader
# together with the application (badger-merged.hex), then asks for the next board. Enter flashes
# again, both after a success and after a failure; q quits.
#
# It only flashes what is already in the CMake build directory, build the merged image first:
#   cmake --build build --target batch-jlink   (or: --target merged-hex)
#
# Usage: ./batch_jlink.sh [build directory]   (default: code/build)
#
# MIT License, Copyright (c) 2026 Vaclav Mach

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CODE_DIR="$(cd "$DIR/../code" && pwd)"
BUILD_DIR="${1:-$CODE_DIR/build}"

MERGED_HEX="$BUILD_DIR/badger-merged.hex"
COMMAND_FILE="$BUILD_DIR/jlink-batch-command.jlink"
JLINK_SCRIPT="$CODE_DIR/misc/jlink-script"
JLINK_DEVICE="${JLINK_DEVICE:-PY32F071xB}"
LOG="$BUILD_DIR/batch_jlink.log"

# JLinkExe as configured in CMake (-DJLINKEXE=...), JLinkExe from PATH otherwise.
JLINKEXE="$(sed -n 's/^JLINKEXE:[A-Z]*=//p' "$BUILD_DIR/CMakeCache.txt" 2>/dev/null)"
JLINKEXE="${JLINKEXE:-JLinkExe}"

for f in "$MERGED_HEX" "$COMMAND_FILE"; do
    if [ ! -f "$f" ]; then
        echo "Not found: $f" >&2
        echo "Build it first: cmake --build build --target batch-jlink" >&2
        exit 1
    fi
done

flash() {
    "$JLINKEXE" -noGui 1 -ExitOnError 1 -device "$JLINK_DEVICE" -if swd -speed 4000 \
        -JLinkScriptFile "$JLINK_SCRIPT" -CommanderScript "$COMMAND_FILE" >"$LOG" 2>&1
}

echo "Batch flashing $MERGED_HEX with J-Link"
echo "(built $(date -r "$MERGED_HEX" '+%Y-%m-%d %H:%M'))"

flashed=0
board=1
while true; do
    echo
    echo "Flashing board #$board..."
    if flash; then
        flashed=$((flashed + 1))
        board=$((board + 1))
        printf '\033[1;32mOK\033[0m, %d boards flashed so far.\n' "$flashed"
        prompt="Connect the next board and press Enter to flash it (q to quit): "
    else
        echo "--- last lines of $LOG ---"
        tail -n 15 "$LOG"
        printf '\033[1;31mFAILED\033[0m to flash board #%d.\n' "$board"
        prompt="Check the connection and press Enter to try again (q to quit): "
    fi
    read -r -p "$prompt" answer || break
    case "$answer" in
        q | Q) break ;;
    esac
done

echo
echo "Done, $flashed boards flashed."
