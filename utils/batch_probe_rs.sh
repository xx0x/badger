#!/usr/bin/env bash
# Batch flashing of Badger boards with probe-rs: erases the whole chip and flashes the bootloader
# together with the application (badger-merged.hex), then asks for the next board. Enter flashes
# again, both after a success and after a failure; q quits.
#
# It only flashes what is already in the CMake build directory, build the merged image first:
#   cmake --build build --target batch-probe-rs   (or: --target merged-hex)
#
# Usage: ./batch_probe_rs.sh [build directory]   (default: code/build)
#
# MIT License, Copyright (c) 2026 Vaclav Mach

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CODE_DIR="$(cd "$DIR/../code" && pwd)"
BUILD_DIR="${1:-$CODE_DIR/build}"

MERGED_HEX="$BUILD_DIR/badger-merged.hex"
PROBE_RS_CHIP="${PROBE_RS_CHIP:-PY32F071xB}"
LOG="$BUILD_DIR/batch_probe_rs.log"

# probe-rs and the probe selector as configured in CMake (-DPROBE_RS=..., -DPROBE_RS_PROBE=...).
cache_var() {
    sed -n "s/^$1:[A-Z]*=//p" "$BUILD_DIR/CMakeCache.txt" 2>/dev/null
}
PROBE_RS="$(cache_var PROBE_RS)"
PROBE_RS="${PROBE_RS:-probe-rs}"
PROBE_RS_PROBE="$(cache_var PROBE_RS_PROBE)"

if [ ! -f "$MERGED_HEX" ]; then
    echo "Not found: $MERGED_HEX" >&2
    echo "Build it first: cmake --build build --target batch-probe-rs" >&2
    exit 1
fi

COMMON_ARGS=(--chip "$PROBE_RS_CHIP" --protocol swd --non-interactive --speed 1800)
if [ -n "$PROBE_RS_PROBE" ]; then
    COMMON_ARGS+=(--probe "$PROBE_RS_PROBE")
fi

flash() {
    {
        "$PROBE_RS" download "${COMMON_ARGS[@]}" --chip-erase --binary-format hex "$MERGED_HEX" &&
            "$PROBE_RS" reset "${COMMON_ARGS[@]}"
    } >"$LOG" 2>&1
}

echo "Batch flashing $MERGED_HEX with probe-rs"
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
