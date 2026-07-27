#!/usr/bin/env bash
#
# Copies the sources shared with the ESP32 console firmware.
#
# The two projects are built by different toolchains from different directories,
# so the shared files exist twice on disk. That is a standing invitation for the
# copies to drift -- a CPU fix landing on the desktop and not the console shows
# up as the console mis-running one opcode, which is a miserable thing to debug.
# Run this after touching anything below.
#
#   sync-esp.sh           copy host -> console
#   sync-esp.sh --check   report drift and exit non-zero; changes nothing
#
set -euo pipefail

HOST="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ESP="${CHIP8_ESP_DIR:-$HOME/Documents/PlatformIO/Projects/chip8-esp}"

# Every one of these must compile under both C++20 on the host and gnu++11 on
# the Xtensa toolchain, which is why the portable bits are guarded on ARDUINO
# rather than forked into a second copy.
FILES=(
    "include/protocol.hpp"
    "include/cpu.hpp"
    "include/font.hpp"
    "src/cpu.cpp"
)

if [ ! -d "$ESP" ]; then
    echo "console project not found: $ESP" >&2
    echo "set CHIP8_ESP_DIR if it lives somewhere else" >&2
    exit 1
fi

check_only=0
[ "${1:-}" = "--check" ] && check_only=1

drifted=0

for file in "${FILES[@]}"; do
    src="$HOST/$file"
    dst="$ESP/$file"

    if [ ! -f "$src" ]; then
        echo "missing on host: $file" >&2
        exit 1
    fi

    if [ -f "$dst" ] && cmp -s "$src" "$dst"; then
        echo "  same     $file"
        continue
    fi

    drifted=$((drifted + 1))

    if [ "$check_only" -eq 1 ]; then
        echo "  DRIFTED  $file"
    else
        mkdir -p "$(dirname "$dst")"
        cp "$src" "$dst"
        echo "  copied   $file"
    fi
done

if [ "$check_only" -eq 1 ] && [ "$drifted" -gt 0 ]; then
    echo
    echo "$drifted file(s) out of sync -- run tools/sync-esp.sh, then reflash." >&2
    exit 1
fi

echo
if [ "$drifted" -eq 0 ]; then
    echo "console is in sync."
else
    echo "$drifted file(s) copied -- reflash the console for it to take effect."
fi
