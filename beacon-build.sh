#!/bin/bash
# BEACON Buddies build script (v0.9.9)
# Puts BEACON Buddies into the POOM firmware at ~/esp/the_poom and builds it.
# Run it with:  bash ~/Downloads/beacon-build.sh

POOM="$HOME/esp/the_poom"
APP="$POOM/applications/poom_app_pack"

fail() { echo; echo "BUILD FAILED: $1"; exit 1; }

# 1. Find the BEACON Buddies files: the newest BeaconBuddies zip in Downloads or on the Desktop
#    (or the folder Safari makes when it unzips by itself)
ZIP="$(ls -t "$HOME"/Downloads/BeaconBuddies*.zip "$HOME"/Desktop/BeaconBuddies*.zip 2>/dev/null | head -1)"

TMP="$(mktemp -d)"
if [ -n "$ZIP" ]; then
  echo "Using $ZIP"
  unzip -q -o "$ZIP" -d "$TMP" || fail "couldn't unzip $ZIP"
else
  DIR="$(ls -td "$HOME"/Downloads/BeaconBuddies*/ "$HOME"/Desktop/BeaconBuddies*/ 2>/dev/null | head -1)"
  [ -n "$DIR" ] || fail "there's no BeaconBuddies zip or folder in Downloads or on the Desktop"
  echo "Using the folder $DIR"
  cp -R "$DIR/." "$TMP/"
fi

C_FILE="$(find "$TMP" -path '*applications/poom_app_pack/src/menu_sigmon.c' | head -1)"
[ -n "$C_FILE" ] || fail "menu_sigmon.c isn't in the BEACON Buddies files"
SRC="${C_FILE%/applications/poom_app_pack/src/menu_sigmon.c}"

# 2. Check the POOM firmware is there
[ -d "$POOM/.git" ] || fail "the POOM firmware isn't at $POOM"

# 3. Copy BEACON Buddies in
for f in menu_sigmon.c sigmon_core.c sigmon_core.h sigmon_font.h sigmon_sprites.h; do
  cp "$SRC/applications/poom_app_pack/src/$f" "$APP/src/" || fail "couldn't copy $f"
done
cp "$SRC/applications/poom_app_pack/include/menu_sigmon.h" "$APP/include/" || fail "couldn't copy menu_sigmon.h"
cp "$SRC/tools/add_to_menu.py" "$TMP/add_to_menu.py" || fail "couldn't find add_to_menu.py"

# 4. Turn on ESP-IDF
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

# 5. Add BEACON BUDDIES to THE GAMER menu (safe to run again, renames an old RADIO RASCALS
#    or SIGNAL BEASTS entry,
#    and keeps PolterPoom in THE ZEN)
cd "$POOM" || fail "couldn't open $POOM"
python3 "$TMP/add_to_menu.py" "$POOM/applications/poom_menu/src/poom_menu.c" || fail "the menu change didn't fit this POOM firmware"

LINES="$(cat "$APP/src/menu_sigmon.c" "$APP/src/sigmon_core.c" | wc -l | tr -d ' ')"
echo "BEACON Buddies files in place: $LINES lines"
rm -rf "$TMP"

# 6. New files need the build to look at the app folder again
touch "$APP/CMakeLists.txt"

# 7. Build, with the POOM's own memory settings. They switch on its 8 MB of extra memory, which the
#    Wi-Fi listening needs. It has its own folder, so it never mixes with another build.
B="build/beacon"
[ -f sdkconfig.esp32c5.ram_optimization ] || fail "this POOM firmware is missing its memory settings. Update it, then run this again"
mkdir -p "$B"

write_settings() {
  cat > "$B/beacon.defaults" <<'SETTINGS'
CONFIG_COMPILER_OPTIMIZATION_SIZE=y
CONFIG_ESPTOOLPY_FLASHMODE_DIO=y
CONFIG_ESPTOOLPY_FLASHFREQ_80M=y
CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y
CONFIG_ESP_WIFI_STATIC_RX_BUFFER_NUM=10
CONFIG_ESP_WIFI_RX_BA_WIN=6
SETTINGS
  # with several added apps the space runs out. Leaving out the firmware's debug messages (they only
  # ever show on a computer plugged in by USB) makes about 115 KB of room
  if [ -f "$B/make-room" ]; then
    cat >> "$B/beacon.defaults" <<'SETTINGS'
CONFIG_LOG_DEFAULT_LEVEL_WARN=y
CONFIG_LOG_MAXIMUM_EQUALS_DEFAULT=y
CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_SILENT=y
CONFIG_COMPILER_OPTIMIZATION_CHECKS_SILENT=y
CONFIG_BT_STACK_NO_LOG=y
SETTINGS
  fi
  # start the settings afresh if the POOM's own, or these, have changed
  SUM="$(cat sdkconfig.defaults sdkconfig.esp32c5.ram_optimization "$B/beacon.defaults" | cksum)"
  [ "$SUM" = "$(cat "$B/settings.sum" 2>/dev/null)" ] || rm -f "$B/sdkconfig"
  echo "$SUM" > "$B/settings.sum"
}

LOG="/tmp/beacon-build.log"
set -o pipefail
build() {
  write_settings
  idf.py -B "$B" -D IDF_TARGET=esp32c5 -D SDKCONFIG="$B/sdkconfig" \
    -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.esp32c5.ram_optimization;$B/beacon.defaults" build 2>&1 | tee "$LOG"
}
full() { grep -q -i "too small\|partition.*overflow\|overflowed" "$LOG"; }

if ! build; then
  if full && [ ! -f "$B/make-room" ]; then
    echo
    echo "Almost there: your apps need a bit more room. Building once more to make some."
    echo
    touch "$B/make-room"
    build || { full && fail "the POOM's app space is full. Nothing on your POOM changed. Copy what Terminal shows and post it at github.com/jaychugstein/BEACON-Buddies/issues"; fail "the firmware didn't build (the error is above)"; }
  else
    full && fail "the POOM's app space is full. Nothing on your POOM changed. Copy what Terminal shows and post it at github.com/jaychugstein/BEACON-Buddies/issues"
    fail "the firmware didn't build (the error is above)"
  fi
fi

grep -q '^CONFIG_SPIRAM=y' "$B/sdkconfig" || fail "the POOM's extra memory didn't switch on. Copy what Terminal shows and post it at github.com/jaychugstein/BEACON-Buddies/issues"

echo
grep -i "bytes.*free" "$LOG" | tail -1
echo "BUILD OK"
