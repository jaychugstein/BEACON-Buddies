// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jay Chugstein
//
// The game: the radar, catching, the index and the save. No POOM hardware here, so the
// same code runs on the POOM and on the browser test page. No C library either (it's built bare
// for the browser), so it has its own little string and number helpers.

#include "sigmon_core.h"
#include "sigmon_font.h"
#include "sigmon_sprites.h"

#define SM_MAGIC (0x534D4F4EU)   /* "SMON" */
#define SM_VERSION (6U)   /* 6: buddies grow by surprise, no steps (0.8.0). 5: one slot per kind, with scores (0.7.0). 4: room for 128 kinds (0.5.0). 3 had room for 64, 2 for 50. */

/* how far away something can be and still be heard on the radar */
#define SM_FLOOR_WIFI (-92.0f)
#define SM_FLOOR_BLE (-98.0f)
#define SM_FLOOR_ZB (-95.0f)
#define SM_STALE_MS (25000U)       /* a signal not heard for this long has gone */
#define SM_LOST_MS (45000U)        /* the beast you're after slips away if it isn't heard for this long */
#define SM_RETRY_MS (120000U)      /* one that got away can turn up again after this */
#define SM_BANNER_MS (2600U)
/* one beast at a time: the first turns up soon after you start, then each one after a catch or a
   miss takes one to three minutes */
#define SM_FIRST_MIN (20000U)
#define SM_FIRST_MAX (40000U)
#define SM_GAP_MIN (60000U)
#define SM_GAP_MAX (180000U)
/* one that wandered off without ever being met wasn't your fault: the next comes sooner */
#define SM_MISS_MIN (30000U)
#define SM_MISS_MAX (75000U)
/* a new player's first few catches: any gadget will do, and a miss is soon forgotten */
#define SM_WARMUP (3U)
/* it gets curious: the longer it waits, the less close you have to get, up to this much (so one inside
   a house can still be caught from the sidewalk) */
#define SM_CURIOUS_DB (10.0f)
/* places run dry: this many catches near one router, then it's quiet until this many more catches */
#define SM_PLACE_MAX (3U)
#define SM_PLACE_REST (10U)
#define SM_PLACE_NEAR (-75.0f)     /* a router this strong counts as where you are */
#define SM_PLACE_SAME (8.0f)       /* routers this close in strength to the strongest count as the same place */
/* Steadiness: what the app reports from the motion chip (0 = dead still). Every hand and every chip
   is a little different, so while you hunt the game learns how still you are when you're simply
   holding the POOM (about 2 to 5), and measures you against that. Over your own line the buddy gets
   scared, and rarer ones have a stricter line. A JOLT scares it off at once. */
#define SM_HAND_START (4.0f)       /* until it knows you */
#define SM_HAND_MIN (2.5f)         /* however still you are, the line never gets tighter than this makes it... */
#define SM_HAND_MAX (5.5f)         /* ...and shaking on purpose while you hunt can't loosen it past this */
#define SM_HAND_CALM (9.0f)        /* a second that moves more than this isn't somebody just holding it */
#define SM_JOLT (40.0f)
#define SM_SETTLE_MS (700U)        /* the press that started it doesn't count as moving */
#define SM_REVEAL_MS (1600U)       /* "A WILD ...!" */
/* the lights: not asked yet, off (which also stops the screen flashing), or how bright */
enum { LT_ASK = 0, LT_OFF, LT_LOW, LT_MEDIUM, LT_HIGH, LT_KINDS };
/* every so many catches, one of your buddies (any that isn't mega yet) grows by surprise */
#define SM_GROW_MIN (8U)
#define SM_GROW_MAX (12U)
#define SM_GROW_QUIET_MS (8000U)   /* it waits for this long a quiet moment on the radar */

enum { SC_TITLE = 0, SC_HELP, SC_RADAR, SC_MENU, SC_ENCOUNTER, SC_CAUGHT, SC_EVOLVE, SC_FLED, SC_INDEX, SC_NAME, SC_LEARN, SC_DONE, SC_SWAP, SC_SURE, SC_ASK };
enum { PH_SENSE = 0, PH_ANALYZE, PH_INTRO, PH_MASH };
enum { FX_NONE = 0, FX_NEARBY, FX_NEWKIND, FX_RARE, FX_CAUGHT, FX_FLED, FX_EVOLVE, FX_LOCKED, FX_REVEAL, FX_DONE, FX_MILE };

typedef struct
{
    const char *name;
    const char *hint;       /* what it is, as its signal says */
    uint8_t rarity;
    uint8_t radio;          /* where it's usually heard */
    int8_t catch_rssi;      /* this strong (or stronger) and it can be caught */
} sm_type_info_t;

#define W SM_RADIO_WIFI
#define BT SM_RADIO_BLE
#define C_ SM_COMMON
#define U_ SM_UNCOMMON
#define R_ SM_RARE
#define E_ SM_EPIC
#define L_ SM_LEGEND
static const sm_type_info_t s_types[SM_TYPES] = {
    {"ROUTLET", "WI-FI ROUTERS", C_, W, -62},
    {"BELLHOP", "BELL WI-FI", C_, W, -62},
    {"RODGIE", "ROGERS WI-FI", C_, W, -62},
    {"TELLUX", "TELUS WI-FI", C_, W, -62},
    {"LINKLE", "TP-LINK AND LINKSYS ROUTERS", C_, W, -62},
    {"NETTLE", "NETGEAR ROUTERS", C_, W, -62},
    {"PEBBLE", "EERO MESH ROUTERS", U_, W, -62},
    {"ECHOWL", "WI-FI EXTENDERS AND MESH SPOTS", U_, W, -62},
    {"HOTPUP", "PHONE HOTSPOTS", U_, W, -64},
    {"GAPEY", "OPEN WI-FI WITH NO PASSWORD", U_, W, -62},
    {"SHYFI", "WI-FI THAT HIDES ITS NAME", U_, W, -64},
    {"INKLET", "PRINTERS", U_, W, -64},
    {"TELLYVIS", "SMART TVS", U_, W, -64},
    {"ROOKOO", "ROKU STREAMERS", U_, W, -64},
    {"VROOMY", "CARS", R_, W, -64},
    {"RINGLET", "RING DOORBELLS AND CAMERAS", U_, W, -66},
    {"PEEKABOO", "HOME CAMERAS (WYZE, ARLO...)", R_, W, -66},
    {"PEDALO", "PELOTON BIKES", R_, W, -66},
    {"SHAPESY", "PLAYSTATIONS", R_, W, -66},
    {"SWITCHY", "NINTENDO CONSOLES", R_, W, -66},
    {"BOOMBO", "SONOS SPEAKERS", U_, W, -64},
    {"CLINGO", "GADGETS ON SOMEONE'S WI-FI", C_, W, -66},
    {"SNIFFLE", "PHONES LOOKING FOR WI-FI", C_, W, -66},
    {"PEEPER", "LICENSE PLATE CAMERAS", E_, W, -72},
    {"HACKLE", "WI-FI PINEAPPLES", L_, W, -68},
    {"GOTCHU", "PWNAGOTCHIS", L_, W, -68},
    {"BUZZBY", "IPHONES, IPADS, APPLE WATCHES", C_, BT, -68},
    {"BUDDLE", "AIRPODS AND BEATS", U_, BT, -68},
    {"TAGLING", "AIRTAGS AND OTHER TRACKERS", U_, BT, -70},
    {"BEEKON", "STORE BEACONS", R_, BT, -70},
    {"DROIDLE", "GOOGLE GADGETS", C_, BT, -68},
    {"GALAXO", "SAMSUNG GADGETS", C_, BT, -68},
    {"TAGWAG", "SAMSUNG SMARTTAGS", U_, BT, -70},
    {"TILEBUG", "TILE TRACKERS", U_, BT, -70},
    {"GARMOOSE", "GARMIN GADGETS", U_, BT, -70},
    {"FITLING", "FITBITS", U_, BT, -70},
    {"TICKLET", "SMARTWATCHES", U_, BT, -70},
    {"LAPLET", "LAPTOPS", U_, BT, -68},
    {"PADDLER", "GAMEPADS", R_, BT, -70},
    {"CLICKIT", "INPUT GADGETS", U_, BT, -70},
    {"WOOFLE", "BLUETOOTH SPEAKERS", U_, BT, -68},
    {"PODLING", "EARBUDS", U_, BT, -68},
    {"EMBERLY", "AMAZON GADGETS", U_, BT, -68},
    {"VOLTSY", "TESLAS", R_, BT, -68},
    {"SPECKS", "META SMART GLASSES", E_, BT, -70},
    {"FLIPPO", "FLIPPER ZEROS", E_, BT, -72},
    {"WHIRLY", "DRONES (REMOTE ID)", E_, BT, -74},
    {"SHIELDY", "POLICE BODY CAMERAS", L_, BT, -72},
    {"BLIPPET", "MYSTERY BLUETOOTH GADGETS", C_, BT, -68},
    {"ZIGGLET", "SMART HOMES (ZIGBEE)", R_, SM_RADIO_ZB, -66},
    {"EARSHOT", "GUNSHOT SENSORS", L_, W, -72},
    {"GAZEBO", "SECURITY CAMERAS", R_, W, -66},
    {"HICCUP", "HC BLUETOOTH BOARDS", R_, BT, -70},
    {"ESPY", "DIY ESP BOARDS", R_, W, -66},
    {"SOCKIT", "SMART PLUGS AND SWITCHES", U_, W, -64},
    {"SNAPPER", "GOPROS AND DJI CAMERAS", R_, W, -66},
    /* added in 0.5.0: one for each kind of product a signal can prove */
    {"TOWERBY", "DESKTOP COMPUTERS", R_, BT, -70},
    {"SLABBIT", "TABLETS", U_, BT, -70},
    {"DIALO", "PHONES (NOT APPLE)", U_, BT, -68},
    {"CONSOLLY", "GAME CONSOLES", R_, BT, -70},
    {"BARRUMBLE", "SOUNDBARS", U_, BT, -68},
    {"CUPPLE", "HEADPHONES AND HEADSETS", U_, BT, -68},
    {"HUMBUG", "BOSE AND JBL SOUND GEAR", U_, BT, -68},
    {"AMPY", "HOME AUDIO AND VIDEO BOXES", R_, BT, -70},
    {"GAWKY", "MONITORS AND SCREENS", R_, BT, -70},
    {"BEAMSY", "PROJECTORS", E_, BT, -72},
    {"STREEMO", "TV STREAMING GEAR", U_, W, -64},
    {"FRIDGET", "FRIDGES AND FREEZERS", E_, BT, -72},
    {"OVENNA", "OVENS", E_, BT, -72},
    {"ZAPPO", "MICROWAVES", E_, BT, -72},
    {"SUDSY", "WASHING MACHINES", E_, BT, -72},
    {"TUMBLY", "CLOTHES DRYERS", E_, BT, -72},
    {"PERKY", "COFFEE MAKERS", E_, BT, -72},
    {"KETTLEBY", "SMALL APPLIANCES", E_, BT, -72},
    {"DUSTBUN", "VACUUM CLEANERS", R_, BT, -70},
    {"SWEEPLE", "ROBOT VACUUMS", R_, BT, -70},
    {"BULBEE", "SMART LIGHTS", U_, BT, -70},
    {"THERMOTH", "THERMOSTATS", R_, BT, -70},
    {"HEATHER", "HEATERS AND BOILERS", E_, BT, -72},
    {"CHILLY", "AIR CONDITIONERS", E_, BT, -72},
    {"DAMPLE", "HUMIDIFIERS", E_, BT, -72},
    {"BREEZLE", "FANS", R_, BT, -70},
    {"LOCKJAW", "SMART LOCKS", R_, BT, -70},
    {"GARAGOO", "GARAGE DOORS AND GATES", E_, BT, -72},
    {"BLINDY", "BLINDS AND CURTAINS", E_, BT, -72},
    {"JUICY", "POWER BANKS", R_, BT, -70},
    {"SMOGGLE", "SMOKE AND GAS ALARMS", R_, BT, -70},
    {"DRIPPET", "LEAK SENSORS", R_, BT, -70},
    {"TATTLER", "MOTION AND DOOR SENSORS", U_, BT, -70},
    {"WEATHERBY", "WEATHER AND AIR SENSORS", U_, BT, -70},
    {"FLIPSY", "LIGHT SWITCHES AND BUTTONS", R_, BT, -70},
    {"PRICKLE", "STORE PRICE TAGS AND SIGNS", R_, BT, -70},
    {"ZOOMLET", "SCOOTERS AND MOTORBIKES", R_, BT, -70},
    {"BIGRIG", "TRUCKS, BUSES AND RVS", E_, BT, -72},
    {"SPOKEY", "BIKE SENSORS", R_, BT, -70},
    {"STRIDO", "STEP SENSORS", E_, BT, -72},
    {"THUMPY", "HEART RATE STRAPS", R_, BT, -70},
    {"GOGGLY", "SNAP SPECTACLES", L_, BT, -72},
    {"CLACKER", "KEYBOARDS", U_, BT, -70},
    {"SQUEAKS", "MICE AND TOUCHPADS", U_, BT, -70},
    {"REMMY", "REMOTE CONTROLS", U_, BT, -70},
    /* added in 0.5.1 */
    {"BLINKPAD", "XBOX CONTROLLERS", E_, BT, -70},
    /* added in 0.5.3 */
    {"RASPBY", "RASPBERRY PI COMPUTERS", R_, W, -68},
    {"TOCKY", "CLOCKS", R_, BT, -70},
    {"SQUINTY", "SMART GLASSES", E_, BT, -72},
    {"BARKODE", "BARCODE SCANNERS", R_, BT, -70},
    {"PLAYPUP", "MEDIA PLAYERS", R_, BT, -70},
    {"HOLLER", "MICROPHONES, ALARMS AND BELLS", R_, BT, -70},
    {"WAYPUP", "GPS PODS", E_, BT, -72},
    {"TORKY", "SMART WORKSHOP TOOLS", E_, BT, -72},
    {"SKYWHALE", "AIRCRAFT", L_, BT, -72},
};
#undef W
#undef BT
#undef C_
#undef U_
#undef R_
#undef E_
#undef L_

/* the sprites and the list of kinds must match (an enum can't be checked with #if) */
typedef char sm_sprites_match[(SM_SPRITE_TYPES == SM_TYPES) ? 1 : -1];
typedef char sm_save_room[(SM_TYPES <= SM_SAVE_KINDS) ? 1 : -1];

static const char *const s_rarity_name[SM_RARITIES] = {"COMMON", "UNCOMMON", "RARE", "EPIC", "LEGEND"};
/* the catch, slower and harder the rarer it is.
   sense: stay still this long (in all) while it works out something is there.
   analyze: then stay still this long while it works out what it is.
   skittish: how fast moving makes it nervous.
   mash: how much a press adds, how fast it slips back (a second), how long you get. */
static const uint16_t s_sense_ms[SM_RARITIES] = {10000U, 12000U, 14000U, 17000U, 20000U};
static const uint16_t s_analyze_ms[SM_RARITIES] = {3000U, 3500U, 4000U, 5000U, 6000U};
/* how far over your own stillness counts as moving: rarer ones notice more */
static const float s_calm_times[SM_RARITIES] = {2.1f, 1.8f, 1.55f, 1.35f, 1.2f};
static const float s_skittish[SM_RARITIES] = {0.8f, 1.0f, 1.2f, 1.4f, 1.6f};
static const float s_press_add[SM_RARITIES] = {6.0f, 5.0f, 4.0f, 3.5f, 3.0f};
static const float s_drain[SM_RARITIES] = {6.0f, 7.0f, 8.0f, 8.5f, 9.0f};
static const uint16_t s_mash_ms[SM_RARITIES] = {10000U, 12000U, 14000U, 16000U, 18000U};
/* each rarity's colour on the lights: green, blue, purple, orange, gold */
static const uint8_t s_rarity_rgb[SM_RARITIES][3] = {{0, 255, 70}, {0, 110, 255}, {170, 0, 255}, {255, 90, 0}, {255, 190, 0}};
/* which beast turns up: rarer ones and new kinds are more likely when they're around */
/* a catch's level starts here, then signal, steadiness and speed add up to 10 each (max 50) */
static const uint8_t s_level_base[SM_RARITIES] = {1U, 5U, 10U, 15U, 20U};
#define SM_LEVEL_MAX (50U)
#define SM_LEVEL_BITS (0x3FU)   /* level keeps its level here, and the radio it was caught on above */
#define SM_LEVEL_CLOSE (-40.0f)   /* this strong or stronger: full signal points */
#define SM_TABLE_PTS (5U)         /* the most steady points for a catch made lying on something */
#define SM_LEVEL_FAST (0.4f)      /* filled the bar in this share of the time or less: full speed points */
/* how long a beast waits for you once it's turned up, before it wanders off: rarer ones are
   more impatient. It gets restless near the end (the last quarter, at least 10 seconds). */
static const uint32_t s_patience_ms[SM_RARITIES] = {120000U, 100000U, 80000U, 65000U, 50000U};   /* long enough to walk up to even a legend */
#define SM_RESTLESS_MIN_MS (10000U)
/* warmer / colder: dB change over 1.5 s (smoothed) to say it, to stop saying it, and how long a word stays */
#define SM_WARM_ON (2.0f)
#define SM_WARM_OFF (0.6f)
#define SM_WARM_HOLD_MS (2000U)
/* the radar pulse when nothing is about yet */
#define SM_IDLE_PULSE_MS (2400U)
static const uint8_t s_pick_weight[SM_RARITIES] = {2U, 4U, 9U, 15U, 20U};


/* ------------------------------------------------------------------ */
/* little helpers (no C library)                                       */
/* ------------------------------------------------------------------ */

static void sm_zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
    {
        *b++ = 0U;
    }
}

static void sm_copy(void *d, const void *s, uint32_t n)
{
    uint8_t *o = (uint8_t *)d;
    const uint8_t *i = (const uint8_t *)s;
    while (n--)
    {
        *o++ = *i++;
    }
}

static int sm_len(const char *s)
{
    int n = 0;
    while (s[n] != '\0')
    {
        n++;
    }
    return n;
}

/* appends text to a buffer of size cap; returns the new length */
static int sm_cat(char *buf, int cap, int at, const char *s)
{
    while ((*s != '\0') && (at < cap - 1))
    {
        buf[at++] = *s++;
    }
    buf[at] = '\0';
    return at;
}

static int sm_cat_int(char *buf, int cap, int at, int v)
{
    char t[12];
    int n = 0;
    bool neg = v < 0;
    unsigned u = neg ? (unsigned)(-v) : (unsigned)v;
    do
    {
        t[n++] = (char)('0' + (u % 10U));
        u /= 10U;
    } while ((u > 0U) && (n < 11));
    if (neg && (at < cap - 1))
    {
        buf[at++] = '-';
    }
    while ((n > 0) && (at < cap - 1))
    {
        buf[at++] = t[--n];
    }
    buf[at] = '\0';
    return at;
}

static float sm_clampf(float v, float lo, float hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

uint32_t sm_hash(const uint8_t *data, int len, uint32_t salt)
{
    uint32_t h = 2166136261U ^ salt;
    for (int i = 0; i < len; ++i)
    {
        h = (h ^ data[i]) * 16777619U;
    }
    return (h == 0U) ? 1U : h;
}

/* sine of a = 0..63 (one turn), times 127 */
static const int8_t s_sin64[64] = {
    0, 12, 25, 37, 49, 60, 71, 81, 90, 98, 106, 112, 117, 122, 125, 126,
    127, 126, 125, 122, 117, 112, 106, 98, 90, 81, 71, 60, 49, 37, 25, 12,
    0, -12, -25, -37, -49, -60, -71, -81, -90, -98, -106, -112, -117, -122, -125, -126,
    -127, -126, -125, -122, -117, -112, -106, -98, -90, -81, -71, -60, -49, -37, -25, -12};
static int sm_sin(int a) { return s_sin64[a & 63]; }
static int sm_cos(int a) { return s_sin64[(a + 16) & 63]; }

const char *sm_type_name(uint8_t type)
{
    return (type < SM_TYPES) ? s_types[type].name : "?";
}

/* ------------------------------------------------------------------ */
/* drawing                                                             */
/* ------------------------------------------------------------------ */

enum { C_BLACK = 0, C_WHITE = 1, C_INVERT = 2 };

/* while a ring is drawn round a beast, it stays a pixel away from what was there before it */
static uint8_t s_under[SM_W * SM_H / 8];
static bool s_apart = false;

static bool lit_under(int x, int y)
{
    if ((x < 0) || (x >= SM_W) || (y < 0) || (y >= SM_H))
    {
        return false;
    }
    return ((s_under[(y >> 3) * SM_W + x] >> (y & 7)) & 1U) != 0U;
}

static bool near_under(int x, int y)
{
    for (int dy = -1; dy <= 1; ++dy)
    {
        for (int dx = -1; dx <= 1; ++dx)
        {
            if (lit_under(x + dx, y + dy))
            {
                return true;
            }
        }
    }
    return false;
}

static void apart_begin(const sm_game_t *g)
{
    sm_copy(s_under, g->fb, sizeof(s_under));
    s_apart = true;
}

static void apart_end(void)
{
    s_apart = false;
}

static void px(sm_game_t *g, int x, int y, int c)
{
    if ((x < 0) || (x >= SM_W) || (y < 0) || (y >= SM_H))
    {
        return;
    }
    if (s_apart && (c == C_WHITE) && near_under(x, y))
    {
        return;
    }
    uint8_t *b = &g->fb[(y >> 3) * SM_W + x];
    const uint8_t bit = (uint8_t)(1U << (y & 7));
    if (c == C_WHITE)
    {
        *b |= bit;
    }
    else if (c == C_BLACK)
    {
        *b &= (uint8_t)~bit;
    }
    else
    {
        *b ^= bit;
    }
}

static void hline(sm_game_t *g, int x, int y, int w, int c)
{
    for (int i = 0; i < w; ++i)
    {
        px(g, x + i, y, c);
    }
}

static void vline(sm_game_t *g, int x, int y, int h, int c)
{
    for (int i = 0; i < h; ++i)
    {
        px(g, x, y + i, c);
    }
}

static void rect(sm_game_t *g, int x, int y, int w, int h, int c)
{
    hline(g, x, y, w, c);
    hline(g, x, y + h - 1, w, c);
    vline(g, x, y + 1, h - 2, c);
    vline(g, x + w - 1, y + 1, h - 2, c);
}

static void fill(sm_game_t *g, int x, int y, int w, int h, int c)
{
    for (int j = 0; j < h; ++j)
    {
        hline(g, x, y + j, w, c);
    }
}


/* a circle; dotted draws every other point */
static void circle(sm_game_t *g, int cx, int cy, int r, int c, bool dotted)
{
    int x = r, y = 0, err = 1 - r, n = 0;
    while (x >= y)
    {
        if (!dotted || ((n++ & 1) == 0))
        {
            px(g, cx + x, cy + y, c);
            px(g, cx - x, cy + y, c);
            px(g, cx + x, cy - y, c);
            px(g, cx - x, cy - y, c);
            px(g, cx + y, cy + x, c);
            px(g, cx - y, cy + x, c);
            px(g, cx + y, cy - x, c);
            px(g, cx - y, cy - x, c);
        }
        y++;
        if (err < 0)
        {
            err += 2 * y + 1;
        }
        else
        {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

/* the frame every screen sits in (nothing else comes within a pixel of it) */
static void frame_border(sm_game_t *g)
{
    rect(g, 0, 0, SM_W, SM_H, C_WHITE);
}

/* ---- text ---- */

enum { F_SMALL = 0, F_BIG = 1, F_HUGE = 2 };

static int glyph_w(char ch, int font)
{
    const uint8_t c = (uint8_t)ch;
    if (font == F_SMALL)
    {
        return ((c >= 32U) && (c < 128U)) ? sm_font_small[c - 32U][0] : 3;
    }
    return (font == F_HUGE) ? 10 : 5;
}

static int text_w(const char *s, int font)
{
    int w = 0;
    for (; *s != '\0'; ++s)
    {
        w += glyph_w(*s, font) + ((font == F_HUGE) ? 2 : 1);
    }
    return (w > 0) ? (w - ((font == F_HUGE) ? 2 : 1)) : 0;
}

static int text(sm_game_t *g, int x, int y, const char *s, int font, int c)
{
    const int x0 = x;
    for (; *s != '\0'; ++s)
    {
        uint8_t ch = (uint8_t)*s;
        if (font == F_SMALL)
        {
            if ((ch < 32U) || (ch >= 128U))
            {
                ch = '?';
            }
            const uint8_t *gl = sm_font_small[ch - 32U];
            const int w = gl[0];
            for (int r = 0; r < 5; ++r)
            {
                for (int col = 0; col < w; ++col)
                {
                    if ((gl[1 + r] & (0x10U >> col)) != 0U)
                    {
                        px(g, x + col, y + r, c);
                    }
                }
            }
            x += w + 1;
        }
        else
        {
            if ((ch >= 'a') && (ch <= 'z'))
            {
                ch = (uint8_t)(ch - 32U);
            }
            if ((ch < 32U) || (ch > 90U))
            {
                ch = '?';
            }
            const uint8_t *gl = sm_font_big[ch - 32U];
            const int sc = (font == F_HUGE) ? 2 : 1;
            for (int col = 0; col < 5; ++col)
            {
                for (int r = 0; r < 7; ++r)
                {
                    if ((gl[col] & (1U << r)) != 0U)
                    {
                        if (sc == 1)
                        {
                            px(g, x + col, y + r, c);
                        }
                        else
                        {
                            fill(g, x + col * 2, y + r * 2, 2, 2, c);
                        }
                    }
                }
            }
            x += 5 * sc + sc;
        }
    }
    return x - x0;
}

static void text_c(sm_game_t *g, int cx, int y, const char *s, int font, int c)
{
    (void)text(g, cx - text_w(s, font) / 2, y, s, font, c);
}

/* word-wraps small text into lines at most w wide; returns the y after the last line */
/* word-wraps small text into lines w wide; with draw false it only measures. Returns the y
   after the last line */
static int wrap_core(sm_game_t *g, int x, int y, int w, const char *s, int c, bool draw)
{
    char line_buf[40];
    line_buf[0] = '\0';   /* start empty: stack leftovers showed up as stray words */
    int n = 0;
    const char *p = s;
    while (*p != '\0')
    {
        /* next word */
        const char *q = p;
        while ((*q != '\0') && (*q != ' '))
        {
            q++;
        }
        char word[32];
        int wl = 0;
        for (const char *k = p; (k < q) && (wl < 31); ++k)
        {
            word[wl++] = *k;
        }
        word[wl] = '\0';
        char trial[40];
        int tl = 0;
        trial[0] = '\0';
        tl = sm_cat(trial, 40, tl, line_buf);
        if (n > 0)
        {
            tl = sm_cat(trial, 40, tl, " ");
        }
        (void)sm_cat(trial, 40, tl, word);
        if ((n > 0) && (text_w(trial, F_SMALL) > w))
        {
            if (draw)
            {
                (void)text(g, x, y, line_buf, F_SMALL, c);
            }
            y += 7;
            n = sm_cat(line_buf, 40, 0, word);
        }
        else
        {
            n = sm_cat(line_buf, 40, 0, trial);
        }
        p = (*q == ' ') ? q + 1 : q;
        if (n == 0)
        {
            line_buf[0] = '\0';
        }
    }
    if (n > 0)
    {
        if (draw)
            {
                (void)text(g, x, y, line_buf, F_SMALL, c);
            }
        y += 7;
    }
    return y;
}


static int text_wrap(sm_game_t *g, int x, int y, int w, const char *s, int c)
{
    return wrap_core(g, x, y, w, s, c, true);
}

/* word-wrapped small text, centred up and down between rows top and bottom */
static void text_wrap_mid(sm_game_t *g, int x, int top, int bottom, int w, const char *s, int c)
{
    const int h = wrap_core(g, x, 0, w, s, c, false) - 2;   /* 7 a line, less the gap under the last */
    const int y = top + ((bottom - top + 1) - h) / 2;
    (void)text_wrap(g, x, (y > top) ? y : top, w, s, c);
}

/* ---- sprites ---- */

enum { SP_NORMAL = 0, SP_SHADOW };

/* how big a buddy has grown, 1 as caught, 2 big, 3 mega */
static uint8_t stage_of(const sm_beast_t *b)
{
    return (b->grown >= 2U) ? 3U : (uint8_t)(b->grown + 1U);
}

/* animation: 0, 1, 0, 2 at about 4 frames a second, each creature a little out of step */
static int anim_frame(const sm_game_t *g, uint8_t type, int speed_ms)
{
    static const uint8_t seq[4] = {0U, 1U, 0U, 2U};
    return seq[((g->now / (uint32_t)speed_ms) + type) & 3U];
}

/* Every catch looks a little different. The look byte comes from the device's hashed id:
   bits 0-2 the pattern on its body, bits 3-5 nothing, bit 6 which way it faces. */
enum { PAT_NONE = 0, PAT_SPOTS, PAT_STRIPES, PAT_SLANTS, PAT_SPECKLES, PAT_ZIGZAG, PAT_DOTS, PAT_PLAIN2 };

static uint8_t look_of(uint32_t id)
{
    uint32_t h = id * 0x9E3779B1U;
    h ^= h >> 15;
    h *= 0x85EBCA77U;
    h ^= h >> 13;
    return (uint8_t)((h >> 8) & 0x7FU);
}

static bool pattern_on(uint8_t pat, int x, int y)
{
    /* only soft patterns: lines across a body made the small sprites hard to read */
    switch (pat)
    {
        case PAT_SPOTS: return (((x + (((y / 6) & 1) * 4)) % 8) < 2) && ((y % 6) < 2);
        case PAT_SPECKLES:
        {
            uint32_t h = (uint32_t)(x * 73856093) ^ (uint32_t)(y * 19349663);
            h ^= h >> 13;
            h *= 0x5BD1E995U;
            return ((h >> 7) % 9U) == 0U;
        }
        case PAT_DOTS: return ((x % 4) == 1) && ((y % 4) == 1);
        default: return false;
    }
}

/* Unpacks one frame of the packed art into two 32-row bitmaps: the lines and the filled outline.
   The last frame unpacked is kept, so drawing the same frame again costs nothing. */
static uint32_t s_spr_bits[32];
static uint32_t s_spr_shape[32];
static int s_spr_key = -1;

static void spr_unpack_(uint16_t off, uint8_t *px, bool delta)
{
    int i = 0;
    uint32_t p = off;
    while ((i < 1024) && (p < (uint32_t)sizeof(sm_spr_data)))
    {
        const uint8_t b = sm_spr_data[p];
        ++p;
        const uint8_t v = (uint8_t)(b >> 6);
        int len = (int)(b & 63U) + 1;
        while ((len > 0) && (i < 1024))
        {
            px[i] = delta ? (uint8_t)((px[i] + v) % 3U) : v;
            ++i;
            --len;
        }
    }
}

static void spr_frame_(uint8_t type, int fr, const uint32_t **bits, const uint32_t **shape)
{
    if ((fr < 0) || (fr > 2))
    {
        fr = 0;
    }
    const int key = ((int)type * 3) + fr;
    if (key != s_spr_key)
    {
        static uint8_t px[1024];
        spr_unpack_(sm_spr_off[type][0], px, false);
        if (fr > 0)
        {
            spr_unpack_(sm_spr_off[type][fr], px, true);
        }
        for (int r = 0; r < 32; ++r)
        {
            uint32_t lb = 0U;
            uint32_t sb = 0U;
            for (int c = 0; c < 32; ++c)
            {
                const uint8_t v = px[(r * 32) + c];
                const uint32_t bit = 1U << (31U - (uint32_t)c);
                if (v == 2U)
                {
                    lb |= bit;
                }
                if (v != 0U)
                {
                    sb |= bit;
                }
            }
            s_spr_bits[r] = lb;
            s_spr_shape[r] = sb;
        }
        s_spr_key = key;
    }
    *bits = s_spr_bits;
    *shape = s_spr_shape;
}

static bool spr_px(const uint32_t *rows, int x, int y)
{
    if ((x < 0) || (x > 31) || (y < 0) || (y > 31))
    {
        return false;
    }
    return ((rows[y] >> (31 - x)) & 1U) != 0U;
}

/* body pixels with plain body two pixels all round them: where the pattern goes, so it never
   crowds an outline, an eye or a mouth */
static bool spr_inside(const uint32_t *bits, const uint32_t *shape, int x, int y)
{
    for (int dy = -2; dy <= 2; ++dy)
    {
        for (int dx = -2; dx <= 2; ++dx)
        {
            if (!spr_px(shape, x + dx, y + dy) || spr_px(bits, x + dx, y + dy))
            {
                return false;
            }
        }
    }
    return true;
}

static void beast_draw(sm_game_t *g, uint8_t type, uint8_t look, int fr, int x, int y, int mode)
{
    if (type >= SM_TYPES)
    {
        return;
    }
    const uint32_t *bits;
    const uint32_t *shape;
    spr_frame_(type, fr, &bits, &shape);
    const bool flip = (look & 0x40U) != 0U;
    const uint8_t pat = (uint8_t)(look & 7U);
    for (int r = 0; r < 32; ++r)
    {
        for (int c = 0; c < 32; ++c)
        {
            const int sc = flip ? (31 - c) : c;
            if (!spr_px(shape, sc, r))
            {
                continue;
            }
            const bool edge = spr_px(bits, sc, r);
            int col;
            if (mode == SP_SHADOW)
            {
                /* a mystery shape: its lines solid, its inside lightly speckled */
                col = (edge || (((r * 3 + c) & 3) == 0)) ? C_WHITE : C_BLACK;
            }
            else if (edge)
            {
                col = C_WHITE;
            }
            else
            {
                col = (pattern_on(pat, sc, r) && spr_inside(bits, shape, sc, r)) ? C_WHITE : C_BLACK;
            }
            px(g, x + c, y + r, col);
        }
    }

}

/* a sparkle: a small plus */
static bool lit_at(const sm_game_t *g, int x, int y)
{
    if ((x < 0) || (x >= SM_W) || (y < 0) || (y >= SM_H))
    {
        return false;
    }
    return ((g->fb[(y >> 3) * SM_W + x] >> (y & 7)) & 1U) != 0U;
}

/* a sparkle only shows where it has a clear pixel all round it, and keeps off the frame's gap */
static void sparkle(sm_game_t *g, int x, int y, bool big)
{
    const int r = big ? 2 : 1;
    if ((x - r < 2) || (x + r > SM_W - 3) || (y - r < 2) || (y + r > SM_H - 3))
    {
        return;
    }
    for (int dy = -r - 1; dy <= r + 1; ++dy)
    {
        for (int dx = -r - 1; dx <= r + 1; ++dx)
        {
            if (lit_at(g, x + dx, y + dy))
            {
                return;
            }
        }
    }
    px(g, x, y, C_WHITE);
    px(g, x - 1, y, C_WHITE);
    px(g, x + 1, y, C_WHITE);
    px(g, x, y - 1, C_WHITE);
    px(g, x, y + 1, C_WHITE);
    if (big)
    {
        px(g, x - 2, y, C_WHITE);
        px(g, x + 2, y, C_WHITE);
        px(g, x, y - 2, C_WHITE);
        px(g, x, y + 2, C_WHITE);
    }
}

/* A grown buddy reaches a pixel past its 32x32 box. Big: a second line all round the outside, so it
   looks bold. Mega: lit up, its body solid white with dark lines, and a white edge round it. */
#define GR_M (2)                    /* spare pixels round the box */
#define GR_N (32 + 2 * GR_M)
static void grown_draw(sm_game_t *g, uint8_t type, uint8_t look, int fr, int x, int y, bool mega)
{
    static uint8_t out[GR_N][GR_N]; /* 1 = outside the buddy (not a gap inside it) */
    static int out_key = -1;
    const uint32_t *bits;
    const uint32_t *shape;
    spr_frame_(type, fr, &bits, &shape);
    const int key = ((int)type * 3) + fr;
    if (key != out_key)
    {
        /* spreads in from the edge until nothing changes */
        for (int r = 0; r < GR_N; ++r)
        {
            for (int c = 0; c < GR_N; ++c)
            {
                out[r][c] = ((r == 0) || (c == 0) || (r == GR_N - 1) || (c == GR_N - 1)) ? 1U : 0U;
            }
        }
        for (bool more = true; more;)
        {
            more = false;
            for (int pass = 0; pass < 2; ++pass)   /* down and right, then up and left */
            {
                for (int i = 0; i < GR_N * GR_N; ++i)
                {
                    const int k = (pass == 0) ? i : (GR_N * GR_N - 1 - i);
                    const int r = k / GR_N;
                    const int c = k % GR_N;
                    if ((out[r][c] != 0U) || spr_px(shape, c - GR_M, r - GR_M))
                    {
                        continue;
                    }
                    if ((out[r - 1][c] | out[r + 1][c] | out[r][c - 1] | out[r][c + 1]) != 0U)
                    {
                        out[r][c] = 1U;
                        more = true;
                    }
                }
            }
        }
        out_key = key;
    }
    const bool flip = (look & 0x40U) != 0U;
    if (!mega)
    {
        beast_draw(g, type, look, fr, x, y, SP_NORMAL);
    }
    for (int r = -1; r < 33; ++r)
    {
        for (int c = -1; c < 33; ++c)
        {
            const int sc = flip ? (31 - c) : c;
            bool on;
            if (mega)
            {
                on = false;
                for (int k = 0; (k < 9) && !on; ++k)
                {
                    on = spr_px(shape, sc + (k % 3) - 1, r + (k / 3) - 1);
                }
                on = on && !spr_px(bits, sc, r);
            }
            else
            {
                on = (out[r + GR_M][sc + GR_M] != 0U) &&
                     (spr_px(shape, sc + 1, r) || spr_px(shape, sc - 1, r) || spr_px(shape, sc, r + 1) || spr_px(shape, sc, r - 1));
            }
            if (on)
            {
                px(g, x + c, y + r, C_WHITE);
            }
        }
    }
}

/* a buddy at its size: 1 as caught, 2 big, 3 mega. Mega ones sparkle.
   rx: how far the sparkles reach out sideways from its middle */
static void creature_rx(sm_game_t *g, uint8_t type, uint8_t look, int x, int y, uint8_t stage, bool known, int rx)
{
    const int fr = anim_frame(g, type, 260);
    if (!known || (stage < 2U) || (type >= SM_TYPES))
    {
        beast_draw(g, type, look, fr, x, y, known ? SP_NORMAL : SP_SHADOW);
        return;
    }
    grown_draw(g, type, look, fr, x, y, stage >= 3U);
    if (stage < 3U)
    {
        return;
    }
    const int a = (int)((g->now / 90U) & 63U);
    const int ry = (rx < 20) ? 15 : 17;   /* with words close by, they stay off the line below too */
    for (int k = 0; k < 4; ++k)
    {
        const int aa = a + k * 16;
        sparkle(g, x + 16 + (sm_cos(aa) * rx) / 127, y + 16 + (sm_sin(aa) * ry) / 127, (k & 1) == 0);
    }
}

static void creature(sm_game_t *g, uint8_t type, uint8_t look, int x, int y, uint8_t stage, bool known)
{
    creature_rx(g, type, look, x, y, stage, known, 22);
}

/* ------------------------------------------------------------------ */
/* sound and lights                                                    */
/* ------------------------------------------------------------------ */

static void tone(sm_game_t *g, uint16_t f, uint16_t ms)
{
    if ((g->save.sound == 0U) || (g->tone_count >= SM_TONES))
    {
        return;
    }
    g->tones[g->tone_count].freq = f;
    g->tones[g->tone_count].ms = ms;
    g->tone_count++;
}

/* a new tune replaces whatever is still playing */
static void tune_start(sm_game_t *g)
{
    g->tone_count = 0U;
    g->tone_cut = true;
}

/* the radar ping's pitch: higher the closer you get */
static uint16_t ping_hz(float h, bool ready)
{
    if (ready)
    {
        return 3100U;
    }
    return (uint16_t)(1500.0f + sm_clampf(h, 0.0f, 1.0f) * 1400.0f);
}

static void snd_nearby(sm_game_t *g, uint8_t kind)
{
    tune_start(g);
    if (kind == 0U)
    {
        tone(g, 1320U, 40U); tone(g, 0U, 50U); tone(g, 1760U, 50U);
    }
    else if (kind == 1U)
    {
        tone(g, 1568U, 45U); tone(g, 0U, 35U); tone(g, 1245U, 45U); tone(g, 0U, 35U); tone(g, 1976U, 40U); tone(g, 1865U, 70U);
    }
    else
    {
        tone(g, 2349U, 50U); tone(g, 1760U, 50U); tone(g, 2349U, 50U); tone(g, 1760U, 50U); tone(g, 2794U, 120U);
    }
}

/* sensing: a soft two-beat pulse, a little higher as it gets surer */
static void snd_heartbeat(sm_game_t *g, float f)
{
    const uint16_t lo = (uint16_t)(220U + (unsigned)(sm_clampf(f, 0.0f, 1.0f) * 160.0f));
    tone(g, lo, 25U);
    tone(g, 0U, 70U);
    tone(g, (uint16_t)(lo + 40U), 20U);
}

/* analyzing: quick blips that climb as it works it out */
static void snd_blip(sm_game_t *g, float f, uint32_t now)
{
    const unsigned wob = (unsigned)(((now * 2654435761U) >> 28) & 7U) * 70U;
    tone(g, (uint16_t)(900U + (unsigned)(sm_clampf(f, 0.0f, 1.0f) * 1300.0f) + wob), 12U);
}

/* it's getting nervous: two quick warbles */
static void snd_nervous(sm_game_t *g)
{
    tune_start(g);
    tone(g, 1900U, 30U); tone(g, 1400U, 30U); tone(g, 1900U, 30U); tone(g, 1400U, 40U);
}

/* it's getting restless: a quick shuffle of two low notes */
static void snd_restless(sm_game_t *g)
{
    tune_start(g);
    tone(g, 520U, 25U); tone(g, 0U, 25U); tone(g, 610U, 25U);
}

/* something's there: a dip, then a question going up */
static void snd_found(sm_game_t *g)
{
    tune_start(g);
    tone(g, 932U, 45U); tone(g, 0U, 45U); tone(g, 622U, 90U); tone(g, 0U, 45U); tone(g, 698U, 30U); tone(g, 1109U, 70U);
}

/* the rarity shows: one note for common, a run of up to five for legend */
static void snd_rarity(sm_game_t *g, uint8_t rar)
{
    static const uint16_t run[SM_RARITIES] = {1175U, 1397U, 1661U, 1976U, 2349U};
    tune_start(g);
    for (unsigned i = 0U; i <= rar && i < SM_RARITIES; ++i)
    {
        tone(g, run[i], 45U);
        tone(g, 0U, 25U);
    }
}

static void snd_appear(sm_game_t *g, uint8_t rar)
{
    tune_start(g);
    tone(g, 1800U, 30U); tone(g, 1500U, 30U); tone(g, 1200U, 30U); tone(g, 900U, 30U); tone(g, 650U, 40U);
    tone(g, 0U, 90U); tone(g, 330U, 50U); tone(g, 0U, 60U); tone(g, 330U, 70U);
    if (rar >= SM_EPIC)
    {
        /* something big: a low rumble and a high ring */
        tone(g, 0U, 60U); tone(g, 196U, 120U); tone(g, 2637U, 160U);
    }
}

static void snd_caught(sm_game_t *g, uint8_t rar)
{
    /* its own little tune: up, a skip back, then a held top note with a turn. Rarer ones go further. */
    tune_start(g);
    tone(g, 659U, 80U); tone(g, 988U, 80U); tone(g, 784U, 80U); tone(g, 1319U, 190U);
    tone(g, 0U, 40U); tone(g, 1175U, 70U); tone(g, 1319U, 220U);
    if (rar >= SM_RARE)
    {
        tone(g, 0U, 50U); tone(g, 1568U, 70U); tone(g, 1760U, 70U); tone(g, 1976U, 180U);
    }
    if (rar >= SM_LEGEND)
    {
        tone(g, 0U, 50U); tone(g, 2637U, 90U); tone(g, 1976U, 90U); tone(g, 2637U, 300U);
    }
}

static void snd_fled(sm_game_t *g)
{
    tune_start(g);
    tone(g, 466U, 110U); tone(g, 392U, 110U); tone(g, 311U, 110U); tone(g, 233U, 260U);
}

/* you scared it: a squeak and a scamper off */
static void snd_scared(sm_game_t *g)
{
    tune_start(g);
    tone(g, 2800U, 40U); tone(g, 3300U, 60U); tone(g, 0U, 40U);
    for (int i = 0; i < 6; ++i)
    {
        tone(g, (uint16_t)(1400U - (unsigned)i * 150U), 25U);
        tone(g, 0U, 25U);
    }
}

static void snd_evolve(sm_game_t *g, bool mega)
{
    /* eight notes hopping upward, closer and closer together, as it flickers (3 seconds)... */
    static const uint16_t gap[8] = {620U, 490U, 390U, 310U, 240U, 180U, 130U, 80U};
    tune_start(g);
    for (unsigned i = 0U; i < 8U; ++i)
    {
        tone(g, (uint16_t)(494U + i * 66U + (((i & 1U) != 0U) ? 150U : 0U)), 70U);
        tone(g, 0U, gap[i]);
    }
    /* ...then it's grown */
    if (mega)
    {
        tone(g, 1397U, 80U); tone(g, 1109U, 80U); tone(g, 1661U, 160U); tone(g, 0U, 40U);
        tone(g, 1865U, 90U); tone(g, 1480U, 90U); tone(g, 2217U, 460U);
    }
    else
    {
        tone(g, 1397U, 80U); tone(g, 1109U, 80U); tone(g, 1661U, 300U);
    }
}

/* the ending: the title's own call (BEA, CON, BUDDIES, then its little line), a bounce between two
   voices, and the call once more to finish (written for this game) */
static void snd_done(sm_game_t *g)
{
    tune_start(g);
    tone(g, 988U, 130U); tone(g, 784U, 130U); tone(g, 1175U, 320U); tone(g, 0U, 70U);
    tone(g, 880U, 100U); tone(g, 659U, 100U); tone(g, 988U, 260U); tone(g, 0U, 90U);
    for (int i = 0; i < 3; ++i)
    {
        tone(g, (uint16_t)(1480U + (unsigned)i * 88U), 60U);
        tone(g, (uint16_t)(1109U - (unsigned)i * 66U), 60U);
    }
    tone(g, 0U, 80U);
    tone(g, 1976U, 110U); tone(g, 1568U, 110U); tone(g, 2349U, 90U); tone(g, 2217U, 60U); tone(g, 2349U, 480U);
}

/* swapped: one goes down and out, the other hops in */
static void snd_swap(sm_game_t *g)
{
    tune_start(g);
    tone(g, 1109U, 60U); tone(g, 831U, 60U); tone(g, 554U, 90U); tone(g, 0U, 70U);
    tone(g, 1397U, 40U); tone(g, 1245U, 40U); tone(g, 1661U, 130U);
}

/* kept yours: two warm nods */
static void snd_keep(sm_game_t *g)
{
    tune_start(g);
    tone(g, 740U, 70U); tone(g, 0U, 50U); tone(g, 740U, 70U); tone(g, 659U, 120U);
}

/* a milestone's tune: a quick skip up and a bright last note that climbs with every milestone (written for this game) */
static void snd_mile(sm_game_t *g, int kinds)
{
    tune_start(g);
    const uint16_t lift = (uint16_t)((kinds / 10) * 40);
    tone(g, 698U, 70U); tone(g, 880U, 70U); tone(g, 0U, 40U);
    tone(g, 880U, 70U); tone(g, 1047U, 70U); tone(g, 0U, 60U);
    tone(g, (uint16_t)(1397U + lift), 280U);
}

static void snd_click(sm_game_t *g, uint16_t f)
{
    tone(g, f, 12U);
}

static void led(sm_game_t *g, int i, int r, int gr, int b)
{
    if ((i < 0) || (i >= SM_LEDS))
    {
        return;
    }
    g->leds[i][0] = (uint8_t)sm_clampf((float)r, 0.0f, 255.0f);
    g->leds[i][1] = (uint8_t)sm_clampf((float)gr, 0.0f, 255.0f);
    g->leds[i][2] = (uint8_t)sm_clampf((float)b, 0.0f, 255.0f);
}

static void fx_start(sm_game_t *g, uint8_t fx)
{
    g->led_fx = fx;
    g->led_fx_ms = g->now;
}

/* a colour wheel 0..255 */
static void wheel(int p, int *r, int *gr, int *b)
{
    p &= 255;
    if (p < 85) { *r = 255 - p * 3; *gr = p * 3; *b = 0; }
    else if (p < 170) { p -= 85; *r = 0; *gr = 255 - p * 3; *b = p * 3; }
    else { p -= 170; *r = p * 3; *gr = 0; *b = 255 - p * 3; }
}

/* ------------------------------------------------------------------ */
/* the save                                                            */
/* ------------------------------------------------------------------ */
/* ------------------------------------------------------------------ */
/* the title letters                                                   */
/* ------------------------------------------------------------------ */

/* made by tools/make_logo.py. Original lettering, one bit a pixel: bit 0 is the left of a letter.
   BEACON's O is left empty, because it's an eye. */
#define LOGO_PARTS (13U)   /* B E A C O N, then B U D D I E S */
#define LOGO_TOP_PARTS (6U)
#define LOGO_O (4U)        /* the letter that is an eye */
#define LOGO_D1 (8U)       /* and the two with small ones in them */
#define LOGO_D2 (9U)
#define LOGO_H (17)
static const uint8_t s_logo_x[LOGO_PARTS] = {8, 26, 44, 62, 80, 103, 7, 24, 41, 61, 81, 88, 105};
static const uint8_t s_logo_w[LOGO_PARTS] = {16, 16, 16, 16, 21, 16, 15, 15, 18, 18, 5, 15, 15};
static const uint32_t s_logo[LOGO_PARTS][LOGO_H] = {
    {0x01FFEU, 0x03FFFU, 0x07FFFU, 0x0FFFFU, 0x0FC3FU, 0x0FC3FU, 0x0FFFFU, 0x07FFFU, 0x07FFFU, 0x0FFFFU, 0x0FE3FU, 0x0FC3FU, 0x0FE3FU, 0x0FFFFU, 0x07FFFU, 0x03FFFU, 0x01FFFU},   /* B */
    {0x0FFF8U, 0x0FFFCU, 0x0FFFEU, 0x0FFFFU, 0x0003FU, 0x0003FU, 0x03FFFU, 0x03FFFU, 0x03FFFU, 0x03FFFU, 0x0003FU, 0x0003FU, 0x0003FU, 0x0FFFFU, 0x0FFFEU, 0x0FFFCU, 0x0FFF8U},   /* E */
    {0x01FF8U, 0x03FFCU, 0x07FFEU, 0x0FFFFU, 0x0FE7FU, 0x0FC3FU, 0x0FC3FU, 0x0FC3FU, 0x0FC3FU, 0x0FFFFU, 0x0FFFFU, 0x0FFFFU, 0x0FC3FU, 0x0FC3FU, 0x0FC3FU, 0x0FC3FU, 0x0FC3FU},   /* A */
    {0x01FF8U, 0x03FFCU, 0x07FFEU, 0x0FFFFU, 0x0FE7FU, 0x0FC3FU, 0x0FC3FU, 0x0003FU, 0x0003FU, 0x0003FU, 0x0FC3FU, 0x0FC3FU, 0x0FE7FU, 0x0FFFFU, 0x07FFEU, 0x03FFCU, 0x01FF8U},   /* C */
    {0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U, 0x00000U},   /* O */
    {0x0F83FU, 0x0F83FU, 0x0F87FU, 0x0F87FU, 0x0F8FFU, 0x0F8FFU, 0x0F9DFU, 0x0F9DFU, 0x0FBDFU, 0x0FB9FU, 0x0FB9FU, 0x0FF1FU, 0x0FF1FU, 0x0FE1FU, 0x0FE1FU, 0x0FC1FU, 0x0FC1FU},   /* N */
    {0x007FEU, 0x01FFFU, 0x03FFFU, 0x03E1FU, 0x07C1FU, 0x07E1FU, 0x07FFFU, 0x03FFFU, 0x07FFFU, 0x07E1FU, 0x07C1FU, 0x03E1FU, 0x03FFFU, 0x01FFFU, 0x007FFU, 0x00000U, 0x00000U},   /* B */
    {0x07C1FU, 0x07C1FU, 0x07C1FU, 0x07C1FU, 0x07C1FU, 0x07C1FU, 0x07C1FU, 0x07C1FU, 0x07C1FU, 0x07C1FU, 0x07C1FU, 0x03E3EU, 0x03FFEU, 0x01FFCU, 0x007F0U, 0x00000U, 0x00000U},   /* U */
    {0x00FFFU, 0x03FFFU, 0x0F80FU, 0x0E00FU, 0x1C00FU, 0x1C00FU, 0x3800FU, 0x3800FU, 0x3800FU, 0x1C00FU, 0x1C00FU, 0x0E00FU, 0x0F80FU, 0x03FFFU, 0x00FFFU, 0x00000U, 0x00000U},   /* D */
    {0x00FFFU, 0x03FFFU, 0x0F80FU, 0x0E00FU, 0x1C00FU, 0x1C00FU, 0x3800FU, 0x3800FU, 0x3800FU, 0x1C00FU, 0x1C00FU, 0x0E00FU, 0x0F80FU, 0x03FFFU, 0x00FFFU, 0x00000U, 0x00000U},   /* D */
    {0x0001FU, 0x0001FU, 0x0001FU, 0x0001FU, 0x0001FU, 0x0001FU, 0x0001FU, 0x0001FU, 0x0001FU, 0x0001FU, 0x0001FU, 0x0001FU, 0x0001FU, 0x0001FU, 0x0001FU, 0x00000U, 0x00000U},   /* I */
    {0x07FF0U, 0x07FFCU, 0x07FFEU, 0x0001EU, 0x0001FU, 0x0001FU, 0x01FFFU, 0x01FFFU, 0x01FFFU, 0x0001FU, 0x0001FU, 0x0001EU, 0x07FFEU, 0x07FFCU, 0x07FF0U, 0x00000U, 0x00000U},   /* E */
    {0x007F0U, 0x01FFCU, 0x03FFEU, 0x0001EU, 0x0001FU, 0x0001FU, 0x07FFFU, 0x07FFFU, 0x07FFFU, 0x07C00U, 0x07C00U, 0x03C00U, 0x03FFEU, 0x01FFCU, 0x007F0U, 0x00000U, 0x00000U},   /* S */
};

/* ------------------------------------------------------------------ */
/* the save                                                            */
/* ------------------------------------------------------------------ */

static uint32_t save_sum(const sm_save_t *s)
{
    return sm_hash((const uint8_t *)s, (int)((const uint8_t *)&s->check - (const uint8_t *)s), 0x5EEDU);
}

void sm_save_seal(sm_save_t *s)
{
    s->check = save_sum(s);
}

bool sm_save_valid(const sm_save_t *s)
{
    return (s != 0) && (s->magic == SM_MAGIC) && (s->version == SM_VERSION) && (s->ids_count <= SM_SAVE_IDS) &&
           (s->ids_head < SM_SAVE_IDS) && (s->check == save_sum(s));
}

/* one catch, as saves before 0.7.0 kept it: every catch had its own page, the newest 150 of them */
typedef struct
{
    uint8_t type;
    uint8_t look;
    uint16_t no;
    char nick[SM_NICK + 1];
    uint8_t level;
} sm_old_beast_t;

/* a place, as saves before 0.7.0 kept it */
typedef struct
{
    uint32_t id;
    uint8_t caught;
    uint8_t pad;
    uint16_t rest_until;
} sm_old_place_t;
#define SM_OLD_PLACES (16)

/* the save as 0.5.0 to 0.6.1 kept it (version 4) */
typedef struct
{
    uint32_t magic;
    uint16_t version;
    uint16_t ids_count;
    uint16_t ids_head;
    uint8_t sound;
    uint8_t seen_help;
    uint32_t salt;
    uint32_t plays;
    uint32_t total;
    uint16_t place_head;
    uint16_t pad_p;
    uint16_t kept;
    uint16_t kept_head;
    uint8_t seen[16];
    uint8_t pad[2];
    uint16_t count[128];
    sm_old_beast_t beasts[SM_OLD_KEEP];
    uint16_t pad2;
    sm_old_place_t places[SM_OLD_PLACES];
    uint32_t ids[SM_SAVE_IDS];
    uint16_t buddy;
    uint16_t buddy_steps;
    uint32_t steps;
    uint8_t cheered;
    uint8_t pad3[3];
    uint32_t check;
} sm_save_v4_t;

/* the save as 0.2.0 to 0.3.9 kept it (version 2): room for 50 kinds */
typedef struct
{
    uint32_t magic;
    uint16_t version;
    uint16_t ids_count;
    uint16_t ids_head;
    uint8_t sound;
    uint8_t seen_help;
    uint32_t salt;
    uint32_t plays;
    uint32_t total;
    uint16_t place_head;
    uint16_t pad_p;
    uint16_t kept;
    uint16_t kept_head;
    uint8_t seen[7];
    uint8_t pad[3];
    uint16_t count[50];
    sm_old_beast_t beasts[SM_OLD_KEEP];
    uint16_t pad2;
    sm_old_place_t places[SM_OLD_PLACES];
    uint32_t ids[SM_SAVE_IDS];
    uint32_t check;
} sm_save_v2_t;

/* the save as 0.4.0 to 0.4.9 kept it (version 3): room for 64 kinds, no ending flag */
typedef struct
{
    uint32_t magic;
    uint16_t version;
    uint16_t ids_count;
    uint16_t ids_head;
    uint8_t sound;
    uint8_t seen_help;
    uint32_t salt;
    uint32_t plays;
    uint32_t total;
    uint16_t place_head;
    uint16_t pad_p;
    uint16_t kept;
    uint16_t kept_head;
    uint8_t seen[8];
    uint8_t pad[2];
    uint16_t count[64];
    sm_old_beast_t beasts[SM_OLD_KEEP];
    uint16_t pad2;
    sm_old_place_t places[SM_OLD_PLACES];
    uint32_t ids[SM_SAVE_IDS];
    uint16_t buddy;
    uint16_t buddy_steps;
    uint32_t steps;
    uint32_t check;
} sm_save_v3_t;

/* an older save's own check, and the limits every older version shares */
#define OLD_SAVE_OK(o, ver) (((o).magic == SM_MAGIC) && ((o).version == (ver)) && \
    ((o).check == sm_hash((const uint8_t *)&(o), (int)((const uint8_t *)&(o).check - (const uint8_t *)&(o)), 0x5EEDU)) && \
    ((o).ids_count <= SM_SAVE_IDS) && ((o).ids_head < SM_SAVE_IDS) && ((o).kept <= SM_OLD_KEEP) && ((o).kept_head < SM_OLD_KEEP))

/* every kind keeps its number: newer kinds come after the old ones */
#define OLD_SAVE_COPY(out, o) do { \
    sm_zero((out), sizeof(*(out))); \
    (out)->magic = SM_MAGIC; (out)->version = SM_VERSION; \
    (out)->ids_count = (o).ids_count; (out)->ids_head = (o).ids_head; \
    (out)->sound = (o).sound; (out)->salt = (o).salt; \
    (out)->plays = (o).plays; (out)->total = (o).total; \
    sm_copy((out)->seen, (o).seen, sizeof((o).seen)); sm_copy((out)->count, (o).count, sizeof((o).count)); \
    sm_copy((out)->ids, (o).ids, sizeof((o).ids)); \
    old_places((out), (o).places, (o).place_head); \
    old_slots((out), (o).beasts, (int)(o).kept, (int)(o).kept_head); } while (0)

static unsigned old_level(const sm_old_beast_t *b)
{
    const unsigned lv = b->level & SM_LEVEL_BITS;
    const unsigned base = s_level_base[s_types[b->type].rarity];
    return (lv < base) ? base : ((lv > SM_LEVEL_MAX) ? SM_LEVEL_MAX : lv);   /* from before levels: the start for its rarity */
}

static void old_places(sm_save_t *out, const sm_old_place_t *p, uint16_t head)
{
    for (int i = 0; i < SM_OLD_PLACES; ++i)
    {
        out->places[i].id = p[i].id;
        out->places[i].caught = p[i].caught;
        out->places[i].rest_until = p[i].rest_until;
    }
    out->place_head = (uint16_t)(head % SM_PLACES);
}

/* Older saves had a page for every catch. Each kind gets one slot now: the highest-level one of that
   kind moves in, with its nickname (or another one's of that kind, if it had none). Five of a kind
   used to make them big and fifteen mega, so those looks carry over. */
static void old_slots(sm_save_t *out, const sm_old_beast_t *beasts, int kept, int kept_head)
{
    for (int k = 0; k < kept; ++k)   /* the newest first, so a tie keeps the newest */
    {
        const sm_old_beast_t *b = &beasts[(kept_head - 1 - k + 2 * SM_OLD_KEEP) % SM_OLD_KEEP];
        if (b->type >= SM_TYPES)
        {
            continue;
        }
        sm_beast_t *s = &out->slots[b->type];
        const unsigned lv = old_level(b);
        if ((s->no == 0U) || (lv > ((unsigned)s->level & SM_LEVEL_BITS)))
        {
            s->type = b->type;
            s->look = b->look;
            s->no = (b->no != 0U) ? b->no : 1U;
            s->level = (uint8_t)((b->level & (uint8_t)~SM_LEVEL_BITS) | lv);
            if (b->nick[0] != '\0')
            {
                sm_copy(s->nick, b->nick, sizeof(s->nick));
            }
        }
        else if (s->nick[0] == '\0')
        {
            sm_copy(s->nick, b->nick, sizeof(s->nick));
        }
        s->nick[SM_NICK] = '\0';
    }
    for (int t = 0; t < SM_TYPES; ++t)
    {
        sm_beast_t *s = &out->slots[t];
        if (s->no != 0U)
        {
            out->count[t] = (out->count[t] != 0U) ? out->count[t] : 1U;
        }
        else if (out->count[t] != 0U)
        {
            s->type = (uint8_t)t;   /* caught so long ago that its page had gone: a fresh one of its kind */
            s->no = 1U;
            s->level = s_level_base[s_types[t].rarity];
        }
        else
        {
            continue;
        }
        /* its scores weren't kept: its value is worked out from its level */
        const unsigned lv = (unsigned)s->level & SM_LEVEL_BITS;
        const unsigned top = (unsigned)s_level_base[s_types[t].rarity] + 30U;
        s->value = (uint8_t)((lv > top) ? top : lv);
        for (int k = 0; k < 3; ++k)
        {
            s->pts[k] = SM_PTS_UNKNOWN;
        }
        s->grown = (out->count[t] >= 15U) ? 2U : ((out->count[t] >= 5U) ? 1U : 0U);
    }
}

/* 0.7.x walked its buddies: 5,000 steps made one big and 15,000 mega. One that got there keeps its
   size. The save is the same length, with the steps in each slot's last four bytes. */
#define SM_V5_BIG (5000U)
#define SM_V5_MEGA (15000U)
static bool from_v5(sm_save_t *s)
{
    if ((s->magic != SM_MAGIC) || (s->version != 5U) || (s->ids_count > SM_SAVE_IDS) || (s->ids_head >= SM_SAVE_IDS) ||
        (s->check != save_sum(s)))
    {
        return false;
    }
    for (int t = 0; t < SM_SAVE_KINDS; ++t)
    {
        sm_beast_t *b = &s->slots[t];
        uint32_t steps;
        sm_copy(&steps, &b->pad[3], sizeof(steps));
        sm_zero(b->pad, sizeof(b->pad));
        b->grown = (steps >= SM_V5_MEGA) ? 2U : ((steps >= SM_V5_BIG) ? 1U : 0U);
        b->level = (uint8_t)((b->level & (uint8_t)~SM_LEVEL_BITS) | (b->value & SM_LEVEL_BITS));
    }
    s->grow_at = 0U;
    s->lights = LT_ASK;
    s->version = SM_VERSION;
    sm_save_seal(s);
    return sm_save_valid(s);
}

bool sm_save_load(const void *data, uint32_t len, sm_save_t *out)
{
    if ((data == 0) || (out == 0))
    {
        return false;
    }
    if (len == (uint32_t)sizeof(sm_save_t))
    {
        sm_copy(out, data, len);
        return sm_save_valid(out) || from_v5(out);
    }
    if (len == (uint32_t)sizeof(sm_save_v4_t))
    {
        const sm_save_v4_t *old = (const sm_save_v4_t *)data;
        if (!OLD_SAVE_OK(*old, 4U))
        {
            return false;
        }
        OLD_SAVE_COPY(out, *old);
        out->cheered = old->cheered;
        sm_save_seal(out);
        return sm_save_valid(out);
    }
    if (len == (uint32_t)sizeof(sm_save_v3_t))
    {
        const sm_save_v3_t *old = (const sm_save_v3_t *)data;
        if (!OLD_SAVE_OK(*old, 3U))
        {
            return false;
        }
        OLD_SAVE_COPY(out, *old);
        sm_save_seal(out);
        return sm_save_valid(out);
    }
    if (len == (uint32_t)sizeof(sm_save_v2_t))
    {
        const sm_save_v2_t *old = (const sm_save_v2_t *)data;
        if (!OLD_SAVE_OK(*old, 2U))
        {
            return false;
        }
        OLD_SAVE_COPY(out, *old);
        sm_save_seal(out);
        return sm_save_valid(out);
    }
    return false;
}

static bool caught_before(const sm_game_t *g, uint32_t id)
{
    for (int i = 0; i < (int)g->save.ids_count; ++i)
    {
        if (g->save.ids[i] == id)
        {
            return true;
        }
    }
    return false;
}

static void remember_id(sm_game_t *g, uint32_t id)
{
    g->save.ids[g->save.ids_head] = id;
    g->save.ids_head = (uint16_t)((g->save.ids_head + 1U) % SM_SAVE_IDS);
    if (g->save.ids_count < SM_SAVE_IDS)
    {
        g->save.ids_count++;
    }
}

static int kinds_caught(const sm_game_t *g)
{
    int n = 0;
    for (int t = 0; t < SM_TYPES; ++t)
    {
        n += (g->save.count[t] > 0U) ? 1 : 0;
    }
    return n;
}

/* the kinds counts that get their own congratulations: 5, 10, then every 10 (the last kind gets the ending) */
static bool is_milestone(int kinds)
{
    return (kinds < SM_TYPES) && ((kinds == 5) || ((kinds >= 10) && ((kinds % 10) == 0)));
}


/* your buddy of this kind, or 0 if you haven't caught one */
static sm_beast_t *slot_of(sm_game_t *g, int type)
{
    return ((type >= 0) && (type < SM_TYPES) && (g->save.slots[type].no != 0U)) ? &g->save.slots[type] : 0;
}

/* page pos of MY BUDDIES, from common to legend, or 0 if there isn't one. Page -1 is the fresh catch. */
#define POS_FRESH (-1)
static sm_beast_t *kept_beast(sm_game_t *g, int pos)
{
    if (pos == POS_FRESH)
    {
        if (g->fresh.no == 0U)
        {
            return 0;
        }
        /* a new kind is in its slot already; another of a kind you have is still waiting */
        return g->enc_new_type ? slot_of(g, g->fresh.type) : &g->fresh;
    }
    int at = 0;
    for (int r = 0; (r < SM_RARITIES) && (pos >= 0); ++r)
    {
        for (int t = 0; t < SM_TYPES; ++t)
        {
            if ((s_types[t].rarity == r) && (g->save.slots[t].no != 0U))
            {
                if (at == pos)
                {
                    return &g->save.slots[t];
                }
                at++;
            }
        }
    }
    return 0;
}

/* how many pages MY BUDDIES has */
static int kept_count(const sm_game_t *g)
{
    int n = 0;
    for (int t = 0; t < SM_TYPES; ++t)
    {
        n += (g->save.slots[t].no != 0U) ? 1 : 0;
    }
    return n;
}

static uint32_t rnd(sm_game_t *g)
{
    g->rng ^= g->rng << 13;
    g->rng ^= g->rng >> 17;
    g->rng ^= g->rng << 5;
    return g->rng;
}

/* the next beast may turn up somewhere between lo and hi from now */
static void wait_next(sm_game_t *g, uint32_t lo, uint32_t hi)
{
    g->next_ms = g->now + lo + rnd(g) % (hi - lo + 1U);
}

/* the wait after a catch or a miss. It's written to the save too, so turning the POOM off and on
   can't skip it. */
static void wait_for(sm_game_t *g, uint32_t lo, uint32_t hi)
{
    wait_next(g, lo, hi);
    g->save.wait_s = (uint16_t)((g->next_ms - g->now) / 1000U + 1U);
    g->save_dirty = true;
}

static void wait_gap(sm_game_t *g)
{
    wait_for(g, SM_GAP_MIN, SM_GAP_MAX);
}

/* the wait after one that wandered off, or any miss while you're new */
static void wait_miss(sm_game_t *g, bool met)
{
    if (g->save.total < SM_WARMUP)
    {
        wait_for(g, SM_FIRST_MIN, SM_FIRST_MAX);
    }
    else if (!met)
    {
        wait_for(g, SM_MISS_MIN, SM_MISS_MAX);
    }
    else
    {
        wait_gap(g);
    }
}

/* Not every gadget has a beast in it. Each one always gives the same answer, so going back
   to it doesn't help. Rare kinds hold one more often, epic and legend ones always. */
static bool holds_beast(const sm_game_t *g, uint32_t id, uint8_t type)
{
    uint32_t x = (id ^ g->save.salt) * 0x85EBCA6BU;
    x ^= x >> 13;
    x *= 0xC2B2AE35U;
    x ^= x >> 16;
    const uint8_t rar = s_types[type].rarity;
    if (rar >= SM_EPIC)
    {
        return true;
    }
    if (rar == SM_RARE)
    {
        return (x & 1U) == 0U;
    }
    return (x & 3U) == 0U;
}

/* ---- places ---- */

static bool router_kind(uint8_t t)
{
    return (t == SM_ROUTLET) || (t == SM_BELLHOP) || (t == SM_RODGIE) || (t == SM_TELLUX) || (t == SM_LINKLE) ||
           (t == SM_NETTLE) || (t == SM_PEBBLE) || (t == SM_ECHOWL) || (t == SM_GAPEY) || (t == SM_SHYFI);
}

static sm_place_t *place_find(sm_game_t *g, uint32_t id)
{
    for (int i = 0; i < SM_PLACES; ++i)
    {
        if ((g->save.places[i].id == id) && (id != 0U))
        {
            return &g->save.places[i];
        }
    }
    return 0;
}

static bool place_is_quiet(sm_game_t *g, uint32_t id)
{
    sm_place_t *p = place_find(g, id);
    if ((p == 0) || (p->caught < SM_PLACE_MAX))
    {
        return false;
    }
    if (g->save.total >= (uint32_t)p->rest_until)
    {
        p->caught = 0U;   /* rested: it can give up buddies again */
        g->save_dirty = true;
        return false;
    }
    return true;
}

/* is this place still holding something back: resting, or kinds it has already given? */
static bool place_busy(const sm_game_t *g, const sm_place_t *p)
{
    return (p->id != 0U) && (((p->caught >= SM_PLACE_MAX) && (g->save.total < (uint32_t)p->rest_until)) ||
                             (g->save.total < p->kinds_until));
}

/* the place with this id, remembered from now on if it's new. It takes the oldest spare place: one
   that has finished resting if there is one. */
static sm_place_t *place_get(sm_game_t *g, uint32_t id)
{
    sm_place_t *p = place_find(g, id);
    if (p != 0)
    {
        return p;
    }
    int at = (int)(g->save.place_head % SM_PLACES);
    for (int k = 0; k < SM_PLACES; ++k)
    {
        const int i = ((int)(g->save.place_head % SM_PLACES) + k) % SM_PLACES;
        if (!place_busy(g, &g->save.places[i]))
        {
            at = i;
            break;
        }
    }
    g->save.place_head = (uint16_t)((at + 1) % SM_PLACES);
    p = &g->save.places[at];
    sm_zero(p, sizeof(*p));
    p->id = id;
    return p;
}

/* each kind turns up once per place until 10 more catches: phones and earbuds keep changing their
   address, so without this your own phone could be caught over and over at home */
static void place_mark_kind(sm_game_t *g, uint32_t id, uint8_t type)
{
    sm_place_t *p = place_get(g, id);
    if (g->save.total >= p->kinds_until)
    {
        sm_zero(p->kinds, sizeof(p->kinds));
        p->kinds_until = g->save.total + SM_PLACE_REST;
    }
    p->kinds[type >> 3] |= (uint8_t)(1U << (type & 7U));
    g->save_dirty = true;
}

static bool place_gave_kind(sm_game_t *g, uint32_t id, uint8_t type)
{
    const sm_place_t *p = place_find(g, id);
    return (p != 0) && (g->save.total < p->kinds_until) && ((p->kinds[type >> 3] & (1U << (type & 7U))) != 0U);
}

static void place_count(sm_game_t *g, uint32_t id)
{
    if (id == 0U)
    {
        return;
    }
    sm_place_t *p = place_get(g, id);
    if (p->caught < SM_PLACE_MAX)
    {
        p->caught++;
    }
    if (p->caught >= SM_PLACE_MAX)
    {
        const uint32_t until = g->save.total + SM_PLACE_REST;
        p->rest_until = (uint16_t)((until < 65535U) ? until : 65535U);
    }
    g->save_dirty = true;
}

/* ------------------------------------------------------------------ */
/* signals                                                             */
/* ------------------------------------------------------------------ */

static float floor_of(uint8_t radio)
{
    return (radio == SM_RADIO_BLE) ? SM_FLOOR_BLE : ((radio == SM_RADIO_ZB) ? SM_FLOOR_ZB : SM_FLOOR_WIFI);
}

/* 0 far .. 1 close enough to catch (can go past 1) */
static float heat_of(const sm_spot_t *s)
{
    const float lo = floor_of(s->radio);
    const float hi = (float)s_types[s->type].catch_rssi;
    return (s->ema - lo) / (hi - lo);
}

static bool spot_live(const sm_game_t *g, const sm_spot_t *s)
{
    return s->used && ((g->now - s->last_ms) < SM_STALE_MS);
}

/* How much a kind says about a gadget. The first message heard from one often says little, and a
   later one says exactly what it is, so a clearer answer replaces a vaguer one (never the other
   way round, so it doesn't flicker). */
static int kind_rank(uint8_t t)
{
    switch (t)
    {
        case SM_BLIPPET: case SM_SNIFFLE: case SM_SHYFI:
            return 0;   /* nothing known yet */
        case SM_CLINGO: case SM_ROUTLET: case SM_ECHOWL:
            return 1;   /* only its part in a network */
        case SM_BUZZBY: case SM_DROIDLE: case SM_GALAXO: case SM_GARMOOSE: case SM_FITLING: case SM_HUMBUG:
        case SM_EMBERLY: case SM_CLICKIT: case SM_PODLING: case SM_GAPEY:
            return 2;   /* who made it, or one thing about it */
        default:
            return 3;   /* what it is */
    }
}

void sm_sight(sm_game_t *g, const sm_sighting_t *in)
{
    if ((in == 0) || (in->type >= SM_TYPES) || (in->id == 0U))
    {
        return;
    }
    int free_i = -1, oldest = -1;
    for (int i = 0; i < SM_SPOTS; ++i)
    {
        sm_spot_t *s = &g->spot[i];
        if (s->used && (s->id == in->id))
        {
            s->ema = s->ema * 0.6f + (float)in->rssi * 0.4f;
            s->last_ms = g->now;
            s->channel = in->channel;
            if ((in->type != s->type) && (kind_rank(in->type) > kind_rank(s->type)) &&
                !((i == g->target) && (g->screen == SC_ENCOUNTER)))
            {
                s->type = in->type;
                s->radio = in->radio;
                if (i == g->target)
                {
                    g->target_ms = g->now;   /* it's something else than it seemed: it waits for you afresh */
                }
            }
            return;
        }
        if (i == g->target)
        {
            continue;   /* the beast you're after keeps its place */
        }
        if (!s->used || !spot_live(g, s))
        {
            if (free_i < 0)
            {
                free_i = i;
            }
        }
        else if ((oldest < 0) || (s->last_ms < g->spot[oldest].last_ms))
        {
            oldest = i;
        }
    }
    const int slot = (free_i >= 0) ? free_i : oldest;
    if (slot < 0)
    {
        return;
    }
    sm_spot_t *s = &g->spot[slot];
    uint32_t keep_retry = (s->used && (s->id == in->id)) ? s->retry_ms : g->now;
    for (int k = 0; k < SM_AWAY; ++k)
    {
        /* one that got away before the game was closed still needs its rest */
        if ((g->away_id[k] != 0U) && (g->away_id[k] == in->id) && ((int32_t)(g->away_until[k] - keep_retry) > 0))
        {
            keep_retry = g->away_until[k];
        }
    }
    sm_zero(s, sizeof(*s));
    s->used = true;
    s->id = in->id;
    s->type = in->type;
    s->radio = in->radio;
    s->channel = in->channel;
    s->ema = (float)in->rssi;
    for (int k = 0; k < 4; ++k)
    {
        s->hist[k] = s->ema;
    }
    s->first_ms = g->now;
    s->last_ms = g->now;
    s->retry_ms = keep_retry;
    s->seen_ms = g->now;
}

/* how still you usually hold it, kept in sensible limits */
static float hand_of(const sm_game_t *g)
{
    return sm_clampf((g->save.hand != 0U) ? ((float)g->save.hand / 10.0f) : SM_HAND_START, SM_HAND_MIN, SM_HAND_MAX);
}

/* over this counts as moving, for a buddy of this rarity */
static float calm_line(const sm_game_t *g, uint8_t rar)
{
    return hand_of(g) * s_calm_times[(rar < SM_RARITIES) ? rar : 0U];
}

void sm_motion(sm_game_t *g, float shake)
{
    g->shake_raw = shake;
    /* rises fast, settles over about a quarter second */
    g->shake = (shake > g->shake) ? (g->shake * 0.3f + shake * 0.7f) : (g->shake * 0.7f + shake * 0.3f);
    /* learning your hand, a second at a time. Never during a catch: that's the test. A stiller second
       counts for more than a shakier one, so it settles on you at your steadiest. */
    if (!g->imu_ok || (g->screen == SC_ENCOUNTER))
    {
        g->hand_n = 0U;
        return;
    }
    if (g->hand_n == 0U)
    {
        g->hand_sum = 0.0f;
        g->hand_ms = g->now;
    }
    g->hand_sum += shake;
    g->hand_n++;
    if (((g->now - g->hand_ms) >= 1000U) && (g->hand_n >= 10U))
    {
        const float was = hand_of(g);
        const float m = g->hand_sum / (float)g->hand_n;
        if (m < SM_HAND_CALM)
        {
            const float to = sm_clampf(was + (m - was) * ((m < was) ? 0.25f : 0.12f), SM_HAND_MIN, SM_HAND_MAX);
            int k = (int)(to * 10.0f + 0.5f);
            const int w = (int)(was * 10.0f + 0.5f);
            k = (k == w) ? (w + ((m > was + 0.5f) ? 1 : ((m < was - 0.2f) ? -1 : 0))) : k;   /* small steps still add up */
            g->save.hand = (uint8_t)sm_clampf((float)k, SM_HAND_MIN * 10.0f, SM_HAND_MAX * 10.0f);   /* written with the next save */
        }
        g->hand_n = 0U;
    }
}

static bool target_ok(const sm_game_t *g)
{
    return (g->target >= 0) && g->spot[g->target].used && (g->spot[g->target].id == g->target_id);
}

/* Where you are: the strongest router heard lately. A catch counts against up to three routers
   about as strong as that one, so a house with a mesh of routers is still one place, while the
   neighbours' (further off, so weaker) aren't touched. */
static void where_am_i(sm_game_t *g)
{
    int best = -1;
    for (int i = 0; i < SM_SPOTS; ++i)
    {
        const sm_spot_t *s = &g->spot[i];
        if (!spot_live(g, s) || !router_kind(s->type) || ((g->now - s->last_ms) > 10000U))
        {
            continue;
        }
        if ((best < 0) || (s->ema > g->spot[best].ema))
        {
            best = i;
        }
    }
    g->place_id = (best >= 0) ? g->spot[best].id : 0U;
    g->place_quiet = (g->place_id != 0U) && place_is_quiet(g, g->place_id);
}

/* the routers that say where you are: the strongest, and up to two more about as strong. Returns
   how many, strongest first. */
#define SM_NEAR (3)
static int near_routers(const sm_game_t *g, int out[SM_NEAR])
{
    int n = 0;
    while (n < SM_NEAR)
    {
        int best = -1;
        for (int i = 0; i < SM_SPOTS; ++i)
        {
            const sm_spot_t *s = &g->spot[i];
            bool used = false;
            for (int k = 0; k < n; ++k)
            {
                used = used || (out[k] == i);
            }
            if (used || !spot_live(g, s) || !router_kind(s->type) || ((g->now - s->last_ms) > 10000U))
            {
                continue;
            }
            if ((best < 0) || (s->ema > g->spot[best].ema))
            {
                best = i;
            }
        }
        if ((best < 0) || ((n > 0) && (g->spot[best].ema < (g->spot[out[0]].ema - SM_PLACE_SAME))))
        {
            break;
        }
        out[n] = best;
        n++;
    }
    return n;
}

static void count_catch_here(sm_game_t *g, uint8_t type)
{
    int near[SM_NEAR];
    const int n = near_routers(g, near);
    if (n == 0)
    {
        place_mark_kind(g, SM_NOWHERE, type);
    }
    for (int k = 0; k < n; ++k)
    {
        const sm_spot_t *s = &g->spot[near[k]];
        const bool strong = s->ema >= SM_PLACE_NEAR;
        if (strong)
        {
            place_count(g, s->id);
        }
        if (strong || (k == 0))
        {
            place_mark_kind(g, s->id, type);
        }
    }
}

/* has this spot given up this kind lately? */
static bool kind_done_here(sm_game_t *g, uint8_t type)
{
    int near[SM_NEAR];
    const int n = near_routers(g, near);
    if (n == 0)
    {
        return place_gave_kind(g, SM_NOWHERE, type);
    }
    for (int k = 0; k < n; ++k)
    {
        if (place_gave_kind(g, g->spot[near[k]].id, type))
        {
            return true;
        }
    }
    return false;
}

/* things people carry or drive: they can still turn up once a spot has gone quiet, so a bus stop
   or a graveyard keeps giving as people pass. Things that stay put (routers, cameras, TVs) run dry.
   SNIFFLE is left out: a phone looking for Wi-Fi makes up a new address every time it looks. */
static bool on_the_move(uint8_t t)
{
    switch (t)
    {
        case SM_HOTPUP: case SM_VROOMY: case SM_HACKLE: case SM_GOTCHU: case SM_BUZZBY: case SM_BUDDLE:
        case SM_TAGLING: case SM_DROIDLE: case SM_GALAXO: case SM_TAGWAG: case SM_TILEBUG: case SM_GARMOOSE:
        case SM_FITLING: case SM_TICKLET: case SM_PODLING: case SM_VOLTSY: case SM_SPECKS: case SM_FLIPPO:
        case SM_WHIRLY: case SM_SHIELDY: case SM_SNAPPER:
        /* 0.5.0: phones, tablets, laptops, headphones, glasses, scooters, buses, bike and run
           sensors, heart straps and power banks go where people go */
        case SM_DIALO: case SM_SLABBIT: case SM_LAPLET: case SM_CUPPLE: case SM_GOGGLY: case SM_ZOOMLET:
        case SM_BIGRIG: case SM_SPOKEY: case SM_STRIDO: case SM_THUMPY: case SM_JUICY:
        /* 0.5.3: glasses and GPS pods are worn and carried */
        case SM_SQUINTY: case SM_WAYPUP:
            return true;
        default:
            return false;
    }
}

/* Once the wait is over, one signal you haven't caught, with a beast in it, becomes the beast to
   find. Rarer ones and kinds you haven't caught are more likely, when they're about. */
static void pick_target(sm_game_t *g)
{
    uint32_t total = 0U;
    uint32_t w[SM_SPOTS];
    for (int i = 0; i < SM_SPOTS; ++i)
    {
        const sm_spot_t *s = &g->spot[i];
        w[i] = 0U;
        if (!spot_live(g, s) || ((g->now - s->last_ms) > 8000U) || ((int32_t)(g->now - s->retry_ms) < 0) ||
            caught_before(g, s->id) || (heat_of(s) < 0.15f) || ((g->save.total >= SM_WARMUP) && !holds_beast(g, s->id, s->type)) ||
            (g->place_quiet && !on_the_move(s->type)) || kind_done_here(g, s->type))
        {
            continue;
        }
        uint32_t k = s_pick_weight[s_types[s->type].rarity];
        if (g->save.count[s->type] == 0U)
        {
            k *= 4U;
        }
        if ((s->type == SM_BLIPPET) || (s->type == SM_CLINGO) || (s->type == SM_SNIFFLE))
        {
            k = (k + 1U) / 2U;   /* there are lots of these about */
        }
        /* one you stand a chance of reaching is much more likely than one far off behind walls */
        const float h = heat_of(s);
        k *= (h >= 0.65f) ? 8U : ((h >= 0.4f) ? 3U : 1U);
        w[i] = k;
        total += k;
    }
    if (total == 0U)
    {
        return;
    }
    uint32_t r = rnd(g) % total;
    for (int i = 0; i < SM_SPOTS; ++i)
    {
        if (r < w[i])
        {
            const sm_spot_t *s = &g->spot[i];
            g->target = i;
            g->target_id = s->id;
            g->target_ms = g->now;
            g->save.wait_s = 0U;
            g->save.seen[s->type >> 3] |= (uint8_t)(1U << (s->type & 7U));
            const uint8_t rar = s_types[s->type].rarity;
            g->banner_kind = (rar >= SM_RARE) ? 2U : ((g->save.count[s->type] == 0U) ? 1U : 0U);
            g->banner_until = g->now + SM_BANNER_MS;
            snd_nearby(g, g->banner_kind);
            fx_start(g, (g->banner_kind == 2U) ? FX_RARE : ((g->banner_kind == 1U) ? FX_NEWKIND : FX_NEARBY));
            g->save_dirty = true;
            return;
        }
        r -= w[i];
    }
}

static void drop_target(sm_game_t *g)
{
    g->target = -1;
    g->target_id = 0U;
}

/* how long the beast you're after will still wait, in ms (0 when it's had enough) */
static uint32_t patience_left(const sm_game_t *g)
{
    if (!target_ok(g))
    {
        return 0U;
    }
    const uint32_t p = s_patience_ms[s_types[g->spot[g->target].type].rarity];
    const uint32_t gone = g->now - g->target_ms;
    return (gone >= p) ? 0U : (p - gone);
}

/* how close you are to catching it: 1 or more is close enough. It comes to meet you as it waits: after
   the first quarter of its patience the mark eases, a little at a time, until three quarters. */
static float target_heat(const sm_game_t *g)
{
    const sm_spot_t *s = &g->spot[g->target];
    const float p = (float)s_patience_ms[s_types[s->type].rarity];
    const float gone = (float)(g->now - g->target_ms) / p;
    const float ease = sm_clampf((gone - 0.25f) * 2.0f, 0.0f, 1.0f) * SM_CURIOUS_DB;
    const float lo = floor_of(s->radio);
    return (s->ema + ease * sm_clampf(heat_of(s) * 2.0f, 0.0f, 1.0f) - lo) / ((float)s_types[s->type].catch_rssi - lo);
}

/* near the end of its patience it gets restless */
static bool restless(const sm_game_t *g)
{
    if (!target_ok(g))
    {
        return false;
    }
    const uint32_t p = s_patience_ms[s_types[g->spot[g->target].type].rarity];
    const uint32_t warn = (p / 4U > SM_RESTLESS_MIN_MS) ? (p / 4U) : SM_RESTLESS_MIN_MS;
    return patience_left(g) < warn;
}

/* ------------------------------------------------------------------ */
/* screens                                                             */
/* ------------------------------------------------------------------ */

static void go(sm_game_t *g, uint8_t sc)
{
    g->prev_screen = g->screen;
    g->screen = sc;
    g->screen_ms = g->now;
    g->title_step = 0U;
}

/* LIGHTS: OFF means nothing flashes, on the screen either */
static bool no_flash(const sm_game_t *g)
{
    return (g->save.lights == LT_OFF) || (g->save.lights == LT_ASK);
}

uint8_t sm_light_level(const sm_game_t *g)
{
    static const uint8_t level[LT_KINDS] = {0U, 0U, 16U, 64U, 112U};
    return level[(g->save.lights < LT_KINDS) ? g->save.lights : LT_ASK];
}

static void flash_msg(sm_game_t *g, const char *m, uint32_t ms)
{
    g->msg = m;
    g->msg_until = g->now + ms;
}

static const char *radio_label(uint8_t r)
{
    return (r == SM_RADIO_WIFI) ? "WI-FI" : ((r == SM_RADIO_BLE) ? "BLUETOOTH" : ((r == SM_RADIO_ZB) ? "ZIGBEE" : "-"));
}

static void stage_name(uint8_t type, uint8_t stage, char *buf, int cap)
{
    int n = 0;
    buf[0] = '\0';
    if (stage == 2U)
    {
        n = sm_cat(buf, cap, n, "BIG ");
    }
    else if (stage >= 3U)
    {
        n = sm_cat(buf, cap, n, "MEGA ");
    }
    (void)sm_cat(buf, cap, n, s_types[type].name);
}

/* your name for it if you gave it one, otherwise its kind's */
static const char *beast_name(const sm_beast_t *b)
{
    return (b->nick[0] != '\0') ? b->nick : s_types[b->type].name;
}

/* the radio it was caught on (the top 2 bits of level, plus one); beasts from before 0.4.1 use
   their kind's usual radio */
static uint8_t beast_radio(const sm_beast_t *b)
{
    const unsigned r = (unsigned)b->level >> 6;
    return (r != 0U) ? (uint8_t)(r - 1U) : s_types[b->type].radio;
}

/* ---- naming ---- */

static const char s_name_chars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-!?.";

static void start_naming(sm_game_t *g, int pos, uint8_t back)
{
    const sm_beast_t *b = kept_beast(g, pos);
    if (b == 0)
    {
        return;
    }
    const char *from = beast_name(b);
    int i = 0;
    for (; (i < SM_NICK) && (from[i] != '\0'); ++i)
    {
        g->name_buf[i] = from[i];
    }
    for (; i < SM_NICK; ++i)
    {
        g->name_buf[i] = ' ';
    }
    g->name_buf[SM_NICK] = '\0';
    g->name_slot = pos;
    g->name_back = back;
    g->name_pos = 0;
    go(g, SC_NAME);
    snd_click(g, 1600U);
}

static void finish_naming(sm_game_t *g, bool keep)
{
    sm_beast_t *b = kept_beast(g, g->name_slot);
    if (keep && (b != 0))
    {
        char t[SM_NICK + 1];
        int n = SM_NICK;
        while ((n > 0) && (g->name_buf[n - 1] == ' '))
        {
            n--;
        }
        int s = 0;
        while ((s < n) && (g->name_buf[s] == ' '))
        {
            s++;
        }
        int k = 0;
        for (int i = s; i < n; ++i)
        {
            t[k++] = g->name_buf[i];
        }
        t[k] = '\0';
        /* empty, or the same as its kind's name: no nickname */
        const char *own = s_types[b->type].name;
        bool same = (k == sm_len(own));
        for (int i = 0; same && (i < k); ++i)
        {
            same = (t[i] == own[i]);
        }
        for (int i = 0; i <= SM_NICK; ++i)
        {
            b->nick[i] = (same || (k == 0) || (i > k)) ? '\0' : t[i];
        }
        g->save_dirty = true;
        tune_start(g);
        tone(g, 1319U, 50U);
        tone(g, 1760U, 90U);
    }
    const uint32_t keep_ms = g->screen_ms;
    go(g, g->name_back);
    if (g->name_back == SC_CAUGHT)
    {
        g->screen_ms = keep_ms - 5000U;   /* don't replay the catch */
    }
}

static int name_char_index(char ch)
{
    for (int i = 0; s_name_chars[i] != '\0'; ++i)
    {
        if (s_name_chars[i] == ch)
        {
            return i;
        }
    }
    return 0;
}

static void draw_name(sm_game_t *g)
{
    const sm_beast_t *b = kept_beast(g, g->name_slot);
    if (b == 0)
    {
        return;
    }
    (void)text(g, 5, 4, "NAME YOUR BUDDY", F_SMALL, C_WHITE);
    hline(g, 4, 11, 120, C_WHITE);
    /* the whole beast on the left, with a clear gap before the letters */
    beast_draw(g, b->type, b->look, anim_frame(g, b->type, 260), 3, 18, SP_NORMAL);
    /* ten letter boxes */
    const int x0 = 39;
    for (int i = 0; i < SM_NICK; ++i)
    {
        const int x = x0 + i * 8;
        char ch[2] = {g->name_buf[i], '\0'};
        if (i == g->name_pos)
        {
            /* the letter being changed: arrows above and below */
            text_c(g, x + 3, 17, "^", F_SMALL, C_WHITE);
            text_c(g, x + 3, 36, "|", F_SMALL, C_WHITE);
            if (((g->now / 350U) & 1U) == 0U)
            {
                hline(g, x, 33, 7, C_WHITE);
            }
        }
        else
        {
            hline(g, x + 1, 33, 5, C_WHITE);
        }
        if (ch[0] != ' ')
        {
            (void)text(g, x + 1, 24, ch, F_BIG, C_WHITE);
        }
    }
    (void)text(g, 39, 45, "^| LETTER <> MOVE", F_SMALL, C_WHITE);
    (void)text(g, 5, 56, "A SAVE", F_SMALL, C_WHITE);
    (void)text(g, 122 - text_w("B CANCEL", F_SMALL), 56, "B CANCEL", F_SMALL, C_WHITE);
}

/* ---- title ---- */

/* the title's intro, paced like PolterPoom's: BEA pops up with a short beep, CON with another (its O
   is a big sleepy eye), then BUDDIES hops down with a long one and the eye springs open. Then the eye
   sends out three signals, one for each note of a little "do du doo": they run along the line between
   the words both ways and knock the letters apart as they pass. The last one wakes up the two small
   eyes in the D's. START HUNT starts blinking once that's done. Original tune. */
#define TITLE_BEA_MS (500U)
#define TITLE_CON_MS (880U)
#define TITLE_BUD_MS (1260U)
#define TITLE_LINE_MS (1960U)       /* "do": the first signal */
#define TITLE_NOTE_GAP_MS (180U)    /* "du" and "doo" follow this far apart */
#define TITLE_LAST_MS (TITLE_LINE_MS + (2U * TITLE_NOTE_GAP_MS))
#define TITLE_LINE_END_MS (TITLE_LAST_MS + 380U)
#define TITLE_DONE_MS (TITLE_LINE_END_MS + 280U)
#define TITLE_STEPS (6U)
#define TITLE_LIGHT_MS (300U)       /* how long BEA's and CON's light blinks last */
#define TITLE_WHEEL_MS (700U)       /* the colours that come with BUDDIES */

/* rows: BEACON 5 to 21 (the eye 3 to 23), the line's waves 25 to 31, BUDDIES 34 to 48, START HUNT from 51 */
#define TITLE_TOP_Y (5)
#define TITLE_WAVE_Y (28)
#define TITLE_BOT_Y (34)
#define TITLE_WAVE_X0 (4)
#define TITLE_WAVE_X1 (123)

static const uint16_t s_title_ms[TITLE_STEPS] = {
    TITLE_BEA_MS, TITLE_CON_MS, TITLE_BUD_MS,
    TITLE_LINE_MS, TITLE_LINE_MS + TITLE_NOTE_GAP_MS, TITLE_LAST_MS,
};
/* BEA, CON, BUDDIES, then do, du, doo */
static const uint16_t s_title_hz[TITLE_STEPS] = { 988U, 784U, 1175U, 880U, 659U, 988U };
static const uint16_t s_title_len[TITLE_STEPS] = { 230U, 230U, 520U, 140U, 140U, 380U };

/* plays the intro's tones as their moments come (called every frame on the title) */
static void title_intro(sm_game_t *g)
{
    const uint32_t t = g->now - g->screen_ms;
    bool started = false;
    while ((g->title_step < TITLE_STEPS) && (t >= s_title_ms[g->title_step]))
    {
        if (!started)
        {
            tune_start(g);
            started = true;
        }
        tone(g, s_title_hz[g->title_step], s_title_len[g->title_step]);
        g->title_step++;
    }
}

static int iabs_(int v)
{
    return (v < 0) ? -v : v;
}

/* after the intro the title goes round this, for as long as it's left on */
#define TITLE_CYCLE_START_MS (TITLE_LINE_END_MS + 500U)
#define TITLE_CYCLE_MS (8000U)
#define TITLE_CALL_MS (2900U)       /* in each round, when the eye sends another signal */
#define TITLE_CALL2_MS (6500U)      /* and two quick ones */
#define TITLE_CALL3_MS (6720U)
#define PULSE_GROW_MS (220U)        /* a ring spreads across the eye first */

/* ms since the k-th signal of the title left the eye, or -1 if it hasn't yet (or is long gone) */
#define PULSES (6U)
static int pulse_age(uint32_t t, unsigned k)
{
    uint32_t at;
    uint32_t now = t;
    if (k < 3U)
    {
        at = s_title_ms[3U + k];
    }
    else
    {
        if (t < TITLE_CYCLE_START_MS)
        {
            return -1;
        }
        now = (t - TITLE_CYCLE_START_MS) % TITLE_CYCLE_MS;
        at = (k == 3U) ? TITLE_CALL_MS : ((k == 4U) ? TITLE_CALL2_MS : TITLE_CALL3_MS);
    }
    return ((now < at) || ((now - at) > 1400U)) ? -1 : (int)(now - at);
}

/* how far from the eye a signal has got, in pixels, 'age' ms after it left */
static int pulse_at(int age)
{
    return (age * 12) / 100;
}

/* the title's lights during the intro, all together; after it, a blue glow that spreads out from the
   middle with each signal the eye sends. False when there's nothing to show. */
static bool title_lights(sm_game_t *g, uint32_t t)
{
    int r = 0;
    int gr = 0;
    int b = 0;
    if (t < TITLE_BUD_MS)
    {
        /* a white blink with BEA and with CON */
        int br = 0;
        for (unsigned k = 0U; k < 2U; ++k)
        {
            const uint32_t at = s_title_ms[k];
            if ((t >= at) && (t < (at + TITLE_LIGHT_MS)))
            {
                br = 160 - (int)((t - at) * 130U / TITLE_LIGHT_MS);
            }
        }
        r = br;
        gr = br;
        b = br;
    }
    else if (t < (TITLE_BUD_MS + TITLE_WHEEL_MS))
    {
        /* BUDDIES brings the colours round, all the lights together */
        wheel(40 + (int)((t - TITLE_BUD_MS) / 4U), &r, &gr, &b);
        r = r * 3 / 8;
        gr = gr * 3 / 8;
        b = b * 3 / 8;
    }
    else if (t < TITLE_LINE_END_MS)
    {
        /* a soft white blink with each signal */
        int br = 0;
        for (unsigned k = 3U; k < TITLE_STEPS; ++k)
        {
            const uint32_t at = s_title_ms[k];
            const uint32_t len = (k + 1U < TITLE_STEPS) ? TITLE_NOTE_GAP_MS : (TITLE_LINE_END_MS - at);
            if ((t >= at) && (t < (at + len)))
            {
                br = 130 - (int)((t - at) * 100U / len);
            }
        }
        r = br;
        gr = br;
        b = br;
    }
    else
    {
        int age = -1;
        for (unsigned k = 3U; k < PULSES; ++k)
        {
            const int a = pulse_age(t, k);
            age = ((a >= 0) && ((age < 0) || (a < age))) ? a : age;
        }
        if ((age < 0) || (age > 800))
        {
            return false;
        }
        for (int i = 0; i < SM_LEDS; ++i)
        {
            const int out = iabs_((2 * i) - (SM_LEDS - 1));   /* 0 in the middle, more further out */
            const int since = age - (out * 70);
            const int br = ((since < 0) || (since > 400)) ? 0 : (150 - ((since * 150) / 400));
            led(g, i, br / 8, br / 2, br);
        }
        return true;
    }
    for (int i = 0; i < SM_LEDS; ++i)
    {
        led(g, i, r, gr, b);
    }
    return true;
}

/* ---- the title's eyes ---- */

#define EYE_X (90)          /* the big eye, where BEACON's O would be */
#define EYE_Y (TITLE_TOP_Y + 8)
#define EYE_R (10)
#define EYE_SHUT (99)

typedef struct
{
    int look_x;   /* where the pupil looks, in pixels: negative left, positive right */
    int look_y;   /* negative up, positive down */
    int lid;      /* rows the top lid has come down, or EYE_SHUT */
    int smile;    /* rows the bottom lid has come up */
    int wide;     /* the pupil: -1 small, 0 normal, 1 wide */
} sm_eye_t;

/* a blink starting at ms 'at': down, shut, up. Returns how far the lid is, or -1 when not blinking. */
static int eye_blink(uint32_t ph, uint32_t at)
{
    if ((ph < at) || ((ph - at) >= 190U))
    {
        return -1;
    }
    const uint32_t k = ph - at;
    return ((k < 40U) || (k >= 150U)) ? 7 : EYE_SHUT;
}

/* what the big eye is doing, t ms into the title */
static sm_eye_t eye_big(uint32_t t)
{
    sm_eye_t s = { 0, 0, 0, 0, 0 };
    if (t < (TITLE_BUD_MS + 60U))
    {
        s.lid = EYE_SHUT;                              /* asleep */
        return s;
    }
    if (t < TITLE_LINE_MS)
    {
        /* awake with a start, then a look at what just landed */
        const uint32_t k = t - (TITLE_BUD_MS + 60U);
        s.lid = (k < 50U) ? 6 : 0;
        s.wide = (k < 260U) ? -1 : 0;
        s.look_x = (k < 260U) ? 0 : -4;
        s.look_y = (k < 260U) ? 0 : 3;
        return s;
    }
    if (t < TITLE_CYCLE_START_MS)
    {
        s.look_y = (t < TITLE_LINE_END_MS) ? 1 : 3;
        s.look_x = (t < TITLE_LINE_END_MS) ? 0 : -4;   /* who's that in the D's? */
        s.wide = (((t - TITLE_LINE_MS) % TITLE_NOTE_GAP_MS) < 90U) && (t < TITLE_LINE_END_MS) ? 1 : 0;
        return s;
    }
    const uint32_t ph = (t - TITLE_CYCLE_START_MS) % TITLE_CYCLE_MS;
    if (ph < 600U)
    {
        s.look_x = -4;
        s.look_y = 3;
        s.smile = (ph > 150U) ? 4 : 2;                 /* a smile at them */
    }
    else if (ph < 1300U)
    {
        s.look_x = -5;
    }
    else if (ph < 2000U)
    {
        s.look_x = 5;
        s.look_y = -1;
    }
    else if (ph < 2500U)
    {
        s.look_y = -4;
    }
    else if (ph < TITLE_CALL_MS)
    {
        s.wide = -1;                                   /* getting ready */
        s.lid = 3;
        s.smile = 3;
    }
    else if (ph < (TITLE_CALL_MS + 500U))
    {
        s.wide = 1;
    }
    else if (ph < 4300U)
    {
        s.look_x = -4;                                 /* watching it go, and who it wakes */
        s.look_y = 3;
    }
    else if (ph < 5400U)
    {
        s.look_x = -3;                                 /* at START HUNT */
        s.look_y = 4;
    }
    else if (ph < 6000U)
    {
        s.look_x = 3;
        s.lid = 6;                                     /* a suspicious squint */
        s.smile = 2;
    }
    else if (ph < TITLE_CALL2_MS)
    {
        s.look_x = -3;
        s.lid = 6;
        s.smile = 2;
    }
    else if (ph < (TITLE_CALL3_MS + 450U))
    {
        s.wide = 1;
    }
    static const uint16_t blinks[4] = { 1210U, 4200U, 4450U, 7500U };
    for (unsigned k = 0U; k < 4U; ++k)
    {
        const int bl = eye_blink(ph, blinks[k]);
        s.lid = (bl > s.lid) ? bl : s.lid;
    }
    return s;
}

/* half the width of the big eye's ball on each row from its middle */
static const uint8_t s_ball[EYE_R + 1] = { 10, 10, 10, 10, 9, 9, 8, 7, 6, 5, 2 };

static void draw_eye_big(sm_game_t *g, int lift, const sm_eye_t *s, int ring)
{
    const int cy = EYE_Y - lift;
    const int pr2 = (s->wide > 0) ? 22 : ((s->wide < 0) ? 5 : 13);   /* the pupil's radius, squared */
    for (int y = -EYE_R; y <= EYE_R; ++y)
    {
        const int half = (int)s_ball[iabs_(y)];
        for (int x = -half; x <= half; ++x)
        {
            bool lit = true;
            const int bend = (x * x) / 26;             /* lids curve with the ball */
            if (s->lid == EYE_SHUT)
            {
                lit = !((y == (4 - bend)) || (y == (5 - bend))) || (iabs_(x) >= half);
            }
            else
            {
                const int top = (-EYE_R + s->lid) + bend;
                const int bot = (EYE_R - s->smile) - bend;
                const int dx = x - s->look_x;
                const int dy = y - s->look_y;
                const int d2 = (dx * dx) + (dy * dy);
                if (((s->lid > 0) && (y <= top)) || ((s->smile > 0) && (y >= bot)))
                {
                    /* a lid, with a dark edge */
                    lit = !((((s->lid > 0) && (y == top)) || ((s->smile > 0) && (y == bot))) && (iabs_(x) < half));
                }
                else if (d2 <= pr2)
                {
                    /* the pupil, and the light in it */
                    lit = ((dx == -1) && ((dy == -1) || ((dy == -2) && (s->wide > 0)))) ||
                          ((dx == -2) && (dy == -1) && (s->wide >= 0)) || ((dx == -1) && (dy == -2) && (s->wide == 0)) ||
                          ((dx == 2) && (dy == 2) && (s->wide > 0));
                }
                else if (ring > 0)
                {
                    lit = !((d2 >= ((ring * ring) - ring)) && (d2 <= ((ring * ring) + ring)));
                }
            }
            if (lit)
            {
                px(g, EYE_X + x, cy + y, C_WHITE);
            }
        }
    }
}

/* the two small eyes in the D's: asleep until the third signal reaches them */
static void draw_eye_small(sm_game_t *g, uint32_t t, int cx, int cy)
{
    const uint32_t wake = TITLE_LAST_MS + (uint32_t)((iabs_(cx - EYE_X) * 100) / 12);
    int look_x = 0;
    int look_y = 0;
    bool shut = t < wake;
    bool happy = false;
    if (t >= TITLE_CYCLE_START_MS)
    {
        const uint32_t ph = (t - TITLE_CYCLE_START_MS) % TITLE_CYCLE_MS;
        if (ph < 1300U)
        {
            look_x = 1;                                /* up at the big one */
            look_y = -1;
            happy = (ph >= 250U) && (ph < 900U);
        }
        else if (ph < 2000U)
        {
            look_x = (cx < 64) ? 1 : -1;               /* at each other */
        }
        else if (ph < 2900U)
        {
            look_x = 1;
            look_y = -1;
        }
        else if ((ph >= 4300U) && (ph < 5400U))
        {
            look_y = 1;                                /* at START HUNT */
        }
        else if ((ph >= 5400U) && (ph < 6000U))
        {
            look_x = -1;                               /* didn't do anything */
        }
        shut = eye_blink(ph, (cx < 64) ? 2300U : 2420U) == EYE_SHUT;
        for (unsigned k = 3U; k < PULSES; ++k)
        {
            /* every signal makes them blink */
            const int age = pulse_age(t, k);
            const int d = (age < 0) ? 99 : (pulse_at(age) - iabs_(cx - EYE_X));
            shut = shut || ((d >= 0) && (d < 14));
        }
    }
    else if (!shut)
    {
        look_x = (t < (wake + 350U)) ? 0 : 1;
        look_y = (t < (wake + 350U)) ? 0 : -1;
    }
    if (shut)
    {
        hline(g, cx - 3, cy + 1, 7, C_WHITE);
        px(g, cx - 4, cy, C_WHITE);
        px(g, cx + 4, cy, C_WHITE);
        return;
    }
    if (happy)
    {
        for (int x = -4; x <= 4; ++x)
        {
            const int e = (iabs_(x) > 3) ? 2 : ((iabs_(x) > 1) ? (iabs_(x) - 1) : 0);
            px(g, cx + x, cy - 1 + e, C_WHITE);
            px(g, cx + x, cy + e, C_WHITE);
        }
        return;
    }
    for (int y = -4; y <= 4; ++y)
    {
        for (int x = -4; x <= 4; ++x)
        {
            const int dx = x - look_x;
            const int dy = y - look_y;
            const bool pupil = (dx >= -1) && (dx <= 1) && (dy >= -1) && (dy <= 2);
            if ((((x * x) + (y * y)) <= 17) && !pupil)
            {
                px(g, cx + x, cy + y, C_WHITE);
            }
        }
    }
}

/* ---- the line between the words, and what runs along it ---- */

#define WAVE_HALF (11)
/* a signal: how high the line is at each pixel of it (up is negative) */
static const int8_t s_wave[(2 * WAVE_HALF) + 1] = {
    0, -1, -1, 0, 1, 2, 1, -1, -3, -2, 1, 3, 1, -2, -3, -1, 1, 2, 1, 0, -1, -1, 0,
};

static int wave_y(uint32_t t, int x)
{
    int best = 0;
    for (unsigned k = 0U; k < PULSES; ++k)
    {
        const int age = pulse_age(t, k);
        if (age < 0)
        {
            continue;
        }
        const int d = iabs_(x - EYE_X) - pulse_at(age);
        if ((d >= -WAVE_HALF) && (d <= WAVE_HALF))
        {
            const int v = s_wave[d + WAVE_HALF];
            best = (iabs_(v) > iabs_(best)) ? v : best;
        }
    }
    return best;
}

static void draw_wave(sm_game_t *g, uint32_t t)
{
    if (t < TITLE_LINE_MS)
    {
        return;
    }
    /* the first signal draws the line as it goes */
    const int reach = pulse_at((int)(((t - TITLE_LINE_MS) < 2000U) ? (t - TITLE_LINE_MS) : 2000U)) + WAVE_HALF;
    int prev = 0;
    bool on = false;
    for (int x = TITLE_WAVE_X0; x <= TITLE_WAVE_X1; ++x)
    {
        if (iabs_(x - EYE_X) > reach)
        {
            on = false;
            continue;
        }
        const int y = wave_y(t, x);
        int a = on ? prev : y;
        const int step = (y > a) ? 1 : -1;
        if (a != y)
        {
            a += step;
        }
        for (;; a += step)
        {
            px(g, x, TITLE_WAVE_Y + a, C_WHITE);
            if (a == y)
            {
                break;
            }
        }
        prev = y;
        on = true;
    }
}

/* how hard the signals are knocking the letter whose middle is at x: 0, 1 or 2 */
static int wave_knock(uint32_t t, int x)
{
    int most = 0;
    for (unsigned k = 0U; k < PULSES; ++k)
    {
        const int age = pulse_age(t, k);
        const int d = (age < 0) ? 99 : iabs_(iabs_(x - EYE_X) - pulse_at(age));
        const int n = (d < 6) ? 2 : ((d < 12) ? 1 : 0);
        most = (n > most) ? n : most;
    }
    return most;
}

/* how far a BEACON letter sits above its place as it pops up: from below, a little past, then settled */
static int pop_lift(uint32_t since)
{
    return (since < 60U) ? -3 : ((since < 120U) ? -1 : ((since < 180U) ? 1 : 0));
}

/* a BUDDIES letter hops down into place: from above, a little squash, then settled */
static int hop_lift(uint32_t since)
{
    return (since < 60U) ? 3 : ((since < 120U) ? 1 : ((since < 180U) ? -1 : 0));
}

/* START HUNT's letters are on rows 53 to 57; the round A button beside them is rows 51 to 59 */
#define TITLE_START_Y (53)
#define TITLE_BTN_R (4)
#define TITLE_BTN_GAP (3)

/* a round A button: a white disc with a black A in the middle, like the POOM's own A button */
static void title_a_button(sm_game_t *g, int cx, int cy)
{
    for (int dy = -TITLE_BTN_R; dy <= TITLE_BTN_R; ++dy)
    {
        for (int dx = -TITLE_BTN_R; dx <= TITLE_BTN_R; ++dx)
        {
            if ((4 * (dx * dx + dy * dy)) <= ((2 * TITLE_BTN_R + 1) * (2 * TITLE_BTN_R + 1)))
            {
                px(g, cx + dx, cy + dy, C_WHITE);
            }
        }
    }
    (void)text(g, cx - 1, cy - 2, "A", F_SMALL, C_BLACK);
}

static void draw_title(sm_game_t *g)
{
    const uint32_t t = g->now - g->screen_ms;
    for (unsigned p = 0U; p < LOGO_PARTS; ++p)
    {
        const bool top = p < LOGO_TOP_PARTS;
        const uint32_t at = s_title_ms[top ? (p / 3U) : 2U];   /* BEA, CON, BUDDIES */
        if (t < at)
        {
            continue;
        }
        const int x0 = (int)s_logo_x[p];
        const int w = (int)s_logo_w[p];
        /* a signal going by pushes the words apart: BEACON up, BUDDIES down */
        const int knock = wave_knock(t, x0 + (w / 2));
        const int lift = top ? (pop_lift(t - at) + ((p == LOGO_O) ? 0 : knock)) : (hop_lift(t - at) - ((knock + 1) / 2));
        const int y0 = (top ? TITLE_TOP_Y : TITLE_BOT_Y) - lift;
        for (int y = 0; y < LOGO_H; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                if (((s_logo[p][y] >> x) & 1U) != 0U)
                {
                    px(g, x0 + x, y0 + y, C_WHITE);
                }
            }
        }
        if (p == LOGO_O)
        {
            /* each signal starts as a ring spreading across the eye */
            int ring = 0;
            for (unsigned k = 0U; k < PULSES; ++k)
            {
                const int age = pulse_age(t, k);
                ring = ((age >= 0) && (age < (int)PULSE_GROW_MS)) ? (5 + ((age * 6) / (int)PULSE_GROW_MS)) : ring;
            }
            const sm_eye_t s = eye_big(t);
            draw_eye_big(g, lift, &s, ring);
        }
        else if ((p == LOGO_D1) || (p == LOGO_D2))
        {
            draw_eye_small(g, t, x0 + 9, y0 + 7);
        }
    }
    draw_wave(g, t);
    if (t < TITLE_DONE_MS)
    {
        return;
    }
    if ((((t - TITLE_DONE_MS) / 500U) & 1U) == 0U)
    {
        /* the A button and START HUNT, centred together */
        const int bw = (2 * TITLE_BTN_R) + 1;
        const int w = bw + TITLE_BTN_GAP + text_w("START HUNT", F_SMALL);
        const int x0 = (SM_W - w) / 2;
        title_a_button(g, x0 + TITLE_BTN_R, TITLE_START_Y + 2);
        (void)text(g, x0 + bw + TITLE_BTN_GAP, TITLE_START_Y, "START HUNT", F_SMALL, C_WHITE);
    }
}

/* ---- how to play ---- */

#define HELP_PAGES (12)
#define HELP_TRY (3)     /* a live test of how still you are */
#define HELP_FIRST (4)   /* someone new sees just these; the rest are in the menu */
static const char *const s_help_title[HELP_PAGES] = {
    "THE GOAL", "FINDING", "CATCHING", "TRY IT: HOLD STILL", "THE LIGHTS", "HOW RARE", "ITS VALUE", "ONE OF EACH", "BIG AND MEGA", "HOW OFTEN", "THE RADIOS", "GOOD TO KNOW",
};
static const char *const s_help[HELP_PAGES] = {
    "GADGETS ALL AROUND YOU SEND OUT SIGNALS, AND SOME HAVE A BUDDY HIDING INSIDE OF THEM. THERE ARE 111 BUDDIES TO FIND.",
    "WAIT FOR A BUDDY TO POP UP! THE RADAR SHOWS HOW CLOSE IT IS, NOT WHICH WAY. WARMER & COLDER TELL YOU IF YOU'RE ON TRACK.",
    "WHEN IT SAYS CATCH IT, PRESS A. HOLD STILL WHILE IT SCANS OR IT GETS SCARED AND RUNS. THEN MASH A! MOVE ALL YOU LIKE.",
    "HOLD IT LIKE YOU WILL FOR A CATCH. KEEP THE BAR LOW!",
    "BLUE TO RED: CLOSER. WHITE FLASH: PRESS A. AMBER BLINK: LEAVING SOON. RED: IT'S SCARED. THE MENU CAN DIM THEM OR STOP ALL FLASHING.",
    "A BUDDY'S LIGHTS SHOW HOW RARE IT IS. GREEN: COMMON. BLUE: UNCOMMON. PURPLE: RARE. ORANGE: EPIC. GOLD: LEGEND.",
    "GET CLOSE, STAY STILL AND MASH FAST FOR MORE VALUE. RARE ONES GET EXTRA. 50 IS THE MOST. ON A TABLE, STEADY ONLY EARNS HALF.",
    "YOU KEEP ONE OF EACH KIND. CATCH ANOTHER AND YOU SEE BOTH, THEN KEEP YOURS OR SWAP. SWAP AND THE OLD ONE IS GONE.",
    "EVERY 8 TO 12 CATCHES, ONE OF YOUR BUDDIES GROWS. IT COULD BE ANY OF THEM! FIRST IT GETS BIG. IF IT GROWS AGAIN, IT GOES MEGA.",
    "ONE BUDDY AT A TIME, 1 TO 3 MINUTES APART. RARE ONES LEAVE SOONER. A SPOT GIVES 3, THEN RESTS UNTIL YOU CATCH 10 MORE.",
    "THE POOM LISTENS TO 3 RADIOS IN TURN. WI-FI: ROUTERS AND HOME GADGETS. BLUETOOTH: PHONES, WATCHES AND TAGS. ZIGBEE: SMART HOMES.",
    "ON THE RADAR, B OPENS THE MENU. IN \"MY BUDDIES\", UP NAMES ONE AND A EXPLAINS ITS GADGET. THE GAME ONLY LISTENS. IT NEVER CONNECTS.",
};

static int help_pages(const sm_game_t *g)
{
    return (g->save.seen_help == 0U) ? HELP_FIRST : HELP_PAGES;
}

/* 0 rock steady (even a legend would stay), 1 steady enough for a common one, 2 too wobbly, 3 far too much */
static int try_level(const sm_game_t *g)
{
    if (g->shake < calm_line(g, SM_LEGEND))
    {
        return 0;
    }
    return (g->shake < calm_line(g, SM_COMMON)) ? 1 : ((g->shake < SM_JOLT) ? 2 : 3);
}

/* the live test: the bar is how much you're moving now, and the two marks are how still a legend and
   a common buddy need you to be */
static void draw_try(sm_game_t *g)
{
    if (!g->imu_ok)
    {
        text_wrap_mid(g, 5, 13, 54, 118, "THE MOTION CHIP ISN'T ANSWERING. YOU CAN STILL CATCH BUDDIES WITHOUT IT.", C_WHITE);
        return;
    }
    (void)text_wrap(g, 5, 15, 118, s_help[HELP_TRY], C_WHITE);
    const float full = calm_line(g, SM_COMMON) * 2.0f;
    rect(g, 5, 33, 118, 7, C_WHITE);
    fill(g, 7, 35, (int)(sm_clampf(g->shake / full, 0.0f, 1.0f) * 114.0f), 3, C_WHITE);
    static const uint8_t mark[2] = {SM_LEGEND, SM_COMMON};
    for (int k = 0; k < 2; ++k)
    {
        const int x = 7 + (int)(calm_line(g, mark[k]) / full * 114.0f);
        vline(g, x, 30, 2, C_WHITE);
        vline(g, x, 41, 2, C_WHITE);
    }
    static const char *const word[4] = {"ROCK STEADY!", "STEADY", "TOO WOBBLY", "WHOA!"};
    text_c(g, 64, 45, word[try_level(g)], F_BIG, C_WHITE);
}

static void draw_help(sm_game_t *g)
{
    char b[8];
    int n = sm_cat_int(b, 8, 0, g->help_page + 1);
    n = sm_cat(b, 8, n, "/");
    (void)sm_cat_int(b, 8, n, help_pages(g));
    (void)text(g, 5, 4, s_help_title[g->help_page], F_SMALL, C_WHITE);
    (void)text(g, 122 - text_w(b, F_SMALL), 4, b, F_SMALL, C_WHITE);
    hline(g, 4, 11, 120, C_WHITE);
    if (g->help_page == HELP_TRY)
    {
        draw_try(g);
    }
    else
    {
        text_wrap_mid(g, 5, 13, 54, 118, s_help[g->help_page], C_WHITE);
    }
    (void)text(g, 5, 56, (g->help_page < help_pages(g) - 1) ? "A NEXT" : "A PLAY", F_SMALL, C_WHITE);
    (void)text(g, 122 - text_w("B BACK", F_SMALL), 56, "B BACK", F_SMALL, C_WHITE);
}

/* ---- radar ---- */

#define RADAR_X (22)
#define RADAR_Y (33)   /* centred between the top line and the bottom row */
#define RADAR_R (16)

static void draw_bar(sm_game_t *g, int x, int y, int w, float v)
{
    rect(g, x, y, w, 6, C_WHITE);
    fill(g, x + 2, y + 2, (int)(sm_clampf(v, 0.0f, 1.0f) * (float)(w - 4)), 2, C_WHITE);
}

/* FOUND 12/111 */
static void found_text(const sm_game_t *g, char *b, int cap)
{
    int n = sm_cat(b, cap, 0, "FOUND ");
    n = sm_cat_int(b, cap, n, kinds_caught(g));
    n = sm_cat(b, cap, n, "/");
    (void)sm_cat_int(b, cap, n, SM_TYPES);
}

static void draw_radar(sm_game_t *g)
{
    char b[32];
    int n;
    /* top line */
    (void)text(g, 5, 4, "RADAR", F_SMALL, C_WHITE);
    const char *rl = (g->radio_now == SM_RADIO_WIFI) ? "WI-FI" : ((g->radio_now == SM_RADIO_BLE) ? "BT" : ((g->radio_now == SM_RADIO_ZB) ? "ZIGBEE" : ""));
    if (*rl != '\0')
    {
        /* which radio is listening right now, with a blinking dot */
        const int x = 30;
        if (((g->now / 400U) & 1U) == 0U)
        {
            fill(g, x, 6, 2, 2, C_WHITE);
        }
        (void)text(g, x + 4, 4, rl, F_SMALL, C_WHITE);
    }
    found_text(g, b, 32);
    (void)text(g, 122 - text_w(b, F_SMALL), 4, b, F_SMALL, C_WHITE);
    hline(g, 4, 11, 120, C_WHITE);

    /* the radar: it can't tell which way, only how close. Its pulse ring spreads out from the
       middle on every ping, and a beast's blip sits on a ring that closes in as you get nearer */
    circle(g, RADAR_X, RADAR_Y, RADAR_R, C_WHITE, false);

    const int px0 = 44;
    const bool note = (int32_t)(g->msg_until - g->now) > 0;   /* a short message is up, like GET CLOSER */
    if (!target_ok(g))
    {
        if (g->place_quiet)
        {
            /* this spot has given up its beasts for now */
            (void)text(g, px0, 18, "ALL QUIET", F_BIG, C_WHITE);
            (void)text_wrap(g, px0, 30, 78, note ? "" : "ONLY PASSERS-BY CAN COME NOW. OR TRY SOMEWHERE NEW.", C_WHITE);
        }
        else
        {
            (void)text(g, px0, 18, "LISTENING", F_BIG, C_WHITE);
            const int dots = (int)((g->now / 400U) % 4U);
            for (int d = 0; (d < dots) && !note; ++d)
            {
                fill(g, px0 + d * 4, 29, 2, 2, C_WHITE);
            }
            const bool soon = (int32_t)(g->now - g->next_ms) >= 0;
            (void)text(g, px0, 36, note ? "" : (soon ? "ONE COULD BE" : "SEARCHING"), F_SMALL, C_WHITE);
            (void)text(g, px0, 44, (soon && !note) ? "CLOSE. LOOK AROUND" : "", F_SMALL, C_WHITE);
        }
    }
    else
    {
        const sm_spot_t *s = &g->spot[g->target];
        const float h = target_heat(g);
        /* its blip: on a ring that closes in the closer you are, drifting slowly round so it
           never points anywhere */
        const int a = (int)((s->id + (g->now / 250U)) & 63U);
        const int r = 3 + (int)((1.0f - sm_clampf(h, 0.0f, 1.0f)) * (float)(RADAR_R - 6));
        const int bx = RADAR_X + (sm_cos(a) * r) / 127;
        const int by = RADAR_Y + (sm_sin(a) * r) / 127;
        if (((g->now / 200U) & 1U) == 0U)
        {
            rect(g, bx - 2, by - 2, 5, 5, C_WHITE);
        }
        px(g, bx, by, C_WHITE);
        /* its ring breaks round the blip instead of running through it */
        apart_begin(g);
        circle(g, RADAR_X, RADAR_Y, r, C_WHITE, true);
        apart_end();
        /* what it is stays a mystery until you catch up with it */
        const bool ready = h >= 1.0f;
        if (restless(g))
        {
            /* it won't wait much longer; in its last few seconds the word flashes */
            if (no_flash(g) || (patience_left(g) >= 5000U) || (((g->now / 250U) & 1U) == 0U))
            {
                (void)text(g, px0, 16, "HURRY!", F_BIG, C_WHITE);
            }
        }
        else
        {
            (void)text(g, px0, 16, ready ? "CATCH IT!" : "SOMETHING!", F_BIG, C_WHITE);
        }
        /* only the radio: how rare it is shows when you analyze it */
        n = sm_cat(b, 32, 0, radio_label(s->radio));
        (void)sm_cat(b, 32, n, " SIGNAL");
        (void)text(g, px0, 26, b, F_SMALL, C_WHITE);
        const int bw = 78;
        rect(g, px0, 35, bw, 7, C_WHITE);
        const int fw = (int)(sm_clampf(h, 0.0f, 1.0f) * (float)(bw - 4));
        fill(g, px0 + 2, 37, fw, 3, C_WHITE);
        vline(g, px0 + bw - 3, 32, 2, C_WHITE);   /* the catch mark, a pixel clear of the bar */
        vline(g, px0 + bw - 3, 43, 2, C_WHITE);
        const char *word;
        if (ready)
        {
            word = "PRESS A";
        }
        else if ((g->now - s->last_ms) > 8000U)
        {
            word = "LOST IT. LOOK";
        }
        else if (g->warm > 0)
        {
            word = "WARMER";
        }
        else if (g->warm < 0)
        {
            word = "COLDER";
        }
        else if (h >= 0.75f)
        {
            word = "HOT";
        }
        else if (h >= 0.45f)
        {
            word = "WARM";
        }
        else
        {
            word = "COLD";
        }
        if (!ready || no_flash(g) || (((g->now / 250U) & 1U) == 0U))
        {
            (void)text(g, px0, 46, word, F_SMALL, C_WHITE);
        }
    }
    (void)text(g, 5, 56, "B MENU", F_SMALL, C_WHITE);

    /* a short message takes the place of the small words under the headline */
    if (note && (g->msg[0] != '\0'))
    {
        if (target_ok(g))
        {
            fill(g, px0, 24, 72, 9, C_BLACK);
            fill(g, px0, 25, 72, 7, C_WHITE);   /* lit up, clear of the headline, the bar and its mark */
            text_c(g, px0 + 36, 26, g->msg, F_SMALL, C_BLACK);
        }
        else
        {
            rect(g, px0, 31, 78, 13, C_WHITE);
            text_c(g, px0 + 39, 35, g->msg, F_SMALL, C_WHITE);
        }
    }
    if ((int32_t)(g->banner_until - g->now) > 0)
    {
        static const char *const words[3] = {"A BUDDY IS NEARBY!", "A NEW KIND IS NEARBY!", "A RARE ONE IS NEARBY!"};
        /* the note flashes between white-on-black and black-on-white */
        const bool inv = no_flash(g) || ((((g->now - (g->banner_until - SM_BANNER_MS)) / 300U) & 1U) == 0U) || (g->banner_kind == 0U);
        fill(g, 3, 3, 122, 9, inv ? C_WHITE : C_BLACK);
        if (!inv)
        {
            rect(g, 3, 3, 122, 9, C_WHITE);
        }
        text_c(g, 64, 5, words[g->banner_kind], F_SMALL, inv ? C_BLACK : C_WHITE);
    }
}

/* ---- the first thing anyone sees: nothing has flashed yet ---- */

static void draw_ask(sm_game_t *g)
{
    text_c(g, 64, 5, "FLASHING LIGHTS", F_BIG, C_WHITE);
    hline(g, 4, 15, 120, C_WHITE);
    text_c(g, 64, 20, "THE LIGHTS AND SCREEN FLASH.", F_SMALL, C_WHITE);
    text_c(g, 64, 28, "TURN THE FLASHING OFF?", F_SMALL, C_WHITE);
    text_c(g, 64, 40, "IT'S ALSO IN THE MENU.", F_SMALL, C_WHITE);
    (void)text(g, 5, 56, "A KEEP IT ON", F_SMALL, C_WHITE);
    (void)text(g, 122 - text_w("B TURN IT OFF", F_SMALL), 56, "B TURN IT OFF", F_SMALL, C_WHITE);
}

/* ---- the pause menu ---- */

#define MENU_ITEMS (6)
#define MENU_LIGHTS (4)

static void draw_menu(sm_game_t *g)
{
    static const char *const lit[LT_KINDS] = {"LIGHTS: OFF", "LIGHTS: OFF", "LIGHTS: LOW", "LIGHTS: MEDIUM", "LIGHTS: HIGH"};
    const char *items[MENU_ITEMS] = {"BACK TO RADAR", "MY BUDDIES", "HOW TO PLAY", g->save.sound ? "SOUND: ON" : "SOUND: OFF",
                                     lit[(g->save.lights < LT_KINDS) ? g->save.lights : LT_ASK], "LEAVE"};
    for (int i = 0; i < MENU_ITEMS; ++i)
    {
        /* 10 pixels a line, so the chosen line's bar keeps two clear rows from the lines next to it */
        const int y = 4 + i * 10;
        if (i == g->menu_sel)
        {
            fill(g, 4, y - 1, 120, 9, C_WHITE);
            (void)text(g, 8, y, items[i], F_BIG, C_BLACK);
        }
        else
        {
            (void)text(g, 8, y, items[i], F_BIG, C_WHITE);
        }
    }
}

/* ---- my buddies: a flip-book, one page per kind, common to legend ---- */

static void draw_index(sm_game_t *g)
{
    char b[32];
    int n;
    sm_beast_t *bst = kept_beast(g, g->idx_pos);
    if (bst == 0)
    {
        (void)text(g, 5, 4, "MY BUDDIES", F_SMALL, C_WHITE);
        hline(g, 4, 11, 120, C_WHITE);
        creature(g, SM_ROUTLET, 0U, 6, 20, 0U, false);
        (void)text_wrap(g, 44, 20, 78, "NOTHING CAUGHT YET. GO OUT AND LISTEN!", C_WHITE);
        (void)text(g, 122 - text_w("B BACK", F_SMALL), 56, "B BACK", F_SMALL, C_WHITE);
        return;
    }
    const uint8_t t = bst->type;
    const uint8_t st = stage_of(bst);
    const int pages = kept_count(g);
    /* the buddy, big on the left */
    creature_rx(g, t, bst->look, 6, 20, st, true, 15);   /* sparkles stay clear of the words */
    /* which catch it was, then its name */
    n = sm_cat(b, 32, 0, "#");
    (void)sm_cat_int(b, 32, n, bst->no);
    (void)text(g, 5, 4, b, F_BIG, C_WHITE);
    const int x = 44;
    if (bst->nick[0] != '\0')
    {
        (void)text(g, x, 4, bst->nick, F_BIG, C_WHITE);
        stage_name(t, st, b, 32);
        (void)text(g, x, 13, b, F_SMALL, C_WHITE);
    }
    else
    {
        /* the kind's name on its own, so even long ones fit; its form goes with the rarity */
        (void)text(g, x, 4, s_types[t].name, F_BIG, C_WHITE);
        n = 0;
        b[0] = '\0';
        if (st == 2U)
        {
            n = sm_cat(b, 32, n, "BIG, ");
        }
        else if (st >= 3U)
        {
            n = sm_cat(b, 32, n, "MEGA, ");
        }
        (void)sm_cat(b, 32, n, s_rarity_name[s_types[t].rarity]);
        (void)text(g, x, 13, b, F_SMALL, C_WHITE);
    }
    n = sm_cat(b, 32, 0, "VALUE ");
    n = sm_cat_int(b, 32, n, (int)bst->value);
    (void)sm_cat(b, 32, n, "/50");
    (void)text(g, x, 22, b, F_SMALL, C_WHITE);
    hline(g, x, 31, 12, C_WHITE);
    (void)text_wrap(g, x, 35, 79, s_types[t].hint, C_WHITE);
    /* flip arrows and keys */
    if (pages > 1)   /* both ways always work: the pages go round */
    {
        (void)text(g, 5, 56, "<", F_SMALL, C_WHITE);
        (void)text(g, 39, 56, ">", F_SMALL, C_WHITE);
    }
    /* the count sits between the arrows, with room for 111/111 */
    n = sm_cat_int(b, 32, 0, g->idx_pos + 1);
    n = sm_cat(b, 32, n, "/");
    (void)sm_cat_int(b, 32, n, pages);
    text_c(g, 23, 56, b, F_SMALL, C_WHITE);
    text_c(g, 67, 56, "^ NAME", F_SMALL, C_WHITE);   /* centred between > and A LEARN */
    (void)text(g, 122 - text_w("A LEARN", F_SMALL), 56, "A LEARN", F_SMALL, C_WHITE);
}
/* ------------------------------------------------------------------ */
/* learn: what each signal really is                                   */
/* ------------------------------------------------------------------ */

/* made by tools/make_learn.py from tools/learn_data.py: what it is, and how the POOM knew */
static const char *const s_learn[SM_TYPES][2] = {
    {"A WI-FI ROUTER LINKS A HOME'S GADGETS TO THE INTERNET. IT NAMES ITS NETWORK (THE SSID) AND SENDS IT OUT SO DEVICES CAN JOIN.",
     "IT SENT WI-FI BEACONS, AND NOTHING ABOUT IT POINTED TO A MAKER OR A SPECIAL KIND, SO IT'S A PLAIN ROUTER."},
    {"A ROUTER FROM BELL, A CANADIAN INTERNET PROVIDER. BELL'S HOME HUBS COME WITH A NAME LIKE BELL AND A NUMBER.",
     "ITS NETWORK NAME IS BELL AND A NUMBER, THE WAY BELL'S HUBS NAME THEMSELVES OUT OF THE BOX."},
    {"A ROUTER FROM ROGERS, A CANADIAN INTERNET PROVIDER. MANY ROGERS MODEMS KEEP THE NAME THEY CAME WITH.",
     "ITS NETWORK NAME IS ROGERS AND A CODE, THE WAY ROGERS MODEMS NAME THEMSELVES OUT OF THE BOX."},
    {"A ROUTER FROM TELUS, A CANADIAN INTERNET PROVIDER. MANY TELUS MODEMS KEEP THE NAME THEY CAME WITH.",
     "ITS NETWORK NAME IS TELUS AND A CODE, THE WAY TELUS MODEMS NAME THEMSELVES OUT OF THE BOX."},
    {"A ROUTER MADE BY TP-LINK OR LINKSYS, TWO BIG ROUTER MAKERS. LOTS OF OWNERS NEVER CHANGE THE NAME IT CAME WITH.",
     "ITS NETWORK NAME STARTS WITH TP-LINK OR LINKSYS, THE NAME IT CAME WITH."},
    {"A ROUTER MADE BY NETGEAR. LOTS OF OWNERS NEVER CHANGE THE NAME IT CAME WITH.",
     "ITS NETWORK NAME STARTS WITH NETGEAR, THE NAME IT CAME WITH."},
    {"AN EERO MESH ROUTER. EERO, OWNED BY AMAZON, SPREADS WI-FI THROUGH A HOME WITH A FEW SMALL BOXES THAT WORK AS ONE.",
     "THE FIRST HALF OF ITS WI-FI ADDRESS IS A MAKER CODE THAT BELONGS TO EERO."},
    {"AN EXTENDER OR MESH POINT. IT REPEATS A ROUTER'S WI-FI SO IT REACHES FURTHER INTO A HOME.",
     "ITS NAME ENDS IN _EXT, THE WAY MANY EXTENDERS NAME THEMSELVES, OR IT SHARES A NETWORK NAME WITH A STRONGER BOX NEARBY."},
    {"A PHONE OR TABLET SHARING ITS MOBILE DATA AS A WI-FI HOTSPOT. IT GOES WHEREVER ITS OWNER GOES.",
     "ITS NETWORK NAME IS ONE A PHONE MAKES FOR ITSELF, LIKE SAM'S IPHONE, ANDROIDAP1234 OR GALAXY S24."},
    {"OPEN WI-FI HAS NO PASSWORD, SO ANYONE CAN JOIN, AND WHAT'S SENT OFTEN ISN'T SCRAMBLED. CAFES AND STORES OFTEN RUN ONE.",
     "ITS BEACON SAID IT NEEDS NO PASSWORD."},
    {"A HIDDEN NETWORK LEAVES ITS NAME BLANK. IT'S STILL THERE: DEVICES THAT KNOW THE NAME CAN JOIN. HIDING THE NAME DOESN'T MAKE IT MUCH SAFER.",
     "ITS BEACONS CARRIED AN EMPTY NETWORK NAME."},
    {"A PRINTER WITH WI-FI. MANY MAKE THEIR OWN LITTLE NETWORK (WI-FI DIRECT) SO A PHONE CAN PRINT WITHOUT A ROUTER.",
     "ITS NETWORK NAME IS ONE A PRINTER MAKES FOR ITSELF: DIRECT- AND A MAKER LIKE HP, EPSON, CANON OR BROTHER, OR HP-SETUP."},
    {"A SMART TV. MANY PUT UP THEIR OWN LITTLE NETWORK SO A PHONE CAN CAST TO THE SCREEN.",
     "ITS NETWORK NAME IS ONE A TV MAKES FOR ITSELF, LIKE [TV], [LG] OR DIRECT- AND BRAVIA, OR IT SAID OVER BLUETOOTH THAT IT'S A TELEVISION."},
    {"A ROKU STREAMING PLAYER OR ROKU TV. ITS REMOTE AND PHONE APP CAN TALK TO IT STRAIGHT OVER WI-FI.",
     "ITS WI-FI MAKER CODE BELONGS TO ROKU, OR ITS OWN LITTLE NETWORK IS NAMED DIRECT-ROKU."},
    {"A CAR. MANY HAVE WI-FI FOR AN IN-CAR HOTSPOT OR BLUETOOTH FOR THE PHONE AND KEYS.",
     "ITS NETWORK NAME IS ONE A CAR MAKES FOR ITSELF, LIKE MYCHEVROLET, AUDI_MMI OR UCONNECT, OR IT SAID OVER BLUETOOTH THAT IT'S A CAR."},
    {"A RING DOORBELL OR CAMERA. RING IS OWNED BY AMAZON. IT SENDS VIDEO OVER THE HOME'S WI-FI TO AN APP.",
     "THE FIRST HALF OF ITS WI-FI ADDRESS IS A MAKER CODE THAT BELONGS TO RING."},
    {"A HOME SECURITY CAMERA FROM WYZE, ARLO, BLINK, EUFY OR TAPO. IT SENDS VIDEO TO AN APP OVER WI-FI.",
     "ITS MAKER CODE BELONGS TO WYZE OR ARLO, OR ITS SETUP NETWORK IS NAMED LIKE TAPO_CAM, BLINK OR ARLO_VMB AND A CODE."},
    {"A PELOTON BIKE OR TREADMILL. ITS BIG SCREEN STREAMS CLASSES OVER WI-FI.",
     "THE FIRST HALF OF ITS WI-FI ADDRESS IS A MAKER CODE THAT BELONGS TO PELOTON."},
    {"A SONY PLAYSTATION: A PS3, PS4, PS5, VITA, PSP OR PORTAL. THEY USE WI-FI FOR GAMES, DOWNLOADS AND REMOTE PLAY.",
     "THE FIRST HALF OF ITS WI-FI ADDRESS IS A MAKER CODE THAT BELONGS TO SONY'S GAMES COMPANY. THE CODE NAMES THE MAKER, NOT THE MODEL."},
    {"A NINTENDO CONSOLE LIKE THE SWITCH. SWITCHES CAN ALSO TALK STRAIGHT TO EACH OTHER FOR LOCAL MULTIPLAYER.",
     "THE FIRST HALF OF ITS WI-FI ADDRESS IS A MAKER CODE THAT BELONGS TO NINTENDO."},
    {"A SONOS SPEAKER. SONOS SPEAKERS STREAM MUSIC OVER WI-FI AND CAN PLAY IN SYNC IN EVERY ROOM.",
     "ITS WI-FI MAKER CODE BELONGS TO SONOS, OR ITS BLUETOOTH DATA CARRIED SONOS'S COMPANY NUMBER (05A7)."},
    {"SOME OTHER GADGET ON WI-FI: A SMART PLUG, BULB, LAPTOP OR ANYTHING ELSE THAT JOINED A NETWORK.",
     "IT WAS HEARD ON A NETWORK, OR RUNS ITS OWN DIRECT- NETWORK, BUT NOTHING SAID WHAT IT IS."},
    {"A PHONE LOOKING FOR WI-FI. PHONES SEND PROBE REQUESTS ASKING IF NETWORKS THEY KNOW ARE NEAR. MOST USE A MADE-UP ADDRESS FOR PRIVACY.",
     "IT SENT WI-FI BUT WASN'T JOINED TO ANY NETWORK, THE WAY A PHONE SEARCHING FOR WI-FI DOES."},
    {"A LICENCE PLATE CAMERA, LIKE THE ONES FLOCK SAFETY OR VIGILANT MAKE. THEY PHOTOGRAPH THE PLATES OF PASSING CARS.",
     "THE POOM'S OWN CAMERA CHECK MATCHED IT, OR IT SENT THE BLUETOOTH MAKER NUMBER THAT FLOCK'S CAMERAS USE."},
    {"A WI-FI PINEAPPLE, A SECURITY TESTING TOOL. IT CAN PRETEND TO BE NETWORKS THAT PHONES TRUST. SECURITY TESTERS USE THEM.",
     "THE POOM'S OWN PINEAPPLE CHECK CONFIRMED IT."},
    {"A PWNAGOTCHI: A DIY GADGET, OFTEN BUILT ON A RASPBERRY PI, WITH A LITTLE FACE. IT LEARNS TO COLLECT WI-FI HANDSHAKES.",
     "PWNAGOTCHIS ANNOUNCE THEMSELVES TO EACH OTHER IN SPECIAL WI-FI BEACONS, AND THE POOM'S OWN CHECK SPOTTED ONE."},
    {"AN APPLE DEVICE: AN IPHONE, IPAD, APPLE WATCH OR MAC. APPLE GEAR SENDS BLUETOOTH MESSAGES ALL DAY FOR THINGS LIKE AIRDROP AND HANDOFF.",
     "IT SENT BLUETOOTH DATA MARKED WITH APPLE'S COMPANY NUMBER (004C)."},
    {"AIRPODS OR BEATS EARBUDS. THE CASE SENDS ITS STATUS, LIKE BATTERY LEVEL, SO A NEARBY IPHONE CAN SHOW A POP-UP.",
     "IT SENT THE APPLE MESSAGE THAT AIRPODS AND BEATS USE TO PAIR AND SHOW THEIR BATTERY."},
    {"A TRACKER, LIKE AN AIRTAG, A CHIPOLO OR A GOOGLE FIND HUB TAG, OR A LOST APPLE DEVICE. PASSING PHONES HEAR IT AND REPORT WHERE IT IS.",
     "IT SENT A FIND MY OR FIND HUB TRACKER MESSAGE, A TRACKER'S NAME LIKE CHIPOLO, OR SAID OVER BLUETOOTH THAT IT'S A TAG OR KEY RING."},
    {"A BEACON: A SMALL BOX THAT STORES AND MUSEUMS USE SO AN APP KNOWS WHICH AISLE OR ROOM YOU'RE IN.",
     "IT SENT AN IBEACON (APPLE'S BEACON FORMAT) OR EDDYSTONE (GOOGLE'S) MESSAGE."},
    {"SOME GOOGLE GADGET: A PIXEL PHONE, PIXEL WATCH, EARBUDS OR ANOTHER GOOGLE DEVICE.",
     "ITS BLUETOOTH DATA WAS MARKED WITH GOOGLE'S COMPANY NUMBER (00E0), BUT NOTHING SAID WHICH KIND OF GADGET."},
    {"SOME SAMSUNG GADGET: A PHONE, WATCH, EARBUDS, TV OR APPLIANCE. SAMSUNG MAKES ALL OF THEM.",
     "ITS BLUETOOTH DATA WAS MARKED WITH SAMSUNG'S COMPANY NUMBER (0075), BUT NOTHING SAID WHICH KIND OF GADGET."},
    {"A SAMSUNG GALAXY SMARTTAG. LIKE AN AIRTAG, PASSING GALAXY PHONES HELP FIND IT WHEN IT'S LOST.",
     "IT SENT SAMSUNG'S SMARTTAG SERVICE CODE (FD5A)."},
    {"A TILE TRACKER, THE LITTLE TAG PEOPLE CLIP TO KEYS. OTHER PEOPLE'S TILE APPS HELP FIND LOST ONES.",
     "IT SENT TILE'S BLUETOOTH SERVICE CODE (FEEC OR FEED)."},
    {"SOME GARMIN GADGET: A WATCH, BIKE COMPUTER OR OTHER GEAR. IT SENDS WORKOUTS TO A PHONE.",
     "ITS BLUETOOTH DATA WAS MARKED WITH GARMIN'S COMPANY NUMBER (0087), BUT NOTHING SAID WHICH KIND OF GADGET."},
    {"A FITBIT TRACKER OR WATCH. FITBIT IS OWNED BY GOOGLE. IT SENDS STEPS AND SLEEP TO A PHONE OVER BLUETOOTH.",
     "ITS BLUETOOTH DATA WAS MARKED WITH FITBIT'S COMPANY NUMBER (018E)."},
    {"A SMARTWATCH OR SPORTS WATCH. IT SHOWS TEXTS AND TRACKS WORKOUTS, AND TALKS TO A PHONE ALL DAY.",
     "IT SAID OVER BLUETOOTH THAT IT'S A WATCH."},
    {"A LAPTOP. WINDOWS USES BLUETOOTH TO FIND NEARBY GADGETS AND TO SHARE WITH NEARBY PCS.",
     "IT SAID OVER BLUETOOTH THAT IT'S A LAPTOP, OR SENT MICROSOFT'S NEARBY-DEVICE BEACON MARKED AS A WINDOWS LAPTOP."},
    {"A GAMEPAD OR JOYSTICK. MANY CONTROLLERS USE BLUETOOTH TO TALK TO PHONES, PCS AND CONSOLES.",
     "IT SAID OVER BLUETOOTH THAT IT'S A GAMEPAD OR A JOYSTICK."},
    {"SOME KEYBOARD, MOUSE OR OTHER INPUT GADGET. THESE USE BLUETOOTH'S HID SERVICE: HID MEANS HUMAN INTERFACE DEVICE.",
     "IT OFFERED THE HID SERVICE (1812) OR WAS MADE BY LOGITECH, BUT NOTHING SAID WHICH KIND."},
    {"A BLUETOOTH SPEAKER. IT PLAYS MUSIC SENT FROM A PHONE.",
     "IT SAID OVER BLUETOOTH THAT IT'S A SPEAKER OR A SPEAKERPHONE."},
    {"EARBUDS. MANY ANDROID ONES USE GOOGLE FAST PAIR, WHICH POPS UP ON A PHONE TO PAIR IN ONE TAP.",
     "IT SAID OVER BLUETOOTH THAT IT'S EARBUDS, OR OFFERED FAST PAIR (FE2C), WHICH EARBUDS AND HEADSETS USE."},
    {"SOME AMAZON GADGET, LIKE AN ECHO SPEAKER, FIRE TV OR KINDLE.",
     "ITS BLUETOOTH DATA WAS MARKED WITH AMAZON'S COMPANY NUMBER (0171), BUT NOTHING SAID WHICH KIND OF GADGET."},
    {"A TESLA. ITS PHONE KEY WORKS OVER BLUETOOTH: THE CAR UNLOCKS WHEN IT HEARS ITS OWNER'S PHONE.",
     "ITS BLUETOOTH NAME FIT TESLA'S PATTERN (S, 16 LETTERS AND NUMBERS, C), OR IT CARRIED TESLA'S COMPANY NUMBER OR MAKER CODE."},
    {"META'S SMART GLASSES, LIKE THE RAY-BAN ONES, WITH A CAMERA IN THE FRAME. THEY TALK TO A PHONE OVER BLUETOOTH AND WI-FI.",
     "IT CARRIED ONE OF META'S BLUETOOTH NUMBERS (LIKE 01AB), ITS NAME SAYS RAY-BAN, OR ITS WI-FI MAKER CODE IS LUXOTTICA'S."},
    {"A FLIPPER ZERO: A POCKET TOOL FOR EXPLORING RADIO, NFC AND INFRARED, WITH A DOLPHIN PET ON ITS SCREEN.",
     "ITS BLUETOOTH NAME STARTS WITH FLIPPER, OR IT OFFERED A FLIPPER SERVICE CODE (3081 TO 3083)."},
    {"A DRONE. IN THE US AND EUROPE MOST DRONES MUST BROADCAST REMOTE ID: WHERE THE DRONE AND ITS PILOT ARE, LIKE A LICENCE PLATE.",
     "IT BROADCAST A REMOTE ID, THE CODE A DRONE SENDS TO SAY IT IS ONE, OVER BLUETOOTH OR WI-FI."},
    {"A POLICE BODY CAMERA, LIKE AN AXON OR A MOTOROLA WATCHGUARD. AXON ALSO MAKES THE TASER.",
     "ITS REAL BLUETOOTH ADDRESS HAS AXON'S MAKER CODE, OR ITS NAME SAYS AXON BODY OR WATCHGUARD."},
    {"A BLUETOOTH GADGET THAT DIDN'T SAY WHAT IT IS. THE GAME ONLY NAMES A BUDDY WHEN THE SIGNAL SAYS WHAT IT IS.",
     "IT SENT BLUETOOTH MESSAGES, BUT NOTHING IN THEM NAMED A MAKER OR A KIND OF DEVICE THE GAME KNOWS."},
    {"A ZIGBEE SMART HOME: BULBS (LIKE PHILIPS HUE), PLUGS AND SENSORS THAT PASS MESSAGES ALONG TO EACH OTHER.",
     "THE POOM HEARD ZIGBEE PACKETS ON THIS CHANNEL. IT COUNTS THEM, BUT IT CAN'T READ THEM."},
    {"A SHOTSPOTTER GUNSHOT SENSOR. CITIES MOUNT THESE LISTENING BOXES ON POLES AND ROOFS TO LOCATE GUNFIRE. THE COMPANY IS NOW CALLED SOUNDTHINKING.",
     "THE FIRST HALF OF ITS WI-FI ADDRESS IS A MAKER CODE THAT BELONGS TO SHOTSPOTTER."},
    {"A SECURITY CAMERA FROM A MAKER LIKE HIKVISION, DAHUA, AXIS, REOLINK, HANWHA, LOREX, VERKADA OR GENETEC. STORES AND OFFICES USE MANY.",
     "ITS WI-FI MAKER CODE BELONGS TO A SECURITY CAMERA MAKER, OR ITS SETUP NETWORK IS A CAMERA MAKER'S NAME AND A CODE."},
    {"AN HC BLUETOOTH BOARD (LIKE HC-05 OR HC-06): A CHEAP MODULE THAT GIVES DIY PROJECTS A WIRELESS SERIAL LINK. SOME HAVE TURNED UP IN CARD SKIMMERS.",
     "ITS BLUETOOTH NAME HAS HC-03, HC-05, HC-06 OR HC-08 IN IT, THE NAME THESE BOARDS COME WITH. A NAME ALONE DOESN'T SHOW WHAT IT'S IN."},
    {"A DO-IT-YOURSELF BOARD, OFTEN BUILT ON AN ESPRESSIF ESP32 OR ESP8266 CHIP, THE SAME KIND OF CHIP INSIDE THE POOM.",
     "IT'S RUNNING A SETUP NETWORK WITH A DIY BOARD'S OWN NAME, LIKE ESP_1A2B3C, TASMOTA OR WLED-AP."},
    {"A SMART PLUG OR SWITCH THAT TURNS THINGS ON AND OFF FROM A PHONE. WHILE BEING SET UP, MANY RUN THEIR OWN LITTLE WI-FI NETWORK.",
     "ITS NETWORK NAME IS A SMART PLUG'S SETUP NAME, LIKE SHELLY, SMARTLIFE, TAPO_PLUG, WEMO OR MEROSS, OR IT SAID OVER BLUETOOTH THAT IT'S A PLUG OR OUTLET."},
    {"A GOPRO ACTION CAMERA OR A DJI CAMERA OR DRONE. THEY MAKE THEIR OWN WI-FI SO A PHONE CAN SEE THE PICTURE LIVE.",
     "ITS WI-FI MAKER CODE BELONGS TO GOPRO OR DJI, OR ITS NETWORK NAME IS ONE THEY MAKE FOR THEMSELVES, LIKE GP AND 8 NUMBERS, OR DJI-."},
    {"A DESKTOP COMPUTER: A TOWER, AN ALL-IN-ONE OR A MINI PC THAT STAYS ON A DESK.",
     "IT SAID OVER BLUETOOTH THAT IT'S A DESKTOP, OR SENT MICROSOFT'S NEARBY-DEVICE BEACON MARKED AS A WINDOWS DESKTOP."},
    {"A TABLET: A BIG TOUCH SCREEN WITH NO KEYBOARD, OR ONE THAT SNAPS OFF.",
     "IT SAID OVER BLUETOOTH THAT IT'S A TABLET, OR SENT MICROSOFT'S NEARBY-DEVICE BEACON MARKED AS A WINDOWS TABLET."},
    {"A PHONE THAT ISN'T AN APPLE ONE. PHONES TALK BLUETOOTH ALL DAY TO WATCHES, EARBUDS AND CARS.",
     "IT SAID OVER BLUETOOTH THAT IT'S A PHONE, OR SENT MICROSOFT'S NEARBY-DEVICE BEACON MARKED AS AN ANDROID PHONE."},
    {"A GAME CONSOLE. BESIDES ITS CONTROLLERS, IT MAY USE BLUETOOTH TO LET PHONES AND OTHER GADGETS NEARBY KNOW IT'S THERE.",
     "IT SAID OVER BLUETOOTH THAT IT'S A GAME CONSOLE, OR SENT MICROSOFT'S NEARBY-DEVICE BEACON MARKED AS AN XBOX."},
    {"A SOUNDBAR: A LONG SPEAKER THAT SITS UNDER A TV.",
     "IT SAID OVER BLUETOOTH THAT IT'S A SOUNDBAR, OR ITS NAME HAS SOUNDBAR IN IT."},
    {"HEADPHONES OR A HEADSET THAT GO OVER OR ON THE EARS.",
     "IT SAID OVER BLUETOOTH THAT IT'S HEADPHONES, A HEADSET OR A NECKBAND."},
    {"SOME BOSE OR JBL SOUND GEAR: A SPEAKER, HEADPHONES OR EARBUDS. JBL IS PART OF HARMAN, WHICH SAMSUNG OWNS.",
     "ITS DATA HAD BOSE'S OR HARMAN'S COMPANY NUMBER (009E OR 0057), BUT NOTHING SAID WHICH KIND OF GADGET."},
    {"A HOME AUDIO OR VIDEO BOX: AN AMP, RECEIVER, RADIO, TURNTABLE, DISC PLAYER OR TV BOX.",
     "IT SAID OVER BLUETOOTH THAT IT'S AUDIO OR VIDEO EQUIPMENT."},
    {"A COMPUTER MONITOR OR ANOTHER KIND OF SCREEN.",
     "IT SAID OVER BLUETOOTH THAT IT'S A MONITOR OR A DISPLAY."},
    {"A PROJECTOR. IT THROWS A PICTURE ONTO A WALL OR A SCREEN.",
     "IT SAID OVER BLUETOOTH THAT IT'S A PROJECTOR."},
    {"TV STREAMING GEAR, LIKE A CHROMECAST, A FIRE TV OR AN ANDROID TV. IT PLAYS SHOWS FROM THE INTERNET ON A TV.",
     "ITS NETWORK NAME IS ONE IT MAKES FOR ITSELF, LIKE CHROMECAST AND A NUMBER, OR DIRECT- AND FIRETV."},
    {"A SMART FRIDGE OR FREEZER. SOME CAN TELL A PHONE THE DOOR IS OPEN OR THE FILTER NEEDS CHANGING.",
     "IT SAID OVER BLUETOOTH THAT IT'S A FRIDGE OR A FREEZER."},
    {"A SMART OVEN. SOME CAN BE PREHEATED FROM A PHONE.",
     "IT SAID OVER BLUETOOTH THAT IT'S AN OVEN."},
    {"A SMART MICROWAVE. A PHONE APP CAN SET IT GOING OR TELL YOU WHEN THE FOOD IS READY.",
     "IT SAID OVER BLUETOOTH THAT IT'S A MICROWAVE."},
    {"A SMART WASHING MACHINE. IT CAN TELL A PHONE WHEN THE WASH IS DONE.",
     "IT SAID OVER BLUETOOTH THAT IT'S A WASHING MACHINE."},
    {"A SMART CLOTHES DRYER. IT CAN TELL A PHONE WHEN THE CLOTHES ARE DRY.",
     "IT SAID OVER BLUETOOTH THAT IT'S A DRYER."},
    {"A SMART COFFEE MAKER. IT CAN BE STARTED FROM A PHONE, SO THE COFFEE IS READY WHEN YOU ARE.",
     "IT SAID OVER BLUETOOTH THAT IT'S A COFFEE MAKER."},
    {"A SMALL SMART APPLIANCE: A TOASTER, IRON, HAIR DRYER, CURLING IRON, RICE COOKER OR STEAMER.",
     "IT SAID OVER BLUETOOTH THAT IT'S ONE OF THESE SMALL APPLIANCES."},
    {"A VACUUM CLEANER YOU PUSH.",
     "IT SAID OVER BLUETOOTH THAT IT'S A VACUUM CLEANER."},
    {"A ROBOT VACUUM. IT CLEANS BY ITSELF AND MAPS THE ROOMS AS IT GOES.",
     "IT SAID OVER BLUETOOTH THAT IT'S A ROBOT VACUUM, OR ITS SETUP NETWORK IS NAMED ROOMBA-."},
    {"A SMART LIGHT: A BULB OR A LAMP YOU CAN DIM OR CHANGE COLOUR FROM A PHONE.",
     "IT SAID OVER BLUETOOTH THAT IT'S A LIGHT OR A LAMP."},
    {"A SMART THERMOSTAT ON THE WALL. IT SETS THE HEAT AND COOLING FROM A PHONE.",
     "IT SAID OVER BLUETOOTH THAT IT'S A THERMOSTAT."},
    {"A SMART HEATER, RADIATOR, BOILER OR HEAT PUMP.",
     "IT SAID OVER BLUETOOTH THAT IT'S HEATING GEAR."},
    {"A SMART AIR CONDITIONER. IT CAN BE TURNED ON OR SET FROM A PHONE BEFORE ANYONE GETS HOME.",
     "IT SAID OVER BLUETOOTH THAT IT'S AN AIR CONDITIONER."},
    {"A SMART HUMIDIFIER OR DEHUMIDIFIER. IT ADDS OR TAKES WATER FROM THE AIR.",
     "IT SAID OVER BLUETOOTH THAT IT'S A HUMIDIFIER OR DEHUMIDIFIER."},
    {"A SMART FAN: A CEILING, DESK, WALL OR STANDING FAN.",
     "IT SAID OVER BLUETOOTH THAT IT'S A FAN."},
    {"A SMART LOCK. A PHONE CAN UNLOCK IT OVER BLUETOOTH.",
     "IT SAID OVER BLUETOOTH THAT IT'S A LOCK OR A DOOR CONTROLLER."},
    {"A GARAGE DOOR OPENER OR A GATE, OPENED FROM A PHONE.",
     "IT SAID OVER BLUETOOTH THAT IT'S A GARAGE DOOR OR A GATE."},
    {"SMART BLINDS, SHADES OR CURTAINS THAT OPEN AND CLOSE BY THEMSELVES.",
     "IT SAID OVER BLUETOOTH THAT IT'S A WINDOW COVERING, BLINDS, AN AWNING OR CURTAINS."},
    {"A POWER BANK: A BATTERY TO CHARGE A PHONE ON THE GO.",
     "IT SAID OVER BLUETOOTH THAT IT'S A POWER BANK."},
    {"A SMART SMOKE, FIRE OR GAS ALARM.",
     "IT SAID OVER BLUETOOTH THAT IT'S A SMOKE, FIRE, FLAME OR GAS SENSOR."},
    {"A LEAK SENSOR. IT SITS ON THE FLOOR AND WARNS WHEN IT GETS WET.",
     "IT SAID OVER BLUETOOTH THAT IT'S A LEAK OR RAIN SENSOR."},
    {"A MOTION, DOOR OR WINDOW SENSOR. IT TELLS A SMART HOME WHEN SOMETHING MOVES OR OPENS.",
     "IT SAID OVER BLUETOOTH THAT IT'S A MOTION, CONTACT, OCCUPANCY OR PROXIMITY SENSOR."},
    {"A WEATHER OR AIR SENSOR: TEMPERATURE, HUMIDITY, AIR QUALITY, LIGHT OR WIND.",
     "IT SAID OVER BLUETOOTH THAT IT'S ONE OF THESE SENSORS."},
    {"A SMART LIGHT SWITCH OR BUTTON.",
     "IT SAID OVER BLUETOOTH THAT IT'S A SWITCH OR A BUTTON."},
    {"AN ELECTRONIC PRICE TAG OR SIGN. STORES CHANGE PRICES ON THESE LITTLE SCREENS BY RADIO.",
     "IT SAID OVER BLUETOOTH THAT IT'S AN ELECTRONIC LABEL OR A DIGITAL SIGN."},
    {"AN ELECTRIC SCOOTER, MOPED OR MOTORBIKE.",
     "IT SAID OVER BLUETOOTH THAT IT'S A SCOOTER, MOPED, MOTORBIKE OR ANOTHER TWO OR THREE-WHEELER."},
    {"A BIG VEHICLE: A TRUCK, BUS, TRACTOR, CAMPER OR MOTORHOME.",
     "IT SAID OVER BLUETOOTH THAT IT'S ONE OF THESE BIG VEHICLES."},
    {"A BIKE SENSOR OR BIKE COMPUTER. IT COUNTS SPEED, PEDALLING OR POWER.",
     "IT SAID OVER BLUETOOTH THAT IT'S CYCLING GEAR, OR OFFERED THE CYCLING SPEED SERVICE (1816)."},
    {"A STEP SENSOR: A POD ON A SHOE OR A HIP THAT COUNTS RUNNING STEPS.",
     "IT SAID OVER BLUETOOTH THAT IT'S A WALKING OR RUNNING SENSOR, OR OFFERED THE RUNNING SPEED SERVICE (1814)."},
    {"A HEART RATE STRAP WORN AROUND THE CHEST DURING WORKOUTS.",
     "IT SAID OVER BLUETOOTH THAT IT'S A HEART RATE SENSOR, OR OFFERED THE HEART RATE SERVICE (180D)."},
    {"SNAP SPECTACLES: SNAP'S GLASSES THAT SHOW PICTURES IN FRONT OF YOUR EYES.",
     "IT CARRIED SNAP'S BLUETOOTH COMPANY NUMBER (03C2)."},
    {"A BLUETOOTH KEYBOARD. IT SENDS EVERY KEY PRESS TO A COMPUTER, TABLET OR PHONE WITH NO WIRE.",
     "IT SAID OVER BLUETOOTH THAT IT'S A KEYBOARD."},
    {"A BLUETOOTH MOUSE OR TOUCHPAD.",
     "IT SAID OVER BLUETOOTH THAT IT'S A MOUSE OR A TOUCHPAD."},
    {"A REMOTE CONTROL, LIKE A TV REMOTE OR A SLIDE CLICKER.",
     "IT SAID OVER BLUETOOTH THAT IT'S A REMOTE OR A PRESENTATION REMOTE."},
    {"AN XBOX CONTROLLER. NEWER ONES CAN CONNECT TO PHONES AND PCS OVER BLUETOOTH LOW ENERGY.",
     "ITS BLUETOOTH NAME HAD XBOX IN IT. IT ONLY CALLS OUT LIKE THIS WHILE IT PAIRS OR RECONNECTS."},
    {"A RASPBERRY PI: A SMALL, CHEAP COMPUTER THE SIZE OF A CARD. PEOPLE USE THEM FOR HOME SERVERS, RETRO GAMES AND ROBOTS.",
     "ITS WI-FI ADDRESS STARTS WITH A MAKER CODE THAT BELONGS TO RASPBERRY PI, LIKE B8:27:EB OR DC:A6:32."},
    {"A CLOCK THAT TALKS BLUETOOTH, LIKE A SMART ALARM CLOCK OR A WALL CLOCK THAT A PHONE CAN SET.",
     "IT SAID OVER BLUETOOTH THAT IT'S A CLOCK."},
    {"SMART GLASSES FROM A MAKER THE POOM CAN'T NAME, WITH SPEAKERS, A CAMERA OR A LITTLE SCREEN IN THE FRAME.",
     "IT SAID OVER BLUETOOTH THAT IT'S GLASSES, WITH NO META OR SNAP NUMBER."},
    {"A BARCODE SCANNER, LIKE THE ONES AT A STORE'S TILL OR IN A WAREHOUSE. IT SENDS EACH CODE IT READS WITH NO WIRE.",
     "IT SAID OVER BLUETOOTH THAT IT'S A BARCODE SCANNER."},
    {"A MEDIA PLAYER: A GADGET MADE TO PLAY MUSIC OR VIDEO.",
     "IT SAID OVER BLUETOOTH THAT IT'S A MEDIA PLAYER."},
    {"SOMETHING THAT MAKES SOUND FOR A ROOM OR A CROWD: A WIRELESS MICROPHONE, AN ALARM, A BELL, A HORN OR A SPEAKER SYSTEM AT A DESK OR KIOSK.",
     "IT SAID OVER BLUETOOTH THAT IT'S A SOUND SOURCE, LIKE A MICROPHONE, ALARM, BELL OR HORN."},
    {"A GPS POD OR DISPLAY FOR OUTDOOR SPORTS, LIKE THE ONES HIKERS, RUNNERS AND CYCLISTS USE TO SEE WHERE THEY ARE.",
     "IT SAID OVER BLUETOOTH THAT IT'S A LOCATION POD OR DISPLAY FOR OUTDOOR SPORTS."},
    {"A SMART WORKSHOP TOOL, LIKE A TORQUE WRENCH, A DIGITAL CALIPER OR A GAUGE THAT SENDS ITS READINGS TO A PHONE OR COMPUTER.",
     "IT SAID OVER BLUETOOTH THAT IT'S A MEASURING TOOL OR A WORKSHOP TOOL."},
    {"AN AIRCRAFT, LIKE A LIGHT PLANE, A MICROLIGHT OR A PARAGLIDER, SENDING OUT ITS OWN BLUETOOTH SIGNAL.",
     "IT SAID OVER BLUETOOTH THAT IT'S AN AIRCRAFT. VERY FEW DO, SO IT'S A LEGEND."},
};
/* ---- learn: a beast's stats, what it is and how it was found ---- */

#define LEARN_PAGES (4)

static void start_learning(sm_game_t *g, int pos, uint8_t back)
{
    if (kept_beast(g, pos) == 0)
    {
        return;
    }
    g->learn_slot = pos;
    g->learn_page = 0;
    g->learn_back = back;
    go(g, SC_LEARN);
    snd_click(g, 2400U);
}

static void draw_learn(sm_game_t *g)
{
    const sm_beast_t *bst = kept_beast(g, g->learn_slot);
    if (bst == 0)
    {
        return;
    }
    const uint8_t t = bst->type;
    const uint8_t radio = beast_radio(bst);   /* the radio it was really heard on */
    char b[32];
    int n;
    /* top line: what this page is, and which page */
    const char *head = (g->learn_page == 0) ? beast_name(bst)
                     : ((g->learn_page == 1) ? "ITS STORY"
                     : ((g->learn_page == 2) ? "WHAT IT IS" : "HOW THE POOM KNEW"));
    (void)text(g, 5, 4, head, F_SMALL, C_WHITE);
    n = sm_cat_int(b, 32, 0, g->learn_page + 1);
    n = sm_cat(b, 32, n, "/");
    (void)sm_cat_int(b, 32, n, LEARN_PAGES);
    (void)text(g, 122 - text_w(b, F_SMALL), 4, b, F_SMALL, C_WHITE);
    hline(g, 4, 11, 120, C_WHITE);
    if (g->learn_page == 0)
    {
        /* its size and rarity, its value and the scores that made it */
        creature(g, t, bst->look, 4, 18, stage_of(bst), true);
        const int x = 42;
        const uint8_t st = stage_of(bst);
        n = sm_cat(b, 32, 0, (st >= 3U) ? "MEGA, " : ((st == 2U) ? "BIG, " : ""));
        (void)sm_cat(b, 32, n, s_rarity_name[s_types[t].rarity]);
        (void)text(g, x, 15, b, F_SMALL, C_WHITE);
        n = sm_cat(b, 32, 0, "VALUE ");
        n = sm_cat_int(b, 32, n, (int)bst->value);
        (void)sm_cat(b, 32, n, "/50");
        (void)text(g, x, 22, b, F_SMALL, C_WHITE);
        static const char *const what[3] = {"SIGNAL ", "STEADY ", "SPEED "};
        for (int k = 0; k < 3; ++k)
        {
            n = sm_cat(b, 32, 0, what[k]);
            if (bst->pts[k] == SM_PTS_UNKNOWN)
            {
                (void)sm_cat(b, 32, n, "?");
            }
            else
            {
                n = sm_cat_int(b, 32, n, (int)bst->pts[k]);
                (void)sm_cat(b, 32, n, "/10");
            }
            (void)text(g, x, 31 + k * 7, b, F_SMALL, C_WHITE);
        }
    }
    else if (g->learn_page == 1)
    {
        /* how you caught it and how big it has grown */
        n = sm_cat(b, 32, 0, "CATCH NO. ");
        n = sm_cat_int(b, 32, n, bst->no);
        n = sm_cat(b, 32, n, " ON ");
        (void)sm_cat(b, 32, n, (radio == SM_RADIO_WIFI) ? "WI-FI" : ((radio == SM_RADIO_BLE) ? "BLUETOOTH" : "ZIGBEE"));
        (void)text(g, 5, 19, b, F_SMALL, C_WHITE);
        n = sm_cat(b, 32, 0, "THIS KIND CAUGHT: ");
        (void)sm_cat_int(b, 32, n, g->save.count[t]);
        (void)text(g, 5, 30, b, F_SMALL, C_WHITE);
        const uint8_t st = stage_of(bst);
        (void)text(g, 5, 41, (st >= 3U) ? "IT'S MEGA: FULLY GROWN" : ((st == 2U) ? "IT'S BIG, AND COULD GO MEGA" : "IT COULD GROW ONE DAY"), F_SMALL, C_WHITE);
    }
    else if (g->learn_page == 2)
    {
        text_wrap_mid(g, 5, 13, 54, 118, s_learn[t][0], C_WHITE);
    }
    else
    {
        text_wrap_mid(g, 5, 13, 54, 118, s_learn[t][1], C_WHITE);
    }
    (void)text(g, 5, 56, (g->learn_page + 1 < LEARN_PAGES) ? "A NEXT" : "A DONE", F_SMALL, C_WHITE);
    text_c(g, 64, 56, "< >", F_SMALL, C_WHITE);
    (void)text(g, 122 - text_w("B BACK", F_SMALL), 56, "B BACK", F_SMALL, C_WHITE);
}

/* ---- the catch ---- */

static void start_encounter(sm_game_t *g)
{
    const sm_spot_t *s = &g->spot[g->target];
    g->enc_type = s->type;
    g->enc_id = s->id;
    g->enc_look = look_of(s->id ^ g->save.salt);
    g->enc_rarity = s_types[s->type].rarity;
    g->enc_radio = s->radio;
    g->enc_phase = PH_SENSE;
    g->enc_phase_ms = g->now;
    g->enc_lock = 0.0f;
    g->enc_spook = 0.0f;
    g->enc_spook_peak = 0.0f;
    g->enc_scared = false;
    g->enc_revealed = false;
    g->enc_warned = false;
    g->enc_meter = 0.0f;
    g->enc_presses = 0;
    g->enc_shake_hit = 0.0f;
    g->enc_hold_ms = 0U;
    g->enc_table_ms = 0U;
    g->enc_rssi = s->ema;
    g->enc_last_lock_tick = g->now;
    /* turning the POOM off in the middle of a catch doesn't skip the wait either */
    g->save.wait_s = (uint16_t)(SM_GAP_MIN / 1000U);
    g->save_dirty = true;
    g->save_now = true;
    go(g, SC_ENCOUNTER);
    tune_start(g);
    tone(g, 330U, 60U);
    tone(g, 0U, 40U);
    tone(g, 262U, 90U);
    fx_start(g, FX_NONE);
}

/* 0 to 10 points from a 0..1 score */
static uint8_t pts10(float f)
{
    return (uint8_t)(sm_clampf(f, 0.0f, 1.0f) * 10.0f + 0.5f);
}

/* How good a catch this was: its rarity sets the start, then how close you got (signal),
   how still you stayed while it was sensed and analyzed, and how fast you filled the bar add up to
   10 each. */
static void score_catch(sm_game_t *g)
{
    const uint8_t t = g->enc_type;
    const uint8_t rar = g->enc_rarity;
    /* signal: from just catchable up to right next to it */
    float rssi = g->enc_rssi;
    for (int i = 0; i < SM_SPOTS; ++i)
    {
        if (g->spot[i].used && (g->spot[i].id == g->enc_id) && (g->spot[i].ema > rssi))
        {
            rssi = g->spot[i].ema;
        }
    }
    const float lo = (float)s_types[t].catch_rssi;
    g->enc_pts[0] = pts10((rssi - lo) / (SM_LEVEL_CLOSE - lo));
    /* steady: never nervous and done in the least time = full; nervous or slow takes it down */
    const float ideal = (float)(s_sense_ms[rar] + s_analyze_ms[rar]);
    const float slow = 1.0f - ((float)g->enc_hold_ms - ideal) / (2.0f * ideal);
    g->enc_pts[1] = pts10(sm_clampf(slow, 0.0f, 1.0f) * (1.0f - g->enc_spook_peak));
    if ((g->enc_table_ms * 3U > g->enc_hold_ms) && (g->enc_pts[1] > SM_TABLE_PTS))
    {
        g->enc_pts[1] = SM_TABLE_PTS;   /* the table was steady, not you */
    }
    /* speed: filled the bar in the first 40% of the time = full, at the last moment = none */
    const uint32_t took = g->now - g->enc_phase_ms;
    const float lim = (float)s_mash_ms[rar];
    g->enc_pts[2] = pts10((lim - (float)took) / (lim * (1.0f - SM_LEVEL_FAST)));
    unsigned lv = (unsigned)s_level_base[rar] + g->enc_pts[0] + g->enc_pts[1] + g->enc_pts[2];
    g->enc_level = (uint8_t)((lv > SM_LEVEL_MAX) ? SM_LEVEL_MAX : ((lv < 1U) ? 1U : lv));
}

/* the next surprise: this many more catches, then one of your buddies grows */
static void grow_later(sm_game_t *g)
{
    g->save.grow_at = g->save.total + SM_GROW_MIN + rnd(g) % (SM_GROW_MAX - SM_GROW_MIN + 1U);
    g->save_dirty = true;
}

static void caught(sm_game_t *g)
{
    score_catch(g);
    const uint8_t t = g->enc_type;
    g->enc_new_type = slot_of(g, t) == 0;
    if (g->save.count[t] < 65535U)
    {
        g->save.count[t]++;
    }
    g->save.total++;
    remember_id(g, g->enc_id);
    sm_beast_t *b = &g->fresh;
    sm_zero(b, sizeof(*b));
    b->type = t;
    b->look = g->enc_look;
    b->level = (uint8_t)((g->enc_level & SM_LEVEL_BITS)
                         | ((g->enc_radio < SM_RADIO_NONE) ? ((unsigned)(g->enc_radio + 1U) << 6) : 0U));   /* and its radio */
    b->value = g->enc_level;
    for (int k = 0; k < 3; ++k)
    {
        b->pts[k] = g->enc_pts[k];
    }
    b->no = (uint16_t)((g->save.total < 65535U) ? g->save.total : 65535U);
    if (g->save.grow_at == 0U)
    {
        grow_later(g);
    }
    if (g->enc_new_type)
    {
        g->save.slots[t] = *b;   /* a new kind fills its slot; another of a kind you have waits for you to choose */
    }
    g->enc_all = g->enc_new_type && (g->save.cheered == 0U) && (kinds_caught(g) >= SM_TYPES);   /* the last kind: the ending comes next */
    g->enc_mile = (g->enc_new_type && !g->enc_all && is_milestone(kinds_caught(g))) ? (uint8_t)kinds_caught(g) : 0U;
    count_catch_here(g, t);
    drop_target(g);
    wait_gap(g);
    g->save_dirty = true;
    g->save_now = true;
    go(g, SC_CAUGHT);
    snd_caught(g, g->enc_rarity);
    fx_start(g, FX_CAUGHT);
}

static void fled(sm_game_t *g)
{
    for (int i = 0; i < SM_SPOTS; ++i)
    {
        if (g->spot[i].used && (g->spot[i].id == g->enc_id))
        {
            g->spot[i].retry_ms = g->now + SM_RETRY_MS;
        }
    }
    drop_target(g);
    wait_miss(g, true);
    go(g, SC_FLED);
    if (g->enc_scared)
    {
        snd_scared(g);
    }
    else
    {
        snd_fled(g);
    }
    fx_start(g, FX_FLED);
}

/* rings pulsing out from the middle */
static void pulse_rings(sm_game_t *g, int cx, int cy, uint32_t period)
{
    for (int k = 0; k < 3; ++k)
    {
        const uint32_t p = (g->now + (uint32_t)k * (period / 3U)) % period;
        const int r = 7 + (int)(p * 19U / period);   /* starts clear of the "?" in the middle */
        circle(g, cx, cy, r, C_WHITE, r > 16);
    }
}

static void draw_encounter(sm_game_t *g)
{
    const uint32_t in = g->now - g->enc_phase_ms;
    const uint8_t t = g->enc_type;
    const bool known = g->save.count[t] > 0U;
    const bool blink = no_flash(g) || (((g->now / 150U) & 1U) == 0U);
    char b[28];
    const int cx = 28, cy = 32;   /* the middle of the left side */
    if (g->enc_phase == PH_SENSE)
    {
        /* something's out there: you can't see it yet */
        pulse_rings(g, cx, cy, 2000U);
        text_c(g, cx, cy - 4, "?", F_BIG, C_WHITE);
        const bool nervous = g->enc_spook > 0.25f;
        if (!nervous || blink)
        {
            (void)text(g, 62, 5, nervous ? "YOU'RE" : "STAY", F_BIG, C_WHITE);
            (void)text(g, 62, 14, nervous ? "MOVING!" : "STILL", F_BIG, C_WHITE);
        }
        (void)text(g, 62, 25, "DETECTING", F_SMALL, C_WHITE);
        (void)text(g, 62, 32, "BUDDY...", F_SMALL, C_WHITE);
        draw_bar(g, 62, 39, 60, g->enc_lock);
        if (g->imu_ok)
        {
            /* how scared it is: empty is good */
            (void)text(g, 62, 48, "SCARED", F_SMALL, C_WHITE);
            draw_bar(g, 92, 48, 30, g->enc_spook);
        }
        (void)text(g, 62, 56, "B RUN", F_SMALL, C_WHITE);
        return;
    }
    if (g->enc_phase == PH_ANALYZE)
    {
        /* its shape shows, a scan line going over it */
        beast_draw(g, t, (uint8_t)(g->enc_look & 0x40U), anim_frame(g, t, 400), cx - 16, cy - 16, SP_SHADOW);
        const int sy = cy - 16 + (int)((g->now / 40U) % 32U);
        apart_begin(g);   /* the scan line passes behind the shape, never touching it */
        hline(g, cx - 17, sy, 34, C_WHITE);   /* a pixel clear of the box each side */
        apart_end();
        rect(g, cx - 19, cy - 19, 38, 38, C_WHITE);
        const bool nervous = g->enc_spook > 0.25f;
        if (nervous)
        {
            if (blink)
            {
                (void)text(g, 62, 5, "YOU'RE", F_BIG, C_WHITE);
                (void)text(g, 62, 14, "MOVING!", F_BIG, C_WHITE);
            }
        }
        else
        {
            (void)text(g, 62, 5, "ANALYZING", F_SMALL, C_WHITE);
            (void)text(g, 62, 12, radio_label(g->enc_radio), F_SMALL, C_WHITE);
        }
        (void)text(g, 62, 23, g->enc_revealed ? s_rarity_name[g->enc_rarity] : "RARITY ???", F_SMALL, C_WHITE);
        (void)text(g, 62, 30, known ? "YOU HAVE ONE" : "NEW KIND?", F_SMALL, C_WHITE);
        draw_bar(g, 62, 39, 60, g->enc_lock);
        if (g->imu_ok)
        {
            (void)text(g, 62, 48, "SCARED", F_SMALL, C_WHITE);
            draw_bar(g, 92, 48, 30, g->enc_spook);
        }
        (void)text(g, 62, 56, "B RUN", F_SMALL, C_WHITE);
        return;
    }
    if (g->enc_phase == PH_INTRO)
    {
        /* it comes into view from the top down, after two flashes */
        if (!no_flash(g) && ((in < 150U) || ((in > 300U) && (in < 400U))))
        {
            fill(g, 2, 2, 124, 60, C_WHITE);   /* a flash: nothing else shows through it */
            return;
        }
        creature(g, t, g->enc_look, cx - 16, cy - 16, 1U, true);
        if (in < 700U)
        {
            const int shown = (int)(in * 34U / 700U);
            /* a clear row above the edge, and wide enough to hide a grown beast's sparkles beside it */
            fill(g, cx - 26, cy - 19 + shown, 54, 37 - shown, C_BLACK);
            hline(g, cx - 18, cy - 18 + shown, 36, C_WHITE);
        }
        (void)text(g, 62, 14, "A WILD", F_BIG, C_WHITE);
        int n = sm_cat(b, 28, 0, s_types[t].name);
        (void)sm_cat(b, 28, n, "!");
        (void)text(g, 62, 25, b, F_BIG, C_WHITE);
        (void)text(g, 62, 37, s_rarity_name[g->enc_rarity], F_SMALL, C_WHITE);
        (void)text(g, 62, 45, known ? "" : "NEW KIND!", F_SMALL, C_WHITE);
        return;
    }
    /* PH_MASH: it squirms more the fuller the bar */
    const int amp = 1 + (int)(g->enc_meter / 40.0f);
    const int wob = (((g->now / (no_flash(g) ? 400U : 90U)) & 1U) == 0U) ? amp : -amp;
    creature(g, t, g->enc_look, cx - 16 + wob, cy - 16, 1U, true);
    apart_begin(g);   /* the rings break round the beast instead of touching it */
    circle(g, cx, cy, 21, C_WHITE, false);
    circle(g, cx, cy, 23, C_WHITE, true);
    apart_end();
    (void)text(g, 62, 5, "MASH A!", F_BIG, C_WHITE);
    title_a_button(g, 114, 12);   /* the A button, with a ring pulsing round it */
    if (no_flash(g) || (((g->now / 160U) & 1U) == 0U))
    {
        circle(g, 114, 12, 7, C_WHITE, true);
    }
    (void)text(g, 62, 16, "REEL IT IN", F_SMALL, C_WHITE);
    draw_bar(g, 62, 23, 60, g->enc_meter / 100.0f);
    const uint32_t lim = s_mash_ms[g->enc_rarity];
    const float left = (in < lim) ? (float)(lim - in) / (float)lim : 0.0f;
    (void)text(g, 62, 32, "TIME", F_SMALL, C_WHITE);
    draw_bar(g, 92, 32, 30, left);
    if (g->imu_ok)
    {
        /* the holding still is over */
        (void)text(g, 62, 41, "MOVE ALL", F_SMALL, C_WHITE);
        (void)text(g, 62, 47, "YOU LIKE!", F_SMALL, C_WHITE);
    }
    (void)text(g, 62, 56, "B RUN", F_SMALL, C_WHITE);
}

static void draw_caught(sm_game_t *g)
{
    const sm_beast_t *bst = kept_beast(g, POS_FRESH);
    if (bst == 0)
    {
        return;
    }
    const uint8_t t = bst->type;
    const uint32_t in = g->now - g->screen_ms;
    const int bounce = (in < 600U) ? (int)((600U - in) / 100U) * ((((in / 100U) & 1U) == 0U) ? -1 : 1) : 0;
    creature(g, t, bst->look, 14, 13 + bounce, 1U, true);   /* centred on the left */
    (void)text(g, 62, 6, "CAUGHT!", F_BIG, C_WHITE);
    char b[28];
    const char *nm = beast_name(bst);
    (void)text(g, 62, 17, nm, (text_w(nm, F_BIG) <= 60) ? F_BIG : F_SMALL, C_WHITE);
    /* its value counts up, then what it came from takes turns with the news */
    const unsigned lv = bst->value;
    const unsigned shown = (in < 900U) ? (1U + (lv - 1U) * in / 900U) : lv;
    int n = sm_cat(b, 28, 0, "VALUE ");
    (void)sm_cat_int(b, 28, n, (int)shown);
    (void)text(g, 62, 28, b, F_BIG, C_WHITE);
    if ((in > 900U) && ((((in - 900U) / 3300U) & 1U) == 0U))
    {
        /* what it came from, one line at a time */
        static const char *const what[3] = {"SIGNAL +", "STEADY +", "SPEED +"};
        const int k = (int)(((in - 900U) / 1100U) % 3U);
        n = sm_cat(b, 28, 0, what[k]);
        (void)sm_cat_int(b, 28, n, g->enc_pts[k]);
        (void)text(g, 62, 39, b, F_SMALL, C_WHITE);
    }
    else if (in > 900U)
    {
        (void)text(g, 62, 39, g->enc_new_type ? "NEW KIND!" : "YOU HAVE ONE.", F_SMALL, C_WHITE);
        if (!g->enc_new_type)
        {
            (void)text(g, 62, 46, "COMPARE THEM", F_SMALL, C_WHITE);
        }
    }
    if (in > 800U)
    {
        if (g->enc_new_type)
        {
            (void)text(g, 62, 56, "A OK", F_SMALL, C_WHITE);
            (void)text(g, 122 - text_w("^ NAME", F_SMALL), 56, "^ NAME", F_SMALL, C_WHITE);
        }
        else
        {
            (void)text(g, 122 - text_w("A COMPARE", F_SMALL), 56, "A COMPARE", F_SMALL, C_WHITE);
        }
        (void)text(g, 5, 56, "| LEARN", F_SMALL, C_WHITE);
    }
    /* sparkles burst out at first (drawn last, so they keep clear of everything else) */
    if (in < 1200U)
    {
        for (int k = 0; k < 6; ++k)
        {
            const int a = k * 11 + (int)(in / 60U);
            const int r = 12 + (int)(in / 200U);
            sparkle(g, 30 + (sm_cos(a) * r) / 127, 29 + (sm_sin(a) * r) / 127, false);
        }
    }
}

/* ---- another of a kind you have: compare the two, then keep yours or swap ---- */

static void start_swap(sm_game_t *g)
{
    g->swap_sel = 0U;   /* yours is picked to start with, so pressing A never loses it */
    go(g, SC_SWAP);
    fx_start(g, FX_NONE);
    snd_click(g, 1600U);
}

static void finish_swap(sm_game_t *g, bool swap)
{
    if (swap)
    {
        g->save.slots[g->fresh.type] = g->fresh;   /* the old one leaves, with its name and size */
        g->save_dirty = true;
        g->save_now = true;
        snd_swap(g);
    }
    else
    {
        snd_keep(g);
    }
    g->fresh.no = 0U;
    go(g, SC_RADAR);
    fx_start(g, FX_NONE);
    flash_msg(g, swap ? "SWAPPED!" : "KEPT YOURS", 1800U);
}

/* a little arrow beside the better of the two numbers */
static void better_mark(sm_game_t *g, int x, int y)
{
    vline(g, x, y, 5, C_WHITE);
    vline(g, x + 1, y + 1, 3, C_WHITE);
    px(g, x + 2, y + 2, C_WHITE);
}

static void draw_swap(sm_game_t *g)
{
    const uint8_t t = g->fresh.type;
    const sm_beast_t *own = slot_of(g, t);
    if (own == 0)
    {
        return;
    }
    char b[28];
    (void)text(g, 5, 4, s_types[t].name, F_SMALL, C_WHITE);
    /* two columns: yours, then the new one. The picked one's heading is lit. */
    static const char *const head[2] = {"YOURS", "NEW"};
    static const int cx[2] = {65, 105};
    for (int c = 0; c < 2; ++c)
    {
        const bool on = (int)g->swap_sel == c;
        if (on)
        {
            fill(g, cx[c] - 15, 3, 31, 7, C_WHITE);
        }
        text_c(g, cx[c], 4, head[c], F_SMALL, on ? C_BLACK : C_WHITE);
    }
    hline(g, 4, 11, 120, C_WHITE);
    static const char *const row[5] = {"VALUE", "SIGNAL", "STEADY", "SPEED", "SIZE"};
    const sm_beast_t *two[2] = {own, &g->fresh};
    const bool grown = own->grown != 0U;   /* yours has grown: that's something to weigh up too */
    for (int r = 0; r < (grown ? 5 : 4); ++r)
    {
        const int y = grown ? (15 + r * 8) : (17 + r * 10);
        (void)text(g, 5, y, row[r], F_SMALL, C_WHITE);
        if (r == 4)
        {
            text_c(g, cx[0], y, (stage_of(own) >= 3U) ? "MEGA" : "BIG", F_SMALL, C_WHITE);
            text_c(g, cx[1], y, "NORMAL", F_SMALL, C_WHITE);
            better_mark(g, cx[0] - 13, y);
            break;
        }
        int v[2];
        for (int c = 0; c < 2; ++c)
        {
            v[c] = (r == 0) ? (int)two[c]->value : (int)two[c]->pts[r - 1];
            const bool unknown = (r >= 1) && (two[c]->pts[r - 1] == SM_PTS_UNKNOWN);
            if (unknown)
            {
                v[c] = -1;
            }
            (void)sm_cat_int(b, 28, 0, v[c]);
            text_c(g, cx[c], y, unknown ? "?" : b, F_SMALL, C_WHITE);
        }
        if ((v[0] >= 0) && (v[1] >= 0) && (v[0] != v[1]))
        {
            better_mark(g, cx[(v[1] > v[0]) ? 1 : 0] - 13, y);
        }
    }
    (void)text(g, 5, 56, "<> PICK", F_SMALL, C_WHITE);
    const char *k = (g->swap_sel == 0U) ? "A KEEP YOURS" : "A SWAP";
    (void)text(g, 122 - text_w(k, F_SMALL), 56, k, F_SMALL, C_WHITE);
}

/* are you sure? Only for swapping: it's the one choice that loses something for good */
static void draw_sure(sm_game_t *g)
{
    const sm_beast_t *own = slot_of(g, g->fresh.type);
    if (own == 0)
    {
        return;
    }
    text_c(g, 64, 5, "ARE YOU SURE?", F_BIG, C_WHITE);
    hline(g, 4, 15, 120, C_WHITE);
    char b[40];
    int n = sm_cat(b, 40, 0, "SWAP ");
    n = sm_cat(b, 40, n, beast_name(own));
    (void)sm_cat(b, 40, n, " FOR THE NEW ONE?");
    text_c(g, 64, 20, (text_w(b, F_SMALL) <= 116) ? b : "SWAP IT FOR THE NEW ONE?", F_SMALL, C_WHITE);
    const uint8_t st = stage_of(own);
    const bool named = own->nick[0] != '\0';
    if ((st >= 2U) || named)
    {
        n = sm_cat(b, 40, 0, "YOU'LL LOSE ITS ");
        (void)sm_cat(b, 40, n, (st >= 3U) ? "MEGA SIZE" : ((st == 2U) ? "BIG SIZE" : "NAME"));
        text_c(g, 64, 31, b, F_SMALL, C_WHITE);
        text_c(g, 64, 39, ((st >= 2U) && named) ? "AND ITS NAME FOR GOOD." : "FOR GOOD.", F_SMALL, C_WHITE);
    }
    else
    {
        text_c(g, 64, 35, "YOU CAN'T GET IT BACK.", F_SMALL, C_WHITE);
    }
    (void)text(g, 5, 56, "A YES, SWAP", F_SMALL, C_WHITE);
    (void)text(g, 122 - text_w("B NO, GO BACK", F_SMALL), 56, "B NO, GO BACK", F_SMALL, C_WHITE);
}

/* ---- one of your buddies grows ---- */

#define GROW_STAY_MS (20000U)   /* it shows for this long if nobody's looking, then the hunt goes on */

static void start_grow(sm_game_t *g, sm_beast_t *b)
{
    g->grow_type = b->type;
    g->enc_stage_before = stage_of(b);
    b->grown++;
    g->enc_stage_after = stage_of(b);
    g->save_dirty = true;
    go(g, SC_EVOLVE);
    snd_evolve(g, g->enc_stage_after >= 3U);
    fx_start(g, FX_EVOLVE);
}

static void draw_evolve(sm_game_t *g)
{
    const sm_beast_t *bst = slot_of(g, g->grow_type);
    if (bst == 0)
    {
        return;
    }
    const uint8_t t = bst->type;
    const uint32_t in = g->now - g->screen_ms;
    char b[28];
    if (in < 3000U)
    {
        /* it flickers between its old and new self, faster and faster */
        const uint32_t period = no_flash(g) ? 750U : (400U - (in * 120U) / 1000U);
        const bool newer = ((in / ((period > 40U) ? period : 40U)) & 1U) != 0U;
        creature(g, t, bst->look, 48, 20, newer ? g->enc_stage_after : g->enc_stage_before, true);
        int n = sm_cat(b, 28, 0, beast_name(bst));
        (void)sm_cat(b, 28, n, " IS GROWING!");
        text_c(g, 64, 5, b, F_SMALL, C_WHITE);
        if ((in > 2600U) && !no_flash(g))
        {
            fill(g, 2, 2, 124, 60, C_WHITE);
        }
        return;
    }
    creature(g, t, bst->look, 12, 12, g->enc_stage_after, true);
    /* two big lines, the same size, in the middle of the space above the key */
    const char *nm = beast_name(bst);
    (void)text(g, 56, 20, nm, (text_w(nm, F_BIG) <= 66) ? F_BIG : F_SMALL, C_WHITE);
    (void)text(g, 56, 31, (g->enc_stage_after >= 3U) ? "WENT MEGA!" : "GREW BIG!", F_BIG, C_WHITE);
    (void)text(g, 5, 56, "A OK", F_SMALL, C_WHITE);
}

/* ---- the ending: every kind caught ---- */

#define DONE_RINGS_MS (900U)
#define DONE_LINE2_MS (1500U)
#define DONE_LINE3_MS (2100U)
#define DONE_KEY_MS (4000U)
#define MILE_KEY_MS (2500U)   /* a milestone's congratulations can be closed sooner than the ending */

/* a firework: dots flying out from a point, each one only where it has clear space all round */
static void burst(sm_game_t *g, int cx, int cy, uint32_t age)
{
    const int r = 4 + (int)(age / 70U);
    if (r > 12)
    {
        return;
    }
    for (int k = 0; k < 8; ++k)
    {
        const int x = cx + (sm_cos(k * 8) * r) / 127;
        const int y = cy + (sm_sin(k * 8) * r) / 127;
        if ((x < 3) || (x > SM_W - 4) || (y < 3) || (y > SM_H - 4))
        {
            continue;
        }
        bool clear = true;
        for (int dy = -1; (dy <= 1) && clear; ++dy)
        {
            for (int dx = -1; dx <= 1; ++dx)
            {
                if (lit_at(g, x + dx, y + dy))
                {
                    clear = false;
                    break;
                }
            }
        }
        if (clear)
        {
            px(g, x, y, C_WHITE);
        }
    }
}

/* CONGRATULATIONS, letter by letter, each one hopping in turn */
static void bouncy_title(sm_game_t *g, int y, uint32_t in)
{
    const char *s = "CONGRATULATIONS!";
    int x = 64 - text_w(s, F_BIG) / 2;
    char one[2] = {0, 0};
    for (int k = 0; s[k] != '\0'; ++k)
    {
        one[0] = s[k];
        const int hop = (((in / 90U) % 22U) == (uint32_t)k) ? 1 : 0;
        (void)text(g, x, y - hop, one, F_BIG, C_WHITE);
        x += text_w(one, F_BIG) + 1;
    }
}

static void draw_done(sm_game_t *g)
{
    const uint32_t in = g->now - g->screen_ms;
    if (in < DONE_RINGS_MS)
    {
        /* rings spreading out from the middle */
        for (int k = 0; k < 3; ++k)
        {
            const int r = (int)(in / 30U) - k * 8;
            if ((r > 0) && (r <= 28))
            {
                circle(g, 64, 32, r, C_WHITE, false);
            }
        }
        return;
    }
    bouncy_title(g, 5, in);
    const bool mile = g->done_mile != 0U;
    if (in >= DONE_LINE2_MS)
    {
        text_c(g, 64, 20, mile ? "YOU CAUGHT" : "YOU CAUGHT ALL", F_BIG, C_WHITE);
    }
    if (in >= DONE_LINE3_MS)
    {
        char b[24];
        int n = sm_cat_int(b, 24, 0, mile ? (int)g->done_mile : SM_TYPES);
        (void)sm_cat(b, 24, n, mile ? " KINDS!" : " BUDDIES!");
        text_c(g, 64, 30, b, F_BIG, C_WHITE);
    }
    if (in >= (mile ? MILE_KEY_MS : DONE_KEY_MS))
    {
        (void)text(g, 5, 56, "A OK", F_SMALL, C_WHITE);
    }
    /* fireworks going off below the words, three at a time (one at a time for a milestone) */
    for (int k = 0; k < (mile ? 1 : 3); ++k)
    {
        const uint32_t t = in + (uint32_t)k * 300U;
        const uint32_t slot = t / 900U;
        uint32_t h = ((slot * 3U + (uint32_t)k) * 2654435761U) ^ ((uint32_t)k * 40503U);
        h ^= h >> 13;
        const int cx = 26 + (int)(h % 92U);
        const int cy = 46 + (int)((h >> 8) % 8U);
        burst(g, cx, cy, t % 900U);
    }
}

/* a milestone's congratulations: 5, 10, 20... kinds caught. Each one comes once, the catch that reaches it */
static void start_mile(sm_game_t *g)
{
    g->done_mile = g->enc_mile;
    g->enc_mile = 0U;
    go(g, SC_DONE);
    snd_mile(g, g->done_mile);
    fx_start(g, FX_MILE);
}

/* the ending starts: it plays once, and the game remembers it did */
static void start_done(sm_game_t *g)
{
    g->done_mile = 0U;
    g->enc_mile = 0U;
    g->enc_all = false;
    g->save.cheered = 1U;
    g->save_dirty = true;
    go(g, SC_DONE);
    snd_done(g);
    fx_start(g, FX_DONE);
}

static void draw_fled(sm_game_t *g)
{
    const uint8_t t = g->enc_type;
    const uint32_t in = g->now - g->screen_ms;
    const int x = 48 + (int)(in / (g->enc_scared ? 7U : 10U));   /* from the middle, it runs off to the right */
    if (x <= 90)
    {
        beast_draw(g, t, (uint8_t)(g->enc_look & 0xBFU), anim_frame(g, t, 90), x, 22,
                   g->enc_revealed ? SP_NORMAL : SP_SHADOW);
        /* little dust puffs behind it */
        px(g, x - 3, 51, C_WHITE);
        px(g, x - 7, 49, C_WHITE);
        px(g, x - 5, 52, C_WHITE);
    }
    else if (x <= 120)
    {
        /* gone in a puff of dust */
        const int r = 3 + (x - 90) / 3;
        circle(g, 106, 38, r, C_WHITE, true);
        circle(g, 106, 38, r / 2, C_WHITE, true);
    }
    /* once it's gone, the words move to the middle */
    const int ty = (x > 120) ? ((g->enc_scared) ? 20 : 25) : 5;
    if (g->enc_scared)
    {
        text_c(g, 64, ty, "YOU SCARED", F_BIG, C_WHITE);
        text_c(g, 64, ty + 9, "IT AWAY!", F_BIG, C_WHITE);
    }
    else
    {
        text_c(g, 64, ty, "IT GOT AWAY...", F_BIG, C_WHITE);
    }
    if (in > 800U)
    {
        (void)text(g, 5, 56, "A OK", F_SMALL, C_WHITE);
        (void)text(g, 122 - text_w(g->enc_scared ? "STAY STILL NEXT TIME" : "MORE WILL COME", F_SMALL), 56,
                   g->enc_scared ? "STAY STILL NEXT TIME" : "MORE WILL COME", F_SMALL, C_WHITE);
    }
}
/* ------------------------------------------------------------------ */
/* lights                                                              */
/* ------------------------------------------------------------------ */

/* Every light does the same thing at the same moment, so the patterns look right however the
   POOM's lights are laid out. What changes is colour, brightness and speed: closer means warmer
   colours and a faster beat, a nervous beast flickers red, and a beast's rarity is its colour.
   Only the parties (a catch, a milestone, a buddy going mega) twinkle light by light. */

/* How bright a buddy's colour is while you look at it. Big ones glow slowly up and down. Mega ones
   have a heartbeat: two quick pulses and a rest, in their rarity's colour. */
#define SM_BROWSE_BR (200)
#define SM_GLOW_MS (3200U)
#define SM_BEAT_MS (1400U)
static int browse_br(uint32_t now, uint8_t stage)
{
    if (stage < 2U)
    {
        return SM_BROWSE_BR;
    }
    if (stage == 2U)
    {
        return 70 + (sm_sin((int)((now % SM_GLOW_MS) * 64U / SM_GLOW_MS)) + 127) * 170 / 254;
    }
    const uint32_t p = now % SM_BEAT_MS;
    const uint32_t in = (p < 260U) ? p : (((p >= 320U) && (p < 620U)) ? (p - 320U) : 1000U);
    if (in >= 300U)
    {
        return 35;
    }
    return (in < 60U) ? (35 + (int)in * 220 / 60) : (255 - (int)((in - 60U) * 220U / 240U));
}

/* a quick random pick for light i at this moment (the same for the whole tick) */
static bool twinkle(int i, uint32_t t, uint32_t one_in)
{
    const uint32_t h = ((uint32_t)i * 2654435761U) ^ (t * 40503U);
    return ((h >> 7) % one_in) == 0U;
}

/* a light in a rarity's colour at this brightness (0..255); legend's gold shimmers */
static void rarity_led(sm_game_t *g, int i, uint8_t rar, int br)
{
    const uint8_t *c = s_rarity_rgb[(rar < SM_RARITIES) ? rar : 0];
    int k = br;
    if (rar == SM_LEGEND)
    {
        k = br * (180 + (sm_sin((int)(g->now / 6U)) + 127) * 75 / 254) / 255;
    }
    led(g, i, c[0] * k / 255, c[1] * k / 255, c[2] * k / 255);
}

/* how long the catch party lasts: longer for rarer ones */
static uint32_t caught_fx_ms(uint8_t rar)
{
    return 3000U + (uint32_t)rar * 700U;
}

/* the catch party: a white burst from the middle, a rainbow running round, then sparkles in its
   rarity's colour. Epic and legend get rainbow and sparkles together. */
static void celebrate(sm_game_t *g, uint32_t in)
{
    const uint8_t rar = g->enc_rarity;
    int r, gr, b;
    if (in < 350U)
    {
        /* a white flash, fading */
        const int k = 255 - (int)(in * 200U / 350U);
        for (int i = 0; i < SM_LEDS; ++i)
        {
            led(g, i, k, k, k);
        }
        return;
    }
    const uint32_t rainbow_end = 1800U + (uint32_t)rar * 300U;
    for (int i = 0; i < SM_LEDS; ++i)
    {
        const uint32_t h = ((uint32_t)i * 2654435761U) ^ (in / 80U) * 40503U;
        const bool spark = (h % 3U) == 0U;
        if ((in < rainbow_end) && !((rar >= SM_EPIC) && spark))
        {
            wheel((int)(in / 4U) + i * 28, &r, &gr, &b);
            led(g, i, r, gr, b);
        }
        else if (spark)
        {
            rarity_led(g, i, rar, 255);
        }
    }
}

/* One of your buddies grows: its colour pulses, faster and faster, while it flickers on the screen.
   Big: then one long bright flash, settling into its slow glow. Mega: a white flash, then a rainbow
   with white sparks, longer than any catch's party, settling into its heartbeat. */
#define GROW_BUILD_MS (3000U)
#define GROW_BIG_MS (4600U)
#define GROW_MEGA_MS (9500U)
static void grow_lights(sm_game_t *g, uint32_t in)
{
    const uint8_t rar = s_types[(g->grow_type < SM_TYPES) ? g->grow_type : 0U].rarity;
    const bool mega = g->enc_stage_after >= 3U;
    int r, gr, b;
    int br = browse_br(in, g->enc_stage_after);
    if (in < GROW_BUILD_MS)
    {
        const int turn = (int)(in / 12U + (in * in) / 20000U);
        br = 15 + (sm_sin(turn - 16) + 127) * 240 / 254;
    }
    else if (in < (GROW_BUILD_MS + (mega ? 500U : 250U)))
    {
        for (int i = 0; i < SM_LEDS; ++i)
        {
            led(g, i, 255, 255, 255);
        }
        return;
    }
    else if (mega && (in < GROW_MEGA_MS))
    {
        for (int i = 0; i < SM_LEDS; ++i)
        {
            if (twinkle(i, in / 70U, 6U))
            {
                led(g, i, 255, 255, 255);
                continue;
            }
            wheel((int)(in / 4U), &r, &gr, &b);
            led(g, i, r, gr, b);
        }
        return;
    }
    else if (!mega && (in < GROW_BIG_MS))
    {
        br = 255;
    }
    for (int i = 0; i < SM_LEDS; ++i)
    {
        rarity_led(g, i, rar, br);
    }
}

static void lights(sm_game_t *g)
{
    sm_zero(g->leds, sizeof(g->leds));
    if (sm_light_level(g) == 0U)
    {
        return;   /* off, or not asked yet: dark */
    }
    if ((g->screen == SC_MENU) && (g->menu_sel == MENU_LIGHTS))
    {
        /* choosing how bright: a steady light to judge it by */
        for (int i = 0; i < SM_LEDS; ++i)
        {
            led(g, i, 0, 160, 255);
        }
        return;
    }
    const uint32_t fx_in = g->now - g->led_fx_ms;
    int r, gr, b;
    /* one-off patterns first */
    if ((g->led_fx == FX_CAUGHT) && (fx_in < caught_fx_ms(g->enc_rarity)))
    {
        celebrate(g, fx_in);
        return;
    }
    if (g->led_fx == FX_DONE)
    {
        /* the ending's light show: white strobes, then every light running through the rainbow together,
           with white fireworks popping on top, for as long as the screen is up */
        for (int i = 0; i < SM_LEDS; ++i)
        {
            if (fx_in < 700U)
            {
                const int k = (((fx_in / 70U) & 1U) == 0U) ? 255 : 0;
                led(g, i, k, k, k);
                continue;
            }
            if (twinkle(i, fx_in / 60U, 7U))
            {
                led(g, i, 255, 255, 255);
                continue;
            }
            wheel((int)(fx_in / 5U), &r, &gr, &b);
            const int br = 140 + (sm_sin((int)(fx_in / 8U)) + 127) * 115 / 254;
            led(g, i, r * br / 255, gr * br / 255, b * br / 255);
        }
        return;
    }
    if (g->led_fx == FX_MILE)
    {
        /* a milestone: a quick white flash, then every light running through the rainbow together, with white sparks */
        for (int i = 0; i < SM_LEDS; ++i)
        {
            if (fx_in < 300U)
            {
                const int k = (((fx_in / 75U) & 1U) == 0U) ? 255 : 0;
                led(g, i, k, k, k);
                continue;
            }
            if (twinkle(i, fx_in / 80U, 11U))
            {
                led(g, i, 255, 255, 255);
                continue;
            }
            wheel((int)(fx_in / 6U), &r, &gr, &b);
            led(g, i, r * 3 / 4, gr * 3 / 4, b * 3 / 4);
        }
        return;
    }
    if ((g->led_fx == FX_REVEAL) && (fx_in < SM_REVEAL_MS))
    {
        /* it shows itself: its rarity's colour comes up bright, then flashes */
        const int up = (fx_in < 300U) ? (int)(fx_in * 255U / 300U) : 255;
        const bool on = (fx_in < 400U) || (((fx_in / 160U) & 1U) == 0U);
        for (int i = 0; i < SM_LEDS; ++i)
        {
            if (on)
            {
                rarity_led(g, i, g->enc_rarity, up);
            }
        }
        return;
    }
    if ((g->led_fx == FX_FLED) && (fx_in < 1500U) && g->enc_scared)
    {
        /* it bolted: a fast red flutter, fading */
        const int br = 255 - (int)(fx_in * 255U / 1500U);
        if (((fx_in / 60U) & 1U) == 0U)
        {
            for (int i = 0; i < SM_LEDS; ++i)
            {
                led(g, i, br, br / 12, 0);
            }
        }
        return;
    }
    if ((g->led_fx == FX_FLED) && (fx_in < 1500U))
    {
        /* red, three slow fading blinks */
        const int k = 255 - (int)(fx_in * 235U / 1500U);
        if (((fx_in / 250U) & 1U) == 0U)
        {
            for (int i = 0; i < SM_LEDS; ++i)
            {
                led(g, i, k, 0, 0);
            }
        }
        return;
    }
    if ((g->led_fx == FX_EVOLVE) && (g->screen == SC_EVOLVE))
    {
        grow_lights(g, fx_in);
        return;
    }
    if (((g->led_fx == FX_NEARBY) || (g->led_fx == FX_NEWKIND) || (g->led_fx == FX_RARE)) && (fx_in < 900U))
    {
        /* flashes: yellow twice for nearby, magenta three times for a new kind, cyan-white fast for rare */
        const uint32_t per = (g->led_fx == FX_RARE) ? 120U : ((g->led_fx == FX_NEWKIND) ? 150U : 225U);
        if (((fx_in / per) & 1U) == 0U)
        {
            for (int i = 0; i < SM_LEDS; ++i)
            {
                if (g->led_fx == FX_NEARBY) led(g, i, 255, 170, 0);
                else if (g->led_fx == FX_NEWKIND) led(g, i, 255, 0, 200);
                else led(g, i, 120, 255, 255);
            }
        }
        return;
    }
    if ((g->led_fx == FX_LOCKED) && (fx_in < 400U))
    {
        for (int i = 0; i < SM_LEDS; ++i)
        {
            rarity_led(g, i, g->enc_rarity, 255);
        }
        return;
    }

    switch (g->screen)
    {
        case SC_TITLE:
        case SC_HELP:
            if ((g->screen == SC_TITLE) && title_lights(g, g->now - g->screen_ms))
            {
                break;
            }
            if ((g->screen == SC_HELP) && (g->help_page == HELP_TRY) && g->imu_ok)
            {
                /* the hold-still test: green, then amber, then red flashes */
                const int lv = try_level(g);
                const bool off = (lv >= 2) && (((g->now / 80U) & 1U) != 0U);
                for (int i = 0; (i < SM_LEDS) && !off; ++i)
                {
                    if (lv == 0) led(g, i, 0, 200, 40);
                    else if (lv == 1) led(g, i, 130, 160, 0);
                    else led(g, i, 255, 0, 0);
                }
                break;
            }
            /* a slow rainbow breath, all lights together */
            for (int i = 0; i < SM_LEDS; ++i)
            {
                wheel((int)(g->now / 30U), &r, &gr, &b);
                const int br = 60 + sm_sin((int)(g->now / 60U)) * 50 / 127;
                led(g, i, r * br / 110, gr * br / 110, b * br / 110);
            }
            break;
        case SC_RADAR:
        case SC_MENU:
            if (target_ok(g))
            {
                /* the closer you are, the warmer the colour (blue, teal, green, yellow, orange,
                   red) and the faster it beats. White flashing: press A to catch it. Blinking
                   amber, off in between (or white, if you can catch it): it's about to wander off. */
                static const uint8_t ramp[6][3] = {{0, 60, 255}, {0, 200, 200}, {80, 255, 0}, {230, 220, 0}, {255, 110, 0}, {255, 0, 0}};
                const float h = sm_clampf(target_heat(g), 0.0f, 1.0f);
                const int c = (int)(h * 5.0f + 0.5f);
                const bool ready = target_heat(g) >= 1.0f;
                const bool leaving = restless(g);
                const bool on = ((g->now / 120U) & 1U) == 0U;
                const uint32_t per = 18U - (uint32_t)(h * 12.0f);
                const int br = 30 + (sm_sin((int)(g->now / per)) + 127) * 170 / 254;
                bool amber = false;
                if (restless(g))
                {
                    const uint32_t rp = (patience_left(g) < 5000U) ? 90U : 200U;
                    amber = ((g->now / rp) & 1U) == 0U;
                }
                for (int i = 0; i < SM_LEDS; ++i)
                {
                    if (amber) led(g, i, 255, 120, 0);
                    else if (leaving && !ready) led(g, i, 0, 0, 0);
                    else if (ready) led(g, i, on ? 255 : 0, on ? 255 : 0, on ? 255 : 0);
                    else led(g, i, ramp[c][0] * br / 255, ramp[c][1] * br / 255, ramp[c][2] * br / 255);
                }
            }
            else
            {
                /* listening: a soft blue glow comes and goes with the radar's pulse. This spot is
                   resting: the same, slower, in a dim white */
                const uint32_t per = g->place_quiet ? (2U * SM_IDLE_PULSE_MS) : SM_IDLE_PULSE_MS;
                const int br = sm_sin((int)((g->now % per) * 64U / per));
                for (int i = 0; (i < SM_LEDS) && (br > 0); ++i)
                {
                    if (g->place_quiet) led(g, i, br * 40 / 127, br * 40 / 127, br * 40 / 127);
                    else led(g, i, 0, br * 90 / 127, br * 140 / 127);
                }
            }
            break;
        case SC_ENCOUNTER:
            if ((g->enc_phase == PH_SENSE) || (g->enc_phase == PH_ANALYZE))
            {
                /* how far along it is: the lights get brighter as the bar fills. White while
                   detecting, blue while analyzing (with quick white blinks, like a scan), then its
                   rarity's colour once that shows. Nervous: they turn red and flicker. */
                const float lock = sm_clampf(g->enc_lock, 0.0f, 1.0f);
                const int kb = 30 + (int)(lock * 200.0f);
                const float sp = sm_clampf(g->enc_spook, 0.0f, 1.0f);
                const bool flick = (g->enc_spook > 0.15f) && ((((g->now / 70U) + (uint32_t)(g->enc_spook * 7.0f)) % 3U) == 0U);
                for (int i = 0; i < SM_LEDS; ++i)
                {
                    if (flick)
                    {
                        led(g, i, 255, 0, 0);
                    }
                    else if ((g->enc_phase == PH_ANALYZE) && !g->enc_revealed && twinkle(0, g->now / 60U, 6U))
                    {
                        led(g, i, 255, 255, 255);
                    }
                    else
                    {
                        int r0 = 160, g0 = 160, b0 = 160;   /* detecting: white */
                        if ((g->enc_phase == PH_ANALYZE) && g->enc_revealed)
                        {
                            const uint8_t *rc = s_rarity_rgb[(g->enc_rarity < SM_RARITIES) ? g->enc_rarity : 0];
                            r0 = rc[0]; g0 = rc[1]; b0 = rc[2];
                        }
                        else if (g->enc_phase == PH_ANALYZE)
                        {
                            r0 = 0; g0 = 140; b0 = 255;
                        }
                        /* more nervous, more red */
                        r0 = r0 + (int)((float)(255 - r0) * sp);
                        g0 = (int)((float)g0 * (1.0f - sp));
                        b0 = (int)((float)b0 * (1.0f - sp));
                        led(g, i, r0 * kb / 255, g0 * kb / 255, b0 * kb / 255);
                    }
                }
            }
            else if (g->enc_phase == PH_MASH)
            {
                /* its rarity's colour, brighter as the catch bar fills, blinking near the end */
                const float m = sm_clampf(g->enc_meter / 100.0f, 0.0f, 1.0f);
                const bool blink = (m > 0.8f) && (((g->now / 100U) & 1U) == 0U);
                for (int i = 0; i < SM_LEDS; ++i)
                {
                    if (blink)
                    {
                        led(g, i, 255, 255, 255);
                    }
                    else
                    {
                        rarity_led(g, i, g->enc_rarity, 50 + (int)(m * 205.0f));
                    }
                }
            }
            else
            {
                /* it appears: its colour */
                for (int i = 0; i < SM_LEDS; ++i)
                {
                    rarity_led(g, i, g->enc_rarity, 180);
                }
            }
            break;
        case SC_CAUGHT:
            /* after the party, a soft glow in its rarity's colour */
        case SC_SWAP:
        case SC_SURE:
            if (kept_beast(g, POS_FRESH) != 0)
            {
                const int br = 30 + (sm_sin((int)(g->now / 20U)) + 127) * 50 / 254;
                for (int i = 0; i < SM_LEDS; ++i)
                {
                    rarity_led(g, i, s_types[g->fresh.type].rarity, br);
                }
            }
            break;
        case SC_INDEX:
        case SC_LEARN:
        {
            /* the one you're looking at: its rarity's colour, so it changes as you flip through */
            const sm_beast_t *bst = kept_beast(g, (g->screen == SC_LEARN) ? g->learn_slot : g->idx_pos);
            if (bst != 0)
            {
                const uint8_t rar = s_types[bst->type].rarity;
                const int br = browse_br(g->now, stage_of(bst));
                for (int i = 0; i < SM_LEDS; ++i)
                {
                    rarity_led(g, i, rar, br);
                }
            }
            break;
        }
        default:
            break;
    }
}

/* ------------------------------------------------------------------ */
/* steadiness: how much the POOM is moving                             */
/* ------------------------------------------------------------------ */

/* A motion chip can read a little turning even when it's still. Once a second, if that second was
   steady (the pull on the POOM hardly changed and it ended up tilted the way it started), the average
   turning it read is what "still" looks like, and that's taken off. It keeps checking, so if it ever
   learns from a moment when the POOM was really moving, the next steady second puts it right. */
#define ST_WINDOW (25U)         /* readings in a window: about a second */
#define ST_JOLT (80.0f)         /* average change in the pull between readings (thousandths of g) */
#define ST_TILT (60.0f)         /* change in the pull from the window's start to its end */
#define ST_WOBBLE (5.0f)        /* how much the turning may jump about (degrees a second) */
#define ST_REST_HELD (12.0f)    /* the most a resting reading can be when it's held in a hand... */
#define ST_REST_TABLE (40.0f)   /* ...and when it's so even that it must be lying on something */
#define ST_TABLE (0.3f)
#define ST_ENOUGH (0.8f)        /* don't chase differences smaller than this */

static float sm_abs(float v)
{
    return (v < 0.0f) ? -v : v;
}

float sm_steady(sm_steady_t *s, const float acc[3], const float gyro[3])
{
    float jolt = 0.0f;
    for (int k = 0; k < 3; ++k)
    {
        jolt += s->have_prev ? sm_abs(acc[k] - s->prev[k]) : 0.0f;
        s->prev[k] = acc[k];
    }
    s->have_prev = true;
    s->missed = 0U;
    if (s->n == 0U)
    {
        s->jolt = 0.0f;
        for (int k = 0; k < 3; ++k)
        {
            s->sum[k] = 0.0f;
            s->sq[k] = 0.0f;
            s->first[k] = acc[k];
            s->acc[k] = acc[k];
        }
    }
    s->jolt += jolt;
    s->n++;
    for (int k = 0; k < 3; ++k)
    {
        s->sum[k] += gyro[k];
        s->sq[k] += gyro[k] * gyro[k];
        s->acc[k] += (acc[k] - s->acc[k]) * 0.2f;
    }
    if (s->n >= ST_WINDOW)
    {
        const float n = (float)s->n;
        float tilt = 0.0f, most = 0.0f, apart = 0.0f;
        bool even = true, calm = (s->jolt / n) < ST_JOLT;
        for (int k = 0; k < 3; ++k)
        {
            const float mean = s->sum[k] / n;
            const float var = s->sq[k] / n - mean * mean;
            tilt += sm_abs(s->acc[k] - s->first[k]);
            even = even && (var < ST_TABLE * ST_TABLE);
            calm = calm && (var < ST_WOBBLE * ST_WOBBLE);
            most = (sm_abs(mean) > most) ? sm_abs(mean) : most;
            apart = (sm_abs(mean - s->rest[k]) > apart) ? sm_abs(mean - s->rest[k]) : apart;
        }
        s->table = even && calm && (tilt < ST_TILT);
        if (calm && (tilt < ST_TILT) && (most < (even ? ST_REST_TABLE : ST_REST_HELD)) && (apart > ST_ENOUGH))
        {
            for (int k = 0; k < 3; ++k)
            {
                s->rest[k] = s->sum[k] / n;
            }
        }
        s->n = 0U;
    }
    float turn = 0.0f;
    for (int k = 0; k < 3; ++k)
    {
        turn += sm_abs(gyro[k] - s->rest[k]);
    }
    s->last = turn * 0.6f + jolt / 20.0f;
    return s->last;
}

/* A reading that didn't come isn't a sign of being still: carry on with the last one */
float sm_steady_missed(sm_steady_t *s)
{
    if (s->missed < 60000U)
    {
        s->missed++;
    }
    return (s->missed >= SM_STEADY_LOST) ? 0.0f : s->last;
}

/* how nervous moving makes it: a little wobble slowly, a real shake fast, a jolt at once */
static void spook_step(sm_game_t *g, float dt, float move, float calm, float per, float scale)
{
    if (!g->imu_ok)
    {
        return;
    }
    if (move > calm)
    {
        g->enc_spook += dt * (move - calm) / per * scale;
    }
    else
    {
        g->enc_spook -= dt * 0.25f;
    }
    g->enc_spook = sm_clampf(g->enc_spook, 0.0f, 1.0f);
}

static void update_encounter(sm_game_t *g, float dt)
{
    const uint32_t in = g->now - g->enc_phase_ms;
    const uint8_t rar = g->enc_rarity;
    if ((g->enc_phase == PH_SENSE) || (g->enc_phase == PH_ANALYZE))
    {
        const bool sense = g->enc_phase == PH_SENSE;
        g->enc_table_ms += g->on_table ? (uint32_t)(dt * 1000.0f + 0.5f) : 0U;
        const float need_s = (float)(sense ? s_sense_ms[rar] : s_analyze_ms[rar]) / 1000.0f;
        const float line = calm_line(g, rar);   /* your own usual stillness, stricter for rarer ones */
        const bool settling = sense && (in < SM_SETTLE_MS);
        const bool calm = !g->imu_ok || (g->shake < line);
        if (!settling)
        {
            if (g->imu_ok && (g->shake > SM_JOLT))
            {
                g->enc_spook = 1.0f;
            }
            spook_step(g, dt, g->shake, line, 8.0f, s_skittish[rar]);
        }
        if (calm || settling)
        {
            g->enc_lock += dt / need_s;
        }
        g->enc_lock = sm_clampf(g->enc_lock, 0.0f, 1.0f);
        if (g->enc_spook > g->enc_spook_peak)
        {
            g->enc_spook_peak = g->enc_spook;
        }
        /* a warning chirp when it starts getting nervous */
        if ((g->enc_spook > 0.45f) && !g->enc_warned)
        {
            g->enc_warned = true;
            snd_nervous(g);
        }
        else if (g->enc_spook < 0.2f)
        {
            g->enc_warned = false;
        }
        /* sensing: a slow soft heartbeat; analyzing: quick data blips */
        const uint32_t gap = sense ? 1000U : 160U;
        if (((g->now - g->enc_last_lock_tick) >= gap) && (g->tone_count == 0U))
        {
            g->enc_last_lock_tick = g->now;
            if (sense)
            {
                snd_heartbeat(g, g->enc_lock);
            }
            else
            {
                snd_blip(g, g->enc_lock, g->now);
            }
        }
        if (!sense && !g->enc_revealed && (g->enc_lock >= 0.6f))
        {
            /* the rarity shows itself first */
            g->enc_revealed = true;
            snd_rarity(g, rar);
        }
        if (g->enc_spook >= 1.0f)
        {
            g->enc_scared = true;
            fled(g);
        }
        else if (g->enc_lock >= 1.0f)
        {
            g->enc_hold_ms += in;
            g->enc_lock = 0.0f;
            g->enc_phase_ms = g->now;
            g->enc_last_lock_tick = g->now;
            if (sense)
            {
                g->enc_phase = PH_ANALYZE;
                snd_found(g);
            }
            else
            {
                g->enc_phase = PH_INTRO;
                g->enc_revealed = true;
                snd_appear(g, rar);
                fx_start(g, FX_REVEAL);
            }
        }
        else if (in > (uint32_t)(need_s * 2500.0f))
        {
            /* you took too long: it wandered off */
            fled(g);
        }
        return;
    }
    if (g->enc_phase == PH_INTRO)
    {
        if (in >= SM_REVEAL_MS)
        {
            g->enc_phase = PH_MASH;
            g->enc_phase_ms = g->now;
            g->enc_meter = 10.0f;
            g->enc_spook = 0.0f;
            g->enc_warned = false;
            tune_start(g);
            tone(g, 1568U, 50U);
            tone(g, 2093U, 90U);
            fx_start(g, FX_LOCKED);
        }
        return;
    }
    /* mash: only the presses count. The holding still is over, so shake it all you like */
    g->enc_meter -= s_drain[rar] * dt;
    g->enc_meter = sm_clampf(g->enc_meter, 0.0f, 120.0f);
    if (g->enc_meter >= 100.0f)
    {
        caught(g);
    }
    else if (in >= s_mash_ms[rar])
    {
        fled(g);
    }
}
/* ------------------------------------------------------------------ */
/* growing: every so often one of your buddies gets bigger by surprise */
/* ------------------------------------------------------------------ */

/* It's due once you've made enough catches since the last one (8 to 12, picked at random), and waits
   for a quiet moment on the radar, so it never gets in the way of a hunt or a catch. Any buddy that
   isn't mega yet can be the one. */
static void grow_check(sm_game_t *g)
{
    if ((g->screen != SC_RADAR) || target_ok(g) || (g->save.grow_at == 0U) || (g->save.total < g->save.grow_at) ||
        ((int32_t)(g->msg_until - g->now) > 0) || ((g->now - g->screen_ms) < SM_GROW_QUIET_MS))
    {
        return;
    }
    uint32_t can = 0U;
    for (int t = 0; t < SM_TYPES; ++t)
    {
        const sm_beast_t *b = slot_of(g, t);
        can += ((b != 0) && (stage_of(b) < 3U)) ? 1U : 0U;
    }
    grow_later(g);
    if (can == 0U)
    {
        return;   /* every one is mega already */
    }
    uint32_t pick = rnd(g) % can;
    for (int t = 0; t < SM_TYPES; ++t)
    {
        sm_beast_t *b = slot_of(g, t);
        if ((b == 0) || (stage_of(b) >= 3U))
        {
            continue;
        }
        if (pick == 0U)
        {
            start_grow(g, b);
            return;
        }
        pick--;
    }
}
/* ------------------------------------------------------------------ */
/* the loop                                                            */
/* ------------------------------------------------------------------ */

void sm_init(sm_game_t *g, const sm_save_t *save, uint32_t seed, uint32_t now_ms)
{
    sm_zero(g, sizeof(*g));
    g->rng = (seed != 0U) ? seed : 0x1234567U;
    if (sm_save_valid(save))
    {
        g->save = *save;
    }
    else
    {
        g->save.magic = SM_MAGIC;
        g->save.version = SM_VERSION;
        g->save.sound = 1U;
        g->save.salt = ((seed != 0U) ? seed : 0x9E3779B9U) | 1U;
    }
    g->save.plays++;
    g->save_dirty = true;
    g->now = now_ms;
    g->start_ms = now_ms;
    g->screen_ms = now_ms;
    /* every timer starts at now, so a clock that has run for weeks (or wraps) can't fool them */
    g->msg = "";
    g->msg_until = now_ms;
    g->banner_until = now_ms;
    g->ping_ms = now_ms;
    g->restless_next = now_ms;
    g->tick_next = now_ms;
    wait_next(g, SM_FIRST_MIN, SM_FIRST_MAX);
    g->first_ms = g->next_ms;
    if (g->save.wait_s != 0U)
    {
        /* a wait was running when the POOM went off: it starts again */
        const uint32_t most = SM_GAP_MAX / 1000U + 1U;
        const uint32_t w = ((uint32_t)g->save.wait_s > most) ? most : (uint32_t)g->save.wait_s;
        const uint32_t until = now_ms + w * 1000U;
        g->next_ms = ((int32_t)(until - g->next_ms) > 0) ? until : g->next_ms;
    }
    if (g->save.lights >= LT_KINDS)
    {
        g->save.lights = LT_ASK;
    }
    g->screen = (g->save.lights == LT_ASK) ? SC_ASK : SC_TITLE;   /* asked once, before anything flashes */
    g->target = -1;
    g->focus_radio = SM_RADIO_NONE;
    g->radio_now = SM_RADIO_NONE;
    g->imu_ok = true;
}

void sm_button(sm_game_t *g, uint8_t btn)
{
    sm_press(g, btn, g->now, false);
}

/* holding an arrow down repeats it, but only where that just moves about: flipping pages, the
   menu and picking letters. Anything that changes something needs its own press. */
static bool repeat_ok(const sm_game_t *g, uint8_t btn)
{
    const bool sideways = (btn == SM_BTN_LEFT) || (btn == SM_BTN_RIGHT);
    switch (g->screen)
    {
        case SC_INDEX: return sideways;
        case SC_MENU: return (btn == SM_BTN_UP) || (btn == SM_BTN_DOWN);
        case SC_NAME: return sideways || (btn == SM_BTN_UP) || (btn == SM_BTN_DOWN);
        default: return false;
    }
}

void sm_press(sm_game_t *g, uint8_t btn, uint32_t at_ms, bool held)
{
    if (held && !repeat_ok(g, btn))
    {
        return;
    }
    switch (g->screen)
    {
        case SC_ASK:
            /* a moment first, so the press that opened the game can't answer it */
            if (((btn == SM_BTN_A) || (btn == SM_BTN_B)) && ((g->now - g->screen_ms) > 700U))
            {
                g->save.lights = (btn == SM_BTN_A) ? LT_MEDIUM : LT_OFF;
                g->save_dirty = true;
                go(g, SC_TITLE);
            }
            break;
        case SC_TITLE:
            if (btn == SM_BTN_A)
            {
                snd_click(g, 1600U);
                if ((g->save.cheered == 0U) && (kinds_caught(g) >= SM_TYPES))
                {
                    start_done(g);   /* the last catch was saved but the ending never showed (the power went off) */
                }
                else if (g->save.seen_help == 0U)
                {
                    g->help_page = 0;
                    go(g, SC_HELP);
                }
                else
                {
                    go(g, SC_RADAR);
                }
            }
            else if (btn == SM_BTN_B)
            {
                g->quit = true;
            }
            break;
        case SC_HELP:
            if ((btn == SM_BTN_A) || (btn == SM_BTN_RIGHT))
            {
                if (g->help_page < help_pages(g) - 1)
                {
                    g->help_page++;
                }
                else
                {
                    if (g->save.seen_help == 0U)
                    {
                        g->save.seen_help = 1U;
                        g->save_dirty = true;
                    }
                    go(g, SC_RADAR);
                }
                snd_click(g, 1600U);
            }
            else if ((btn == SM_BTN_LEFT) && (g->help_page > 0))
            {
                g->help_page--;
                snd_click(g, 1800U);
            }
            else if (btn == SM_BTN_B)
            {
                go(g, (g->save.seen_help != 0U) ? SC_MENU : SC_TITLE);
            }
            break;
        case SC_RADAR:
            if (btn == SM_BTN_A)
            {
                if (target_ok(g) && (target_heat(g) >= 1.0f))
                {
                    start_encounter(g);
                }
                else if (target_ok(g))
                {
                    flash_msg(g, "GET CLOSER", 1200U);
                    snd_click(g, 700U);
                }
                else
                {
                    flash_msg(g, g->place_quiet ? "TRY ELSEWHERE" : "NOTHING YET", 1200U);
                }
            }
            else if (btn == SM_BTN_B)
            {
                g->menu_sel = 0;
                go(g, SC_MENU);
            }
            break;
        case SC_MENU:
            if (btn == SM_BTN_UP)
            {
                g->menu_sel = (g->menu_sel + MENU_ITEMS - 1) % MENU_ITEMS;
                snd_click(g, 1800U);
            }
            else if (btn == SM_BTN_DOWN)
            {
                g->menu_sel = (g->menu_sel + 1) % MENU_ITEMS;
                snd_click(g, 1800U);
            }
            else if (btn == SM_BTN_B)
            {
                go(g, SC_RADAR);
            }
            else if (btn == SM_BTN_A)
            {
                switch (g->menu_sel)
                {
                    case 0: go(g, SC_RADAR); break;
                    case 1: g->idx_pos = 0; go(g, SC_INDEX); break;
                    case 2: g->help_page = 0; go(g, SC_HELP); break;
                    case 3:
                        g->save.sound = (uint8_t)(g->save.sound ? 0U : 1U);
                        g->save_dirty = true;
                        snd_click(g, 1600U);
                        break;
                    case MENU_LIGHTS:
                        /* down a step each press, then round to the brightest */
                        g->save.lights = (uint8_t)((g->save.lights <= LT_OFF) ? LT_HIGH : (g->save.lights - 1U));
                        g->save_dirty = true;
                        snd_click(g, 1600U);
                        break;
                    default: g->quit = true; break;
                }
            }
            break;
        case SC_INDEX:
        {
            const int kept = kept_count(g);
            if ((btn == SM_BTN_LEFT) && (kept > 0))
            {
                g->idx_pos = (g->idx_pos + kept - 1) % kept;
                snd_click(g, 1800U);
            }
            else if ((btn == SM_BTN_RIGHT) && (kept > 0))
            {
                g->idx_pos = (g->idx_pos + 1) % kept;
                snd_click(g, 1800U);
            }
            else if ((btn == SM_BTN_A) && (kept > 0))
            {
                start_learning(g, g->idx_pos, SC_INDEX);
            }
            else if ((btn == SM_BTN_UP) && (kept > 0))
            {
                start_naming(g, g->idx_pos, SC_INDEX);
            }
            else if (btn == SM_BTN_B)
            {
                g->menu_sel = 1;
                go(g, SC_MENU);
            }
            break;
        }
        case SC_LEARN:
            if ((btn == SM_BTN_RIGHT) || ((btn == SM_BTN_A) && (g->learn_page + 1 < LEARN_PAGES)))
            {
                g->learn_page = (g->learn_page + 1) % LEARN_PAGES;
                snd_click(g, 2000U);
            }
            else if (btn == SM_BTN_LEFT)
            {
                g->learn_page = (g->learn_page + LEARN_PAGES - 1) % LEARN_PAGES;
                snd_click(g, 1800U);
            }
            else if ((btn == SM_BTN_A) || (btn == SM_BTN_B))
            {
                go(g, g->learn_back);
                if (g->learn_back == SC_CAUGHT)
                {
                    g->screen_ms = g->now - 5000U;   /* no counting up again */
                }
            }
            break;
        case SC_NAME:
        {
            const int nchars = (int)sizeof(s_name_chars) - 1;
            const int ci = name_char_index(g->name_buf[g->name_pos]);
            if (btn == SM_BTN_UP) { g->name_buf[g->name_pos] = s_name_chars[(ci + 1) % nchars]; snd_click(g, 2200U); }
            else if (btn == SM_BTN_DOWN) { g->name_buf[g->name_pos] = s_name_chars[(ci + nchars - 1) % nchars]; snd_click(g, 2000U); }
            else if (btn == SM_BTN_LEFT) { g->name_pos = (g->name_pos + SM_NICK - 1) % SM_NICK; }
            else if (btn == SM_BTN_RIGHT) { g->name_pos = (g->name_pos + 1) % SM_NICK; }
            else if (btn == SM_BTN_A) { finish_naming(g, true); }
            else if (btn == SM_BTN_B) { finish_naming(g, false); }
            break;
        }
        case SC_ENCOUNTER:
            if (btn == SM_BTN_B)
            {
                fled(g);
                flash_msg(g, "", 0U);
            }
            else if ((btn == SM_BTN_A) && (g->enc_phase == PH_MASH) &&
                     ((g->enc_presses == 0) || ((at_ms - g->enc_press_ms) >= 35U)))
            {
                /* one count per real press: a bouncy button can't count twice in the same moment. It goes
                   by when the button went down, so presses that pile up for a moment all count */
                g->enc_press_ms = at_ms;
                g->enc_meter += s_press_add[g->enc_rarity];
                g->enc_presses++;
                tone(g, (uint16_t)(500U + (unsigned)(sm_clampf(g->enc_meter, 0.0f, 100.0f) * 12.0f)), 14U);
            }
            break;
        case SC_CAUGHT:
            if ((btn == SM_BTN_UP) && ((g->now - g->screen_ms) > 800U) && g->enc_new_type)
            {
                start_naming(g, POS_FRESH, SC_CAUGHT);
            }
            else if ((btn == SM_BTN_DOWN) && ((g->now - g->screen_ms) > 800U))
            {
                start_learning(g, POS_FRESH, SC_CAUGHT);
            }
            else if ((btn == SM_BTN_A) && ((g->now - g->screen_ms) > 1500U))   /* mashing A can't skip the level */
            {
                if (!g->enc_new_type)
                {
                    start_swap(g);
                }
                else if (g->enc_all)
                {
                    start_done(g);
                }
                else if (g->enc_mile != 0U)
                {
                    start_mile(g);
                }
                else
                {
                    go(g, SC_RADAR);
                    fx_start(g, FX_NONE);
                }
            }
            break;
        case SC_EVOLVE:
            if (((btn == SM_BTN_A) || (btn == SM_BTN_B)) && ((g->now - g->screen_ms) > 3000U))
            {
                go(g, SC_RADAR);
                fx_start(g, FX_NONE);
            }
            break;
        case SC_SWAP:
            if ((btn == SM_BTN_LEFT) || (btn == SM_BTN_RIGHT))
            {
                g->swap_sel = (btn == SM_BTN_RIGHT) ? 1U : 0U;
                snd_click(g, (btn == SM_BTN_RIGHT) ? 2000U : 1800U);
            }
            else if ((btn == SM_BTN_A) && ((g->now - g->screen_ms) > 500U))
            {
                if (g->swap_sel == 0U)
                {
                    finish_swap(g, false);
                }
                else
                {
                    go(g, SC_SURE);
                    snd_click(g, 1200U);
                }
            }
            break;
        case SC_SURE:
            if ((btn == SM_BTN_A) && ((g->now - g->screen_ms) > 800U))   /* a double press can't say yes */
            {
                finish_swap(g, true);
            }
            else if (btn == SM_BTN_B)
            {
                go(g, SC_SWAP);
                snd_click(g, 1800U);
            }
            break;
        case SC_DONE:
            if (((btn == SM_BTN_A) || (btn == SM_BTN_B)) && (g->done_mile != 0U) && ((g->now - g->screen_ms) > MILE_KEY_MS))
            {
                g->done_mile = 0U;
                go(g, SC_RADAR);   /* a milestone: back to the hunt */
                fx_start(g, FX_NONE);
            }
            else if (((btn == SM_BTN_A) || (btn == SM_BTN_B)) && (g->done_mile == 0U) && ((g->now - g->screen_ms) > DONE_KEY_MS))
            {
                go(g, SC_TITLE);
                fx_start(g, FX_NONE);
            }
            break;
        case SC_FLED:
            if (((btn == SM_BTN_A) || (btn == SM_BTN_B)) && ((g->now - g->screen_ms) > 800U))
            {
                go(g, SC_RADAR);
                fx_start(g, FX_NONE);
            }
            break;
        default:
            break;
    }
}


static void carry_add(uint32_t *ids, uint32_t *until, uint32_t now, uint32_t id, uint32_t t)
{
    if ((id == 0U) || ((int32_t)(t - now) <= 0))
    {
        return;
    }
    int slot = -1;
    for (int k = 0; k < SM_AWAY; ++k)
    {
        if (ids[k] == id)
        {
            if ((int32_t)(t - until[k]) > 0)
            {
                until[k] = t;
            }
            return;
        }
    }
    for (int k = 0; (k < SM_AWAY) && (slot < 0); ++k)
    {
        if (ids[k] == 0U)
        {
            slot = k;
        }
    }
    if (slot < 0)
    {
        /* full: drop the one whose rest ends soonest, if this one's ends later */
        slot = 0;
        for (int k = 1; k < SM_AWAY; ++k)
        {
            if ((int32_t)(until[k] - until[slot]) < 0)
            {
                slot = k;
            }
        }
        if ((int32_t)(t - until[slot]) <= 0)
        {
            return;
        }
    }
    ids[slot] = id;
    until[slot] = t;
}

void sm_carry_out(const sm_game_t *g, sm_carry_t *c)
{
    sm_zero(c, sizeof(*c));
    c->next_ms = g->next_ms;
    for (int k = 0; k < SM_AWAY; ++k)
    {
        carry_add(c->away_id, c->away_until, g->now, g->away_id[k], g->away_until[k]);
    }
    for (int i = 0; i < SM_SPOTS; ++i)
    {
        if (g->spot[i].used)
        {
            carry_add(c->away_id, c->away_until, g->now, g->spot[i].id, g->spot[i].retry_ms);
        }
    }
    if (g->screen == SC_ENCOUNTER)
    {
        /* closed in the middle of a catch: that counts as it getting away */
        carry_add(c->away_id, c->away_until, g->now, g->enc_id, g->now + SM_RETRY_MS);
        if ((int32_t)((g->now + SM_GAP_MIN) - c->next_ms) > 0)
        {
            c->next_ms = g->now + SM_GAP_MIN;
        }
    }
}

void sm_carry_in(sm_game_t *g, const sm_carry_t *c)
{
    /* the app never closed, so it knows just how much of the wait is left: at least the start's own,
       and never more than the longest wait, in case the clock jumped */
    const uint32_t most = g->now + SM_GAP_MAX;
    g->next_ms = ((int32_t)(c->next_ms - g->first_ms) > 0) ? c->next_ms : g->first_ms;
    if ((int32_t)(g->next_ms - most) > 0)
    {
        g->next_ms = most;
    }
    for (int k = 0; k < SM_AWAY; ++k)
    {
        if ((c->away_id[k] != 0U) && ((int32_t)(c->away_until[k] - g->now) > 0) &&
            ((int32_t)(c->away_until[k] - (g->now + SM_RETRY_MS)) <= 0))
        {
            g->away_id[k] = c->away_id[k];
            g->away_until[k] = c->away_until[k];
        }
    }
}

bool sm_on_title(const sm_game_t *g)
{
    return (g->screen == SC_TITLE) || (g->screen == SC_ASK);
}

void sm_tick(sm_game_t *g, uint32_t now_ms)
{
    const uint32_t last = g->now;
    g->now = now_ms;
    float dt = (float)(now_ms - last) / 1000.0f;
    dt = sm_clampf(dt, 0.0f, 0.25f);
    g->frame++;

    /* every half second, remember each signal's reading for warmer / colder */
    if ((now_ms / 500U) != (last / 500U))
    {
        for (int i = 0; i < SM_SPOTS; ++i)
        {
            sm_spot_t *s = &g->spot[i];
            if (s->used)
            {
                s->hist[3] = s->hist[2];
                s->hist[2] = s->hist[1];
                s->hist[1] = s->hist[0];
                s->hist[0] = s->ema;
            }
        }
        /* warmer or colder: the beast's signal trend, smoothed so the word doesn't flicker */
        if (target_ok(g))
        {
            const sm_spot_t *s = &g->spot[g->target];
            if (g->trend_id != g->target_id)
            {
                g->trend_id = g->target_id;
                g->trend = 0.0f;
                g->warm = 0;
                g->warm_ms = now_ms;
            }
            else
            {
                g->trend = g->trend * 0.6f + (s->ema - s->hist[3]) * 0.4f;
                const bool held = (now_ms - g->warm_ms) >= SM_WARM_HOLD_MS;
                int8_t w = g->warm;
                if (g->trend >= SM_WARM_ON)
                {
                    w = 1;
                }
                else if (g->trend <= -SM_WARM_ON)
                {
                    w = -1;
                }
                else if ((g->trend < SM_WARM_OFF) && (g->trend > -SM_WARM_OFF))
                {
                    w = 0;
                }
                if ((w != g->warm) && (held || (g->warm == 0)))
                {
                    g->warm = w;
                    g->warm_ms = now_ms;
                }
            }
        }
        else
        {
            g->trend_id = 0U;
            g->warm = 0;
        }
    }

    /* where you are, about once a second */
    if ((now_ms / 1000U) != (last / 1000U))
    {
        where_am_i(g);
    }

    if ((g->screen == SC_RADAR) || (g->screen == SC_MENU) || (g->screen == SC_INDEX) || (g->screen == SC_HELP) || (g->screen == SC_LEARN))
    {
        if (target_ok(g))
        {
            /* the one you're after slips away if you lose it for too long */
            if (patience_left(g) == 0U)
            {
                /* it waited as long as it would */
                g->spot[g->target].retry_ms = g->now + SM_RETRY_MS;
                drop_target(g);
                wait_miss(g, false);
                flash_msg(g, "IT WANDERED OFF", (g->screen == SC_RADAR) ? 2500U : 6000U);
                snd_fled(g);
                g->enc_scared = false;
                fx_start(g, FX_FLED);
            }
            else if ((g->now - g->spot[g->target].last_ms) > SM_LOST_MS)
            {
                g->spot[g->target].retry_ms = g->now + SM_RETRY_MS;
                drop_target(g);
                wait_miss(g, false);
                flash_msg(g, "IT SLIPPED AWAY", 2500U);
                snd_fled(g);
            }
        }
        else
        {
            drop_target(g);
            if ((int32_t)(g->now - g->next_ms) >= 0)
            {
                if (g->save.wait_s != 0U)
                {
                    g->save.wait_s = 0U;   /* waited it out */
                    g->save_dirty = true;
                }
                pick_target(g);
            }
        }
        /* restless: a shuffle every couple of seconds, faster at the very end */
        if (target_ok(g) && restless(g) && (g->screen == SC_RADAR) && (g->tone_count == 0U))
        {
            const uint32_t gap = (patience_left(g) < 5000U) ? 1000U : 2000U;
            if ((int32_t)(g->now - g->restless_next) >= 0)
            {
                g->restless_next = g->now + gap;
                snd_restless(g);
            }
        }
        /* the radar ping: faster and higher the closer you get */
        if (target_ok(g) && (g->screen == SC_RADAR))
        {
            const float h = sm_clampf(target_heat(g), 0.0f, 1.0f);
            const bool ready = target_heat(g) >= 1.0f;
            const uint32_t gap = ready ? 260U : (uint32_t)(1400.0f - h * 1150.0f);
            if ((int32_t)(g->now - g->tick_next) >= 0)
            {
                g->tick_next = g->now + gap;
                g->ping_ms = g->now;
                if (g->tone_count == 0U)
                {
                    tone(g, ping_hz(h, ready), 8U);
                    if (ready)
                    {
                        tone(g, 0U, 40U);
                        tone(g, ping_hz(h, ready), 8U);
                    }
                }
            }
        }
        else if ((g->screen == SC_RADAR) && ((int32_t)(g->now - g->ping_ms) >= (int32_t)SM_IDLE_PULSE_MS))
        {
            /* nothing about yet: a quiet pulse now and then so you know it's listening */
            g->ping_ms = g->now;
        }
    }
    if (g->screen == SC_ENCOUNTER)
    {
        update_encounter(g, dt);
    }
    if (g->screen == SC_TITLE)
    {
        title_intro(g);
    }
    if ((g->screen == SC_EVOLVE) && ((g->now - g->screen_ms) > GROW_STAY_MS))
    {
        go(g, SC_RADAR);   /* nobody's looking: back to the hunt */
        fx_start(g, FX_NONE);
    }
    if (g->notice && (g->screen == SC_RADAR) && ((int32_t)(g->msg_until - g->now) <= 0))
    {
        g->notice = false;
        flash_msg(g, g->notice_msg, 6000U);
    }
    grow_check(g);

    /* what the app should listen to: the beast's radio once you're getting close */
    g->focus_radio = SM_RADIO_NONE;
    g->focus_channel = 0U;
    g->focus_drone = target_ok(g) && (g->spot[g->target].type == SM_WHIRLY) && (g->spot[g->target].radio == SM_RADIO_WIFI);
    g->radio_hold = g->screen == SC_ENCOUNTER;
    if ((g->screen != SC_ENCOUNTER) && target_ok(g) && (target_heat(g) >= 0.3f))
    {
        g->focus_radio = g->spot[g->target].radio;
        g->focus_channel = g->spot[g->target].channel;
    }

    /* draw */
    sm_zero(g->fb, sizeof(g->fb));
    switch (g->screen)
    {
        case SC_TITLE: draw_title(g); break;
        case SC_HELP: draw_help(g); break;
        case SC_RADAR: draw_radar(g); break;
        case SC_MENU: draw_menu(g); break;
        case SC_ENCOUNTER: draw_encounter(g); break;
        case SC_CAUGHT: draw_caught(g); break;
        case SC_EVOLVE: draw_evolve(g); break;
        case SC_FLED: draw_fled(g); break;
        case SC_INDEX: draw_index(g); break;
        case SC_NAME: draw_name(g); break;
        case SC_LEARN: draw_learn(g); break;
        case SC_DONE: draw_done(g); break;
        case SC_SWAP: draw_swap(g); break;
        case SC_SURE: draw_sure(g); break;
        case SC_ASK: draw_ask(g); break;
        default: break;
    }
    /* keep a clear gap inside the frame, then draw the frame */
#ifdef SM_BORDER_CHECK
    sm_border_check(g);
#endif
    for (int x = 0; x < SM_W; ++x)
    {
        px(g, x, 1, C_BLACK);
        px(g, x, SM_H - 2, C_BLACK);
        px(g, x, 0, C_BLACK);
        px(g, x, SM_H - 1, C_BLACK);
    }
    for (int y = 0; y < SM_H; ++y)
    {
        px(g, 1, y, C_BLACK);
        px(g, SM_W - 2, y, C_BLACK);
    }
    frame_border(g);
    lights(g);
}

/* ------------------------------------------------------------------ */
/* sorting signals into creatures                                      */
/* Only what a signal itself says counts: a maker code in its address,  */
/* a maker number or service in its Bluetooth message, or the words in  */
/* a Wi-Fi network's name. Anything else is a mystery beast.            */
/* ------------------------------------------------------------------ */

typedef struct
{
    uint32_t oui;
    uint8_t type;
} sm_oui_t;

/* maker codes (the first half of an address), from the IEEE registry: Ring, Sonos, Roku, eero,
   Peloton, Nintendo, Sony Interactive (PlayStation), Tesla, Wyze, Arlo, Axon, ShotSpotter,
   GoPro, DJI, Raspberry Pi, Luxottica (Ray-Ban and Oakley smart glasses) and security camera makers (Hikvision,
   Dahua, Axis, Reolink, Amcrest, Hanwha, Vivotek, Mobotix, Lorex, FLIR, Verkada and Genetec). Sorted. */
static const sm_oui_t s_ouis[] = {
    {0x0002D1U, SM_GAZEBO}, {0x0003C5U, SM_GAZEBO}, {0x00041FU, SM_SHAPESY}, {0x000918U, SM_GAZEBO},
    {0x0009BFU, SM_SWITCHY}, {0x000D4BU, SM_ROOKOO}, {0x000E58U, SM_BOOMBO}, {0x001315U, SM_SHAPESY},
    {0x0015C1U, SM_SHAPESY}, {0x001656U, SM_SWITCHY}, {0x0017ABU, SM_SWITCHY}, {0x00191DU, SM_SWITCHY},
    {0x0019C5U, SM_SHAPESY}, {0x0019FDU, SM_SWITCHY}, {0x001AE9U, SM_SWITCHY}, {0x001B7AU, SM_SWITCHY},
    {0x001BD8U, SM_GAZEBO}, {0x001BEAU, SM_SWITCHY}, {0x001CBEU, SM_SWITCHY}, {0x001D0DU, SM_SHAPESY},
    {0x001DBCU, SM_SWITCHY}, {0x001E35U, SM_SWITCHY}, {0x001EA9U, SM_SWITCHY}, {0x001F32U, SM_SWITCHY},
    {0x001F54U, SM_GAZEBO}, {0x001FA7U, SM_SHAPESY}, {0x001FC5U, SM_SWITCHY}, {0x002147U, SM_SWITCHY},
    {0x0021BDU, SM_SWITCHY}, {0x00224CU, SM_SWITCHY}, {0x0022AAU, SM_SWITCHY}, {0x0022D7U, SM_SWITCHY},
    {0x002331U, SM_SWITCHY}, {0x0023CCU, SM_SWITCHY}, {0x00241EU, SM_SWITCHY}, {0x002444U, SM_SWITCHY},
    {0x00248DU, SM_SHAPESY}, {0x0024F3U, SM_SWITCHY}, {0x0025A0U, SM_SWITCHY}, {0x0025DFU, SM_SHIELDY},
    {0x002659U, SM_SWITCHY}, {0x002709U, SM_SWITCHY}, {0x00407FU, SM_GAZEBO}, {0x00408CU, SM_GAZEBO},
    {0x00651EU, SM_GAZEBO}, {0x00AB48U, SM_PEBBLE}, {0x00B463U, SM_RINGLET}, {0x00BF15U, SM_GAZEBO},
    {0x00D9D1U, SM_SHAPESY}, {0x00E421U, SM_SHAPESY}, {0x040312U, SM_GAZEBO}, {0x0403D6U, SM_SWITCHY},
    {0x044169U, SM_SNAPPER}, {0x045747U, SM_SNAPPER}, {0x04F778U, SM_SHAPESY}, {0x080581U, SM_ROOKOO},
    {0x085411U, SM_GAZEBO}, {0x089BF1U, SM_PEBBLE}, {0x08A189U, SM_GAZEBO}, {0x08CC81U, SM_GAZEBO},
    {0x08EDEDU, SM_GAZEBO}, {0x08F01EU, SM_PEBBLE}, {0x08F78CU, SM_SWITCHY}, {0x0C1C1AU, SM_PEBBLE},
    {0x0C298FU, SM_VOLTSY}, {0x0C393DU, SM_PEBBLE}, {0x0C7043U, SM_SHAPESY}, {0x0C75D2U, SM_GAZEBO},
    {0x0C93A5U, SM_PEBBLE}, {0x0CBF15U, SM_GAZEBO}, {0x0CC763U, SM_PEBBLE}, {0x0CFE45U, SM_SHAPESY},
    {0x1012FBU, SM_GAZEBO}, {0x105932U, SM_ROOKOO}, {0x1422DBU, SM_PEBBLE}, {0x14A78BU, SM_GAZEBO},
    {0x182A7BU, SM_SWITCHY}, {0x1868CBU, SM_GAZEBO}, {0x187F88U, SM_RINGLET}, {0x188025U, SM_GAZEBO},
    {0x189088U, SM_PEBBLE}, {0x18A9EDU, SM_PEBBLE}, {0x1C4586U, SM_SWITCHY}, {0x200BCFU, SM_SWITCHY},
    {0x201C3AU, SM_SWITCHY}, {0x203A0CU, SM_PEBBLE}, {0x2074DDU, SM_PEBBLE}, {0x20AD72U, SM_PEBBLE},
    {0x20BECDU, SM_PEBBLE}, {0x20E6DFU, SM_PEBBLE}, {0x20EFBDU, SM_ROOKOO}, {0x240F9BU, SM_GAZEBO},
    {0x2428FDU, SM_GAZEBO}, {0x242BD6U, SM_RINGLET}, {0x242D6CU, SM_PEBBLE}, {0x2432AEU, SM_GAZEBO},
    {0x244845U, SM_GAZEBO}, {0x24526AU, SM_GAZEBO}, {0x2474F7U, SM_SNAPPER}, {0x24B105U, SM_GAZEBO},
    {0x24F3E3U, SM_PEBBLE}, {0x280DFCU, SM_SHAPESY}, {0x2840DDU, SM_SHAPESY}, {0x2857BEU, SM_GAZEBO},
    {0x28CDC1U, SM_RASPBY}, {0x28CF51U, SM_SWITCHY}, {0x28EC22U, SM_PEBBLE}, {0x2C10C1U, SM_SWITCHY},
    {0x2C2BDBU, SM_PEBBLE}, {0x2C2FF4U, SM_PEBBLE}, {0x2C9E00U, SM_SHAPESY}, {0x2CA59CU, SM_GAZEBO},
    {0x2CAA8EU, SM_PEEKABOO}, {0x2CCC44U, SM_SHAPESY}, {0x2CCF67U, SM_RASPBY}, {0x2CE847U, SM_PEBBLE},
    {0x30292BU, SM_PEBBLE}, {0x303422U, SM_PEBBLE}, {0x303A4AU, SM_PEBBLE}, {0x30578EU, SM_PEBBLE},
    {0x306A4FU, SM_ROOKOO}, {0x3089ECU, SM_SWITCHY}, {0x340962U, SM_GAZEBO}, {0x34238EU, SM_PEBBLE},
    {0x342FBDU, SM_SWITCHY}, {0x343EA4U, SM_RINGLET}, {0x345E08U, SM_ROOKOO}, {0x347E5CU, SM_BOOMBO},
    {0x34AF2CU, SM_SWITCHY}, {0x34BC5EU, SM_PEBBLE}, {0x34D262U, SM_SNAPPER}, {0x38420BU, SM_BOOMBO},
    {0x387035U, SM_SWITCHY}, {0x38AF29U, SM_GAZEBO}, {0x38C6CEU, SM_SWITCHY}, {0x3C1BF8U, SM_GAZEBO},
    {0x3C1F52U, SM_PEBBLE}, {0x3C5CF1U, SM_PEBBLE}, {0x3CA9ABU, SM_SWITCHY}, {0x3CE36BU, SM_GAZEBO},
    {0x3CEF8CU, SM_GAZEBO}, {0x4044F7U, SM_SWITCHY}, {0x40475EU, SM_PEBBLE}, {0x40497CU, SM_PEBBLE},
    {0x40ACBFU, SM_GAZEBO}, {0x40D28AU, SM_SWITCHY}, {0x40F407U, SM_SWITCHY}, {0x441404U, SM_PEBBLE},
    {0x4419B6U, SM_GAZEBO}, {0x4447CCU, SM_GAZEBO}, {0x44A642U, SM_GAZEBO}, {0x44AC85U, SM_PEBBLE},
    {0x44D7B7U, SM_PEBBLE}, {0x481CB9U, SM_SNAPPER}, {0x483177U, SM_SWITCHY}, {0x48A5E7U, SM_SWITCHY},
    {0x48A6B8U, SM_BOOMBO}, {0x48B424U, SM_PEBBLE}, {0x48DD0CU, SM_PEBBLE}, {0x48F1EBU, SM_SWITCHY},
    {0x4C0143U, SM_PEBBLE}, {0x4C11BFU, SM_GAZEBO}, {0x4C306AU, SM_SWITCHY}, {0x4C62DFU, SM_GAZEBO},
    {0x4CBD8FU, SM_GAZEBO}, {0x4CF5DCU, SM_GAZEBO}, {0x4CFCAAU, SM_VOLTSY}, {0x5006F5U, SM_ROOKOO},
    {0x50236DU, SM_SWITCHY}, {0x5027A9U, SM_PEBBLE}, {0x50613FU, SM_PEBBLE}, {0x50857CU, SM_PEBBLE},
    {0x50B03BU, SM_SHAPESY}, {0x50E467U, SM_RINGLET}, {0x50E538U, SM_GAZEBO}, {0x542A1BU, SM_BOOMBO},
    {0x5449DFU, SM_PEDALO}, {0x544EF0U, SM_ROOKOO}, {0x548C81U, SM_GAZEBO}, {0x54C415U, SM_GAZEBO},
    {0x54E019U, SM_RINGLET}, {0x54E6FDU, SM_SHAPESY}, {0x54F8F0U, SM_VOLTSY}, {0x5803FBU, SM_GAZEBO},
    {0x582F40U, SM_SWITCHY}, {0x5850EDU, SM_GAZEBO}, {0x58B03EU, SM_SWITCHY}, {0x58BDA3U, SM_SWITCHY},
    {0x5C0CE6U, SM_SWITCHY}, {0x5C345BU, SM_GAZEBO}, {0x5C475EU, SM_RINGLET}, {0x5C51DFU, SM_PEBBLE},
    {0x5C521EU, SM_SWITCHY}, {0x5C5A35U, SM_PEBBLE}, {0x5C843CU, SM_SHAPESY}, {0x5C9666U, SM_SHAPESY},
    {0x5CA5BCU, SM_PEBBLE}, {0x5CAAFDU, SM_BOOMBO}, {0x5CF51AU, SM_GAZEBO}, {0x601AC7U, SM_SWITCHY},
    {0x60577DU, SM_PEBBLE}, {0x605F8DU, SM_PEBBLE}, {0x60601FU, SM_SNAPPER}, {0x606BFFU, SM_SWITCHY},
    {0x6092C8U, SM_ROOKOO}, {0x60F419U, SM_PEBBLE}, {0x60F620U, SM_BOOMBO}, {0x649714U, SM_PEBBLE},
    {0x649A63U, SM_RINGLET}, {0x64B5C6U, SM_SWITCHY}, {0x64C269U, SM_PEBBLE}, {0x64D9C2U, SM_PEBBLE},
    {0x64DAEDU, SM_PEBBLE}, {0x64DB8BU, SM_GAZEBO}, {0x64FD29U, SM_GAZEBO}, {0x68286CU, SM_SHAPESY},
    {0x684A76U, SM_PEBBLE}, {0x686DBCU, SM_GAZEBO}, {0x6C1C71U, SM_GAZEBO}, {0x6C55F6U, SM_PEBBLE},
    {0x6C7CFDU, SM_PEBBLE}, {0x6CAEF6U, SM_PEBBLE}, {0x6CBF2FU, SM_PEBBLE}, {0x702C09U, SM_SWITCHY},
    {0x7048F7U, SM_SWITCHY}, {0x70662AU, SM_SHAPESY}, {0x7093C1U, SM_PEBBLE}, {0x709E29U, SM_SHAPESY},
    {0x70F088U, SM_SWITCHY}, {0x743FC2U, SM_GAZEBO}, {0x748469U, SM_SWITCHY}, {0x74B6B6U, SM_PEBBLE},
    {0x74C929U, SM_GAZEBO}, {0x74CA60U, SM_BOOMBO}, {0x74F9CAU, SM_SWITCHY}, {0x7820A5U, SM_SWITCHY},
    {0x7828CAU, SM_BOOMBO}, {0x786829U, SM_PEBBLE}, {0x787689U, SM_PEBBLE}, {0x78818CU, SM_SWITCHY},
    {0x78A2A0U, SM_SWITCHY}, {0x78C881U, SM_SHAPESY}, {0x78D6D6U, SM_PEBBLE}, {0x78E04DU, SM_SHAPESY},
    {0x7C49CFU, SM_PEBBLE}, {0x7C5E98U, SM_PEBBLE}, {0x7C67ABU, SM_ROOKOO}, {0x7C78B2U, SM_PEEKABOO},
    {0x7C7EF9U, SM_PEBBLE}, {0x7CBB8AU, SM_SWITCHY}, {0x80482CU, SM_PEEKABOO}, {0x804AF2U, SM_BOOMBO},
    {0x807C62U, SM_GAZEBO}, {0x80AF9FU, SM_PEBBLE}, {0x80B97AU, SM_PEBBLE}, {0x80BEAFU, SM_GAZEBO},
    {0x80D2E5U, SM_SWITCHY}, {0x80DA13U, SM_PEBBLE}, {0x80F5AEU, SM_GAZEBO}, {0x8470D7U, SM_PEBBLE},
    {0x849A40U, SM_GAZEBO}, {0x84C065U, SM_SWITCHY}, {0x84D9E0U, SM_PEBBLE}, {0x84E657U, SM_SHAPESY},
    {0x84EAEDU, SM_ROOKOO}, {0x886746U, SM_PEBBLE}, {0x88DEA9U, SM_ROOKOO}, {0x8C4962U, SM_ROOKOO},
    {0x8C56C5U, SM_SWITCHY}, {0x8CCDE8U, SM_SWITCHY}, {0x8CD1A6U, SM_PEBBLE}, {0x8CDD0BU, SM_PEBBLE},
    {0x8CE748U, SM_GAZEBO}, {0x8CE9B4U, SM_GAZEBO}, {0x9002A9U, SM_GAZEBO}, {0x900E84U, SM_PEBBLE},
    {0x904528U, SM_SWITCHY}, {0x904748U, SM_SHAPESY}, {0x90486CU, SM_RINGLET}, {0x90E643U, SM_VOLTSY},
    {0x9458CBU, SM_SWITCHY}, {0x948E6DU, SM_SWITCHY}, {0x949F3EU, SM_BOOMBO}, {0x94CDFDU, SM_PEBBLE},
    {0x94E1ACU, SM_GAZEBO}, {0x98415CU, SM_SWITCHY}, {0x985949U, SM_SPECKS}, {0x988B0AU, SM_GAZEBO},
    {0x989DE5U, SM_GAZEBO}, {0x98B6E9U, SM_SWITCHY}, {0x98DF82U, SM_GAZEBO}, {0x98E255U, SM_SWITCHY},
    {0x98E8FAU, SM_SWITCHY}, {0x98ED5CU, SM_VOLTSY}, {0x98ED7EU, SM_PEBBLE}, {0x98F112U, SM_GAZEBO},
    {0x98F9CCU, SM_GAZEBO}, {0x98FA2EU, SM_SHAPESY}, {0x9C0B05U, SM_PEBBLE}, {0x9C1463U, SM_GAZEBO},
    {0x9C37CBU, SM_SHAPESY}, {0x9C57BCU, SM_PEBBLE}, {0x9C7613U, SM_RINGLET}, {0x9C8ECDU, SM_GAZEBO},
    {0x9CA570U, SM_PEBBLE}, {0x9CE635U, SM_SWITCHY}, {0x9CF1D4U, SM_ROOKOO}, {0xA06032U, SM_GAZEBO},
    {0xA08E24U, SM_PEBBLE}, {0xA0BD1DU, SM_GAZEBO}, {0xA0FF0CU, SM_GAZEBO}, {0xA40F25U, SM_PEBBLE},
    {0xA41162U, SM_PEEKABOO}, {0xA41437U, SM_GAZEBO}, {0xA438CCU, SM_SWITCHY}, {0xA45C27U, SM_SWITCHY},
    {0xA46B1FU, SM_PEBBLE}, {0xA499A8U, SM_PEBBLE}, {0xA4C0E1U, SM_SWITCHY}, {0xA4C1E8U, SM_SWITCHY},
    {0xA4D5C2U, SM_GAZEBO}, {0xA8130BU, SM_PEBBLE}, {0xA8B088U, SM_PEBBLE}, {0xA8B57CU, SM_ROOKOO},
    {0xA8E3EEU, SM_SHAPESY}, {0xAC040BU, SM_PEDALO}, {0xAC393DU, SM_PEBBLE}, {0xAC3A7AU, SM_ROOKOO},
    {0xAC9FC3U, SM_RINGLET}, {0xACAE19U, SM_ROOKOO}, {0xACB92FU, SM_GAZEBO}, {0xACCB51U, SM_GAZEBO},
    {0xACCC8EU, SM_GAZEBO}, {0xACEC85U, SM_PEBBLE}, {0xACF896U, SM_PEBBLE}, {0xACFAE4U, SM_SWITCHY},
    {0xB0A737U, SM_ROOKOO}, {0xB0EE7BU, SM_ROOKOO}, {0xB0F1AEU, SM_PEBBLE}, {0xB40AD8U, SM_SHAPESY},
    {0xB41F4DU, SM_SHAPESY}, {0xB42046U, SM_PEBBLE}, {0xB44C3BU, SM_GAZEBO}, {0xB4A382U, SM_GAZEBO},
    {0xB4B9E6U, SM_PEBBLE}, {0xB827EBU, SM_RASPBY}, {0xB8328FU, SM_PEBBLE}, {0xB83E59U, SM_ROOKOO},
    {0xB86870U, SM_SWITCHY}, {0xB87826U, SM_SWITCHY}, {0xB88AECU, SM_SWITCHY}, {0xB8A175U, SM_ROOKOO},
    {0xB8A44FU, SM_GAZEBO}, {0xB8AE6EU, SM_SWITCHY}, {0xB8CD2BU, SM_PEBBLE}, {0xB8E937U, SM_BOOMBO},
    {0xBC325FU, SM_GAZEBO}, {0xBC3329U, SM_SHAPESY}, {0xBC5E33U, SM_GAZEBO}, {0xBC60A7U, SM_SHAPESY},
    {0xBC744BU, SM_SWITCHY}, {0xBC89A6U, SM_SWITCHY}, {0xBC9B5EU, SM_GAZEBO}, {0xBC9EBBU, SM_SWITCHY},
    {0xBCAD28U, SM_GAZEBO}, {0xBCBAC2U, SM_GAZEBO}, {0xBCCE25U, SM_SWITCHY}, {0xBCD7D4U, SM_ROOKOO},
    {0xC0151BU, SM_SHAPESY}, {0xC03653U, SM_PEBBLE}, {0xC0395AU, SM_GAZEBO}, {0xC0517EU, SM_GAZEBO},
    {0xC056E3U, SM_GAZEBO}, {0xC06DEDU, SM_GAZEBO}, {0xC06F98U, SM_PEBBLE}, {0xC0A4CFU, SM_SWITCHY},
    {0xC42F90U, SM_GAZEBO}, {0xC43875U, SM_BOOMBO}, {0xC4A816U, SM_PEBBLE}, {0xC4AAC4U, SM_GAZEBO},
    {0xC4DBADU, SM_RINGLET}, {0xC4F174U, SM_PEBBLE}, {0xC83A6BU, SM_ROOKOO}, {0xC84805U, SM_SWITCHY},
    {0xC84AA0U, SM_SHAPESY}, {0xC863F1U, SM_SHAPESY}, {0xC89143U, SM_SWITCHY}, {0xC8B82FU, SM_PEBBLE},
    {0xC8C6FEU, SM_PEBBLE}, {0xC8CC21U, SM_PEBBLE}, {0xC8E306U, SM_PEBBLE}, {0xC8E8AFU, SM_PEBBLE},
    {0xCC3BFBU, SM_RINGLET}, {0xCC5B31U, SM_SWITCHY}, {0xCC6DA0U, SM_ROOKOO}, {0xCC9E00U, SM_SWITCHY},
    {0xCCFB65U, SM_SWITCHY}, {0xD0167CU, SM_PEBBLE}, {0xD03F27U, SM_PEEKABOO}, {0xD04D2CU, SM_ROOKOO},
    {0xD05509U, SM_SWITCHY}, {0xD06827U, SM_PEBBLE}, {0xD0CBDDU, SM_PEBBLE}, {0xD405DEU, SM_PEBBLE},
    {0xD411D6U, SM_EARSHOT}, {0xD43260U, SM_SNAPPER}, {0xD43F32U, SM_PEBBLE}, {0xD4430EU, SM_GAZEBO},
    {0xD44F14U, SM_VOLTSY}, {0xD4BEDCU, SM_ROOKOO}, {0xD4D919U, SM_SNAPPER}, {0xD4E22FU, SM_ROOKOO},
    {0xD4E853U, SM_GAZEBO}, {0xD4F057U, SM_SWITCHY}, {0xD4F7D5U, SM_SHAPESY}, {0xD826D3U, SM_PEBBLE},
    {0xD83134U, SM_ROOKOO}, {0xD83ADDU, SM_RASPBY}, {0xD86B83U, SM_SWITCHY}, {0xD86BF7U, SM_SWITCHY},
    {0xD88ED4U, SM_PEBBLE}, {0xD89685U, SM_SNAPPER}, {0xD8E6ABU, SM_PEBBLE}, {0xDC07F8U, SM_GAZEBO},
    {0xDC3A5EU, SM_ROOKOO}, {0xDC68EBU, SM_SWITCHY}, {0xDC69B5U, SM_PEBBLE}, {0xDCA632U, SM_RASPBY},
    {0xDCB43FU, SM_PEBBLE}, {0xDCCD18U, SM_SWITCHY}, {0xDCD26AU, SM_GAZEBO}, {0xE00C7FU, SM_SWITCHY},
    {0xE02EFEU, SM_GAZEBO}, {0xE0508BU, SM_GAZEBO}, {0xE0A700U, SM_GAZEBO}, {0xE0BAADU, SM_GAZEBO},
    {0xE0CA3CU, SM_GAZEBO}, {0xE0DF13U, SM_GAZEBO}, {0xE0E751U, SM_SWITCHY}, {0xE0EFBFU, SM_SWITCHY},
    {0xE0F6B5U, SM_SWITCHY}, {0xE4197FU, SM_PEBBLE}, {0xE4246CU, SM_GAZEBO}, {0xE43022U, SM_GAZEBO},
    {0xE45F01U, SM_RASPBY}, {0xE47A2CU, SM_SNAPPER}, {0xE82725U, SM_GAZEBO}, {0xE84ECEU, SM_SWITCHY},
    {0xE86E3AU, SM_SHAPESY}, {0xE8A0CDU, SM_SWITCHY}, {0xE8A0EDU, SM_GAZEBO}, {0xE8D3EBU, SM_PEBBLE},
    {0xE8DA20U, SM_SWITCHY}, {0xEC30DDU, SM_PEBBLE}, {0xEC71DBU, SM_GAZEBO}, {0xEC7427U, SM_PEBBLE},
    {0xEC748CU, SM_SHAPESY}, {0xEC9B75U, SM_ROOKOO}, {0xECA971U, SM_GAZEBO}, {0xECC40DU, SM_SWITCHY},
    {0xECC89CU, SM_GAZEBO}, {0xF021E0U, SM_PEBBLE}, {0xF0B661U, SM_PEBBLE}, {0xF0C88BU, SM_PEEKABOO},
    {0xF0F6C1U, SM_BOOMBO}, {0xF4253CU, SM_PEBBLE}, {0xF46412U, SM_SHAPESY}, {0xF4B1C2U, SM_GAZEBO},
    {0xF4B49EU, SM_PEBBLE}, {0xF4DD9EU, SM_SNAPPER}, {0xF8461CU, SM_SHAPESY}, {0xF84DFCU, SM_GAZEBO},
    {0xF85C24U, SM_BOOMBO}, {0xF8622AU, SM_PEBBLE}, {0xF8B22CU, SM_ROOKOO}, {0xF8BBBFU, SM_PEBBLE},
    {0xF8BC0EU, SM_PEBBLE}, {0xF8CE07U, SM_GAZEBO}, {0xF8D0ACU, SM_SHAPESY}, {0xFC0FE6U, SM_SHAPESY},
    {0xFC3D73U, SM_PEBBLE}, {0xFC3FA6U, SM_PEBBLE}, {0xFC5F49U, SM_GAZEBO}, {0xFC9C98U, SM_PEEKABOO},
    {0xFC9FFDU, SM_GAZEBO}, {0xFCB69DU, SM_GAZEBO}, {0xFCCA40U, SM_SHAPESY},
};

/* the maker's kind of beast, or SM_TYPES. A made-up ("locally administered") address names no maker. */
static uint8_t from_oui(const uint8_t a[6])
{
    if ((a[0] & 0x02U) != 0U)
    {
        return SM_TYPES;
    }
    const uint32_t o = ((uint32_t)a[0] << 16) | ((uint32_t)a[1] << 8) | (uint32_t)a[2];
    int lo = 0, hi = (int)(sizeof(s_ouis) / sizeof(s_ouis[0])) - 1;
    while (lo <= hi)
    {
        const int mid = (lo + hi) / 2;
        if (s_ouis[mid].oui == o)
        {
            return s_ouis[mid].type;
        }
        if (s_ouis[mid].oui < o)
        {
            lo = mid + 1;
        }
        else
        {
            hi = mid - 1;
        }
    }
    return SM_TYPES;
}

static uint8_t up_(uint8_t c)
{
    return ((c >= 'a') && (c <= 'z')) ? (uint8_t)(c - 32U) : c;
}

/* does the name hold this word (any case)? */
static bool has_word(const uint8_t *s, int n, const char *w)
{
    const int wl = sm_len(w);
    for (int i = 0; i + wl <= n; ++i)
    {
        int k = 0;
        while ((k < wl) && (up_(s[i + k]) == (uint8_t)w[k]))
        {
            k++;
        }
        if (k == wl)
        {
            return true;
        }
    }
    return false;
}

static bool starts_with(const uint8_t *s, int n, const char *w)
{
    const int wl = sm_len(w);
    if (wl > n)
    {
        return false;
    }
    for (int k = 0; k < wl; ++k)
    {
        if (up_(s[k]) != (uint8_t)w[k])
        {
            return false;
        }
    }
    return true;
}

static bool any_word(const uint8_t *s, int n, const char *const *words, int count)
{
    for (int k = 0; k < count; ++k)
    {
        if (has_word(s, n, words[k]))
        {
            return true;
        }
    }
    return false;
}

#define COUNT_OF(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* A network name only counts when it's the name a gadget makes for itself, so someone's own name for
   their Wi-Fi (like "BigBrother" or "Mercedes' WiFi") never turns into a printer or a car. Each rule
   is a start the maker uses, and what has to follow it:
     T_ANY    nothing more is needed: nobody else starts a name this way
     T_CODE   a mark (space, - or _) if there is one, then 3 or more letters and numbers with at
              least one number in them, like BELL482 or Rogers1A2B
     T_DASH   the same, but the mark has to be there, like BMW_12345
     T_HEX    the mark, then at least 4 numbers or letters A to F, all the way to the end
     T_WHOLE  that's the whole name
     T_CODE2  just two numbers, like NETGEAR42
     T_ID     anything, then a - and at least 6 numbers or letters A to F to finish, like shelly1-ABC123 */
enum { T_ANY = 0, T_CODE, T_DASH, T_HEX, T_WHOLE, T_CODE2, T_ID };
typedef struct
{
    const char *start;
    uint8_t then;
    uint8_t type;
} sm_name_rule_t;

static const sm_name_rule_t s_names[] = {
    /* cameras' and gadgets' own setup networks */
    {"HIKVISION", T_DASH, SM_GAZEBO}, {"DAHUA", T_DASH, SM_GAZEBO}, {"AMCREST", T_DASH, SM_GAZEBO}, {"REOLINK", T_DASH, SM_GAZEBO},
    {"VIVOTEK", T_DASH, SM_GAZEBO}, {"MOBOTIX", T_DASH, SM_GAZEBO}, {"LOREX", T_DASH, SM_GAZEBO}, {"IPCAM", T_DASH, SM_GAZEBO},
    {"GOPRO-BP-", T_ANY, SM_SNAPPER}, {"DJI-", T_ANY, SM_SNAPPER}, {"DJI_", T_ANY, SM_SNAPPER}, {"MAVIC", T_DASH, SM_SNAPPER},
    {"OSMO", T_DASH, SM_SNAPPER},
    {"SHELLY", T_ID, SM_SOCKIT}, {"SMARTLIFE", T_DASH, SM_SOCKIT}, {"SMART LIFE", T_DASH, SM_SOCKIT}, {"TAPO_PLUG", T_DASH, SM_SOCKIT},
    {"WEMO.", T_ANY, SM_SOCKIT}, {"MEROSS_", T_ANY, SM_SOCKIT}, {"ITEAD-", T_ANY, SM_SOCKIT},
    {"ESP", T_HEX, SM_ESPY}, {"ESP32", T_WHOLE, SM_ESPY}, {"ESP32", T_DASH, SM_ESPY}, {"ESP8266", T_WHOLE, SM_ESPY},
    {"ESP8266", T_DASH, SM_ESPY}, {"TASMOTA", T_DASH, SM_ESPY}, {"WLED-AP", T_WHOLE, SM_ESPY}, {"WLED", T_HEX, SM_ESPY},
    {"ROOMBA-", T_ANY, SM_SWEEPLE},
    {"ARLO_VMB", T_ANY, SM_PEEKABOO}, {"NTGR_VMB", T_ANY, SM_PEEKABOO}, {"WYZE", T_DASH, SM_PEEKABOO}, {"BLINK", T_DASH, SM_PEEKABOO},
    {"EUFY", T_DASH, SM_PEEKABOO}, {"TAPO_CAM", T_DASH, SM_PEEKABOO},
    /* screens and printers */
    {"CHROMECAST", T_CODE, SM_STREEMO}, {"FIRE TV STICK", T_ANY, SM_STREEMO},
    {"[TV]", T_ANY, SM_TELLYVIS}, {"[LG]", T_ANY, SM_TELLYVIS}, {"VIZIOCASTDISPLAY", T_ANY, SM_TELLYVIS}, {"VIZIOCAST", T_DASH, SM_TELLYVIS},
    {"ROKU", T_DASH, SM_ROOKOO},
    {"HP-PRINT-", T_ANY, SM_INKLET}, {"HP-SETUP", T_ANY, SM_INKLET},
    /* phones sharing their data, with the name they came with */
    {"IPHONE", T_WHOLE, SM_HOTPUP}, {"IPAD", T_WHOLE, SM_HOTPUP}, {"IPHONE DE ", T_ANY, SM_HOTPUP}, {"IPAD DE ", T_ANY, SM_HOTPUP},
    {"ANDROIDAP", T_WHOLE, SM_HOTPUP}, {"ANDROIDAP", T_CODE, SM_HOTPUP}, {"PIXEL", T_DASH, SM_HOTPUP}, {"REDMI", T_DASH, SM_HOTPUP},
    {"ONEPLUS", T_DASH, SM_HOTPUP},
    /* cars */
    {"MYCHEVROLET", T_ANY, SM_VROOMY}, {"MYCHEVY", T_ANY, SM_VROOMY}, {"MYGMC", T_ANY, SM_VROOMY}, {"MYBUICK", T_ANY, SM_VROOMY},
    {"MYCADILLAC", T_ANY, SM_VROOMY}, {"AUDI_MMI", T_ANY, SM_VROOMY}, {"AUDI MMI", T_ANY, SM_VROOMY}, {"VW_WLAN", T_ANY, SM_VROOMY},
    {"VW WLAN", T_ANY, SM_VROOMY}, {"FORDPASS", T_ANY, SM_VROOMY}, {"UCONNECT", T_ANY, SM_VROOMY}, {"TOYOTA", T_HEX, SM_VROOMY},
    {"LEXUS", T_HEX, SM_VROOMY}, {"HYUNDAI", T_HEX, SM_VROOMY}, {"MBUX", T_HEX, SM_VROOMY}, {"VOLVO", T_HEX, SM_VROOMY},
    {"SUBARU", T_HEX, SM_VROOMY}, {"NISSAN", T_HEX, SM_VROOMY}, {"BMW", T_HEX, SM_VROOMY}, {"PORSCHE", T_HEX, SM_VROOMY},
    {"POLESTAR", T_HEX, SM_VROOMY},
};
/* the same for routers: these come after the checks for an open network and for extenders */
static const sm_name_rule_t s_router_names[] = {
    {"BELL", T_CODE, SM_BELLHOP}, {"ROGERS", T_CODE, SM_RODGIE}, {"TELUS", T_CODE, SM_TELLUX},
    {"TP-LINK_", T_ANY, SM_LINKLE}, {"TP-LINK", T_WHOLE, SM_LINKLE}, {"LINKSYS", T_WHOLE, SM_LINKLE}, {"LINKSYS", T_CODE, SM_LINKLE},
    {"NETGEAR", T_WHOLE, SM_NETTLE}, {"NETGEAR", T_CODE, SM_NETTLE}, {"NETGEAR-5G", T_WHOLE, SM_NETTLE}, {"NETGEAR-GUEST", T_WHOLE, SM_NETTLE},
    {"NETGEAR", T_CODE2, SM_NETTLE},
};

static bool is_digit(uint8_t c) { return (c >= '0') && (c <= '9'); }
static bool is_alnum(uint8_t c) { return is_digit(c) || ((up_(c) >= 'A') && (up_(c) <= 'Z')); }
static bool is_hex(uint8_t c) { return is_digit(c) || ((up_(c) >= 'A') && (up_(c) <= 'F')); }
static bool is_mark(uint8_t c) { return (c == ' ') || (c == '-') || (c == '_'); }

static bool rule_fits(const uint8_t *s, int n, const sm_name_rule_t *r)
{
    if (!starts_with(s, n, r->start))
    {
        return false;
    }
    int i = sm_len(r->start);
    if (r->then == T_ANY)
    {
        return true;
    }
    if (r->then == T_WHOLE)
    {
        return i == n;
    }
    if (r->then == T_ID)
    {
        int tail = 0;
        while ((tail < n - i) && is_hex(s[n - 1 - tail]))
        {
            tail++;
        }
        return (tail >= 6) && (tail < n - i) && (s[n - 1 - tail] == (uint8_t)'-');
    }
    const bool mark = (i < n) && is_mark(s[i]);
    if (!mark && (r->then != T_CODE) && (r->then != T_CODE2))
    {
        return false;
    }
    i += mark ? 1 : 0;
    int run = 0, digits = 0;
    bool hex = true;
    while ((i + run < n) && is_alnum(s[i + run]))
    {
        digits += is_digit(s[i + run]) ? 1 : 0;
        hex = hex && is_hex(s[i + run]);
        run++;
    }
    if (r->then == T_HEX)
    {
        return hex && (run >= 4) && (digits > 0) && ((i + run) == n);
    }
    if (r->then == T_CODE2)
    {
        return !mark && (run == 2) && (digits == 2);
    }
    return (run >= 3) && (digits > 0);
}

static uint8_t from_rules(const uint8_t *s, int n, const sm_name_rule_t *rules, int count)
{
    for (int k = 0; k < count; ++k)
    {
        if (rule_fits(s, n, &rules[k]))
        {
            return rules[k].type;
        }
    }
    return SM_TYPES;
}

static bool ends_with(const uint8_t *s, int n, const char *w)
{
    const int wl = sm_len(w);
    return (wl <= n) && starts_with(s + (n - wl), wl, w);
}

/* a gadget's own little network, for phones to connect to straight: DIRECT-, then its code and name */
static const char *const s_direct_printers[] = {"HP ", "HP-", "OFFICEJET", "DESKJET", "LASERJET", "ENVY", "EPSON", "CANON", "BROTHER",
                                                "_BR", "XEROX", "LEXMARK", "KYOCERA"};
static const char *const s_direct_tvs[] = {"BRAVIA", "WEBOS", "[TV]", "[LG]"};
static const char *const s_direct_streams[] = {"FIRETV", "FIRE TV", "ANDROID TV", "CHROMECAST"};

/* GoPro's GP and 8 numbers; a Samsung phone's Galaxy and its model; a phone that says whose it is */
static bool gopro_name(const uint8_t *s, int n)
{
    if ((n != 10) || !starts_with(s, n, "GP"))
    {
        return false;
    }
    for (int k = 2; k < n; ++k)
    {
        if (!is_digit(s[k]))
        {
            return false;
        }
    }
    return true;
}

static bool phone_name(const uint8_t *s, int n)
{
    if (ends_with(s, n, " IPHONE") || ends_with(s, n, " IPAD"))
    {
        return true;   /* Jordan's iPhone */
    }
    /* iPhone (2) */
    if ((starts_with(s, n, "IPHONE (") || starts_with(s, n, "IPAD (")) && ends_with(s, n, ")"))
    {
        return true;
    }
    if (starts_with(s, n, "GALAXY ") && (n >= 9))
    {
        const uint8_t c = up_(s[7]);
        return (((c == 'S') || (c == 'A') || (c == 'M') || (c == 'F')) && is_digit(s[8])) ||
               starts_with(s + 7, n - 7, "Z FOLD") || starts_with(s + 7, n - 7, "Z FLIP") || starts_with(s + 7, n - 7, "NOTE");
    }
    return starts_with(s, n, "MOTO G ") || starts_with(s, n, "MOTO EDGE ");
}

uint8_t sm_classify_ap(const sm_ap_t *aps, int n, int i)
{
    const sm_ap_t *a = &aps[i];
    const uint8_t *s = a->ssid;
    const int sl = a->ssid_len;
    /* what the POOM's own Wi-Fi listener already spotted for sure */
    if (a->camera)
    {
        return SM_PEEPER;
    }
    if (a->pwnagotchi)
    {
        return SM_GOTCHU;
    }
    if (a->pineapple)
    {
        return SM_HACKLE;
    }
    bool hidden = true;
    for (int k = 0; k < sl; ++k)
    {
        if (s[k] != 0U)
        {
            hidden = false;
        }
    }
    if (hidden)
    {
        return SM_SHYFI;
    }
    /* the maker code in its address */
    const uint8_t maker = from_oui(a->bssid);
    if (maker != SM_TYPES)
    {
        return maker;
    }
    /* the name it gave itself */
    if (starts_with(s, sl, "DIRECT-"))
    {
        if (starts_with(s, sl, "DIRECT-ROKU"))
        {
            return SM_ROOKOO;
        }
        if (any_word(s, sl, s_direct_streams, COUNT_OF(s_direct_streams)))
        {
            return SM_STREEMO;
        }
        if (any_word(s, sl, s_direct_tvs, COUNT_OF(s_direct_tvs)))
        {
            return SM_TELLYVIS;
        }
        if (any_word(s, sl, s_direct_printers, COUNT_OF(s_direct_printers)))
        {
            return SM_INKLET;
        }
        return SM_CLINGO;   /* some other gadget's own little network */
    }
    if (gopro_name(s, sl))
    {
        return SM_SNAPPER;
    }
    if (phone_name(s, sl))
    {
        return SM_HOTPUP;
    }
    const uint8_t own = from_rules(s, sl, s_names, COUNT_OF(s_names));
    if (own != SM_TYPES)
    {
        return own;
    }
    if (has_word(s, sl, "CANON_IJ_SETUP"))
    {
        return SM_INKLET;   /* a Canon printer waiting to be set up */
    }
    if (a->open)
    {
        return SM_GAPEY;
    }
    if (ends_with(s, sl, "_EXT") || (starts_with(s, sl, "TP-LINK") && has_word(s, sl, "EXTENDER")))
    {
        return SM_ECHOWL;   /* the ending extenders add to a network's name */
    }
    const uint8_t router = from_rules(s, sl, s_router_names, COUNT_OF(s_router_names));
    if (router != SM_TYPES)
    {
        return router;
    }
    /* the same network from a second box nearby, on the same band: the strongest is the router,
       the others are extenders or mesh points (two radios in one box sit next to each other in
       address, so those don't count) */
    const bool band5 = a->channel > 14U;
    for (int j = 0; j < n; ++j)
    {
        const sm_ap_t *o = &aps[j];
        if ((j == i) || ((o->channel > 14U) != band5) || (o->ssid_len != a->ssid_len))
        {
            continue;
        }
        bool same = true;
        for (int k = 0; k < sl; ++k)
        {
            if (o->ssid[k] != s[k])
            {
                same = false;
                break;
            }
        }
        int diff = 0;
        for (int k = 0; k < 6; ++k)
        {
            diff += (o->bssid[k] != a->bssid[k]) ? 1 : 0;
        }
        const bool sibling = (diff == 1) && (o->bssid[0] == a->bssid[0]);
        if (same && !sibling && ((o->rssi > a->rssi) || ((o->rssi == a->rssi) && (j < i))))
        {
            return SM_ECHOWL;
        }
    }
    return SM_ROUTLET;
}

uint8_t sm_classify_sta(const uint8_t mac[6], bool has_ap)
{
    const uint8_t maker = from_oui(mac);
    if (maker != SM_TYPES)
    {
        return maker;
    }
    return has_ap ? SM_CLINGO : SM_SNIFFLE;
}

/* what a Bluetooth gadget says it is (its "appearance": a kind and a sub-kind from Bluetooth's own
   list), or SM_TYPES. Health and mobility gear (blood pressure, glucose, insulin, hearing aids,
   wheelchairs and the like) is left out on purpose: nobody wants that caught as a beast. */
static uint8_t from_appearance(uint16_t ap)
{
    const unsigned sub = ap & 0x3FU;
    switch (ap >> 6)
    {
        case 1: return SM_DIALO;                                   /* phone */
        case 2:                                                    /* computer */
            if ((sub == 3U) || (sub == 11U)) return SM_LAPLET;    /* laptop, convertible */
            if ((sub == 7U) || (sub == 12U)) return SM_SLABBIT;   /* tablet, detachable */
            if ((sub == 1U) || (sub == 9U) || (sub == 14U) || (sub == 15U)) return SM_TOWERBY;   /* desktop, all-in-one, mini, stick */
            return SM_TYPES;
        case 3: return SM_TICKLET;                                 /* watch */
        case 4: return SM_TOCKY;                                   /* clock */
        case 5: return SM_GAWKY;                                   /* display */
        case 6: return SM_REMMY;                                   /* remote control */
        case 8: case 9: return SM_TAGLING;                         /* tag, key ring */
        case 10: return SM_PLAYPUP;                                /* media player */
        case 11: return SM_BARKODE;                                /* barcode scanner */
        case 13: return SM_THUMPY;                                 /* heart rate sensor */
        case 15:                                                   /* keyboards, mice, game controllers */
            if (sub == 1U) return SM_CLACKER;
            if ((sub == 2U) || (sub == 9U)) return SM_SQUEAKS;    /* mouse, touchpad */
            if ((sub == 3U) || (sub == 4U)) return SM_PADDLER;    /* joystick, gamepad */
            if (sub == 10U) return SM_REMMY;                       /* presentation remote */
            if (sub == 8U) return SM_BARKODE;                      /* barcode scanner */
            return SM_CLICKIT;
        case 17: return SM_STRIDO;                                 /* running and walking sensor */
        case 18: return SM_SPOKEY;                                 /* cycling sensor */
        case 19: return SM_FLIPSY;                                 /* switch or button */
        case 20:                                                   /* network device */
            if (sub == 1U) return SM_ROUTLET;
            if ((sub == 2U) || (sub == 3U)) return SM_ECHOWL;      /* mesh */
            return SM_TYPES;
        case 21:                                                   /* sensor */
            switch (sub)
            {
                case 0x06U: case 0x09U: case 0x0AU: case 0x0FU: case 0x18U: return SM_SMOGGLE;   /* smoke, CO, CO2, fire, flame */
                case 0x05U: case 0x0EU: return SM_DRIPPET;                                        /* leak, rain */
                case 0x01U: case 0x07U: case 0x08U: case 0x11U: return SM_TATTLER;               /* motion, occupancy, contact, proximity */
                case 0x02U: case 0x03U: case 0x04U: case 0x0BU: case 0x10U: return SM_WEATHERBY; /* air, temperature, humidity, light, wind */
                default: return SM_TYPES;
            }
        case 22: case 31: return SM_BULBEE;                        /* light fixture, light source */
        case 23: return SM_BREEZLE;                                /* fan */
        case 24:                                                   /* heating and cooling */
            if (sub == 1U) return SM_THERMOTH;
            if ((sub == 2U) || (sub == 3U)) return SM_DAMPLE;      /* humidifier, dehumidifier */
            return (sub == 0U) ? SM_TYPES : SM_HEATHER;
        case 25: return SM_CHILLY;                                 /* air conditioning */
        case 26: return SM_DAMPLE;                                 /* humidifier */
        case 27: return SM_HEATHER;                                /* heating */
        case 28:                                                   /* access control */
            if ((sub == 2U) || (sub == 7U)) return SM_GARAGOO;     /* garage door, gate */
            if ((sub == 0U) || (sub == 1U) || (sub == 4U) || (sub == 8U) || (sub == 9U)) return SM_LOCKJAW;
            return SM_TYPES;
        case 29:                                                   /* motorized device */
            if (sub == 1U) return SM_GARAGOO;                      /* gate */
            if ((sub >= 2U) && (sub <= 5U)) return SM_BLINDY;      /* awning, blinds, curtains, screen */
            return SM_TYPES;
        case 30:                                                   /* power */
            if ((sub >= 1U) && (sub <= 3U)) return SM_SOCKIT;      /* outlet, power strip, plug */
            if (sub == 9U) return SM_JUICY;                        /* power bank */
            return SM_TYPES;
        case 32: return SM_BLINDY;                                 /* window covering */
        case 33: return (sub == 2U) ? SM_BARRUMBLE : SM_WOOFLE;    /* soundbar, or another speaker */
        case 34: return SM_HOLLER;                                 /* microphone, alarm, bell, horn, PA */
        case 35:                                                   /* vehicle */
            if ((sub == 1U) || (sub == 8U) || (sub == 9U)) return SM_VROOMY;   /* car, light vehicle, quad */
            if ((sub >= 3U) && (sub <= 7U)) return SM_ZOOMLET;     /* motorbike, scooter, moped */
            if ((sub == 2U) || ((sub >= 10U) && (sub <= 15U))) return SM_BIGRIG;   /* truck, bus, tractor, camper */
            return SM_TYPES;
        case 36:                                                   /* household appliance */
            switch (sub)
            {
                case 1U: case 2U: return SM_FRIDGET;
                case 3U: return SM_OVENNA;
                case 4U: return SM_ZAPPO;
                case 6U: return SM_SUDSY;
                case 7U: return SM_TUMBLY;
                case 8U: return SM_PERKY;
                case 5U: case 9U: case 10U: case 11U: case 14U: case 15U: return SM_KETTLEBY;   /* toaster, iron, hair tools, rice cooker, steamer */
                case 12U: return SM_DUSTBUN;
                case 13U: return SM_SWEEPLE;
                default: return SM_TYPES;
            }
        case 37: return ((sub >= 2U) && (sub <= 4U)) ? SM_CUPPLE : SM_PODLING;   /* headset, headphones, neckband; or earbuds */
        case 39: return SM_AMPY;                                   /* audio and video gear */
        case 40:                                                   /* display equipment */
            if (sub == 1U) return SM_TELLYVIS;
            if (sub == 2U) return SM_GAWKY;
            if (sub == 3U) return SM_BEAMSY;
            return SM_TYPES;
        case 42: return SM_CONSOLLY;                               /* gaming */
        case 43: return SM_PRICKLE;                                /* signage, shelf labels */
        case 81: return SM_WAYPUP;                                 /* location pods and displays for outdoor sports */
        case 82: case 83: return SM_TORKY;                         /* measuring tools, clamps and torque tools */
        default: return SM_TYPES;
    }
}

/* Microsoft's own nearby-device beacon names what sort of device sent it (Microsoft's CDP rules) */
static uint8_t from_microsoft(const uint8_t *v, int vl)
{
    if ((vl < 4) || (v[2] != 1U))
    {
        return SM_TYPES;
    }
    switch (v[3] & 0x1FU)
    {
        case 1U: return SM_CONSOLLY;             /* Xbox */
        case 6U: case 7U: return SM_BUZZBY;      /* iPhone, iPad */
        case 8U: case 11U: return SM_DIALO;      /* Android or Windows phone */
        case 9U: return SM_TOWERBY;              /* Windows desktop */
        case 15U: return SM_LAPLET;              /* Windows laptop */
        case 16U: return SM_SLABBIT;             /* Windows tablet */
        default: return SM_TYPES;
    }
}

/* Tesla keys: "S", 16 letters and numbers, then "C" */
static bool tesla_name(const uint8_t *v, int n)
{
    if ((n != 18) || (v[0] != 'S') || (v[17] != 'C'))
    {
        return false;
    }
    for (int k = 1; k < 17; ++k)
    {
        const uint8_t c = v[k];
        if (!(((c >= '0') && (c <= '9')) || ((c >= 'a') && (c <= 'f'))))
        {
            return false;
        }
    }
    return true;
}

/* a 16-bit service number: what it says, or SM_TYPES. Meta's numbers only count if nothing says
   it's someone else's (the POOM's own rule), so they're noted rather than decided here. */
static uint8_t from_uuid16(uint16_t uuid, const uint8_t *data, int dl, bool *meta, bool *not_meta, bool *eddy)
{
    switch (uuid)
    {
        case 0xFD5AU: *not_meta = true; return SM_TAGWAG;            /* Samsung SmartTag */
        case 0xFD69U: case 0xFEF3U: *not_meta = true; return SM_TYPES;
        case 0xFEECU: case 0xFEEDU: return SM_TILEBUG;               /* Tile */
        case 0xFE2CU: return SM_PODLING;                             /* Fast Pair: earbuds and headphones */
        case 0xFD44U: case 0xFCB2U: return SM_TAGLING;               /* Find My trackers from other makers */
        case 0xFEAAU:
            /* Eddystone: frames 0x40 and 0x41 are Google's Find Hub trackers, the rest are beacons */
            if ((data != 0) && (dl >= 3) && ((data[2] == 0x40U) || (data[2] == 0x41U)))
            {
                return SM_TAGLING;
            }
            if (data != 0)
            {
                return SM_BEEKON;
            }
            *eddy = true;   /* only listed: its service data, if it sends any, says which */
            return SM_TYPES;
        case 0xFFFAU: return SM_WHIRLY;                              /* drone Remote ID */
        case 0x3081U: case 0x3082U: case 0x3083U: return SM_FLIPPO;  /* Flipper Zero */
        case 0xFD5FU: case 0xFEB7U: case 0xFEB8U: *meta = true; return SM_TYPES;   /* Meta */
        case 0x1812U: return SM_CLICKIT;                             /* keyboard, mouse */
        case 0x180DU: return SM_THUMPY;                              /* heart rate */
        case 0x1814U: return SM_STRIDO;                              /* running and walking speed */
        case 0x1816U: return SM_SPOKEY;                              /* cycling speed and cadence */
        default: return SM_TYPES;
    }
}

/* services many different gadgets offer: on their own they're the best answer there is, but what a
   gadget says it is comes first */
static bool only_part(uint8_t t)
{
    return (t == SM_CLICKIT) || (t == SM_PODLING) || (t == SM_THUMPY) || (t == SM_STRIDO) || (t == SM_SPOKEY);
}

/* the unwanted-tracker service (DULT) that trackers from any maker can carry, as sent (low byte first) */
static const uint8_t s_dult[16] = {0x85, 0x2A, 0x9F, 0x57, 0xC5, 0x2A, 0xED, 0x88, 0x26, 0xC2, 0xF4, 0x12, 0x01, 0x00, 0x19, 0x15};
/* Bluetooth's base number: a 16-bit service written out long */
static const uint8_t s_base[12] = {0xFB, 0x34, 0x9B, 0x5F, 0x80, 0x00, 0x00, 0x80, 0x00, 0x10, 0x00, 0x00};

static bool same_bytes(const uint8_t *a, const uint8_t *b, int n)
{
    for (int k = 0; k < n; ++k)
    {
        if (a[k] != b[k])
        {
            return false;
        }
    }
    return true;
}

static bool all_digits(const uint8_t *v, int n)
{
    for (int k = 0; k < n; ++k)
    {
        if ((v[k] < '0') || (v[k] > '9'))
        {
            return false;
        }
    }
    return n > 0;
}

/* the names Flock's cameras and their battery packs use over Bluetooth (the POOM's own rule) */
static bool flock_name(const uint8_t *v, int n)
{
    if ((n == 18) && starts_with(v, n, "PENGUIN-") && all_digits(v + 8, 10))
    {
        return true;
    }
    if ((n == 14) && starts_with(v, n, "FS EXT BATTERY"))
    {
        return true;
    }
    return (n == 10) && all_digits(v, 10);
}

static const char *const s_hc_names[] = {"HC-03", "HC-05", "HC-06", "HC-08"};
static const char *const s_tracker_names[] = {"CHIPOLO", "PEBBLEBEE"};
static const char *const s_bodycam_names[] = {"AXON BODY", "WATCHGUARD"};
static const char *const s_meta_names[] = {"RAY-BAN", "RAYBAN"};

uint8_t sm_classify_ble(const uint8_t *adv, int len, const uint8_t addr[6], bool public_addr)
{
    uint8_t found = SM_TYPES;   /* a maker's general kind, kept unless something says more */
    bool meta = false, not_meta = false;   /* a Meta number heard, something else's number heard */
    bool eddy = false;                     /* an Eddystone number listed, with no data saying which kind */
    bool glasses = false, aircraft = false; /* it says it's glasses or an aircraft: other clues come first */
    bool flock_co = false, named = false, flocky = false;
    /* A service (like the keyboard and mouse one) or a general answer only says part of it. Keep it,
       and read on: its appearance or name may say just what it is, whichever comes first. */
    uint8_t part = SM_TYPES;
    bool pad = false;                       /* it says it's a gamepad: its name may say which */
    int i = 0;
    while (i + 1 < len)
    {
        int l = adv[i];
        if (l == 0)
        {
            break;
        }
        if (i + 1 + l > len)
        {
            l = len - i - 1;   /* cut short: read what's there */
        }
        const uint8_t type = adv[i + 1];
        const uint8_t *v = &adv[i + 2];
        const int vl = l - 1;
        if (((type == 0x08U) || (type == 0x09U)) && (vl > 0))
        {
            /* its name */
            named = true;
            flocky = flock_name(v, vl);
            if (starts_with(v, vl, "FLIPPER"))
            {
                return SM_FLIPPO;
            }
            if (any_word(v, vl, s_hc_names, COUNT_OF(s_hc_names)))
            {
                return SM_HICCUP;
            }
            if (any_word(v, vl, s_bodycam_names, COUNT_OF(s_bodycam_names)))
            {
                return SM_SHIELDY;
            }
            if (any_word(v, vl, s_tracker_names, COUNT_OF(s_tracker_names)))
            {
                return SM_TAGLING;
            }
            if (any_word(v, vl, s_meta_names, COUNT_OF(s_meta_names)))
            {
                return SM_SPECKS;
            }
            if (has_word(v, vl, "SOUNDBAR"))
            {
                return SM_BARRUMBLE;
            }
            if (has_word(v, vl, "XBOX"))
            {
                return SM_BLINKPAD;   /* Xbox controllers say XBOX in their name while they pair or reconnect */
            }
            if (tesla_name(v, vl))
            {
                return SM_VOLTSY;
            }
        }
        else if ((type == 0x19U) && (vl >= 2))
        {
            const uint16_t ap = (uint16_t)(v[0] | (v[1] << 8));
            /* glasses: Meta's and Snap's own numbers say which glasses, so wait for them. Aircraft:
               a drone's Remote ID says drone, so wait for that too */
            if ((ap >> 6) == 7U) glasses = true;
            if ((ap >> 6) == 38U) aircraft = true;
            const uint8_t t = from_appearance(ap);
            if (t == SM_PADDLER)
            {
                pad = true;
            }
            else if (t == SM_CLICKIT)
            {
                part = t;
            }
            else if (t != SM_TYPES)
            {
                return t;
            }
        }
        else if ((type == 0xFFU) && (vl >= 2))
        {
            const uint16_t company = (uint16_t)(v[0] | (v[1] << 8));
            const uint8_t sub = (vl >= 3) ? v[2] : 0U;
            switch (company)
            {
                case 0x004CU:   /* Apple */
                    not_meta = true;
                    if (sub == 0x12U) return SM_TAGLING;     /* Find My: AirTags and lost Apple gear */
                    if (sub == 0x07U) return SM_BUDDLE;      /* AirPods and Beats */
                    if (sub == 0x02U) return SM_BEEKON;      /* iBeacon */
                    if (found == SM_TYPES) found = SM_BUZZBY; /* iPhones, iPads, watches, Macs */
                    break;
                case 0x0006U:   /* Microsoft: only its device beacon says what sort of device */
                {
                    not_meta = true;
                    const uint8_t t = from_microsoft(v, vl);
                    if (t != SM_TYPES)
                    {
                        return t;
                    }
                    break;
                }
                case 0x00E0U: if (found == SM_TYPES) found = SM_DROIDLE; break;  /* Google */
                case 0x0075U: if (found == SM_TYPES) found = SM_GALAXO; break;   /* Samsung */
                /* a maker's number only says who made it, so what it is (its appearance or services)
                   wins if it says so too */
                case 0x0087U: if (found == SM_TYPES) found = SM_GARMOOSE; break;   /* Garmin */
                case 0x018EU: if (found == SM_TYPES) found = SM_FITLING; break;    /* Fitbit */
                case 0x009EU: case 0x0057U: if (found == SM_TYPES) found = SM_HUMBUG; break;   /* Bose, Harman (JBL) */
                case 0x0171U: if (found == SM_TYPES) found = SM_EMBERLY; break;    /* Amazon */
                case 0x022BU: return SM_VOLTSY;      /* Tesla */
                case 0x01ABU: case 0x058EU: case 0x0D53U: meta = true; break;   /* Meta's numbers */
                case 0x01DAU: if (found == SM_TYPES) found = SM_CLICKIT; break;    /* Logitech */
                case 0x03C2U: return SM_GOGGLY;      /* Snap: Spectacles glasses */
                case 0x05A7U: return SM_BOOMBO;      /* Sonos speakers */
                case 0x09C8U: flock_co = true; break; /* the maker number Flock's cameras use */
                default: break;
            }
        }
        else if (((type == 0x02U) || (type == 0x03U) || (type == 0x16U)) && (vl >= 2))
        {
            for (int k = 0; k + 1 < vl; k += 2)
            {
                const uint16_t uuid = (uint16_t)(v[k] | (v[k + 1] << 8));
                const uint8_t t = from_uuid16(uuid, (type == 0x16U) ? v : 0, vl, &meta, &not_meta, &eddy);
                if (only_part(t))
                {
                    part = (part == SM_TYPES) ? t : part;
                }
                else if (t != SM_TYPES)
                {
                    return t;
                }
                if (type == 0x16U)
                {
                    break;   /* service data: only its first two bytes name the service */
                }
            }
        }
        else if (((type == 0x06U) || (type == 0x07U) || (type == 0x21U)) && (vl >= 16))
        {
            /* long (128-bit) service numbers */
            for (int k = 0; k + 15 < vl; k += 16)
            {
                const uint8_t *u = &v[k];
                if (same_bytes(u, s_dult, 16))
                {
                    return SM_TAGLING;
                }
                if (same_bytes(u, s_base, 12) && (u[14] == 0U) && (u[15] == 0U))
                {
                    const uint8_t t = from_uuid16((uint16_t)(u[12] | (u[13] << 8)), 0, 0, &meta, &not_meta, &eddy);
                    if (only_part(t))
                    {
                        part = (part == SM_TYPES) ? t : part;
                    }
                    else if (t != SM_TYPES)
                    {
                        return t;
                    }
                }
                if (type == 0x21U)
                {
                    break;
                }
            }
        }
        i += 1 + l;
    }
    /* Flock's cameras over Bluetooth: their maker number, with one of their names or no name */
    if (flock_co && (flocky || !named))
    {
        return SM_PEEPER;
    }
    if (meta && !not_meta)
    {
        return SM_SPECKS;
    }
    if (eddy)
    {
        return SM_BEEKON;
    }
    if (glasses)
    {
        /* Ray-Ban and Oakley glasses with a real address carry Luxottica's maker code */
        return (public_addr && (addr != 0) && (from_oui(addr) == SM_SPECKS)) ? SM_SPECKS : SM_SQUINTY;
    }
    if (aircraft)
    {
        return SM_SKYWHALE;
    }
    if (pad)
    {
        return SM_PADDLER;
    }
    if (part != SM_TYPES)
    {
        return part;
    }
    /* a maker's real address names the maker (Axon body cameras, Teslas, ...) */
    if (public_addr && (addr != 0))
    {
        const uint8_t maker = from_oui(addr);
        if (maker != SM_TYPES)
        {
            return maker;
        }
    }
    return (found == SM_TYPES) ? SM_BLIPPET : found;
}

/* A pack of Remote ID messages starts with its type (15) and version, the size of each message (25)
   and how many there are (1 to 9), and all of them must really be there. */
static bool drone_pack(const uint8_t *p, int left)
{
    return (left >= 3) && ((p[0] >> 4) == 15U) && (p[1] == 25U) && (p[2] >= 1U) && (p[2] <= 9U) &&
           (left >= (3 + (int)p[2] * 25));
}

/* Drones send their Remote ID over Wi-Fi in one of two ways: tucked into a network's beacon, under a
   code for drone IDs, or as a Wi-Fi Aware message to everyone, for the drone ID service. */
bool sm_drone_frame(const uint8_t *f, int len)
{
    static const uint8_t makers[6][3] = {{0xFAU, 0x0BU, 0xBCU}, {0x90U, 0x3AU, 0xE6U}, {0x50U, 0x6FU, 0x9AU},
                                         {0x60U, 0x60U, 0x1FU}, {0x48U, 0x1CU, 0xB9U}, {0x34U, 0xD2U, 0x62U}};
    static const uint8_t everyone[6] = {0x51U, 0x6FU, 0x9AU, 0x01U, 0x00U, 0x00U};
    static const uint8_t aware[6] = {0x04U, 0x09U, 0x50U, 0x6FU, 0x9AU, 0x13U};
    static const uint8_t service[6] = {0x88U, 0x69U, 0x19U, 0x9DU, 0x92U, 0x09U};
    if ((f == 0) || (len < 36))
    {
        return false;
    }
    if (f[0] == 0x80U)   /* a beacon: look through its parts */
    {
        for (int i = 36; (i + 2) <= len;)
        {
            const int n = f[i + 1];
            const uint8_t *d = &f[i + 2];
            if ((i + 2 + n) > len)
            {
                return false;
            }
            if ((f[i] == 0xDDU) && (n >= 8) && (d[3] == 0x0DU))
            {
                for (int k = 0; k < 6; ++k)
                {
                    if (same_bytes(d, makers[k], 3) && drone_pack(&d[5], n - 5))
                    {
                        return true;
                    }
                }
            }
            i += 2 + n;
        }
        return false;
    }
    if ((f[0] == 0xD0U) && same_bytes(&f[4], everyone, 6) && same_bytes(&f[24], aware, 6))
    {
        for (int i = 30; (i + 3) <= len;)
        {
            const int n = (int)f[i + 1] | ((int)f[i + 2] << 8);
            if ((i + 3 + n) > len)
            {
                return false;
            }
            /* service id, instance, requestor, control, the length of what follows, a counter, the pack */
            if ((f[i] == 0x03U) && (n >= 14) && same_bytes(&f[i + 3], service, 6) && drone_pack(&f[i + 3 + 11], n - 11))
            {
                return true;
            }
            i += 3 + n;
        }
    }
    return false;
}
