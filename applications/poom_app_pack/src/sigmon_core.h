// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jay Chugstein
//
// The game itself, with no POOM hardware in it: screens, catching, the index and the save.
// The POOM app (menu_sigmon.c) feeds it buttons, radio sightings and motion, and sends out
// what it draws, lights and plays. The same file is built for the browser test page.

#ifndef SIGMON_CORE_H
#define SIGMON_CORE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SM_TITLE_1 "BEACON"   /* the game's name, drawn as a logo on the title screen */
#define SM_TITLE_2 "BUDDIES"

#define SM_W (128)
#define SM_H (64)
#define SM_LEDS (9)
#define SM_TONES (24)
#define SM_SPOTS (40)       /* signals tracked at once */
#define SM_AWAY (8)         /* gadgets that got away, remembered while the POOM stays on */
#define SM_SAVE_IDS (256)   /* devices remembered as already caught */
#define SM_NICK (10)        /* letters in a nickname */
#define SM_PLACES (24)      /* places remembered, so one spot can't give up every beast */

/* radios */
enum { SM_RADIO_WIFI = 0, SM_RADIO_BLE = 1, SM_RADIO_ZB = 2, SM_RADIO_NONE = 3 };

/* creature kinds, in the order they were drawn */
enum
{
    SM_ROUTLET = 0, SM_BELLHOP, SM_RODGIE, SM_TELLUX, SM_LINKLE, SM_NETTLE, SM_PEBBLE, SM_ECHOWL,
    SM_HOTPUP, SM_GAPEY, SM_SHYFI, SM_INKLET, SM_TELLYVIS, SM_ROOKOO, SM_VROOMY, SM_RINGLET,
    SM_PEEKABOO, SM_PEDALO, SM_SHAPESY, SM_SWITCHY, SM_BOOMBO, SM_CLINGO, SM_SNIFFLE, SM_PEEPER,
    SM_HACKLE, SM_GOTCHU, SM_BUZZBY, SM_BUDDLE, SM_TAGLING, SM_BEEKON, SM_DROIDLE, SM_GALAXO,
    SM_TAGWAG, SM_TILEBUG, SM_GARMOOSE, SM_FITLING, SM_TICKLET, SM_LAPLET, SM_PADDLER, SM_CLICKIT,
    SM_WOOFLE, SM_PODLING, SM_EMBERLY, SM_VOLTSY, SM_SPECKS, SM_FLIPPO, SM_WHIRLY, SM_SHIELDY,
    SM_BLIPPET, SM_ZIGGLET,
    /* added in 0.4.0 */
    SM_EARSHOT, SM_GAZEBO, SM_HICCUP, SM_ESPY, SM_SOCKIT, SM_SNAPPER,
    /* added in 0.5.0: one for each kind of product a signal can prove */
    SM_TOWERBY, SM_SLABBIT, SM_DIALO, SM_CONSOLLY, SM_BARRUMBLE, SM_CUPPLE, SM_HUMBUG, SM_AMPY,
    SM_GAWKY, SM_BEAMSY, SM_STREEMO, SM_FRIDGET, SM_OVENNA, SM_ZAPPO, SM_SUDSY, SM_TUMBLY,
    SM_PERKY, SM_KETTLEBY, SM_DUSTBUN, SM_SWEEPLE, SM_BULBEE, SM_THERMOTH, SM_HEATHER, SM_CHILLY,
    SM_DAMPLE, SM_BREEZLE, SM_LOCKJAW, SM_GARAGOO, SM_BLINDY, SM_JUICY, SM_SMOGGLE, SM_DRIPPET,
    SM_TATTLER, SM_WEATHERBY, SM_FLIPSY, SM_PRICKLE, SM_ZOOMLET, SM_BIGRIG, SM_SPOKEY, SM_STRIDO,
    SM_THUMPY, SM_GOGGLY, SM_CLACKER, SM_SQUEAKS, SM_REMMY, SM_BLINKPAD,
    /* added in 0.5.3 */
    SM_RASPBY, SM_TOCKY, SM_SQUINTY, SM_BARKODE, SM_PLAYPUP, SM_HOLLER, SM_WAYPUP, SM_TORKY,
    SM_SKYWHALE, SM_TYPES
};

/* room in the save for this many kinds, so new kinds can be added without changing its layout */
#define SM_SAVE_KINDS (128)

enum { SM_COMMON = 0, SM_UNCOMMON, SM_RARE, SM_EPIC, SM_LEGEND, SM_RARITIES };

/* buttons (the POOM's own) */
enum { SM_BTN_UP = 0, SM_BTN_DOWN, SM_BTN_LEFT, SM_BTN_RIGHT, SM_BTN_A, SM_BTN_B };

typedef struct
{
    uint32_t id;      /* a hash of the device's address: the game never keeps the address itself */
    uint8_t type;
    uint8_t radio;
    uint8_t channel;
    int8_t rssi;
} sm_sighting_t;

/* One caught buddy (called a beast in the code). There's one slot per kind. Its look (pattern, which
   way it faces) comes from the device's hashed id. */
typedef struct
{
    uint8_t type;
    uint8_t look;
    uint16_t no;                        /* catch number: 1 for your first catch, and so on. 0 = empty slot */
    char nick[SM_NICK + 1];             /* your name for it, empty = its kind's name */
    uint8_t level;                      /* top 2 bits: the radio it was caught on, plus one; the rest: its value again */
    uint8_t value;                      /* 1 to 50, fixed when it's caught: rarity (up to 20) + the three scores */
    uint8_t pts[3];                     /* signal, steady and speed, 0 to 10 each (SM_PTS_UNKNOWN before 0.7.0) */
    uint8_t grown;                      /* 0 as caught, 1 big, 2 mega */
    uint8_t pad[7];
} sm_beast_t;
#define SM_PTS_UNKNOWN (255U)

/* A place, known by the Wi-Fi router you're near (its hashed id). Each kind turns up only once per
   place until 10 more catches, so the same phone (which keeps changing its address) can't be caught
   over and over. (Before 0.9.9 a place also went quiet after 3 catches: caught and rest_until are
   still saved but no longer stop anything.) */
typedef struct
{
    uint32_t id;
    uint8_t caught;
    uint8_t pad;
    uint16_t rest_until;                /* quiet until the total catches reach this */
    uint32_t kinds_until;               /* kinds[] is forgotten once the total catches reach this */
    uint8_t kinds[SM_SAVE_KINDS / 8];   /* kinds already caught here */
} sm_place_t;
#define SM_NOWHERE (1U)                 /* the place id used when no router is heard, like in a park */

/* What's kept on the POOM between plays. Only kinds, looks and hashed ids: no addresses, no names. */
typedef struct
{
    uint32_t magic;
    uint16_t version;
    uint16_t ids_count;
    uint16_t ids_head;
    uint8_t sound;
    uint8_t seen_help;
    uint32_t salt;                      /* this POOM's own secret mix for hashing device ids */
    uint32_t plays;                     /* times the game has been opened */
    uint32_t total;                     /* everything ever caught */
    uint16_t place_head;                /* where the next new place goes */
    uint16_t wait_s;                    /* the wait for the next buddy in seconds, so turning the POOM off
                                           and on can't skip it. 0 = none running */
    uint8_t seen[SM_SAVE_KINDS / 8];    /* kinds met at least once */
    uint16_t count[SM_SAVE_KINDS];      /* catches per kind */
    sm_beast_t slots[SM_SAVE_KINDS];    /* one buddy per kind, in the order of the kinds above */
    sm_place_t places[SM_PLACES];
    uint32_t ids[SM_SAVE_IDS];          /* hashed ids already caught */
    uint32_t grow_at;                   /* one of your buddies grows once the total catches reach this, 0 = not set yet */
    uint8_t lights;                     /* 0 = not asked yet, 1 = off, 2 = low, 3 = medium, 4 = high (0.9.6) */
    uint8_t cheered;                    /* 1 once the every-kind-caught ending has played (0.5.0) */
    uint8_t hand;                       /* how still you usually hold it, times 10, 0 = not known yet (0.9.0) */
    uint8_t pad3;
    uint32_t check;
} sm_save_t;

typedef struct
{
    uint16_t freq;   /* 0 = rest */
    uint16_t ms;     /* with SM_BELL added, a soft bell that fades over this long */
} sm_tone_t;
#define SM_BELL (0x8000U)

typedef struct
{
    uint32_t id;
    uint32_t first_ms, last_ms, retry_ms, seen_ms;
    float ema;
    float hist[4];        /* the reading 0, 0.5, 1 and 1.5 s ago, for warmer / colder */
    uint8_t type, radio, channel;
    bool used;
} sm_spot_t;

typedef struct
{
    /* outputs */
    uint8_t fb[SM_W * SM_H / 8];          /* the screen, in the POOM's own layout (8 rows per byte) */
    uint8_t leds[SM_LEDS][3];             /* red, green, blue 0..255 */
    sm_tone_t tones[SM_TONES];            /* sounds to play, in order */
    uint8_t tone_count;
    bool tone_cut;                        /* stop what's playing before these */
    bool save_dirty;                      /* write the save */
    bool save_now;                        /* and right away: switching off can't undo a catch */
    bool quit;                            /* leave the app */
    uint8_t focus_radio;                  /* the radio the target is on, while you're closing in */
    uint8_t focus_channel;
    bool focus_drone;                     /* the target is a drone heard over Wi-Fi: listen for its ID */
    bool radio_hold;                      /* a catch is on: stay on this radio, so no press of A is missed */
    /* inputs the app sets */
    uint8_t radio_now;                    /* which radio is listening (shown on the radar) */
    bool imu_ok;
    bool on_table;                        /* stiller than any hand: it's lying on something */

    /* inside */
    sm_save_t save;
    sm_spot_t spot[SM_SPOTS];
    uint32_t now, start_ms, screen_ms, frame;
    uint32_t rng;
    uint8_t screen, prev_screen;
    int target;                           /* index into spot, -1 none: only one buddy at a time */
    uint32_t target_id;
    uint32_t target_ms;                   /* when it turned up */
    uint32_t banner_until;
    uint8_t banner_kind;
    uint32_t tick_next;
    uint32_t next_ms;                     /* no new beast turns up before this */
    uint32_t place_id;                    /* the router you're nearest, 0 = none heard */
    bool place_quiet;                     /* this spot has given up its beasts for now */
    float shake, shake_raw;
    float hand_sum;                       /* learning how still you usually hold it: this second's readings */
    uint16_t hand_n;
    uint32_t hand_ms;
    int menu_sel, idx_pos, help_page;
    uint8_t title_step;     /* how far the title's pop-up intro has got */
    /* learning about one beast */
    int learn_slot, learn_page;
    uint8_t learn_back;
    uint32_t restless_next; /* next restless shuffle sound */
    uint32_t ping_ms;       /* when the radar last pinged, for its pulse ring */
    float trend;            /* the target's signal trend, smoothed (dB per 1.5 s) */
    int8_t warm;            /* 1 warmer, -1 colder, 0 neither */
    uint32_t warm_ms;       /* when warm last changed */
    uint32_t trend_id;      /* which beast the trend is for */
    uint8_t grow_type;      /* the buddy that's growing */
    /* a fresh catch. A new kind goes straight into its slot; another of a kind you have waits here
       while you compare the two and choose */
    sm_beast_t fresh;
    uint8_t swap_sel;       /* on the compare screen: 0 = keep yours, 1 = take the new one */
    /* naming */
    int name_slot;
    uint8_t name_back;
    char name_buf[SM_NICK + 1];
    int name_pos;
    /* the catch */
    uint8_t enc_type, enc_look, enc_phase, enc_rarity;
    uint32_t enc_id, enc_phase_ms, enc_last_lock_tick;
    float enc_lock, enc_meter, enc_shake_hit;
    int enc_presses;
    bool enc_new_type;
    bool enc_all;                         /* this catch finished the set: the ending plays next */
    uint8_t enc_mile;                     /* this catch reached 5, 10, 20... kinds: a congratulations comes next */
    uint8_t done_mile;                    /* the congratulations on screen is for this many kinds (0 = the ending) */
    uint8_t enc_stage_before, enc_stage_after;
    uint32_t enc_table_ms;                /* how much of that it spent lying on something */
    uint32_t enc_hold_ms;                 /* how long sensing and analyzing took in all */
    float enc_spook;                      /* how nervous it is, 0..1: at 1 it's off */
    float enc_spook_peak;                 /* the most nervous it got before it showed itself */
    bool enc_scared;                      /* you scared it away (rather than it getting away) */
    bool enc_revealed;                    /* you've seen what it is */
    uint8_t enc_radio;                    /* what it was heard on */
    bool enc_warned;                      /* the "you're moving" beep has gone */
    float enc_rssi;                       /* its signal when the catch started */
    uint8_t enc_level;                    /* the value it came out at */
    uint8_t enc_pts[3];                   /* what the signal, steadiness and speed added */
    uint32_t msg_until;
    const char *msg;
    uint8_t led_fx;
    uint32_t led_fx_ms;
    /* gadgets that got away, carried over when the game is closed and opened again */
    uint32_t away_id[SM_AWAY];
    uint32_t away_until[SM_AWAY];
    uint32_t enc_press_ms;                /* when the last A press counted while mashing */
    uint32_t first_ms;                    /* the soonest a buddy could turn up after opening the game */
    bool notice;                          /* the app has something to say (notice_msg) once on the radar */
    const char *notice_msg;
    /* the listening radar (0.9.8): gadgets turning up, so the screen, a sound and the lights can show it */
    uint32_t arrive_ms;                   /* when a gadget was last heard for the first time */
    uint8_t arrive_radio;                 /* and on which radio */
    uint32_t told_ms;                     /* when the last arrival got its blip (one per pulse at most) */
    uint32_t thrum_ms;                    /* the pulse the last waiting thrum was for */
    uint8_t heard_n[3];                   /* gadgets heard lately on Wi-Fi, Bluetooth and Zigbee */
    bool hunt_on;                         /* the radar has been reached: the wait for the first buddy runs from then (0.9.8) */
    /* the catch's steady step (0.9.9): a dot you keep in a circle by holding the POOM steady */
    bool tilt_ok;                         /* the motion chip has said which way is down */
    float grav[3];                        /* which way is down, smoothed (thousandths of g) */
    float aim_ref[3];                     /* which way was down when you started holding it (it slowly follows you) */
    bool aim_set;
    float aim_x, aim_y;                   /* where the dot is: degrees from the middle, right and down */
    float aim_wx, aim_wy, aim_tx, aim_ty; /* the buddy wriggling, pushing the dot, and where it's pushing to */
    uint32_t aim_w_ms;                    /* when it last changed where it's pushing */
    bool aim_out;                         /* the dot is outside the circle */
    uint32_t aim_out_ms;                  /* when it last slipped out (for the warning sound) */
    float enc_dev_sum, enc_dev_s;         /* how far from the middle the dot was, added up over the seconds held */
    uint32_t enc_nag_ms;                  /* A was pressed too early: "not yet" shows from this time */
    uint32_t enc_run_ms;                  /* B was pressed once: a second press runs away */
    uint32_t enc_tap_ms;                  /* the last A press that counted, for the lights */
    bool enc_let_go;                      /* you ran away (pressed B twice) */
} sm_game_t;

void sm_init(sm_game_t *g, const sm_save_t *save, uint32_t seed, uint32_t now_ms);

/* Closing the game and opening it again (without turning the POOM off) doesn't skip the wait for
   the next beast, or bring back one that just got away: the app keeps this between plays. */
typedef struct
{
    uint32_t next_ms;                 /* no new beast before this (same clock as sm_tick's) */
    uint32_t away_id[SM_AWAY];
    uint32_t away_until[SM_AWAY];
} sm_carry_t;
void sm_carry_out(const sm_game_t *g, sm_carry_t *c);
void sm_carry_in(sm_game_t *g, const sm_carry_t *c);
void sm_button(sm_game_t *g, uint8_t button);              /* a press, now */
void sm_press(sm_game_t *g, uint8_t button, uint32_t at_ms, bool held); /* a press at this time; held = an arrow repeating while it's held down */
void sm_sight(sm_game_t *g, const sm_sighting_t *s);        /* a device heard */
void sm_motion(sm_game_t *g, float shake);                  /* 0 = dead still; about 10+ is a wobble */
void sm_tilt(sm_game_t *g, const float down_mg[3]);         /* which way is down (sm_steady_t's lp): for the steady step of a catch */
/* How much the POOM is moving, from its motion chip: 0 = dead still. It learns the chip's resting
   reading whenever the POOM is steady and keeps it up to date, so a wrong reading never sticks. */
typedef struct
{
    float prev[3];
    bool have_prev;
    float rest[3];                        /* the turning it reads while still, in degrees a second */
    float sum[3], sq[3];                  /* this window's readings */
    float first[3], acc[3];               /* the pull at the start of the window, and lately */
    float jolt;
    uint16_t n;
    uint16_t missed;                      /* readings missed in a row */
    bool table;                           /* the last second was stiller than any hand */
    float last;
    float lp[3];                          /* which way is down, smoothed so steps and presses hardly show (0.9.9) */
    bool lp_ok;
} sm_steady_t;
#define SM_STEADY_LOST (25U)              /* this many missed in a row (a second): the chip has stopped answering */
float sm_steady(sm_steady_t *s, const float acc_mg[3], const float gyro_dps[3]);
float sm_steady_missed(sm_steady_t *s);   /* no reading this time: what to use instead */
uint8_t sm_light_level(const sm_game_t *g);                 /* how bright the lights should be, 0 to 255 */
bool sm_on_title(const sm_game_t *g);                       /* showing the title screen, or the question before it */
void sm_tick(sm_game_t *g, uint32_t now_ms);
int sm_bell_fade(uint32_t t, uint32_t len);   /* a bell's loudness, 256 down to 0 */                /* about 20 times a second: think and draw */
void sm_save_seal(sm_save_t *s);                            /* sets the check value before writing */
bool sm_save_valid(const sm_save_t *s);
/* reads a save as it was stored (this version or an older one) into out: false if it isn't one.
   data is read where it is, so it must start on a multiple of 4 and not be out itself */
bool sm_save_load(const void *data, uint32_t len, sm_save_t *out);
#define SM_SAVE_LOAD_MAX (sizeof(sm_save_t) + 64U)  /* the most a stored save can be, of any version */
#define SM_OLD_KEEP (150)           /* catches kept by saves before 0.7.0 */

/* sorting signals into creatures (shared with the browser page's tests) */
uint32_t sm_hash(const uint8_t *data, int len, uint32_t salt);
/* adv: the advertisement; addr: the device address; public_addr: true when the address is the
   maker's real one (only then do its first three bytes name the maker) */
uint8_t sm_classify_ble(const uint8_t *adv, int len, const uint8_t addr[6], bool public_addr);
/* a gadget on Wi-Fi (has_ap) or a phone looking for Wi-Fi, by its address */
uint8_t sm_classify_sta(const uint8_t mac[6], bool has_ap);
/* a raw Wi-Fi frame: is it a drone sending its Remote ID? (the ID itself is never read or kept) */
bool sm_drone_frame(const uint8_t *f, int len);

typedef struct
{
    uint8_t bssid[6];
    uint8_t ssid[32];
    uint8_t ssid_len;
    uint8_t channel;
    int8_t rssi;
    bool open;
    bool camera;     /* the POOM's own street-camera check */
    bool pineapple;  /* the POOM's own Wi-Fi Pineapple check */
    bool pwnagotchi; /* the POOM's own Pwnagotchi check */
} sm_ap_t;
uint8_t sm_classify_ap(const sm_ap_t *aps, int n, int i);

const char *sm_type_name(uint8_t type);

#ifdef __cplusplus
}
#endif

#endif /* SIGMON_CORE_H */
