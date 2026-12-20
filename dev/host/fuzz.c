// Fuzz: many random play sessions with random signals, buttons, shaking, sound on and off,
// the motion sensor missing, time jumps and the clock wrapping. Checks the frame, the 1-pixel
// gap, every index and number the game keeps, and that the save stays valid.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "../src/sigmon_core.c"
/* most tests start past the question about flashing, with the lights on */
static void past_ask(sm_game_t *g, const sm_save_t *s, uint32_t seed, uint32_t now) { sm_init(g, s, seed, now); if (g->screen == SC_ASK) { g->save.lights = LT_MEDIUM; g->screen = SC_TITLE; } }
#define sm_init past_ask
static sm_game_t G;
static uint32_t R = 12345;
static uint32_t frnd(void) { R ^= R << 13; R ^= R >> 17; R ^= R << 5; return R; }
static int pix(int x, int y) { return (G.fb[(y >> 3) * 128 + x] >> (y & 7)) & 1; }
static int fails = 0; static long frames = 0;
static void fail(const char *w, int run, long step) { if (fails++ < 20) printf("FAIL %s (run %d step %ld screen %d phase %d)\n", w, run, step, G.screen, G.enc_phase); }
static void check(int run, long step)
{
    frames++;
    for (int x = 0; x < 128; ++x) for (int y = 0; y < 64; ++y)
    {
        if (G.screen == SC_TITLE)   /* its moving border is two dots thick: the two inside that stay dark */
        {
            const int dx = x < 64 ? x : 127 - x, dy = y < 32 ? y : 63 - y, d = dx < dy ? dx : dy;
            if ((d == 2 || d == 3) && !(dx < 4 && dy < 4) && pix(x, y)) { fail("title border gap", run, step); return; }
            continue;
        }
        const int edge = x == 0 || y == 0 || x == 127 || y == 63;
        const int gap = !edge && (x == 1 || y == 1 || x == 126 || y == 62);
        if (edge && !pix(x, y)) { fail("border off", run, step); return; }
        if (gap && pix(x, y)) { fail("gap pixel", run, step); return; }
    }
    if (G.target != -1 && (G.target < 0 || G.target >= SM_SPOTS || !G.spot[G.target].used)) fail("bad target", run, step);
    if (G.screen < SC_TITLE || G.screen > SC_ASK) fail("bad screen", run, step);
    if (G.menu_sel < 0 || G.menu_sel >= MENU_ITEMS) fail("menu_sel", run, step);
    if (G.help_page < 0 || G.help_page >= HELP_PAGES) fail("help_page", run, step);
    if (G.learn_page < 0 || G.learn_page >= LEARN_PAGES) fail("learn_page", run, step);
    if (G.idx_pos < 0 || (kept_count(&G) > 0 && G.idx_pos >= kept_count(&G))) fail("idx_pos", run, step);
    if (G.name_pos < 0 || G.name_pos >= SM_NICK) fail("name_pos", run, step);
    if (!isfinite(G.enc_meter) || !isfinite(G.enc_spook) || !isfinite(G.enc_lock) || !isfinite(G.trend)) fail("nan", run, step);
    if (G.enc_meter < 0 || G.enc_meter > 120 || G.enc_lock < 0 || G.enc_lock > 1 || G.enc_spook < 0 || G.enc_spook > 1) fail("range", run, step);
    if (G.swap_sel > 1) fail("swap_sel", run, step);
    for (int i = 0; i < kept_count(&G); ++i)
    {
        const sm_beast_t *b = kept_beast(&G, i);
        if (b->type >= SM_TYPES || b->grown > 2 || b->value < 1 || b->value > 50) { fail("bad beast", run, step); break; }
        if (b->nick[SM_NICK] != 0) { fail("nick not ended", run, step); break; }
    }
    if (G.save.lights >= LT_KINDS) fail("lights", run, step);
    if (G.save.lights <= LT_OFF) for (int i = 0; i < SM_LEDS; ++i) if (G.leds[i][0] | G.leds[i][1] | G.leds[i][2]) { fail("a light is on with LIGHTS OFF", run, step); break; }
}
int main(int argc, char **argv)
{
    const int runs = argc > 1 ? atoi(argv[1]) : 300; const int off = argc > 2 ? atoi(argv[2]) : 0;
    long caughts = 0, fleds = 0, evolves = 0, names = 0, learns = 0, quits = 0;
    sm_save_t save; memset(&save, 0, sizeof save); int have = 0;
    for (int run = 0; run < runs; ++run)
    {
        R = 0x9E3779B9u * (uint32_t)(run + 1 + off) | 1u;
        uint32_t T = (run % 4 == 0) ? 0xFFFF0000u + (frnd() & 0xFFFF) : (frnd() & 0xFFFFFF);  /* some runs cross the clock wrapping */
        sm_init(&G, have ? &save : NULL, frnd(), T);
        int imu = frnd() % 5 != 0; G.imu_ok = imu;
        if (frnd() % 3 == 0) G.save.sound = 0; G.save.lights = frnd() % LT_KINDS; if (G.save.lights == LT_ASK) G.screen = SC_ASK;
        const int nsig = 1 + frnd() % 30;
        uint32_t ids[30]; int types[30], radios[30], rssi[30];
        for (int k = 0; k < nsig; ++k) { ids[k] = frnd() | 1u; types[k] = frnd() % SM_TYPES; radios[k] = frnd() % 3; rssi[k] = -95 + (int)(frnd() % 70); }
        float shake = 0;
        for (long step = 0; step < 60000 && !G.quit; ++step)
        {
            uint32_t dt = 50;
            const uint32_t r = frnd() % 1000;
            if (r < 2) dt = 1000 + frnd() % 60000;      /* a long freeze */
            else if (r < 4) dt = 0;
            T += dt;
            if (frnd() % 20 == 0) { const int k = frnd() % nsig; rssi[k] += (int)(frnd() % 7) - 3; if (rssi[k] > -20) rssi[k] = -20; if (rssi[k] < -100) rssi[k] = -100;
                sm_sighting_t s = {ids[k], (uint8_t)types[k], (uint8_t)radios[k], 6, (int8_t)rssi[k]}; sm_sight(&G, &s); }
            if (frnd() % 400 == 0) { const int k = frnd() % nsig; ids[k] = frnd() | 1u; types[k] = frnd() % SM_TYPES; }   /* new place */
            if (frnd() % 50 == 0) shake = (frnd() % 4 == 0) ? (float)(frnd() % 60) : (float)(frnd() % 5);
            if (imu) sm_motion(&G, shake);
            if (frnd() % 3000 == 0) { G.imu_ok = !G.imu_ok; }
            int b = -1;
            const uint32_t q = frnd() % 100;
            if (G.screen == SC_ENCOUNTER && G.enc_phase == PH_MASH) { if (q < 30) b = SM_BTN_A; }
            else if (G.screen == SC_RADAR && G.target >= 0) { if (q < 3) b = SM_BTN_A; else if (q < 4) b = SM_BTN_B; if (q < 50) { /* walk closer */ for (int k = 0; k < nsig; ++k) if (ids[k] == G.target_id) { if (rssi[k] < -35) rssi[k] += 1; sm_sighting_t s = {ids[k], (uint8_t)types[k], (uint8_t)radios[k], 6, (int8_t)rssi[k]}; sm_sight(&G, &s); } } }
            else if (q < 6) b = (int)(frnd() % 6);
            if (b >= 0 && G.screen == SC_TITLE && b == SM_BTN_B && frnd() % 20) b = SM_BTN_A;   /* don't quit too often */
            if (b == SM_BTN_B && G.screen == SC_MENU && frnd() % 2) b = SM_BTN_DOWN;
            if (b == SM_BTN_A && G.screen == SC_MENU && G.menu_sel == MENU_ITEMS - 1 && frnd() % 50) b = SM_BTN_UP;
            if (b == SM_BTN_B && G.screen == SC_ENCOUNTER && frnd() % 10) b = -1;
            if (G.screen == SC_ENCOUNTER && G.enc_phase != PH_MASH && frnd() % 4) shake = 0;
            const int before = G.screen;
            if (b >= 0) sm_button(&G, (uint8_t)b);
            sm_tick(&G, T);
            G.tone_count = 0; G.tone_cut = false;
            if (G.screen != before) { if (G.screen == SC_CAUGHT) caughts++; if (G.screen == SC_FLED) fleds++; if (G.screen == SC_EVOLVE) evolves++; if (G.screen == SC_NAME) names++; if (G.screen == SC_LEARN) learns++; }
            check(run, step);
            if (frnd() % 3000 == 0 && G.save.total) G.save.grow_at = G.save.total;
            if (b == SM_BTN_DOWN && frnd() % 3 == 0) sm_press(&G, SM_BTN_DOWN, T, true);
            if (G.save_dirty) { sm_save_seal(&G.save); if (!sm_save_valid(&G.save)) fail("save invalid", run, step); }
        }
        if (G.quit) quits++;
        sm_save_seal(&G.save); save = G.save; have = 1;
        sm_save_t back; if (!sm_save_load(&save, sizeof save, &back) || memcmp(&back, &save, sizeof save)) fail("save reload", run, 0);
    }
    printf("runs %d frames %ld caught %ld fled %ld evolved %ld named %ld learn %ld quit %ld total %u kept %u fails %d\n",
           runs, frames, caughts, fleds, evolves, names, learns, quits, (unsigned)save.total, (unsigned)kept_count(&G), fails);
    return fails != 0;
}
