#!/bin/bash
# Joins the game's parts, checks for warnings, runs every test and rebuilds the browser test page.
# Needs clang and gcc. Run it with: bash dev/test.sh
set -e
cd "$(dirname "$0")/new"
cat p1_top.c p2_helpers.c p3_sprites.c p4_sound.c p5a_logo.c p5_save.c p5b_learn_data.c p5c_learn.c p6_play.c p7_lights.c p8_upd.c p8b_grow.c p9_loop.c p10_tick.c p11_ouis.c p12_classify.c > ../src/sigmon_core.c
cd ..
clang -fsyntax-only -Wall -Wextra -Wconversion -Wsign-conversion -Wshadow -Wpedantic -Werror -std=c11 -Isrc -Istubs src/sigmon_core.c
grep -q 'buzzer_init(PIN_NUM_BUZZER)' src/menu_sigmon.c || { echo 'the speaker is never switched on'; exit 1; }
cd host
for t in harness scenarios fuzz steady flash startwait; do gcc -O2 -w -std=gnu11 -I../src -I../stubs $t.c -o $t -lm; done
./flash; ./scenarios; ./fuzz 20; ./steady; ./startwait; ./harness
rm -f scenarios fuzz steady flash startwait harness
cd ../web
clang --target=wasm32 -O2 -nostdlib -ffreestanding -fvisibility=default -I../src -Wl,--no-entry -Wl,--export-dynamic -o sigmon.wasm glue.c
python3 -c "import base64;open('beacon-buddies-test.html','w').write(open('page.html').read().replace('__WASM__',base64.b64encode(open('sigmon.wasm','rb').read()).decode()))"
rm -f sigmon.wasm
A=../../applications/poom_app_pack
if [ -d "$A" ]; then cp ../src/menu_sigmon.c ../src/sigmon_core.c ../src/sigmon_core.h ../src/sigmon_font.h ../src/sigmon_sprites.h "$A/src/"; cp ../src/menu_sigmon.h "$A/include/"; mv beacon-buddies-test.html ../../test-page/; fi
echo "EVERYTHING PASSED"
