// LIGHTS: OFF really stops the flashing, and mashing no longer minds shaking. Plays the whole game with
// the lights off and on, and counts how often big parts of the screen swing between dark and bright.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/sigmon_core.c"
static sm_game_t G; static uint32_t T; static int fails = 0, worst, worst_screen; static long lit_lights, frames;
static int last[8], dir[8]; static uint32_t when[8][64]; static int at[8];
static void expect(int c, const char *w) { if (!c) { printf("FAIL %s\n", w); fails++; } }
/* eight tiles of 32x32. A swing is a change of a fifth of a tile or more from its last turning point; a flash is two swings */
static void look(void)
{
    frames++;
    for (int i = 0; i < SM_LEDS; ++i) if (G.leds[i][0] | G.leds[i][1] | G.leds[i][2]) { lit_lights++; break; }
    for (int t = 0; t < 8; ++t)
    {
        int n = 0;
        for (int x = (t & 3) * 32; x < (t & 3) * 32 + 32; ++x) for (int p = (t >> 2) * 4; p < (t >> 2) * 4 + 4; ++p) n += __builtin_popcount(G.fb[p * 128 + x]);
        const int d = n - last[t];
        if (dir[t] > 0 && d > 0) last[t] = n; else if (dir[t] < 0 && d < 0) last[t] = n;
        else if (abs(d) >= 205)
        {
            dir[t] = d > 0 ? 1 : -1; last[t] = n; when[t][at[t]++ & 63] = T;
            int c = 0; for (int k = 0; k < 64; ++k) if (when[t][k] && T - when[t][k] < 1000U) ++c;
            if (c > worst) { worst = c; worst_screen = G.screen; }
        }
    }
}
static void run(uint32_t ms, float shake) { for (uint32_t k = 0; k < ms; k += 20) { T += 20; sm_motion(&G, shake); sm_tick(&G, T); G.tone_count = 0; look(); } }
static int catch_it(uint8_t type, float mash_shake)
{
    sm_sighting_t s = {(uint32_t)rand() | 1U, type, s_types[type].radio, 1, -40};
    while (!holds_beast(&G, s.id, s.type)) s.id++;
    G.next_ms = T; G.target = -1; memset(G.save.places, 0, sizeof G.save.places);
    for (int i = 0; i < 100 && !(target_ok(&G) && target_heat(&G) >= 1.0f); ++i) { sm_sight(&G, &s); run(100, 1); }
    run(4000, 1); sm_sight(&G, &s); run(100, 1);
    sm_button(&G, SM_BTN_A);
    if (G.screen != SC_ENCOUNTER) return -1;
    for (int i = 0; i < 3000 && G.screen == SC_ENCOUNTER && G.enc_phase != PH_MASH; ++i) run(20, 1);
    while (G.screen == SC_ENCOUNTER) { sm_button(&G, SM_BTN_A); run(160, mash_shake); }
    const int ok = G.screen == SC_CAUGHT;
    run(6000, 1); sm_button(&G, SM_BTN_A); run(1000, 1);
    if (G.screen == SC_SWAP) { sm_button(&G, SM_BTN_A); run(500, 1); }
    if (G.screen == SC_DONE) { run(8000, 1); sm_button(&G, SM_BTN_A); run(500, 1); }
    return ok;
}
int main(void)
{
    static const uint8_t ty[5] = {SM_ROUTLET, SM_INKLET, SM_VROOMY, SM_FLIPPO, SM_HACKLE};
    for (int on = 0; on < 2; ++on)
    {
        T = 5000; memset(when, 0, sizeof when); memset(last, 0, sizeof last); memset(dir, 0, sizeof dir); worst = 0; lit_lights = 0; frames = 0;
        sm_init(&G, NULL, 7U, T); G.save.seen_help = 1;
        expect(G.screen == SC_ASK, "a new player is asked first");
        sm_button(&G, SM_BTN_A); expect(G.screen == SC_ASK, "the press that opened the game doesn't answer");
        run(3000, 1); expect(lit_lights == 0, "dark while it asks"); expect(worst <= 1, "still while it asks, once it has appeared");
        sm_button(&G, SM_BTN_UP); expect(G.screen == SC_ASK, "only A and B answer");
        sm_button(&G, on ? SM_BTN_A : SM_BTN_B); expect(G.screen == SC_TITLE && G.save.lights == (on ? LT_MEDIUM : LT_OFF) && G.save_dirty, "then the title, and it's kept");
        run(20000, 1); sm_button(&G, SM_BTN_A); expect(G.screen == SC_RADAR, "then the hunt"); run(3000, 1);
        int got = 0, n = 0;
        for (int r = 0; r < 5; ++r) for (int k = 0; k < 3; ++k) { const int c = catch_it(ty[r], 200.0f); n++; got += c == 1; }
        expect(got == n, "every catch works while shaking hard through the mash");
        for (int st = 1; st < 3; ++st) { sm_beast_t *b = slot_of(&G, SM_ROUTLET); b->grown = (uint8_t)(st - 1); start_grow(&G, b); run(12000, 1); sm_button(&G, SM_BTN_A); run(500, 1); }
        start_done(&G); run(15000, 1); sm_button(&G, SM_BTN_A); run(500, 1);
        { const float flat[3] = {0.0f, 0.0f, 1000.0f}, tipped[3] = {-643.0f, 0.0f, 766.0f}; sm_tilt(&G, flat); go(&G, SC_ENCOUNTER); G.enc_phase = PH_SENSE; G.enc_phase_ms = T; G.enc_lock = 0; G.enc_spook = 0; aim_start(&G); run(800, 1); sm_tilt(&G, tipped); run(8000, 14); run(500, 100); expect(G.screen == SC_FLED && G.enc_scared, "swinging it out of the circle while it scans still scares it"); sm_tilt(&G, flat); run(3000, 1); }
        printf("lights %s: %ld frames, %d catches of %d while shaking, lights lit on %ld frames, most big swings in a second %d (screen %d)\n", on ? "on " : "off", frames, got, n, lit_lights, worst, worst_screen);
        if (!on) { expect(lit_lights == 0, "no light ever comes on"); expect(worst < 6, "never three flashes in a second"); }
        sm_save_t s = G.save; sm_save_seal(&s); sm_save_t back; expect(sm_save_load(&s, sizeof s, &back), "save loads"); sm_init(&G, &back, 9U, T); expect(G.screen == SC_TITLE && G.save.lights == (on ? LT_MEDIUM : LT_OFF), "remembered, not asked again");
    }
    printf(fails ? "%d FAILED\n" : "ALL OK\n", fails); return fails != 0;
}
