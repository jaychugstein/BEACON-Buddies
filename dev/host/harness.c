// Host test for v0.2: sorting, one-beast-at-a-time, the wait, places running dry, every
// screen (with the 1-pixel gap inside the frame checked on every frame), and the save.
// Includes the game's .c so it can check the hidden helpers too.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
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
/* tips the POOM this many degrees, right side down (0.9.9: the dot in step 1 of a catch) */
static void tilt_to(sm_game_t *g, float deg) { const float d[3] = {-1000.0f * sinf(deg * 0.0174533f), 0.0f, 1000.0f * cosf(deg * 0.0174533f)}; sm_tilt(g, d); }
/* the unpacked art must match the original art exactly, pixel for pixel */
#define sm_sprite full_sprite
#define sm_shape full_shape
#undef SIGMON_SPRITES_H
#undef SM_SPRITE_TYPES
#include "../tools/sprites_full.h"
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
        if ((T % 1000U) == 0U) for (int k = 0; k < nbg; ++k) sight(bg[k].id, bg[k].type, bg[k].radio, bg[k].rssi);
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
    for (int i = 0; i < 10 && G.screen == SC_DONE; ++i) { tick(1500, where); press(SM_BTN_A, where); }   /* a milestone on the way */
    return G.screen == SC_RADAR;
}

static uint8_t mac(const char *s, uint8_t out[6])
{
    unsigned a[6] = {0};
    sscanf(s, "%x:%x:%x:%x:%x:%x", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]);
    for (int i = 0; i < 6; ++i) out[i] = (uint8_t)a[i];
    return out[0];
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (system("mkdir -p shots && rm -f shots/*.pbm") != 0) return 2;

    /* ---------------- sorting ---------------- */
    {
        sm_ap_t aps[8];
        memset(aps, 0, sizeof aps);
        const char *names[8] = {"MapleHouse", "MapleHouse", "", "DIRECT-7F-HP OfficeJet", "Jordan's iPhone", "Tim Hortons WiFi", "[TV] Samsung 7 Series", "BELL482"};
        for (int i = 0; i < 8; ++i)
        {
            memcpy(aps[i].ssid, names[i], strlen(names[i])); aps[i].ssid_len = (uint8_t)strlen(names[i]);
            aps[i].channel = 6; aps[i].rssi = (int8_t)(-50 - i);
            uint8_t b[6] = {0x12, 0x20, 0x30, 0x40, (uint8_t)(0x50 + i * 7), (uint8_t)(i * 13)}; memcpy(aps[i].bssid, b, 6);
        }
        aps[5].open = true;
        expect(sm_classify_ap(aps, 8, 0) == SM_ROUTLET, "plain router");
        expect(sm_classify_ap(aps, 8, 1) == SM_ECHOWL, "second box, same name = extender");
        expect(sm_classify_ap(aps, 8, 2) == SM_SHYFI, "hidden");
        expect(sm_classify_ap(aps, 8, 3) == SM_INKLET, "printer");
        expect(sm_classify_ap(aps, 8, 4) == SM_HOTPUP, "iphone hotspot");
        expect(sm_classify_ap(aps, 8, 5) == SM_GAPEY, "open");
        expect(sm_classify_ap(aps, 8, 6) == SM_TELLYVIS, "tv");
        expect(sm_classify_ap(aps, 8, 7) == SM_BELLHOP, "bell");
        expect(sm_classify_ap(aps, 8, 3) != sm_classify_ap(aps, 8, 6), "printer and tv differ");
        aps[0].camera = true; expect(sm_classify_ap(aps, 8, 0) == SM_PEEPER, "plate camera"); aps[0].camera = false;
        aps[0].pwnagotchi = true; expect(sm_classify_ap(aps, 8, 0) == SM_GOTCHU, "pwnagotchi"); aps[0].pwnagotchi = false;
        aps[0].pineapple = true; expect(sm_classify_ap(aps, 8, 0) == SM_HACKLE, "pineapple"); aps[0].pineapple = false;
        memcpy(aps[0].ssid, "Rogers1234", 10); aps[0].ssid_len = 10;
        expect(sm_classify_ap(aps, 8, 0) == SM_RODGIE, "rogers router");
        mac("00:0D:4B:11:22:33", aps[0].bssid); expect(sm_classify_ap(aps, 8, 0) == SM_ROOKOO, "roku by maker code");
        {
            static const struct { const char *n; uint8_t want; } w[] = {
                {"Roomba-3F2A1C", SM_SWEEPLE}, {"Tapo_Cam_7A21", SM_PEEKABOO}, {"Chromecast1234.b", SM_STREEMO},
                {"Fire TV Stick", SM_STREEMO}, {"[LG] webOS TV", SM_TELLYVIS},
            };
            for (unsigned q = 0; q < sizeof w / sizeof w[0]; ++q)
            {
                memset(aps[6].ssid, 0, sizeof aps[6].ssid);
                memcpy(aps[6].ssid, w[q].n, strlen(w[q].n)); aps[6].ssid_len = (uint8_t)strlen(w[q].n);
                expect(sm_classify_ap(aps, 8, 6) == w[q].want, w[q].n);
            }
        }

        uint8_t a[6], rnd_a[6];
        mac("12:34:56:78:9A:BC", a);
        mac("C2:34:56:78:9A:BC", rnd_a);
        uint8_t airtag[] = {0x1E, 0xFF, 0x4C, 0x00, 0x12, 0x19, 0x00};
        expect(sm_classify_ble(airtag, sizeof airtag, rnd_a, false) == SM_TAGLING, "airtag");
        uint8_t pods[] = {0x02, 0x01, 0x06, 0x05, 0xFF, 0x4C, 0x00, 0x07, 0x19};
        expect(sm_classify_ble(pods, sizeof pods, rnd_a, false) == SM_BUDDLE, "airpods");
        uint8_t iphone[] = {0x02, 0x01, 0x1A, 0x05, 0xFF, 0x4C, 0x00, 0x10, 0x05};
        expect(sm_classify_ble(iphone, sizeof iphone, rnd_a, false) == SM_BUZZBY, "iphone");
        uint8_t tile[] = {0x03, 0x03, 0xED, 0xFE};
        expect(sm_classify_ble(tile, sizeof tile, rnd_a, false) == SM_TILEBUG, "tile");
        uint8_t stag[] = {0x03, 0x16, 0x5A, 0xFD};
        expect(sm_classify_ble(stag, sizeof stag, rnd_a, false) == SM_TAGWAG, "smarttag");
        uint8_t fit[] = {0x04, 0xFF, 0x8E, 0x01, 0x00};
        expect(sm_classify_ble(fit, sizeof fit, rnd_a, false) == SM_FITLING, "fitbit 0x018E");
        uint8_t radius[] = {0x04, 0xFF, 0x18, 0x01, 0x00};
        expect(sm_classify_ble(radius, sizeof radius, rnd_a, false) != SM_FITLING, "0x0118 isn't fitbit");
        uint8_t garmin[] = {0x04, 0xFF, 0x87, 0x00, 0x00};
        expect(sm_classify_ble(garmin, sizeof garmin, rnd_a, false) == SM_GARMOOSE, "garmin");
        uint8_t xbox[26] = {25, 0x09};
        memcpy(xbox + 2, "Xbox Wireless Controller", 24);
        expect(sm_classify_ble(xbox, sizeof xbox, rnd_a, false) == SM_BLINKPAD, "xbox controller by name");
        uint8_t pad[] = {0x03, 0x19, 0xC4, 0x03};
        expect(sm_classify_ble(pad, sizeof pad, rnd_a, false) == SM_PADDLER, "gamepad by appearance");
        /* 0.5.3: Raspberry Pi and 8 more kinds from Bluetooth's list */
        {
            static const struct { uint16_t ap; uint8_t want; const char *what; } n3[] = {
                {0x0100, SM_TOCKY, "clock"}, {0x0280, SM_PLAYPUP, "media player"},
                {0x02C0, SM_BARKODE, "barcode scanner"}, {0x03C8, SM_BARKODE, "hid barcode scanner"},
                {0x0881, SM_HOLLER, "microphone"}, {0x0883, SM_HOLLER, "bell"}, {0x0887, SM_HOLLER, "kiosk"},
                {0x1443, SM_WAYPUP, "location pod"}, {0x1441, SM_WAYPUP, "location display"},
                {0x1482, SM_TORKY, "caliper"}, {0x14C8, SM_TORKY, "torque wrench"},
                {0x01C0, SM_SQUINTY, "eyeglasses"}, {0x0981, SM_SKYWHALE, "light aircraft"},
                {0x0CC1, SM_BLIPPET, "wheelchair left out"}, {0x0CC2, SM_BLIPPET, "mobility scooter left out"},
            };
            for (unsigned q = 0; q < sizeof n3 / sizeof n3[0]; ++q)
            {
                uint8_t ad[] = {0x03, 0x19, (uint8_t)(n3[q].ap & 0xFF), (uint8_t)(n3[q].ap >> 8)};
                const uint8_t got = sm_classify_ble(ad, sizeof ad, rnd_a, false);
                if (got != n3[q].want) printf("%s gave %s\n", n3[q].what, s_types[got].name);
                expect(got == n3[q].want, n3[q].what);
            }
            /* glasses that also carry Meta's or Snap's number stay those beasts, in either order */
            uint8_t meta_g[] = {0x03, 0x19, 0xC0, 0x01, 0x03, 0xFF, 0xAB, 0x01};
            expect(sm_classify_ble(meta_g, sizeof meta_g, rnd_a, false) == SM_SPECKS, "meta glasses with appearance");
            uint8_t snap_g[] = {0x03, 0x19, 0xC0, 0x01, 0x03, 0xFF, 0xC2, 0x03};
            expect(sm_classify_ble(snap_g, sizeof snap_g, rnd_a, false) == SM_GOGGLY, "snap glasses with appearance");
            uint8_t snap_g2[] = {0x03, 0xFF, 0xC2, 0x03, 0x03, 0x19, 0xC0, 0x01};
            expect(sm_classify_ble(snap_g2, sizeof snap_g2, rnd_a, false) == SM_GOGGLY, "snap glasses, appearance second");
            uint8_t lux_a[6] = {0x98, 0x59, 0x49, 1, 2, 3};
            uint8_t lux_g[] = {0x03, 0x19, 0xC0, 0x01};
            expect(sm_classify_ble(lux_g, sizeof lux_g, lux_a, true) == SM_SPECKS, "luxottica glasses");
            /* a drone's Remote ID wins over an aircraft appearance */
            uint8_t rid[] = {0x03, 0x19, 0x80, 0x09, 0x05, 0x16, 0xFA, 0xFF, 0x0D, 0x00};
            const uint8_t rg = sm_classify_ble(rid, sizeof rid, rnd_a, false);
            if (rg != SM_WHIRLY) printf("remote id + aircraft gave %s\n", s_types[rg].name);
            expect(rg == SM_WHIRLY, "remote id beats aircraft appearance");
            /* Raspberry Pi maker codes, as a Wi-Fi client and as a network */
            uint8_t pi3[6] = {0xB8, 0x27, 0xEB, 0x11, 0x22, 0x33}, pi4[6] = {0xDC, 0xA6, 0x32, 0x11, 0x22, 0x33};
            uint8_t pi5[6] = {0x2C, 0xCF, 0x67, 1, 2, 3};
            expect(sm_classify_sta(pi3, true) == SM_RASPBY, "pi 3 client");
            expect(sm_classify_sta(pi4, false) == SM_RASPBY, "pi 4 alone");
            expect(sm_classify_sta(pi5, true) == SM_RASPBY, "pi 5 client");
            uint8_t pi_l[6] = {0xBA, 0x27, 0xEB, 1, 2, 3};
            expect(sm_classify_sta(pi_l, true) != SM_RASPBY, "made-up address isn't a pi");
        }

        /* 0.5.0: each product kind its own beast */
        {
            static const struct { uint16_t ap; uint8_t want; const char *what; } t[] = {
                {0x0040, SM_DIALO, "appearance phone"}, {0x0083, SM_LAPLET, "appearance laptop"},
                {0x0087, SM_SLABBIT, "appearance tablet"}, {0x0081, SM_TOWERBY, "appearance desktop"},
                {0x0A01, SM_TELLYVIS, "appearance tv"}, {0x0A02, SM_GAWKY, "appearance monitor"},
                {0x0A03, SM_BEAMSY, "appearance projector"}, {0x0842, SM_BARRUMBLE, "appearance soundbar"},
                {0x0841, SM_WOOFLE, "appearance speaker"}, {0x0943, SM_CUPPLE, "appearance headphones"},
                {0x0941, SM_PODLING, "appearance earbud"}, {0x0901, SM_FRIDGET, "appearance fridge"},
                {0x0903, SM_OVENNA, "appearance oven"}, {0x0904, SM_ZAPPO, "appearance microwave"},
                {0x0906, SM_SUDSY, "appearance washer"}, {0x0907, SM_TUMBLY, "appearance dryer"},
                {0x0908, SM_PERKY, "appearance coffee"}, {0x0905, SM_KETTLEBY, "appearance toaster"},
                {0x090C, SM_DUSTBUN, "appearance vacuum"}, {0x090D, SM_SWEEPLE, "appearance robot vacuum"},
                {0x0601, SM_THERMOTH, "appearance thermostat"}, {0x0640, SM_CHILLY, "appearance ac"},
                {0x05C0, SM_BREEZLE, "appearance fan"}, {0x0708, SM_LOCKJAW, "appearance door lock"},
                {0x0702, SM_GARAGOO, "appearance garage"}, {0x0743, SM_BLINDY, "appearance blinds"},
                {0x0783, SM_SOCKIT, "appearance plug"}, {0x0789, SM_JUICY, "appearance power bank"},
                {0x0546, SM_SMOGGLE, "appearance smoke"}, {0x0545, SM_DRIPPET, "appearance leak"},
                {0x0541, SM_TATTLER, "appearance motion"}, {0x0543, SM_WEATHERBY, "appearance temperature"},
                {0x04C0, SM_FLIPSY, "appearance switch"}, {0x0AC1, SM_PRICKLE, "appearance signage"},
                {0x08C5, SM_ZOOMLET, "appearance scooter"}, {0x08CB, SM_BIGRIG, "appearance bus"},
                {0x08C1, SM_VROOMY, "appearance car"}, {0x0480, SM_SPOKEY, "appearance cycling"},
                {0x0440, SM_STRIDO, "appearance walking"}, {0x0340, SM_THUMPY, "appearance heart rate"},
                {0x0A81, SM_CONSOLLY, "appearance console"}, {0x09C1, SM_AMPY, "appearance amplifier"},
                {0x03C2, SM_SQUEAKS, "appearance mouse"}, {0x03CA, SM_REMMY, "appearance presenter"},
                {0x0180, SM_REMMY, "appearance remote"}, {0x0580, SM_BULBEE, "appearance light"},
                {0x0C40, SM_TYPES, "appearance blood pressure left out"},
            };
            for (unsigned q = 0; q < sizeof t / sizeof t[0]; ++q)
            {
                uint8_t ad[] = {0x03, 0x19, (uint8_t)(t[q].ap & 0xFF), (uint8_t)(t[q].ap >> 8)};
                const uint8_t got = sm_classify_ble(ad, sizeof ad, rnd_a, false);
                if (t[q].want == SM_TYPES) expect(got == SM_BLIPPET, t[q].what);
                else { if (got != t[q].want) printf("%s gave %s\n", t[q].what, s_types[got].name); expect(got == t[q].want, t[q].what); }
            }
            /* Microsoft's device beacon */
            uint8_t xbox[] = {0x05, 0xFF, 0x06, 0x00, 0x01, 0x01};
            expect(sm_classify_ble(xbox, sizeof xbox, rnd_a, false) == SM_CONSOLLY, "microsoft beacon xbox");
            uint8_t lap[] = {0x05, 0xFF, 0x06, 0x00, 0x01, 0x2F};
            expect(sm_classify_ble(lap, sizeof lap, rnd_a, false) == SM_LAPLET, "microsoft beacon laptop");
            uint8_t swift[] = {0x05, 0xFF, 0x06, 0x00, 0x03, 0x00};
            expect(sm_classify_ble(swift, sizeof swift, rnd_a, false) == SM_BLIPPET, "microsoft swift pair says no product");
            /* a Bose maker number with a soundbar appearance is a soundbar, in either order */
            uint8_t bose_bar[] = {0x04, 0xFF, 0x9E, 0x00, 0x00, 0x03, 0x19, 0x42, 0x08};
            expect(sm_classify_ble(bose_bar, sizeof bose_bar, rnd_a, false) == SM_BARRUMBLE, "bose soundbar");
            uint8_t bose[] = {0x04, 0xFF, 0x9E, 0x00, 0x00};
            expect(sm_classify_ble(bose, sizeof bose, rnd_a, false) == SM_HUMBUG, "bose maker only");
            uint8_t bar_name[] = {0x13, 0x09, '[','S','a','m','s','u','n','g',']',' ','S','o','u','n','d','b','a','r'};
            expect(sm_classify_ble(bar_name, sizeof bar_name, rnd_a, false) == SM_BARRUMBLE, "samsung soundbar name");
            uint8_t hr[] = {0x03, 0x03, 0x0D, 0x18};
            expect(sm_classify_ble(hr, sizeof hr, rnd_a, false) == SM_THUMPY, "heart rate service");
        }
        uint8_t kb[] = {0x03, 0x19, 0xC1, 0x03};
        expect(sm_classify_ble(kb, sizeof kb, rnd_a, false) == SM_CLACKER, "keyboard appearance");
        uint8_t watch[] = {0x03, 0x19, 0xC0, 0x00};
        expect(sm_classify_ble(watch, sizeof watch, rnd_a, false) == SM_TICKLET, "watch appearance");
        uint8_t drone[] = {0x03, 0x16, 0xFA, 0xFF};
        expect(sm_classify_ble(drone, sizeof drone, rnd_a, false) == SM_WHIRLY, "drone remote id");
        uint8_t none[] = {0x02, 0x01, 0x06};
        expect(sm_classify_ble(none, sizeof none, rnd_a, false) == SM_BLIPPET, "mystery");
        uint8_t axon[6]; mac("00:25:DF:01:02:03", axon);
        expect(sm_classify_ble(none, sizeof none, axon, true) == SM_SHIELDY, "axon by public maker code");
        expect(sm_classify_ble(none, sizeof none, axon, false) == SM_BLIPPET, "random address isn't trusted for a maker");
        uint8_t bad[] = {0x40, 0xFF, 0x4C};
        expect(sm_classify_ble(bad, sizeof bad, a, false) == SM_BLIPPET, "broken length doesn't crash");
        expect(sm_classify_ble(NULL, 0, NULL, false) == SM_BLIPPET, "nothing at all doesn't crash");

        uint8_t ring[6]; mac("00:B4:63:01:02:03", ring);
        expect(sm_classify_sta(ring, true) == SM_RINGLET, "ring on wi-fi");
        uint8_t peloton[6]; mac("54:49:DF:01:02:03", peloton);
        expect(sm_classify_sta(peloton, true) == SM_PEDALO, "peloton");
        uint8_t ps[6]; mac("00:04:1F:01:02:03", ps);
        expect(sm_classify_sta(ps, true) == SM_SHAPESY, "playstation");
        uint8_t loc[6]; mac("02:B4:63:01:02:03", loc);
        expect(sm_classify_sta(loc, true) == SM_CLINGO, "made-up address isn't trusted");
        expect(sm_classify_sta(loc, false) == SM_SNIFFLE, "phone looking for wi-fi");
    }

    /* ---------------- not every gadget has a beast ---------------- */
    sm_init(&G, NULL, 42, T);
    {
        int n = 0, rare = 0, leg = 0;
        for (uint32_t i = 1; i <= 20000; ++i)
        {
            n += holds_beast(&G, i, SM_ROUTLET);
            rare += holds_beast(&G, i, SM_VROOMY);
            leg += holds_beast(&G, i, SM_GOTCHU);
        }
        printf("holders: common %d / 20000, rare %d, legend %d\n", n, rare, leg);
        expect(n > 4500 && n < 5500, "about 1 in 4 common gadgets hold a beast");
        expect(rare > 9000 && rare < 11000, "about 1 in 2 rare ones");
        expect(leg == 20000, "legends always");
        expect(holds_beast(&G, 777, SM_BUZZBY) == holds_beast(&G, 777, SM_BUZZBY), "same gadget, same answer");
    }
    {
        /* difficulty climbs with rarity on every count, and the presses a second you need rise too,
           but even a legend is fair (0.9.9) */
        float prev_need = 0.0f;
        for (int r = 0; r < SM_RARITIES; ++r)
        {
            const float need = (90.0f / ((float)s_mash_ms[r] / 1000.0f) + s_drain[r]) / s_press_add[r];
            printf("rarity %d: hold steady %.1f s (circle %.0f degrees, wriggle %.2f, out %.1f s), mash %.1f presses a second for %.0f s, %.0f s to reach it, level %d+\n", r,
                   (s_sense_ms[r] + s_analyze_ms[r]) / 1000.0f, s_aim_room[r], s_aim_wriggle[r], s_aim_out_s[r], need, s_mash_ms[r] / 1000.0f, s_patience_ms[r] / 1000.0f, s_level_base[r]);
            if (r > 0)
            {
                expect(s_sense_ms[r] > s_sense_ms[r - 1] && s_analyze_ms[r] > s_analyze_ms[r - 1], "rarer: longer to sense and analyze");
                expect(s_aim_room[r] < s_aim_room[r - 1] && s_aim_wriggle[r] > s_aim_wriggle[r - 1] && s_aim_out_s[r] < s_aim_out_s[r - 1], "rarer: smaller circle, wriggles more, runs sooner");
                expect(s_press_add[r] < s_press_add[r - 1] && s_drain[r] > s_drain[r - 1], "rarer: each press worth less, drains faster");
                expect(need > prev_need + 0.2f, "rarer: more presses a second needed");
                expect(s_patience_ms[r] < s_patience_ms[r - 1] && s_level_base[r] > s_level_base[r - 1], "rarer: waits less, starts at a higher level");
            }
            expect(need < 2.6f, "even a legend can be caught tapping under 3 a second");
            expect(s_sense_ms[r] + s_analyze_ms[r] <= 7000U, "the steady part is short");
            expect(s_aim_room[r] >= 6.0f, "the circle is never too small to hold");
            expect(s_patience_ms[r] >= 45000U, "time to walk up to it");
            prev_need = need;
        }
    }

    /* ---------------- play ---------------- */
    tick(300, "title"); dump("00a_title_empty");
    tick(400, "title"); dump("00b_title_bea");
    tick(300, "title"); dump("00c_title_con");
    tick(600, "title"); dump("00d_title_bud");
    tick(800, "title"); dump("00e_title_all");
    tick(400, "title"); dump("00f_title_found");
    tick(700, "title"); dump("01_title");   /* 3500: START HUNT in its shown half */
    tick(3300, "title"); dump("01b_title_roam");
    tick(2900, "title");
    expect(G.title_step == TITLE_STEPS, "the title's intro sounds all played");
    press(SM_BTN_A, "help"); tick(300, "help"); dump("02_help1");
    for (int i = 0; i < HELP_FIRST - 1; ++i) { char nm[16]; press(SM_BTN_A, "help"); snprintf(nm, 16, "02_help%d", i + 2); tick(100, "help"); dump(nm); }
    press(SM_BTN_A, "radar");
    expect(G.screen == SC_RADAR && G.save.seen_help == 1U, "after three pages comes radar");
    /* all of them, from the menu */
    press(SM_BTN_B, "menu"); press(SM_BTN_DOWN, "menu"); press(SM_BTN_DOWN, "menu"); press(SM_BTN_A, "help");
    for (int i = 0; i < HELP_PAGES; ++i) { char nm[16]; expect(G.screen == SC_HELP && G.help_page == i, "every help page is in the menu"); tick(100, "help"); if (i > 2) { snprintf(nm, 16, "02_help%d", i + 1); dump(nm); } press(SM_BTN_A, "help"); }
    expect(G.screen == SC_RADAR, "after the last page comes radar");
    /* the hold-steady test, live: the practice dot */
    go(&G, SC_HELP); G.help_page = HELP_TRY; { const uint8_t h0 = G.save.hand; const bool im = G.imu_ok; const float deg[4] = {2.0f, 7.0f, 13.0f, 25.0f};
      for (int k = 0; k < 4; ++k) { G.aim_set = false; tilt_to(&G, 0.0f); tick(50, "try"); tilt_to(&G, deg[k]); tick(50, "try"); tick(50, "try"); expect(try_level(&G) == k, "the test shows how far the dot is out"); char nm[20]; snprintf(nm, 20, "02_try_%d", k); dump(nm); }
      tilt_to(&G, 0.0f); for (int i = 0; i < 12; ++i) tick(50, "try");
      G.imu_ok = false; tick(50, "try"); dump("02_try_nochip"); G.imu_ok = im; G.save.hand = h0; for (int i = 0; i < 40; ++i) { sm_motion(&G, 0.0f); tick(50, "try"); }
      expect(G.save.hand >= 25U && G.save.hand <= 40U, "it learns, within limits"); G.save.hand = h0; } go(&G, SC_RADAR);
    tick(400, "radar"); dump("03_radar_listening");

    /* house A: one router, and 30 gadgets all close by */
    const uint32_t routerA = 900001U;
    bg_add(routerA, SM_ROUTLET, SM_RADIO_WIFI, -68);
    bg_add(900009U, SM_NETTLE, SM_RADIO_WIFI, -80);   /* the neighbour's, further off */
    for (int k = 0; k < 30; ++k) bg_add(1000U + (uint32_t)k, SM_BUZZBY + (k % 20), SM_RADIO_BLE, -80);
    tick(2000, "radar");
    expect(G.place_id == routerA, "place is house A's router");
    expect(!targets_live(), "nothing before the first wait is over");
    tick(45000, "radar");
    expect(targets_live(), "first beast turns up within about 40 s");
    dump("04_radar_something");
    /* only one at a time, however many are about */
    const uint32_t first = G.target_id;
    tick(10000, "radar");
    expect(G.target_id == first, "target stays the same one");
    press(SM_BTN_A, "radar"); tick(100, "radar"); dump("05_radar_get_closer");

    /* catch it, screens on the way */
    {
        const uint32_t id = G.target_id; const int type = G.spot[G.target].type, radio = G.spot[G.target].radio;
        for (int i = 0; i < 10; ++i) { sight(id, type, radio, -40); tick(200, "radar"); }
        while (((G.now / 250U) & 1U) != 0U) tick(50, "radar");
        dump("06_radar_catch_it");
        if (G.focus_radio == SM_RADIO_NONE) printf("dbg ok=%d scr=%d tgt=%d type=%d heat=%f\n", target_ok(&G), G.screen, G.target, type, target_ok(&G) ? heat_of(&G.spot[G.target]) : -1.0f);
        expect(G.focus_radio != SM_RADIO_NONE, "radio focus when close");
        press(SM_BTN_A, "enc"); expect(G.screen == SC_ENCOUNTER, "encounter starts");
        expect(G.enc_phase == PH_SENSE, "starts by sensing");
        tilt_to(&G, 0.0f); tick(1200, "enc"); tilt_to(&G, 3.0f); tick(300, "enc"); dump("07_sense");
        expect(G.enc_phase == PH_SENSE && !G.aim_out, "step 1: the dot a little off, still in");
        /* A too soon: a kind "not yet", nothing lost */
        press(SM_BTN_A, "enc"); tick(100, "enc"); dump("07c_sense_not_yet");
        expect(G.screen == SC_ENCOUNTER && G.enc_nag_ms != 0U, "A too soon says not yet");
        /* B once only asks */
        press(SM_BTN_B, "enc"); tick(100, "enc"); dump("07d_sense_b_once");
        expect(G.screen == SC_ENCOUNTER, "one press of B doesn't run away");
        tick(2600, "enc");
        /* tipped right out: the dot leaves the circle, it gets scared, and progress stops */
        tilt_to(&G, 0.0f); G.aim_set = false; G.enc_phase = PH_SENSE; G.enc_lock = 0.2f; tick(50, "enc");
        const float before = G.enc_lock;
        tilt_to(&G, 16.0f);
        for (int i = 0; i < 15; ++i) { tick(50, "enc"); }
        dump("07b_sense_moving");
        expect(G.aim_out && G.enc_spook > 0.05f && G.enc_spook < 1.0f && G.enc_lock <= before + 0.03f, "out of the circle: scared, no progress");
        uint32_t t0 = G.now;
        tilt_to(&G, 0.0f);
        for (int i = 0; i < 1000 && G.enc_phase == PH_SENSE; ++i) { sm_motion(&G, 1.0f); tick(50, "enc"); }
        expect(G.enc_phase == PH_ANALYZE, "sensing done when the dot's back in");
        const uint32_t sense_left = G.now - t0;
        expect(sense_left >= 1000U && sense_left <= 4500U, "sensing takes a moment, not long");
        tick(1000, "enc"); dump("08_analyze");
        for (int i = 0; i < 200 && !G.enc_revealed; ++i) { sm_motion(&G, 1.0f); tick(50, "enc"); }
        dump("08b_analyze_rarity");
        for (int i = 0; i < 400 && G.enc_phase == PH_ANALYZE; ++i) { sm_motion(&G, 1.0f); tick(50, "enc"); }
        expect(G.enc_phase == PH_INTRO, "analyzed, then it shows itself");
        tick(650, "enc"); dump("08c_reveal");
        for (int i = 0; i < 100 && G.enc_phase == PH_INTRO; ++i) { tick(50, "enc"); }
        expect(G.enc_phase == PH_MASH, "then mash");
        for (int i = 0; i < 6; ++i) { press(SM_BTN_A, "mash"); tick(50, "mash"); }
        while (((G.now / 160U) & 1U) != 0U) { press(SM_BTN_A, "mash"); tick(50, "mash"); }
        dump("09_mash");
        for (int i = 0; i < 60 && G.screen == SC_ENCOUNTER; ++i) { press(SM_BTN_A, "mash"); tick(70, "mash"); }
        expect(G.screen == SC_CAUGHT, "caught");
        expect(kept_beast(&G, POS_FRESH)->value >= 1 && kept_beast(&G, POS_FRESH)->value <= 50, "value 1 to 50");
        expect(beast_radio(kept_beast(&G, POS_FRESH)) == G.enc_radio && (kept_beast(&G, POS_FRESH)->level >> 6) != 0, "a catch keeps the radio it was heard on");
        printf("first catch value %u (signal %u steady %u speed %u)\n", kept_beast(&G, POS_FRESH)->value, G.enc_pts[0], G.enc_pts[1], G.enc_pts[2]);
        tick(300, "caught"); dump("10a_caught_counting");
        tick(1000, "caught"); dump("10_caught");
        tick(2200, "caught"); dump("10b_caught_news");
        press(SM_BTN_DOWN, "learn"); tick(100, "learn");
        expect(G.screen == SC_LEARN, "down after a catch opens learn");
        dump("21_learn_stats");
        press(SM_BTN_A, "learn"); tick(100, "learn"); dump("21b_learn_story");
        press(SM_BTN_A, "learn"); tick(100, "learn"); dump("22_learn_what");
        press(SM_BTN_RIGHT, "learn"); tick(100, "learn"); dump("23_learn_how");
        press(SM_BTN_A, "learn"); tick(100, "learn");
        expect(G.screen == SC_CAUGHT, "A on the last learn page goes back");
        press(SM_BTN_UP, "name"); tick(100, "name"); dump("11_name");
        press(SM_BTN_RIGHT, "name"); press(SM_BTN_UP, "name"); press(SM_BTN_A, "name");
        expect(G.screen == SC_CAUGHT && kept_beast(&G, POS_FRESH)->nick[0] != 0, "nickname kept");
        press(SM_BTN_A, "radar");
    }
    expect(G.save.total == 1, "one caught");
    /* the wait: nothing for at least a minute */
    tick(55000, "radar");
    expect(!targets_live(), "no new beast within a minute of a catch");
    wait_target(130000, "radar");
    expect(targets_live(), "next one within three minutes");
    expect(catch_target("c2"), "second catch at house A");
    wait_target(400000, "radar");
    expect(catch_target("c3"), "third catch at house A");
    tick(2000, "radar");
    expect(!G.place_quiet, "house A never goes quiet: catch all you can find (0.9.9)");
    expect(place_find(&G, 900009U) == NULL, "the neighbour's router isn't counted");
    {
        /* only things that stay put are about: a 4th and 5th still turn up at home */
        const int keepbg = nbg; static struct { uint32_t id; int type, radio, rssi; } keep[MAXBG];
        memcpy(keep, bg, sizeof bg);
        int w = 0; for (int k = 0; k < nbg; ++k) if (!on_the_move((uint8_t)bg[k].type)) bg[w++] = bg[k];
        nbg = w;
        for (int k = 0; k < 4; ++k) bg_add(holder(8100U + (uint32_t)k * 977U, SM_FRIDGET + k), SM_FRIDGET + k, s_types[SM_FRIDGET + k].radio, -60);
        wait_target(400000, "radar");
        expect(targets_live(), "a 4th buddy at the same house");
        expect(catch_target("c4"), "fourth catch at house A");
        expect(!G.place_quiet, "still not quiet after 4");
        memcpy(bg, keep, sizeof bg); nbg = keepbg;
        tick(100, "radar");
    }
    press(SM_BTN_A, "radar"); tick(100, "radar"); dump("13_radar_quiet_press");

    /* go to house B: house A fades out */
    bg_clear();
    const uint32_t routerB = 900002U;
    bg_add(routerB, SM_BELLHOP, SM_RADIO_WIFI, -50);
    for (int k = 0; k < 30; ++k) bg_add(5000U + (uint32_t)k, SM_BUZZBY + (k % 20), SM_RADIO_BLE, -80);
    tick(30000, "radar");
    expect(G.place_id == routerB && !G.place_quiet, "house B is a fresh spot");
    wait_target(400000, "radar");
    expect(catch_target("b1"), "catch at house B");
    expect(!place_is_quiet(&G, routerA), "house A is never quiet");

    /* a miss: it gets away, then a 1-3 minute wait */
    wait_target(400000, "radar");
    expect(targets_live(), "a beast at house B");
    {
        const uint32_t id = G.target_id; const int type = G.spot[G.target].type, radio = G.spot[G.target].radio;
        for (int i = 0; i < 10; ++i) { sight(id, type, radio, -40); tick(200, "radar"); }
        press(SM_BTN_A, "enc"); tick(1000, "enc");
        tilt_to(&G, 40.0f);
        for (int i = 0; i < 400 && G.screen == SC_ENCOUNTER; ++i) { sm_motion(&G, 60.0f); tick(50, "enc"); }
        tilt_to(&G, 0.0f);
        expect(G.screen == SC_FLED && G.enc_scared && !G.enc_revealed, "the dot kept out of the circle scares it away");
        tick(250, "fled"); dump("14_fled"); tick(750, "fled"); dump("14b_fled_later");
        press(SM_BTN_A, "radar");
        tick(50000, "radar");
        expect(!targets_live(), "wait after a miss too");
    }

    /* it won't wait forever: restless near the end, then it wanders off */
    wait_target(400000, "radar");
    if (targets_live())
    {
        const uint32_t p = s_patience_ms[s_types[G.spot[G.target].type].rarity];
        const uint32_t warn = (p / 4U > SM_RESTLESS_MIN_MS) ? (p / 4U) : SM_RESTLESS_MIN_MS;
        const uint32_t tid = G.target_id;
        tick((int)(p - warn - 2000U), "radar");
        expect(targets_live() && G.target_id == tid && !restless(&G), "it waits, calm, most of its patience");
        tick(3000, "radar");
        expect(targets_live() && restless(&G), "then it gets restless");
        dump("05c_radar_restless");
        tick((int)warn, "radar");
        expect(!targets_live() || G.target_id != tid, "then it wanders off");
        expect(G.msg_until > G.now, "and says so");
        dump("05d_wandered_off");
    }
    else expect(0, "beast for patience test");

    /* the radar shows how close, not which way: warmer / colder from the trend, no flicker */
    wait_target(400000, "radar");
    if (targets_live())
    {
        const uint32_t id = G.target_id; const int type = G.spot[G.target].type, radio = G.spot[G.target].radio;
        const float lo = floor_of((uint8_t)radio), hi = (float)s_types[type].catch_rssi;
        const int far = (int)(lo + 0.25f * (hi - lo)), near = (int)(lo + 0.8f * (hi - lo));
        const int savebg = nbg; bg_clear();
        int changes = 0, last = 0;
        for (int i = 0; i < 32; ++i) { sight(id, type, radio, far); tick(250, "radar"); }
        expect(G.warm == 0, "steady signal: neither warmer nor colder");
        dump("05e_radar_far");
        for (int i = 0; i < 16; ++i) { sight(id, type, radio, far + ((near - far) * i) / 15); tick(250, "radar"); }
        expect(G.warm > 0, "walking closer says WARMER");
        dump("05f_radar_warmer");
        for (int i = 0; i < 24; ++i) { sight(id, type, radio, near); tick(250, "radar"); }
        expect(G.warm == 0, "WARMER goes once you stop getting closer");
        dump("05g_radar_near");
        for (int i = 0; i < 16; ++i) { sight(id, type, radio, near - ((near - far) * i) / 15); tick(250, "radar"); }
        expect(G.warm < 0, "walking away says COLDER");
        dump("05h_radar_colder");
        last = G.warm;
        for (int i = 0; i < 40; ++i)
        {
            sight(id, type, radio, far + (((i & 1) != 0) ? 3 : -3)); tick(250, "radar");
            if (G.warm != last) { changes++; last = G.warm; }
        }
        expect(changes <= 1, "a jumpy signal doesn't make the word flicker");
        expect(ping_hz(0.2f, false) < ping_hz(0.8f, false) && ping_hz(0.8f, false) < ping_hz(1.0f, true), "the ping gets higher as you get closer");
        const uint32_t p0 = G.ping_ms; tick(1500, "radar");
        expect(G.ping_ms != p0, "the radar keeps pinging");
        nbg = savebg;
    }
    else expect(0, "beast for the radar test");

    /* every kind's learn pages 2 to 4 are text, not just a drawing */
    {
        const int sc = G.screen;
        for (int t = 0; t < SM_TYPES; ++t)
        {
            sm_beast_t *b = kept_beast(&G, 0);
            if (b == NULL) { expect(0, "a kept beast for the learn check"); break; }
            const sm_beast_t keep = *b;
            b->type = (uint8_t)t;
            start_learning(&G, 0, SC_INDEX);
            for (int pg = 0; pg < LEARN_PAGES; ++pg)
            {
                G.learn_page = pg; tick(50, "learn");
                int lit = 0;
                for (int y = 14; y < 53; ++y) for (int x = 4; x < 124; ++x) lit += pix(&G, x, y);
                if (pg > 1 && lit < 200) printf("learn %s page %d has %d lit\n", s_types[t].name, pg + 1, lit);
                expect(G.screen == SC_LEARN && (pg < 2 || lit >= 200), "learn page has its text");
                if (t == SM_WHIRLY) { char nm[32]; snprintf(nm, sizeof nm, "27_learn_whirly_%d", pg + 1); dump(nm); }
            }
            *b = keep;
        }
        G.screen = (uint8_t)sc;
    }

    /* every learn page fits above the bottom line */
    for (int t = 0; t < SM_TYPES; ++t)
        for (int k = 0; k < 2; ++k)
        {
            const int y = text_wrap(&G, 5, 15, 118, s_learn[t][k], C_WHITE);
            if (y > 57) printf("too long: %s %d (ends %d)\n", s_types[t].name, k, y);
            expect(y <= 57, "learn text fits");
        }
    for (int h = 0; h < HELP_PAGES; ++h) { const int y = text_wrap(&G, 5, 15, 118, s_help[h], C_WHITE); if (y > 50) printf("help %d ends %d\n", h, y); expect(y <= 50, "help text fits"); }

    /* rarer ones take longer and are harder */
    for (int r = 1; r < SM_RARITIES; ++r)
        expect(s_sense_ms[r] > s_sense_ms[r - 1] && s_analyze_ms[r] > s_analyze_ms[r - 1] && s_mash_ms[r] > s_mash_ms[r - 1] &&
               s_press_add[r] < s_press_add[r - 1] && s_drain[r] > s_drain[r - 1] && s_aim_room[r] < s_aim_room[r - 1], "rarer is slower and harder");
    expect(s_sense_ms[0] >= 2000U, "step 1 is more than a blink");

    /* patience: rarer ones wander off sooner, and get restless first */
    expect(s_patience_ms[SM_COMMON] >= 110000U && s_patience_ms[SM_LEGEND] >= 45000U && s_patience_ms[SM_LEGEND] <= 55000U, "common waits about 2 minutes, legend under a minute");
    for (int r = 1; r < SM_RARITIES; ++r) expect(s_patience_ms[r] < s_patience_ms[r - 1], "rarer is less patient");

#include "new070.inc"
    /* menu and index */
    press(SM_BTN_B, "menu"); tick(100, "menu"); dump("18_menu");
    press(SM_BTN_DOWN, "menu"); press(SM_BTN_A, "index"); tick(100, "index"); dump("19_index");
    press(SM_BTN_RIGHT, "index"); tick(100, "index"); dump("20_index_next");
    press(SM_BTN_B, "menu"); press(SM_BTN_B, "radar");
    /* every kind on the caught screen and in the index, to see each fits */
    for (int t = 0; t < SM_TYPES; ++t)
    {
        sm_beast_t *b = &G.save.slots[t];
        memset(b, 0, sizeof *b); b->type = (uint8_t)t; b->look = (uint8_t)(t * 37);
        b->no = (uint16_t)(100 + t); b->level = (uint8_t)(1 + t % 50); b->value = (uint8_t)(1 + t % 50);
        b->grown = (uint8_t)(t % 3);
        G.save.count[t] = (uint16_t)(1 + (t % 17));
    }
    press(SM_BTN_B, "menu"); press(SM_BTN_DOWN, "menu"); press(SM_BTN_A, "index");
    for (int t = 0; t < SM_TYPES; ++t) { tick(100, "index"); char nm[32]; snprintf(nm, 32, "idx_%02d", t); dump(nm); press(SM_BTN_RIGHT, "index"); }
    press(SM_BTN_B, "menu");
    tick(100, "menu"); dump("18b_menu6");
    /* no light check any more: five lines in the menu, LEAVE last */
    expect(MENU_ITEMS == 6, "six menu lines");
    {
        static const uint8_t want[5] = {LT_LOW, LT_OFF, LT_HIGH, LT_MEDIUM, LT_LOW};
        G.menu_sel = MENU_LIGHTS; G.save.lights = LT_MEDIUM;
        for (int k = 0; k < 5; ++k) { press(SM_BTN_A, "lights"); expect(G.save.lights == want[k], "LIGHTS steps down, then round"); tick(100, "lights"); expect((sm_light_level(&G) == 0U) == (G.leds[0][2] == 0U), "the lights show how bright"); if (k == 1) dump("18c_menu_off"); }
        dump("18d_menu_low"); G.save.lights = LT_MEDIUM;
    }
    G.menu_sel = 5; press(SM_BTN_A, "quit");
    expect(G.quit, "leave from menu");

    /* ---------------- 0.4.0: new sorting rules ---------------- */
    {
        uint8_t a[6], rnd_a[6];
        mac("12:34:56:78:9A:BC", a);
        mac("C2:34:56:78:9A:BC", rnd_a);
        uint8_t findhub[] = {0x02, 0x01, 0x06, 0x03, 0x03, 0xAA, 0xFE, 0x06, 0x16, 0xAA, 0xFE, 0x41, 0x01, 0x02};
        expect(sm_classify_ble(findhub, sizeof findhub, rnd_a, false) == SM_TAGLING, "find hub tracker (FEAA frame 0x41)");
        uint8_t eddy[] = {0x03, 0x03, 0xAA, 0xFE, 0x06, 0x16, 0xAA, 0xFE, 0x10, 0x00, 0x01};
        expect(sm_classify_ble(eddy, sizeof eddy, rnd_a, false) == SM_BEEKON, "plain eddystone beacon");
        uint8_t meta[] = {0x05, 0xFF, 0xAB, 0x01, 0x01, 0x02};
        expect(sm_classify_ble(meta, sizeof meta, rnd_a, false) == SM_SPECKS, "meta company number");
        uint8_t meta_apple[] = {0x05, 0xFF, 0xAB, 0x01, 0x01, 0x02, 0x04, 0xFF, 0x4C, 0x00, 0x10};
        expect(sm_classify_ble(meta_apple, sizeof meta_apple, rnd_a, false) != SM_SPECKS, "meta number next to apple's isn't glasses");
        uint8_t metasvc[] = {0x03, 0x03, 0x5F, 0xFD};
        expect(sm_classify_ble(metasvc, sizeof metasvc, rnd_a, false) == SM_SPECKS, "meta service number");
        uint8_t flock[] = {0x05, 0xFF, 0xC8, 0x09, 0x01, 0x02};
        expect(sm_classify_ble(flock, sizeof flock, rnd_a, false) == SM_PEEPER, "flock maker number, no name");
        uint8_t flock_other[] = {0x05, 0xFF, 0xC8, 0x09, 0x01, 0x02, 0x06, 0x09, 'H', 'E', 'L', 'L', 'O'};
        expect(sm_classify_ble(flock_other, sizeof flock_other, rnd_a, false) != SM_PEEPER, "flock number with another name isn't a camera");
        uint8_t hc[] = {0x07, 0x09, 'H', 'C', '-', '0', '5', 'X'};
        expect(sm_classify_ble(hc, sizeof hc, rnd_a, false) == SM_HICCUP, "hc-05 board");
        uint8_t wg[] = {0x0B, 0x09, 'W', 'A', 'T', 'C', 'H', 'G', 'U', 'A', 'R', 'D'};
        expect(sm_classify_ble(wg, sizeof wg, rnd_a, false) == SM_SHIELDY, "watchguard body camera");
        uint8_t chip[] = {0x08, 0x09, 'C', 'h', 'i', 'p', 'o', 'l', 'o'};
        expect(sm_classify_ble(chip, sizeof chip, rnd_a, false) == SM_TAGLING, "chipolo by name");
        uint8_t flip[] = {0x03, 0x03, 0x82, 0x30};
        expect(sm_classify_ble(flip, sizeof flip, rnd_a, false) == SM_FLIPPO, "flipper service code");
        uint8_t snap[] = {0x05, 0xFF, 0xC2, 0x03, 0x01, 0x02};
        expect(sm_classify_ble(snap, sizeof snap, rnd_a, false) == SM_GOGGLY, "snap spectacles company number");
        uint8_t sonos[] = {0x05, 0xFF, 0xA7, 0x05, 0x01, 0x02};
        expect(sm_classify_ble(sonos, sizeof sonos, rnd_a, false) == SM_BOOMBO, "sonos company number over bluetooth");
        uint8_t lux[6]; mac("98:59:49:01:02:03", lux);
        expect(sm_classify_sta(lux, true) == SM_SPECKS, "luxottica glasses on wi-fi");
        sm_beast_t gl; memset(&gl, 0, sizeof gl); gl.type = SM_SPECKS; gl.level = (uint8_t)(20U | ((SM_RADIO_WIFI + 1U) << 6));
        expect(beast_radio(&gl) == SM_RADIO_WIFI, "glasses caught on wi-fi say wi-fi");
        gl.level = 20U;
        expect(beast_radio(&gl) == SM_RADIO_BLE, "a beast from an older save uses its kind's radio");

        sm_ap_t ap[1];
        const struct { const char *ssid; const char *bssid; int want; const char *what; } w[] = {
            {"MapleHouse", "D4:11:D6:01:02:03", SM_EARSHOT, "shotspotter maker code"},
            {"MapleHouse", "C0:56:E3:01:02:03", SM_GAZEBO, "hikvision maker code"},
            {"Store CCTV 2", "12:20:30:40:50:60", SM_ROUTLET, "a name someone chose stays a router"},
            {"Lobby", "0C:BF:15:01:02:03", SM_GAZEBO, "genetec maker code"},
            {"Lobby", "98:59:49:01:02:03", SM_SPECKS, "luxottica maker code"},
            {"GP24500123", "04:57:47:01:02:03", SM_SNAPPER, "gopro maker code"},
            {"GP24500123", "12:20:30:40:50:60", SM_SNAPPER, "gopro's own name"},
            {"shelly1-ABC123", "12:20:30:40:50:60", SM_SOCKIT, "shelly setup network"},
            {"SmartLife-1A2B", "12:20:30:40:50:60", SM_SOCKIT, "smart life setup network"},
            {"ESP_1A2B3C", "12:20:30:40:50:60", SM_ESPY, "esp setup network"},
            {"WLED-AP", "12:20:30:40:50:60", SM_ESPY, "wled setup network"},
            {"BigBrother", "12:20:30:40:50:60", SM_ROUTLET, "big brother isn't a printer"},
            {"Respond", "FC:9C:98:01:02:03", SM_PEEKABOO, "arlo maker code"},
            {"Nest wifi", "12:20:30:40:50:60", SM_ROUTLET, "made-up name stays a router"},
        };
        for (unsigned k = 0; k < sizeof w / sizeof w[0]; ++k)
        {
            memset(ap, 0, sizeof ap);
            memcpy(ap[0].ssid, w[k].ssid, strlen(w[k].ssid)); ap[0].ssid_len = (uint8_t)strlen(w[k].ssid);
            mac(w[k].bssid, ap[0].bssid); ap[0].channel = 6; ap[0].rssi = -50;
            const uint8_t got = sm_classify_ap(ap, 1, 0);
            if (got != w[k].want) printf("  %s: got %s\n", w[k].what, sm_type_name(got));
            expect(got == w[k].want, w[k].what);
        }
        for (int t = SM_EARSHOT; t < SM_TYPES; ++t)
        {
            expect(strlen(s_types[t].name) > 0 && s_learn[t][0] != NULL && s_learn[t][1] != NULL, "new kinds have names and learn pages");
        }
    }

    /* ---------------- drones' Remote ID over Wi-Fi ---------------- */
    {
        uint8_t f[400]; memset(f, 0, sizeof f); int n = 36;
        f[0] = 0x80U; f[n++] = 0U; f[n++] = 4U; memcpy(&f[n], "FLY1", 4); n += 4;
        const int ie = n; f[n++] = 0xDDU; f[n++] = (uint8_t)(5 + 3 + 50); f[n++] = 0xFAU; f[n++] = 0x0BU; f[n++] = 0xBCU; f[n++] = 0x0DU; f[n++] = 7U; f[n++] = 0xF2U; f[n++] = 25U; f[n++] = 2U; n += 50;
        expect(sm_drone_frame(f, n), "a drone's ID in a beacon");
        expect(!sm_drone_frame(f, n - 1) && !sm_drone_frame(f, 36) && !sm_drone_frame(NULL, 100), "cut short: no");
        f[ie + 5] = 0x0CU; expect(!sm_drone_frame(f, n), "another code from the same maker: no"); f[ie + 5] = 0x0DU;
        f[ie + 8] = 24U; expect(!sm_drone_frame(f, n), "not a real ID pack: no"); f[ie + 8] = 25U;
        f[ie + 2] = 0x00U; expect(!sm_drone_frame(f, n), "an ordinary router's extras: no");
        memset(f, 0, sizeof f); f[0] = 0xD0U; const uint8_t to[6] = {0x51, 0x6F, 0x9A, 1, 0, 0}, aw[6] = {4, 9, 0x50, 0x6F, 0x9A, 0x13}, id[6] = {0x88, 0x69, 0x19, 0x9D, 0x92, 9};
        memcpy(&f[4], to, 6); memcpy(&f[24], aw, 6); n = 30; f[n] = 0x0EU; f[n + 1] = 4U; n += 7; const int at = n; f[n] = 3U; f[n + 1] = 10U + 1U + 3U + 25U; memcpy(&f[n + 3], id, 6); f[n + 9] = 1U; f[n + 11] = 0x10U; f[n + 12] = 29U; f[n + 13] = 5U; f[n + 14] = 0xF1U; f[n + 15] = 25U; f[n + 16] = 1U; n += 3 + 39;
        expect(sm_drone_frame(f, n), "a drone's ID in a Wi-Fi Aware message"); f[at + 3] = 0U; expect(!sm_drone_frame(f, n), "another Wi-Fi Aware service: no");
        for (int k = 0; k < 300000; ++k) { const int len = (int)(rnd(&G) % 400U); for (int q = 0; q < len; ++q) f[q] = (uint8_t)rnd(&G); f[0] = (k & 1) ? 0x80U : 0xD0U; if (k & 2) { memcpy(&f[4], to, 6); memcpy(&f[24], aw, 6); } expect(!sm_drone_frame(f, len), "noise isn't a drone"); }
    }

    /* ---------------- 0.5.0: the ending, once every kind is caught ---------------- */
    {
        static sm_save_t keep; keep = G.save;
        go(&G, SC_RADAR); fx_start(&G, FX_NONE);
        memset(G.save.places, 0, sizeof G.save.places);
        bg_clear(); for (int k = 0; k < 8; ++k) bg_add(holder(0x550000U + (uint32_t)k * 999U + (uint32_t)sizeof "ending radar", SM_FRIDGET + k), SM_FRIDGET + k, SM_RADIO_BLE, -80);
        wait_target(400000, "ending radar");
        if (targets_live())
        {
            const int last = G.spot[G.target].type;
            for (int t = 0; t < SM_TYPES; ++t) { G.save.count[t] = (t == last) ? 0U : 1U; if (t == last) memset(&G.save.slots[t], 0, sizeof G.save.slots[t]); }
            G.save.cheered = 0U;
            const uint32_t id = G.target_id; const int radio = G.spot[G.target].radio;
            for (int i = 0; i < 10; ++i) { sight(id, last, radio, -40); tick(200, "ending"); }
            press(SM_BTN_A, "ending enc");
            for (int i = 0; i < 1200 && G.enc_phase != PH_MASH && G.screen == SC_ENCOUNTER; ++i) { sm_motion(&G, 0.0f); tick(50, "ending enc"); }
            for (int i = 0; i < 80 && G.screen == SC_ENCOUNTER; ++i) { press(SM_BTN_A, "ending mash"); tick(60, "ending mash"); }
            expect(G.screen == SC_CAUGHT && G.enc_all, "the last kind finishes the set");
            tick(1600, "ending caught");
            press(SM_BTN_A, "ending");
            expect(G.screen == SC_DONE && G.save.cheered == 1U && G.led_fx == FX_DONE, "the ending plays");
            tick(450, "ending"); dump("29_ending_rings");
            tick(2400, "ending"); dump("30_ending_words");
            press(SM_BTN_A, "ending"); expect(G.screen == SC_DONE, "the ending can't be skipped at once");
            tick(1500, "ending"); dump("31_ending_done");
            press(SM_BTN_A, "ending"); expect(G.screen == SC_TITLE && G.led_fx == FX_NONE, "A after the ending goes to the title");
            expect(kinds_caught(&G) == SM_TYPES, "every kind counted");
        }
        else expect(0, "beast for the ending test");
        G.save = keep;
        go(&G, SC_RADAR); fx_start(&G, FX_NONE);
    }

    /* ---------------- 0.5.2: a congratulations at 5, 10, 20... kinds ---------------- */
    {
        static sm_save_t keep; keep = G.save;
        expect(is_milestone(5) && is_milestone(10) && is_milestone(20) && is_milestone(100) && !is_milestone(15) &&
               !is_milestone(4) && !is_milestone(SM_TYPES) && !is_milestone(0), "milestones are 5, 10, 20... but not the last kind");
        go(&G, SC_RADAR); fx_start(&G, FX_NONE);
        memset(G.save.places, 0, sizeof G.save.places);
        bg_clear(); for (int k = 0; k < 8; ++k) bg_add(holder(0x550000U + (uint32_t)k * 999U + (uint32_t)sizeof "mile radar", SM_FRIDGET + k), SM_FRIDGET + k, SM_RADIO_BLE, -80);
        wait_target(400000, "mile radar");
        if (targets_live())
        {
            const int last = G.spot[G.target].type;
            int got = 0;
            for (int t = 0; t < SM_TYPES; ++t) { G.save.count[t] = 0U; memset(&G.save.slots[t], 0, sizeof G.save.slots[t]); if ((t != last) && (got < 19)) { G.save.count[t] = 1U; G.save.slots[t].no = 1U; G.save.slots[t].type = (uint8_t)t; got++; } }
            G.save.cheered = 0U;
            const uint32_t id = G.target_id; const int radio = G.spot[G.target].radio;
            for (int i = 0; i < 10; ++i) { sight(id, last, radio, -40); tick(200, "mile"); }
            press(SM_BTN_A, "mile enc");
            for (int i = 0; i < 1200 && G.enc_phase != PH_MASH && G.screen == SC_ENCOUNTER; ++i) { sm_motion(&G, 0.0f); tick(50, "mile enc"); }
            for (int i = 0; i < 80 && G.screen == SC_ENCOUNTER; ++i) { press(SM_BTN_A, "mile mash"); tick(60, "mile mash"); }
            expect(G.screen == SC_CAUGHT && G.enc_mile == 20U && !G.enc_all, "the 20th kind is a milestone");
            tick(1600, "mile caught");
            press(SM_BTN_A, "mile");
            expect(G.screen == SC_DONE && G.done_mile == 20U && G.led_fx == FX_MILE && G.save.cheered == 0U, "the milestone congratulations plays");
            tick(2300, "mile"); dump("32_milestone");
            press(SM_BTN_A, "mile"); expect(G.screen == SC_DONE, "a milestone holds a moment");
            tick(400, "mile");
            press(SM_BTN_A, "mile"); expect(G.screen == SC_RADAR && G.led_fx == FX_NONE && G.done_mile == 0U, "A after a milestone goes back to the radar");
            /* catching another of a kind you have isn't a milestone */
            G.save.count[last] = 1U;
            expect(kinds_caught(&G) == 20, "20 kinds");
        }
        else expect(0, "beast for the milestone test");
        G.save = keep;
        go(&G, SC_RADAR); fx_start(&G, FX_NONE);
    }

    /* ---------------- 0.4.0: an older save carries over ---------------- */
    {
        static sm_save_v2_t v2; memset(&v2, 0, sizeof v2);
        v2.magic = SM_MAGIC; v2.version = 2U; v2.sound = 1U; v2.total = 7U; v2.kept = 0;
        v2.count[SM_ZIGGLET] = 3U; v2.count[SM_ROUTLET] = 2U; v2.seen[SM_ZIGGLET >> 3] = (uint8_t)(1U << (SM_ZIGGLET & 7));
        v2.ids_count = 2U; v2.ids_head = 2U; v2.ids[0] = 111U; v2.ids[1] = 222U; v2.salt = 99U;
        v2.check = sm_hash((const uint8_t *)&v2, (int)((const uint8_t *)&v2.check - (const uint8_t *)&v2), 0x5EEDU);
        static sm_save_t got;
        expect(sm_save_load(&v2, sizeof v2, &got), "a 0.3.9 save loads");
        expect(got.version == SM_VERSION && got.total == 7U && got.count[SM_ZIGGLET] == 3U && got.count[SM_ROUTLET] == 2U &&
               got.ids[1] == 222U && got.salt == 99U && got.slots[SM_ZIGGLET].no != 0U && got.slots[SM_ROUTLET].no != 0U && got.slots[SM_NETTLE].no == 0U && got.grow_at == 0U,
               "a 0.3.9 save keeps its beasts and counts");
        expect(got.count[SM_SNAPPER] == 0U && (got.seen[SM_ZIGGLET >> 3] & (1U << (SM_ZIGGLET & 7))), "kinds keep their numbers");
        v2.total = 8U;
        expect(!sm_save_load(&v2, sizeof v2, &got), "a changed 0.3.9 save is caught");
        expect(!sm_save_load(&v2, 100U, &got), "a short save is refused");
        static sm_save_v3_t v3; memset(&v3, 0, sizeof v3);
        v3.magic = SM_MAGIC; v3.version = 3U; v3.sound = 1U; v3.total = 9U; v3.kept = 1U; v3.kept_head = 1U; v3.beasts[0].type = SM_SNAPPER; v3.beasts[0].no = 3U; v3.beasts[0].level = 22U;
        v3.count[SM_SNAPPER] = 4U; v3.count[SM_ROUTLET] = 5U; v3.seen[SM_SNAPPER >> 3] = (uint8_t)(1U << (SM_SNAPPER & 7));
        v3.ids_count = 1U; v3.ids_head = 1U; v3.ids[0] = 333U; v3.salt = 77U; v3.buddy = 3U; v3.buddy_steps = 420U; v3.steps = 12345U;
        v3.check = sm_hash((const uint8_t *)&v3, (int)((const uint8_t *)&v3.check - (const uint8_t *)&v3), 0x5EEDU);
        expect(sm_save_load(&v3, sizeof v3, &got), "a 0.4.9 save loads");
        expect(got.version == SM_VERSION && got.total == 9U && got.count[SM_SNAPPER] == 4U && got.count[SM_ROUTLET] == 5U &&
               got.count[SM_TOWERBY] == 0U && got.ids[0] == 333U && got.salt == 77U && got.slots[SM_ROUTLET].grown == 1U && got.grow_at == 0U && got.cheered == 0U &&
               (got.seen[SM_SNAPPER >> 3] & (1U << (SM_SNAPPER & 7))), "a 0.4.9 save keeps its beasts and counts");
        v3.total = 10U;
        expect(!sm_save_load(&v3, sizeof v3, &got), "a changed 0.4.9 save is caught");
        static sm_save_t cur; cur = G.save; sm_save_seal(&cur);
        expect(sm_save_load(&cur, sizeof cur, &got) && got.total == G.save.total, "a 0.5.0 save loads");
    }

    /* ---------------- save ---------------- */
    sm_save_t s = G.save;
    sm_save_seal(&s);
    expect(sm_save_valid(&s), "sealed save is valid");
    s.count[0]++;
    expect(!sm_save_valid(&s), "changed save is caught");
    sm_save_seal(&s);
    sm_game_t *g2 = malloc(sizeof *g2);
    sm_init(g2, &s, 1, 5000);
    expect(g2->save.count[0] == s.count[0] && kept_count(g2) == kept_count(&G) && place_find(g2, routerA) != NULL, "save loads back, places too");
    sm_save_t junk; memset(&junk, 0x5A, sizeof junk);
    sm_init(g2, &junk, 1, 5000);
    expect(g2->save.total == 0 && g2->save.sound == 1, "junk save gives a fresh game");
    /* lots of sightings: no crash, the spot table recycles */
    sm_init(g2, NULL, 9, 0);
    for (uint32_t i = 1; i < 20000; ++i)
    {
        sm_sighting_t z = {i * 2654435761U | 1U, (uint8_t)(i % SM_TYPES), (uint8_t)(i % 3), 1, (int8_t)(-40 - (int)(i % 60))};
        sm_sight(g2, &z);
        if (i % 20 == 0) sm_tick(g2, i * 50);
        if (i % 997 == 0) sm_button(g2, (uint8_t)(i % 6));
    }
    free(g2);
    printf("sizeof save %zu, game %zu, frames %ld\n", sizeof(sm_save_t), sizeof(sm_game_t), frames);
    /* levels: rarity sets the start, signal, steadiness and speed add up to 10 each */
    {
        int per[SM_RARITIES] = {0};
        for (int t = 0; t < SM_TYPES; ++t) per[s_types[t].rarity]++;
        printf("tiers: %d common, %d uncommon, %d rare, %d epic, %d legend\n", per[0], per[1], per[2], per[3], per[4]);
        for (int r = 0; r < SM_RARITIES; ++r) expect(per[r] > 0, "every tier has beasts");
        expect(s_types[SM_GOTCHU].rarity == SM_LEGEND && s_types[SM_FLIPPO].rarity == SM_EPIC, "epic and legend kinds");
        expect(holds_beast(&G, 12345U, SM_FLIPPO), "epic kinds always hold a beast");
        for (int r = 0; r < SM_RARITIES; ++r)
        {
            int t = 0; while (s_types[t].rarity != r) t++;
            G.spot[0].used = true; G.spot[0].id = 777U; G.spot[0].type = (uint8_t)t;
            G.enc_type = (uint8_t)t; G.enc_id = 777U; G.enc_rarity = (uint8_t)r;
            /* best: right next to it, never nervous, done at once, bar full in a second */
            G.enc_rssi = -90.0f; G.spot[0].ema = -30.0f; G.enc_dev_sum = 0.0f; G.enc_dev_s = 5.0f; G.enc_spook_peak = 0.0f; G.enc_phase_ms = G.now - 1000U;
            score_catch(&G); const unsigned best = G.enc_level;
            /* worst: barely heard, slow and nervous, filled at the last moment */
            G.enc_rssi = G.spot[0].ema = (float)s_types[t].catch_rssi; G.enc_dev_sum = 50.0f; G.enc_dev_s = 5.0f; G.enc_spook_peak = 0.9f; G.enc_phase_ms = G.now - s_mash_ms[r];
            score_catch(&G); const unsigned worst = G.enc_level;
            /* in between */
            G.enc_rssi = G.spot[0].ema = ((float)s_types[t].catch_rssi - 40.0f) / 2.0f; G.enc_dev_sum = 2.5f; G.enc_dev_s = 5.0f; G.enc_spook_peak = 0.5f; G.enc_phase_ms = G.now - (uint32_t)(s_mash_ms[r] * 0.7f);
            score_catch(&G); const unsigned mid = G.enc_level;
            printf("%-8s levels: worst %u, middling %u, best %u\n", s_rarity_name[r], worst, mid, best);
            expect(worst == s_level_base[r] && best == s_level_base[r] + 30U && mid > worst && mid < best, "level range");
        }
        G.spot[0].used = false;
    }
    if (led_mixed) { printf("FAIL lights differ on %ld of %ld frames\n", led_mixed, led_frames); fails++; }
    else printf("lights match on all %ld frames checked\n", led_frames);
    if (border_hits) { printf("FAIL drawn into the border gap %d times (screens mask %x)\n", border_hits, border_screens); fails++; }
    else printf("border gap clear on every frame\n");
    /* 0.5.3 final checks: closing and opening again can't skip a wait or bring back one that got away */
    {
        static sm_game_t T;
        static sm_carry_t C;
        sm_init(&T, NULL, 7U, 1000U);
        const uint32_t first_wait = T.next_ms;
        expect((first_wait - 1000U) == 10000U || (first_wait - 1000U) == 15000U || (first_wait - 1000U) == 18000U, "first buddy waits 10, 15 or 18 s after the radar is reached");
        T.now = 5000U;
        T.next_ms = 5000U + 150000U;   /* as if one just got away: 2.5 min to the next */
        sm_sighting_t sg = {0xABCDEF01U, SM_ROUTLET, SM_RADIO_WIFI, 6, -50};
        sm_sight(&T, &sg);
        int si = -1;
        for (int i = 0; i < SM_SPOTS; ++i) if (T.spot[i].used && T.spot[i].id == sg.id) si = i;
        expect(si >= 0, "sighting stored");
        if (si >= 0) T.spot[si].retry_ms = 5000U + 120000U;
        sm_carry_out(&T, &C);
        sm_init(&T, NULL, 9U, 9000U);              /* opened again 4 s later */
        sm_carry_in(&T, &C);
        expect(T.next_ms == 155000U, "reopening keeps the wait for the next beast");
        sm_sight(&T, &sg);
        si = -1;
        for (int i = 0; i < SM_SPOTS; ++i) if (T.spot[i].used && T.spot[i].id == sg.id) si = i;
        expect(si >= 0 && T.spot[si].retry_ms == 125000U, "one that got away still rests after reopening");
        /* a short wait is never made longer, and a jumped clock can't make it endless */
        sm_carry_t C2; memset(&C2, 0, sizeof C2); C2.next_ms = 9000U + 5000000U;
        sm_init(&T, NULL, 3U, 9000U);
        sm_carry_in(&T, &C2);
        expect(T.next_ms <= 9000U + SM_GAP_MAX, "carried wait is capped");
        /* closing in the middle of a catch counts as it getting away */
        sm_init(&T, NULL, 5U, 20000U);
        T.screen = SC_ENCOUNTER; T.enc_id = 0x12345678U; T.next_ms = 20000U;
        sm_carry_out(&T, &C);
        expect((int32_t)(C.next_ms - (20000U + SM_GAP_MIN)) >= 0, "quitting mid-catch still waits");
        int found = 0;
        for (int k = 0; k < SM_AWAY; ++k) if (C.away_id[k] == 0x12345678U && C.away_until[k] == 20000U + SM_RETRY_MS) found = 1;
        expect(found, "quitting mid-catch puts it to rest");
        /* one count per real press while mashing */
        sm_init(&T, NULL, 11U, 30000U);
        T.screen = SC_ENCOUNTER; T.enc_phase = PH_MASH; T.enc_rarity = SM_COMMON; T.enc_meter = 10.0f; T.enc_presses = 0;
        sm_button(&T, SM_BTN_A); sm_button(&T, SM_BTN_A);
        expect(T.enc_presses == 1, "two presses in the same moment count once");
        T.now += 40U; sm_button(&T, SM_BTN_A);
        expect(T.enc_presses == 2U, "a press a tick later counts");
    }
    {
        int bad = 0;
        for (int t = 0; t < SM_TYPES; ++t)
            for (int f = 0; f < 3; ++f)
            {
                /* unpack in a jumbled order so the kept frame is also tested */
                const int ft = (t * 7 + f * 37) % SM_TYPES;
                const uint32_t *b, *s;
                spr_frame_((uint8_t)ft, f, &b, &s);
                if (memcmp(b, full_sprite[ft][f], 128) || memcmp(s, full_shape[ft][f], 128)) ++bad;
                spr_frame_((uint8_t)ft, f, &b, &s);
                if (memcmp(b, full_sprite[ft][f], 128) || memcmp(s, full_shape[ft][f], 128)) ++bad;
            }
        printf("packed art matches the original for all %d frames: %s\n", SM_TYPES * 3, bad ? "NO" : "yes");
        if (bad) ++fails;
    }
    printf(fails ? "%d FAILED\n" : "ALL OK\n", fails);
    return fails != 0;
}
