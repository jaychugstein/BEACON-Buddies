#!/bin/bash
# BEACON Buddies flash script (v0.9.4)
# Flashes the firmware that beacon-build.sh built onto the POOM.
# First hold A while you turn the POOM on, then plug it into the Mac.
# Run it with:  bash ~/Downloads/beacon-flash.sh

POOM="$HOME/esp/the_poom"

fail() { echo; echo "FLASH FAILED: $1"; exit 1; }

cd "$POOM" || fail "the POOM firmware isn't at $POOM"
[ -f build/beacon/flash_args ] || fail "nothing is built yet. Run: bash ~/Downloads/beacon-build.sh"

# Turn on ESP-IDF
if ! command -v idf.py >/dev/null 2>&1; then
  for f in "${IDF_PATH:-/no/such/path}/export.sh" \
           "$HOME/esp/esp-idf/export.sh" \
           "$HOME"/esp/v6.1*/esp-idf/export.sh \
           "$HOME"/.espressif/v6.1*/esp-idf/export.sh \
           "$HOME"/esp/*/esp-idf/export.sh \
           "$HOME"/.espressif/*/esp-idf/export.sh \
           "$HOME"/.espressif/tools/activate_idf_v6*.sh; do
    if [ -f "$f" ]; then
      echo "Turning on ESP-IDF from $f"
      . "$f" > /tmp/sigmon-idf.log 2>&1
      break
    fi
  done
fi
command -v idf.py >/dev/null 2>&1 || fail "couldn't find ESP-IDF on this Mac"

# Find the POOM's USB port
PORT="$(ls /dev/cu.usbmodem* 2>/dev/null | head -1)"
[ -n "$PORT" ] || fail "the POOM isn't plugged in. Hold A, turn the POOM on, plug it in, then run this again"
echo "Flashing the POOM on $PORT"

idf.py -B build/beacon -p "$PORT" flash || fail "flashing didn't finish (the error is above)"

echo
echo "FLASH OK. If the screen stays dark, turn the POOM off and on."
