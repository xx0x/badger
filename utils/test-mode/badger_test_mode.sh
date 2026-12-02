#!/usr/bin/env bash
# Runs the Badger test mode monitor (badger_test_mode.py) in its own Python virtual environment.
# The environment is created next to this script (.venv) on the first run, and the requirements
# are (re)installed whenever requirements.txt changes. Any arguments are passed on to the script,
# for example: ./badger_test_mode.sh --port /dev/ttyACM0
#
# MIT License, Copyright (c) 2026 Vaclav Mach

set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VENV="$DIR/.venv"
REQUIREMENTS="$DIR/requirements.txt"
STAMP="$VENV/.requirements-installed"

PYTHON="$(command -v python3 || command -v python || true)"
if [ -z "$PYTHON" ]; then
    echo "Python 3 not found, please install it first: https://www.python.org/downloads/" >&2
    exit 1
fi

if [ ! -x "$VENV/bin/python" ]; then
    echo "Creating the Python virtual environment in $VENV..."
    "$PYTHON" -m venv "$VENV"
    rm -f "$STAMP"
fi

if [ ! -f "$STAMP" ] || [ "$REQUIREMENTS" -nt "$STAMP" ]; then
    echo "Installing the requirements..."
    "$VENV/bin/python" -m pip install --quiet --disable-pip-version-check -r "$REQUIREMENTS"
    touch "$STAMP"
fi

exec "$VENV/bin/python" "$DIR/badger_test_mode.py" "$@"
