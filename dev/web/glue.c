// The browser test page's link to the game: the same sigmon_core.c as on the POOM, built in
// directly so the page can also show the hidden parts (places, the wait) for testing.
void *memset(void *d, int c, unsigned long n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, unsigned long n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
#include "../src/sigmon_core.c"

static sm_game_t G;
static sm_game_t R;   /* scratch, for drawing beasts for the gallery */
static sm_save_t S;

sm_save_t *w_save_buf(void) { return &S; }
int w_save_size(void) { return (int)sizeof(S); }
static uint32_t LB[(SM_SAVE_LOAD_MAX + 3U) / 4U];
uint8_t *w_load_buf(void) { return (uint8_t *)LB; }
int w_load_max(void) { return (int)sizeof(LB); }
int w_load(int len) { return sm_save_load(LB, (uint32_t)len, &S) ? 1 : 0; }   /* an older save is brought up to date */
void w_init(unsigned seed, unsigned now, int has_save) { sm_init(&G, has_save ? &S : 0, seed, now); }
void w_button(int b) { sm_button(&G, (uint8_t)b); }
void w_held(int b) { sm_press(&G, (uint8_t)b, G.now, true); }
void w_sight(unsigned id, int type, int radio, int ch, int rssi)
{
    sm_sighting_t s = {id, (uint8_t)type, (uint8_t)radio, (uint8_t)ch, (int8_t)rssi};
    sm_sight(&G, &s);
}
void w_motion(float m) { sm_motion(&G, m); }
void w_tilt(float x, float y, float z) { const float d[3] = {x, y, z}; sm_tilt(&G, d); }
int w_grow_in(void) { return (G.save.grow_at == 0U) ? -1 : ((G.save.grow_at > G.save.total) ? (int)(G.save.grow_at - G.save.total) : 0); }
int w_grow(void) { int n = 0; for (int t = 0; t < SM_TYPES; ++t) { n += (G.save.slots[t].no != 0U) && (G.save.slots[t].grown < 2U); } if (n > 0) { G.save.grow_at = G.save.total; if (G.screen == SC_RADAR) { G.screen_ms = G.now - SM_GROW_QUIET_MS; } } return n; }   /* testing only: one grows as soon as the radar is quiet */
void w_tick(unsigned now) { sm_tick(&G, now); }
void w_set_radio(int r) { G.radio_now = (uint8_t)r; }
void w_set_imu(int ok) { G.imu_ok = ok != 0; }
unsigned char *w_fb(void) { return G.fb; }
static unsigned char Lb[27];
unsigned char *w_leds(void)   /* shown as bright as LIGHTS in the menu says */
{
    const unsigned lv = sm_light_level(&G);
    const unsigned k = (lv == 0U) ? 0U : ((lv < 40U) ? 110U : ((lv < 100U) ? 190U : 255U));
    for (int i = 0; i < 27; ++i) { Lb[i] = (unsigned char)(((&G.leds[0][0])[i] * k) / 255U); }
    return Lb;
}
sm_tone_t *w_tones(void) { return G.tones; }
int w_tone_count(void) { int n = G.tone_count; G.tone_count = 0; return n; }
int w_tone_cut(void) { int c = G.tone_cut; G.tone_cut = 0; return c; }
int w_focus_radio(void) { return G.focus_radio; }
int w_radio_hold(void) { return G.radio_hold ? 1 : 0; }
int w_focus_channel(void) { return G.focus_channel; }
int w_save_dirty(void) { int d = G.save_dirty; G.save_dirty = 0; if (d) { S = G.save; sm_save_seal(&S); } return d; }
int w_quit(void) { int q = G.quit; G.quit = 0; return q; }
int w_screen(void) { return G.screen; }
int w_count(int t) { return G.save.count[t]; }
int w_total(void) { return (int)G.save.total; }
/* the newest catch: its kind, value and what made it */
int w_last_type(void) { return G.fresh.value ? (int)G.fresh.type : -1; }
int w_last_level(void) { return (int)G.fresh.value; }
int w_last_pts(int k) { return (k >= 0 && k < 3) ? (int)G.enc_pts[k] : 0; }
int w_caught_id(unsigned id) { return caught_before(&G, id) ? 1 : 0; }
unsigned w_target_id(void) { return target_ok(&G) ? G.target_id : 0U; }
/* the kinds, straight from the game's own list */
int w_types(void) { return SM_TYPES; }
const char *w_type_name(int t) { return s_types[t].name; }
const char *w_type_hint(int t) { return s_types[t].hint; }
int w_type_rarity(int t) { return s_types[t].rarity; }
int w_type_radio(int t) { return s_types[t].radio; }
/* the hidden rules, shown on the page for testing */
int w_holds(unsigned id, int t) { return holds_beast(&G, id, (uint8_t)t) ? 1 : 0; }
unsigned w_place_id(void) { return G.place_id; }
int w_place_quiet(void) { return G.place_quiet ? 1 : 0; }
int w_place_caught(unsigned id) { const sm_place_t *p = place_find(&G, id); return p ? p->caught : 0; }
int w_place_rest(unsigned id) { (void)id; return 0; }   /* 0.9.9: places never rest */
int w_wait_left(void) { int32_t d = (int32_t)(G.next_ms - G.now); return (d > 0) ? d : 0; }
void w_skip_wait(void) { G.next_ms = G.now; }
int w_patience_left(void) { return (int)patience_left(&G); }
int w_restless(void) { return restless(&G) ? 1 : 0; }
void w_again(void) { for (int i = 0; i < SM_PLACES; ++i) { G.save.places[i].caught = 0U; G.save.places[i].kinds_until = 0U; } G.save.ids_count = 0U; G.save.ids_head = 0U; G.next_ms = G.now; }   /* testing only: every gadget can be caught again */
/* a beast with a given look, drawn the game's own way, into a 48x48 one-byte-a-pixel buffer */
static unsigned char Bbuf[48 * 48];
unsigned char *w_beast(int t, int look, int frame)
{
    sm_zero(R.fb, sizeof(R.fb));
    beast_draw(&R, (uint8_t)t, (uint8_t)look, (uint8_t)frame, 48, 16, SP_NORMAL);
    for (int y = 0; y < 48; ++y)
        for (int x = 0; x < 48; ++x)
        {
            const int sx = 40 + x, sy = 8 + y;
            Bbuf[y * 48 + x] = (unsigned char)((R.fb[(sy >> 3) * 128 + sx] >> (sy & 7)) & 1);
        }
    return Bbuf;
}
