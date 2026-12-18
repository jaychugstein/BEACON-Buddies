# Working on BEACON Buddies

Run `bash dev/test.sh` after any change. It joins the game's parts, checks for warnings, runs every
test, rebuilds the browser test page and copies the source into `applications/`.

- `new/`: the game, split into 16 parts. `src/sigmon_core.c` is these joined together, so edit the parts.
- `src/menu_sigmon.c`: the POOM side: buttons, radios, motion chip, lights, sound and saving.
- `host/`: the tests. `harness` checks the rules and every screen, `scenarios` plays whole games,
  `fuzz` plays at random, `steady` tries holding, shaking and walking. `mkshots.py` makes the screenshots.
- `web/`: the browser test page.
- `stubs/`: stand-in headers, so it all builds on a computer.
- `guide/`: the words for `BUDDIES.md`.
- `tools/`: the sprites are in `tools/sprites_full.h`. After changing them, run
  `python3 ../tools/pack_sprites.py tools/sprites_full.h src/sigmon_sprites.h` from `dev/`.
  After changing `tools/learn_data.py`, run `python3 tools/make_learn.py`.

Saves: `SM_VERSION` is 6. `sm_save_load` also reads versions 2 to 5. In the code a buddy is called a beast.
