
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
