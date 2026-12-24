// Host test for v0.2: sorting, one-beast-at-a-time, the wait, places running dry, every
// screen (with the 1-pixel gap inside the frame checked on every frame), and the save.
// Includes the game's .c so it can check the hidden helpers too.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
/* anything drawn into the frame or the gap inside it is a mistake: count it before it's wiped */
#define SM_BORDER_CHECK
static int border_hits = 0;
static unsigned border_screens = 0U;
struct sm_game_s;
static void sm_border_check_(const void *gp);
#define sm_border_check(g) sm_border_check_((const void *)(g))
#include "../src/sigmon_core.c"
/* most tests start past the question about flashing, with the lights on */
static void past_ask(sm_game_t *g, const sm_save_t *s, uint32_t seed, uint32_t now) { sm_init(g, s, seed, now); if (g->screen == SC_ASK) { g->save.lights = LT_MEDIUM; g->screen = SC_TITLE; } }
#define sm_init past_ask
static int pix(const sm_game_t *g, int x, int y);
static void sm_border_check_(const void *gp)
{
    const sm_game_t *g = (const sm_game_t *)gp;
    for (int x = 0; x < SM_W; ++x)
        for (int y = 0; y < SM_H; ++y)
            if ((x < 2 || y < 2 || x >= SM_W - 2 || y >= SM_H - 2) && pix(g, x, y))
            {
                border_hits++;
                if (!(border_screens & (1U << g->screen))) printf("border: screen %d phase %d at %d,%d t=%u\n", g->screen, g->enc_phase, x, y, g->now - g->screen_ms);
                border_screens |= 1U << g->screen;
                return;
            }
}

static sm_game_t G;
static uint32_t T = 1000;
static int fails = 0;
static long frames = 0;

static int pix(const sm_game_t *g, int x, int y) { return (g->fb[(y >> 3) * 128 + x] >> (y & 7)) & 1; }

static void check_frame(const char *where)
{
    frames++;
    for (int x = 0; x < 128; ++x)
        for (int y = 0; y < 64; ++y)
        {
            if (G.screen == SC_TITLE)   /* its moving border is two dots thick: the two inside that stay dark */
            {
                const int dx = x < 64 ? x : 127 - x, dy = y < 32 ? y : 63 - y, d = dx < dy ? dx : dy;
                if ((d == 2 || d == 3) && !(dx < 4 && dy < 4) && pix(&G, x, y)) { printf("FAIL title drawn into its border's gap at %d,%d (%s)\n", x, y, where); fails++; return; }
                continue;
            }
            const bool edge = (x == 0) || (y == 0) || (x == 127) || (y == 63);
            const bool gap = !edge && ((x == 1) || (y == 1) || (x == 126) || (y == 62));
            if (edge && !pix(&G, x, y)) { printf("FAIL border off at %d,%d (%s)\n", x, y, where); fails++; return; }
            if (gap && pix(&G, x, y)) { printf("FAIL gap pixel at %d,%d (%s)\n", x, y, where); fails++; return; }
        }
}

static void dump(const char *name)
{
    char path[256];
    snprintf(path, sizeof path, "shots/%s.pbm", name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P1\n128 64\n");
    for (int y = 0; y < 64; ++y) { for (int x = 0; x < 128; ++x) fputc(pix(&G, x, y) ? '1' : '0', f); fputc('\n', f); }
    fclose(f);
}

/* routers and gadgets keep talking while time passes */
#define MAXBG 64
static struct { uint32_t id; int type, radio, rssi; } bg[MAXBG];
static int nbg = 0;
static void bg_add(uint32_t id, int type, int radio, int rssi) { bg[nbg].id = id; bg[nbg].type = type; bg[nbg].radio = radio; bg[nbg].rssi = rssi; nbg++; }
static void bg_clear(void) { nbg = 0; }

static void sight(uint32_t id, int type, int radio, int rssi)
{
    sm_sighting_t s = {id, (uint8_t)type, (uint8_t)radio, 6, (int8_t)rssi};
    sm_sight(&G, &s);
}

/* the lights: outside the random twinkles, all nine always show the same thing, so the layout
   of the lights on the POOM doesn't matter */
static long led_frames = 0, led_mixed = 0;
/* the same colour, allowing the legend gold's shimmer (brightness only) */
static int same_colour(const uint8_t *a, const uint8_t *b)
{
    for (int x = 0; x < 3; ++x) for (int y = 0; y < 3; ++y)
    {
        const long d = (long)a[x] * b[y] - (long)a[y] * b[x];
        if (d > 1500 || d < -1500) return 0;
    }
    return ((a[0] | a[1] | a[2]) != 0) == ((b[0] | b[1] | b[2]) != 0);
}
static void check_leds(void)
{
    const uint32_t fx_in = G.now - G.led_fx_ms;
    if (G.screen == SC_TITLE) return;   /* the title's lights follow the magnifying glass on purpose */
    if ((G.led_fx == FX_CAUGHT) || ((G.led_fx == FX_EVOLVE) && (G.screen == SC_EVOLVE)) || (G.led_fx == FX_DONE) || (G.led_fx == FX_MILE)) return;
    led_frames++;
    for (int i = 1; i < SM_LEDS; ++i)
        if (!same_colour(G.leds[i], G.leds[0])) { if (led_mixed++ == 0) printf("lights differ: screen %d phase %d fx %d\n", G.screen, G.enc_phase, G.led_fx); return; }
}

static void tick(int ms, const char *where)
{
    for (int i = 0; i < ms; i += 50)
    {
        T += 50;
        static unsigned tk = 0;
        if ((++tk % 20U) == 0U) for (int k = 0; k < nbg; ++k) sight(bg[k].id, bg[k].type, bg[k].radio, bg[k].rssi);
        sm_tick(&G, T); check_frame(where); check_leds(); G.tone_count = 0; G.tone_cut = false;
    }
}

static int targets_live(void);
/* tick until a beast turns up (or the time runs out) */
static void wait_target(int maxms, const char *where)
{
    for (int t = 0; t < maxms && !targets_live(); t += 500) tick(500, where);
}

static void press(int b, const char *where) { sm_button(&G, (uint8_t)b); tick(50, where); }

static void expect(int cond, const char *what)
{
    if (!cond) { printf("FAIL %s\n", what); fails++; }
}

static int targets_live(void) { return target_ok(&G) ? 1 : 0; }

/* an id (from start) that holds a beast */
static uint32_t holder(uint32_t start, int type)
{
    for (uint32_t i = start;; ++i) if (holds_beast(&G, i, (uint8_t)type)) return i;
}

/* walk up to the target and catch it, holding still */
static int catch_target(const char *where)
{
    if (!target_ok(&G)) return 0;
    const uint32_t id = G.target_id;
    const int type = G.spot[G.target].type, radio = G.spot[G.target].radio;
    for (int i = 0; i < 10; ++i) { sight(id, type, radio, -40); tick(200, where); }
    press(SM_BTN_A, where);
    if (G.screen != SC_ENCOUNTER) return 0;
    for (int i = 0; i < 1200 && G.enc_phase != PH_MASH && G.screen == SC_ENCOUNTER; ++i) { sm_motion(&G, 0.0f); tick(50, where); }
    for (int i = 0; i < 80 && G.screen == SC_ENCOUNTER; ++i) { press(SM_BTN_A, where); tick(60, where); }
    if (G.screen != SC_CAUGHT) return 0;
    tick(900, where);
    press(SM_BTN_A, where);
    expect(G.screen == SC_CAUGHT, "mashing A can't skip the catch screen");
    tick(700, where);
    press(SM_BTN_A, where);
    if (G.screen == SC_SWAP) { tick(600, where); press(SM_BTN_A, where); }
    return G.screen == SC_RADAR;
}

static uint8_t mac(const char *s, uint8_t out[6])
{
    unsigned a[6] = {0};
    sscanf(s, "%x:%x:%x:%x:%x:%x", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]);
    for (int i = 0; i < 6; ++i) out[i] = (uint8_t)a[i];
    return out[0];
}


/* ===================== play scenarios ===================== */
static int dones = 0, swaps = 0, evolves = 0, catches = 0, flees = 0;
static int seen_screen[16];
static void tickw(int ms, const char *w) { for (int i = 0; i < ms; i += 50) { tick(50, w); seen_screen[G.screen] = 1; } }

/* go somewhere new: one router, and gadgets of the given kinds */
static uint32_t place_no = 0;
static void move_to(const int *types, int n, int rssi)
{
    bg_clear();
    place_no++;
    uint32_t rid = 0x700000u + place_no * 977u;
    if (getenv("ONLY8") || place_no >= 6000) while (holds_beast(&G, rid, SM_ROUTLET)) rid++;   /* scenario 8 wants only the kind it asks for */
    bg_add(rid, SM_ROUTLET, SM_RADIO_WIFI, -45);
    static uint32_t next_id = 0x100000u;
    for (int k = 0; k < n && nbg < MAXBG; ++k)
    {
        const uint32_t id = holder(next_id, types[k]); next_id = id + 1u;
        bg_add(id, types[k], s_types[types[k]].radio, rssi);
    }
    tickw(30000, "moving");   /* the last place's signals go stale */
}

/* finish the catch flow from the CAUGHT screen; returns 1 if the ending played */
static int miles = 0, mile_last = 0;
static int after_catch(const char *w, int spam)
{
    int ended = 0;
    expect(G.screen == SC_CAUGHT, "on the caught screen");
    tickw(1600, w);
    press(SM_BTN_A, w);
    if (G.screen == SC_SWAP) { swaps++; tickw(600, w); if (swaps % 2) { press(SM_BTN_RIGHT, w); press(SM_BTN_A, w); tickw(900, w); } press(SM_BTN_A, w); }
    if ((G.screen == SC_DONE) && (G.done_mile != 0U))
    {
        miles++; mile_last = G.done_mile;
        expect(G.led_fx == FX_MILE && G.save.cheered == 0U, "milestone lights");
        tickw(spam ? 1000 : 2600, w);
        press(SM_BTN_A, w);
        if (spam) { expect(G.screen == SC_DONE, "milestone holds"); tickw(1700, w); press(SM_BTN_B, w); }
        expect(G.screen == SC_RADAR, "milestone -> radar");
    }
    if (G.screen == SC_DONE)
    {
        ended = 1; dones++;
        expect(G.save.cheered == 1U, "cheered set");
        for (int t = 0; t < 3900; t += 100) { if (spam) { press(t % 200 ? SM_BTN_A : SM_BTN_B, w); tickw(50, w); } else tickw(100, w); expect(G.screen == SC_DONE, "ending holds 4 s"); }
        tickw(300, w);
        press(spam ? SM_BTN_B : SM_BTN_A, w);
        expect(G.screen == SC_TITLE, "ending to title");
        press(SM_BTN_A, w);   /* title -> radar */
        if (G.screen == SC_HELP) { for (int i = 0; i < 30 && G.screen == SC_HELP; ++i) press(SM_BTN_A, w); }
    }
    expect(G.screen == SC_RADAR, "back on the radar");
    return ended;
}

/* the beast on the radar: walk up and catch it; 0 if it couldn't be done */
static int catch_now(const char *w, int spam)
{
    if (!target_ok(&G)) return -1;
    const uint32_t id = G.target_id;
    const int type = G.spot[G.target].type, radio = G.spot[G.target].radio;
    for (int k = 0; k < nbg; ++k) if (bg[k].id == id) bg[k].rssi = s_types[type].catch_rssi + 8;   /* walk up to it */
    for (int i = 0; i < 12; ++i) { sight(id, type, radio, s_types[type].catch_rssi + 8); tickw(200, w); }
    press(SM_BTN_A, w);
    if (G.screen != SC_ENCOUNTER) { printf("no encounter for %s: screen %d target_ok %d heat %.2f ema %.1f\n", s_types[type].name, G.screen, target_ok(&G), target_ok(&G) ? heat_of(&G.spot[G.target]) : -1.0, target_ok(&G) ? G.spot[G.target].ema : 0.0); return 0; }
    for (int i = 0; i < 1600 && G.enc_phase != PH_MASH && G.screen == SC_ENCOUNTER; ++i) { sight(id, type, radio, s_types[type].catch_rssi + 8); sm_motion(&G, 0.0f); tickw(50, w); }
    for (int i = 0; i < 200 && G.screen == SC_ENCOUNTER; ++i) { press(SM_BTN_A, w); tickw(40, w); }
    if (G.screen == SC_FLED) { flees++; tickw(900, w); press(SM_BTN_A, w); return 0; }
    if (G.screen != SC_CAUGHT) { printf("stuck on screen %d phase %d catching %s\n", G.screen, G.enc_phase, s_types[type].name); fails++; return 0; }
    catches++;
    after_catch(w, spam);
    return 1;
}

static int uncaught(int *out)
{
    int n = 0;
    for (int t = 0; t < SM_TYPES; ++t) if (G.save.count[t] == 0U) out[n++] = t;
    return n;
}

static void start_game(const sm_save_t *s, uint32_t salt, int imu, int sound)
{
    sm_init(&G, s, salt, T);
    G.imu_ok = imu;
    if (!sound) G.save.sound = 0;
    tickw(3000, "title");
    press(SM_BTN_A, "title");
    for (int i = 0; i < 30 && G.screen == SC_HELP; ++i) press(SM_BTN_A, "help");
    if (G.screen != SC_RADAR) printf("start: screen %d help %d\n", G.screen, G.help_page);
    expect(G.screen == SC_RADAR, "title -> radar");
}

/* play from where the save is until every kind is caught, then `extra` more catches */
static void play_to_end(const char *name, int extra, int spam, int shuffle)
{
    int left[SM_TYPES];
    int guard = 0, extra_done = 0, stuck = 0;
    while (guard++ < 3000)
    {
        int n = uncaught(left);
        if (n == 0 && extra_done >= extra) break;
        if (n == 0) { /* keep playing with old kinds */
            for (int k = 0; k < 6; ++k) left[k] = (int)((place_no * 7u + (unsigned)k * 13u) % SM_TYPES);
            n = 6;
        }
        if (shuffle) for (int k = n - 1; k > 0; --k) { const int j = (int)((place_no * 31u + (unsigned)k * 17u) % (unsigned)(k + 1)); const int x = left[k]; left[k] = left[j]; left[j] = x; }
        move_to(left, n > 6 ? 6 : n, -80);
        for (int c = 0; c < 3; ++c)
        {
            wait_target(400000, name);
            if (!target_ok(&G)) { stuck++; break; }
            const int was_all = uncaught(left) == 0;
            if (catch_now(name, spam) == 1 && was_all) extra_done++;
        }
        if (stuck > 30) { printf("FAIL %s: no beasts turning up (%d kinds left)\n", name, uncaught(left)); fails++; break; }
        sm_save_seal(&G.save); expect(sm_save_valid(&G.save), "save valid");
    }
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (system("mkdir -p shots && rm -f shots/*.pbm") != 0) return 2;

    if (getenv("ONLY8")) goto s8;
    /* 1. a whole game from nothing, then 60 more catches */
    T = 1000;
    start_game(NULL, 0x1234567u, 1, 1);
    play_to_end("whole game", 60, 0, 0);
    printf("whole game: caught %d (total %u, kept %u) fled %d swaps %d endings %d kinds %d\n", catches, G.save.total, kept_count(&G), flees, swaps, dones, kinds_caught(&G));
    expect(dones == 1, "the ending played exactly once");
    printf("whole game milestones %d, last %d\n", miles, mile_last);
    expect(miles == 12 && mile_last == 110, "milestones at 5, 10, 20 ... 110");
    expect(kinds_caught(&G) == SM_TYPES, "every kind caught");
    expect(kept_count(&G) == SM_TYPES, "one slot per kind, all full"); (void)evolves;
    for (int s = 0; s <= SC_DONE; ++s) if (!seen_screen[s] && s != SC_INDEX && s != SC_NAME && s != SC_LEARN && s != SC_MENU && s != SC_HELP) printf("screen %d never seen\n", s);

    /* 2. reload that save: the ending doesn't play again, and the counts survive */
    {
        sm_save_t s = G.save; sm_save_seal(&s);
        sm_save_t back; expect(sm_save_load(&s, sizeof s, &back), "reload");
        dones = 0;
        start_game(&back, 0, 1, 1);
        play_to_end("after the end", 10, 0, 1);
        expect(dones == 0, "no second ending after a reload");
        expect(kinds_caught(&G) == SM_TYPES, "kinds still all caught");
    }

    /* 3. no motion sensor, sound off, buttons mashed through the ending, clock about to wrap */
    {
        dones = 0; catches = 0; place_no = 1000;
        T = getenv("WRAPT") ? (uint32_t)strtoul(getenv("WRAPT"), 0, 0) : 0xFFF00000u;
        start_game(NULL, 0xBEEFu, getenv("IMU") ? 1 : 0, 0);
        play_to_end("no sensor", 5, 1, 1);
        printf("no sensor: caught %d endings %d kinds %d\n", catches, dones, kinds_caught(&G));
        expect(dones == 1, "the ending plays with no sensor and no sound");
    }

    /* 4. the power goes off between the last catch and the ending */
    {
        dones = 0; catches = 0; place_no = 2000; T = 5000;
        start_game(NULL, 0x777u, 1, 1);
        int left[SM_TYPES];
        int guard = 0;
        while (uncaught(left) > 1 && guard++ < 2000) { move_to(left, uncaught(left) > 6 ? 6 : uncaught(left), -80); for (int c = 0; c < 3 && uncaught(left) > 1; ++c) { wait_target(400000, "power"); if (target_ok(&G)) catch_now("power", 0); } }
        uncaught(left);
        move_to(left, 1, -80);
        wait_target(400000, "power last");
        if (target_ok(&G))
        {
            const uint32_t id = G.target_id; const int type = G.spot[G.target].type, radio = G.spot[G.target].radio;
            for (int k = 0; k < nbg; ++k) if (bg[k].id == id) bg[k].rssi = s_types[type].catch_rssi + 8;
            for (int i = 0; i < 12; ++i) { sight(id, type, radio, s_types[type].catch_rssi + 8); tickw(200, "power"); }
            press(SM_BTN_A, "power");
            for (int i = 0; i < 1600 && G.enc_phase != PH_MASH && G.screen == SC_ENCOUNTER; ++i) { sm_motion(&G, 0.0f); tickw(50, "power"); }
            for (int i = 0; i < 200 && G.screen == SC_ENCOUNTER; ++i) { press(SM_BTN_A, "power"); tickw(40, "power"); }
            expect(G.screen == SC_CAUGHT && G.enc_all, "last kind caught");
            /* power off now: the save was marked to write on the catch */
            sm_save_t s = G.save; sm_save_seal(&s); sm_save_t back; sm_save_load(&s, sizeof s, &back);
            sm_init(&G, &back, 0, T); G.imu_ok = 1;
            tickw(3000, "title"); press(SM_BTN_A, "title");
            printf("after power loss: kinds %d, A on the title goes to screen %d\n", kinds_caught(&G), G.screen);
            expect(G.screen == SC_DONE, "the ending plays from the title after the power went off");
            tickw(4200, "ending"); press(SM_BTN_A, "ending"); expect(G.screen == SC_TITLE, "then the title");
            press(SM_BTN_A, "title"); expect(G.screen == SC_RADAR, "and A again goes hunting");
            dones = 0;
            play_to_end("after power loss", 3, 0, 1);
            expect(dones == 0, "it doesn't play a second time");
        }
        else expect(0, "last beast turned up");
    }

    /* 5. a player from an older version with the first 56 kinds: catch the new 45 */
    {
        dones = 0; catches = 0; place_no = 3000; T = 77000;
        sm_init(&G, NULL, 0x4242u, T);
        for (int t = 0; t < SM_EARSHOT + 6; ++t) { G.save.count[t] = 3; G.save.slots[t].no = 1U; G.save.slots[t].type = (uint8_t)t; G.save.slots[t].level = 9U; G.save.slots[t].value = 9U; }
        G.save.total = 400; G.save.seen_help = 1;
        sm_save_seal(&G.save); sm_save_t s = G.save;
        start_game(&s, 0, 1, 1);
        play_to_end("older player", 2, 0, 1);
        printf("older player: caught %d endings %d kinds %d\n", catches, dones, kinds_caught(&G));
        expect(dones == 1, "an older player gets the ending too");
    }

    /* 6. things go wrong: it runs off, it gets scared, it waits too long */
    {
        place_no = 4000; T = 9000;
        start_game(NULL, 0x99u, 1, 1);
        int ty[3] = {SM_TELLYVIS, SM_FRIDGET, SM_BARRUMBLE};
        move_to(ty, 3, -80);
        int scared = 0, slow = 0, wandered = 0;
        for (int round = 0; round < 6; ++round)
        {
            wait_target(400000, "trouble");
            if (!target_ok(&G)) break;
            const uint32_t id = G.target_id; const int type = G.spot[G.target].type, radio = G.spot[G.target].radio;
            if (round == 4)
            {   /* just leave it: it wanders off */
                const uint32_t p = s_patience_ms[s_types[type].rarity];
                tickw((int)p + 2000, "wander");
                expect(!target_ok(&G), "it wandered off");
                wandered++;
                continue;
            }
            for (int k = 0; k < nbg; ++k) if (bg[k].id == id) bg[k].rssi = s_types[type].catch_rssi + 8;
            for (int i = 0; i < 12; ++i) { sight(id, type, radio, s_types[type].catch_rssi + 8); tickw(200, "trouble"); }
            press(SM_BTN_A, "trouble");
            expect(G.screen == SC_ENCOUNTER, "encounter");
            if (round % 2 == 0)
            {   /* shake it while it's being detected */
                for (int i = 0; i < 400 && G.screen == SC_ENCOUNTER; ++i) { sm_motion(&G, 40.0f); tickw(50, "shake"); }
                if (G.screen == SC_FLED) scared++;
            }
            else
            {   /* hold still, then don't mash */
                for (int i = 0; i < 1600 && G.enc_phase != PH_MASH && G.screen == SC_ENCOUNTER; ++i) { sm_motion(&G, 0.0f); tickw(50, "still"); }
                for (int i = 0; i < 1200 && G.screen == SC_ENCOUNTER; ++i) { sm_motion(&G, 0.0f); tickw(50, "no mash"); }
                if (G.screen == SC_FLED) slow++;
            }
            expect(G.screen == SC_FLED, "it got away");
            tickw(1000, "fled"); press(SM_BTN_A, "fled");
            expect(G.screen == SC_RADAR, "fled -> radar");
        }
        printf("trouble: scared %d, too slow %d, wandered %d, caught %u\n", scared, slow, wandered, G.save.total);
        expect(scared >= 2 && slow >= 2 && wandered == 1, "every way of losing one");
        expect(G.save.total == 0U, "nothing counted as caught");
    }

    /* 7. a whole house: everything in it can be caught (0.9.9: no limit of 3 a spot), and passers-by still turn up */
    {
        place_no = 5000; T = 400000;
        start_game(NULL, 0x5151u, 1, 1);
        int fixed[6] = {SM_FRIDGET, SM_OVENNA, SM_SUDSY, SM_TELLYVIS, SM_INKLET, SM_KETTLEBY};
        move_to(fixed, 6, -80);
        const unsigned before = G.save.total;
        for (int c = 0; c < 6; ++c) { wait_target(400000, "home"); if (target_ok(&G)) catch_now("home", 0); }
        tickw(2000, "home");
        printf("  a house with 6 gadgets that stay put: caught %u\n", G.save.total - before);
        expect(G.save.total - before == 6U && !G.place_quiet, "every gadget in the house can be caught");
        static const int carried[] = {SM_BUZZBY, SM_DIALO, SM_SLABBIT, SM_CUPPLE, SM_GOGGLY, SM_ZOOMLET, SM_SPOKEY, SM_STRIDO, SM_THUMPY, SM_JUICY, SM_BIGRIG, SM_LAPLET, SM_CLACKER};
        for (unsigned q = 0; q < sizeof carried / sizeof carried[0]; ++q)
        {
            const uint32_t id = holder(0x900000u + q * 4099u, carried[q]);
            bg_add(id, carried[q], s_types[carried[q]].radio, -70);
            int got = 0;
            for (int tries = 0; tries < 6 && !got; ++tries)
            {
                for (int w8 = 0; w8 < 200 && !target_ok(&G); ++w8) tickw(1000, "passer-by");
                got = target_ok(&G) && G.target_id == id;
                if (!got && target_ok(&G)) catch_now("something else at home", 0);   /* more at home is fine now */
            }
            printf("  %s passing by: %s\n", s_types[carried[q]].name, got ? "turns up" : "never turns up");
            expect(got, "anything new turns up at home too");
            if (target_ok(&G)) catch_now("passer-by", 0);
            nbg--;
        }
    }

s8:;
    /* 8. every kind on every screen: grows to BIG and MEGA, a 10-letter name of the widest
       letter, MY BEASTS, every learn page, the name screen */
    {
        place_no = 6000; T = 123456;
        start_game(NULL, 0x3131u, 1, 1);
        int big = 0, mega = 0;
        const int from = getenv("FROM") ? atoi(getenv("FROM")) : 0, to = getenv("TO") ? atoi(getenv("TO")) : SM_TYPES;
        (void)from; (void)to;
        for (int t = 0; t < SM_TYPES; ++t)
        {
            sm_beast_t *b = &G.save.slots[t]; b->type = (uint8_t)t; b->no = (uint16_t)(t + 1); b->level = 49U; b->value = 20U; G.save.count[t] = 1U;
            memset(b->nick, (t & 1) ? 'W' : 0, SM_NICK);
            for (int k = 0; k < SM_TYPES; ++k) G.save.slots[k].grown = (k == t) ? 0U : 2U; bg_clear(); drop_target(&G); for (int k = 0; k < SM_SPOTS; ++k) G.spot[k].used = false;
            for (int stage = 2; stage <= 3; ++stage)
            {
                G.next_ms = G.now + 500000U; G.msg_until = G.now;
                G.save.total = 50U; G.save.grow_at = 50U;
                for (int i = 0; i < 100 && G.screen != SC_EVOLVE; ++i) tickw(100, "grow");
                expect(G.screen == SC_EVOLVE && stage_of(b) == stage, "it grows");
                if (stage == 2) big++; else mega++;
                tickw(3300, "evolve"); press(SM_BTN_A, "evolve"); expect(G.screen == SC_RADAR, "radar after growing");
            }
        }
        printf("every kind: grew BIG %d, MEGA %d\n", big, mega);
        expect(big == SM_TYPES && mega == SM_TYPES, "every kind grows twice");
        /* MY BEASTS: every page, every learn page, rename one, from the menu */
        press(SM_BTN_B, "menu"); expect(G.screen == SC_MENU, "menu");
        while (G.menu_sel != 1) press(SM_BTN_DOWN, "menu");
        press(SM_BTN_A, "menu"); expect(G.screen == SC_INDEX, "my beasts");
        for (int i = 0; i < kept_count(&G) + 2; ++i)
        {
            tickw(300, "index");
            if (i % 9 == 0) { const int p = G.idx_pos; press(SM_BTN_DOWN, "index down"); expect(G.screen == SC_INDEX && G.idx_pos == p, "down does nothing here"); }
            if (i % 5 == 0) { press(SM_BTN_A, "index learn"); for (int pg = 0; pg < LEARN_PAGES + 1; ++pg) { tickw(300, "index learn"); press(SM_BTN_LEFT, "index learn"); } press(SM_BTN_B, "index learn"); expect(G.screen == SC_INDEX, "learn -> index"); }
            if (i % 7 == 0) { press(SM_BTN_UP, "index name"); for (int k = 0; k < 30; ++k) press((k % 3) ? SM_BTN_UP : SM_BTN_RIGHT, "index name"); press(SM_BTN_B, "index name"); expect(G.screen == SC_INDEX, "name -> index"); }
            press(SM_BTN_RIGHT, "index");
        }
        for (int i = 0; i < 20; ++i) press(SM_BTN_LEFT, "index back");
        press(SM_BTN_B, "index"); expect(G.screen == SC_MENU, "index -> menu");
        /* every help page, sound off and on */
        while (G.menu_sel != 2) press(SM_BTN_DOWN, "menu");
        press(SM_BTN_A, "help");
        for (int i = 0; i < 30 && G.screen == SC_HELP; ++i) { tickw(300, "help"); press(SM_BTN_A, "help"); }
        printf("after help: screen %d\n", G.screen);
    }

    printf("border hits %d, frames %ld, lights mixed %ld/%ld\n", border_hits, frames, led_mixed, led_frames);
    printf(fails ? "FAILS %d\n" : "ALL OK\n", fails);
    return fails != 0;
}
