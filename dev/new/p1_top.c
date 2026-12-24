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
/* each kind turns up once per place, until this many more catches (0.9.9: no more limit of 3 a place) */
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
#define SM_REVEAL_MS (2000U)       /* step 2: "A WILD ...!", get ready */
#define SM_RUN_AGAIN_MS (2500U)    /* B once, then B again within this long, runs away */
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
/* the catch, a bit harder the rarer it is (0.9.9: shorter, and fair when you're walking).
   Step 1, HOLD STEADY: keep the dot in the circle. sense: this long in the circle (in all) while it
   works out something is there; analyze: then this long while it works out what it is.
   room: how far the POOM can tip, in degrees, before the dot leaves the circle.
   wriggle: how hard the buddy pushes the dot about, as a share of that.
   out: the dot out of the circle this long (a bit more if it pops back in now and then) and it runs.
   While the dot is out, the bar slips back a little too.
   Step 3, MASH A: how much a press adds, how fast it slips back (a second), how long you get. Tapping
   about twice a second catches a common one; a legend wants about three. */
static const uint16_t s_sense_ms[SM_RARITIES] = {2500U, 2800U, 3200U, 3700U, 4200U};
static const uint16_t s_analyze_ms[SM_RARITIES] = {1500U, 1700U, 1900U, 2200U, 2600U};
static const float s_aim_room[SM_RARITIES] = {8.0f, 7.5f, 7.0f, 6.5f, 6.0f};
static const float s_aim_wriggle[SM_RARITIES] = {0.0f, 0.6f, 0.9f, 1.1f, 1.3f};
static const float s_aim_out_s[SM_RARITIES] = {4.0f, 3.5f, 3.0f, 2.7f, 2.4f};
static const float s_press_add[SM_RARITIES] = {10.0f, 8.5f, 7.5f, 6.5f, 6.0f};
static const float s_drain[SM_RARITIES] = {5.0f, 6.0f, 7.0f, 8.0f, 9.0f};
static const uint16_t s_mash_ms[SM_RARITIES] = {12000U, 13000U, 14000U, 15000U, 16000U};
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

