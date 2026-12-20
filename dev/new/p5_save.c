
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

/* The name starts out as empty outlines. BEA lights up with a soft bell, then CON, then a magnifying glass
   runs along BUDDIES and fills in one letter at a time. Every note, letter and light comes on at the same
   moment and the light fades as the note does: warm colours for low notes, cool ones for high notes. Then
   the glass comes back and finds a pair of eyes hiding in the name. Original tune. */
#define TITLE_STEPS (9U)
#define TITLE_SWEEP_MS (1300U)      /* the glass is over the first letter of BUDDIES */
#define TITLE_LAST_MS (2100U)       /* and over the last */
#define TITLE_FOUND_MS (2650U)      /* the eyes show up */
#define TITLE_DONE_MS (3200U)       /* START HUNT starts blinking */
#define TITLE_ROAM_MS (4600U)       /* then the glass drifts, for as long as the title's left on */

#define TITLE_TOP_Y (6)             /* BEACON: rows 6 to 22 */
#define TITLE_BOT_Y (26)            /* BUDDIES: rows 26 to 44 */

typedef struct
{
    uint16_t at;        /* when it comes on, ms into the title */
    uint16_t hz;
    uint16_t len;       /* how long it takes to fade away */
    uint8_t r, g, b;    /* its light */
} sm_bell_t;

static const sm_bell_t s_title[TITLE_STEPS] = {
    { 500U, 523U, 520U, 255U, 110U, 0U },        /* BEA: orange */
    { 833U, 392U, 520U, 255U, 40U, 70U },       /* CON: red */
    { 1300U, 523U, 400U, 255U, 110U, 0U },       /* B: orange */
    { 1433U, 659U, 400U, 255U, 200U, 0U },      /* U: yellow */
    { 1567U, 587U, 400U, 255U, 200U, 0U },      /* D: yellow */
    { 1700U, 784U, 400U, 60U, 230U, 60U },      /* D: green */
    { 1833U, 659U, 400U, 60U, 230U, 60U },      /* I: green */
    { 1967U, 880U, 400U, 40U, 110U, 255U },      /* E: blue */
    { 2100U, 1047U, 1800U, 170U, 60U, 255U },   /* S: violet, and it rings on */
};

/* plays the intro's bells as their moments come (called every frame on the title) */
static void title_intro(sm_game_t *g)
{
    const uint32_t t = g->now - g->screen_ms;
    while ((g->title_step < TITLE_STEPS) && (t >= (uint32_t)s_title[g->title_step].at))
    {
        tune_start(g);   /* one voice: a new bell takes over from the last */
        bell(g, s_title[g->title_step].hz, s_title[g->title_step].len);
        g->title_step++;
    }
}

static int iabs_(int v)
{
    return (v < 0) ? -v : v;
}

/* the title's lights: each note's colour, where its letter is, fading with the note. After that a soft
   green glow that breathes. False when there's nothing to show. */
static bool title_lights(sm_game_t *g, uint32_t t)
{
    unsigned n = 0U;
    while ((n < TITLE_STEPS) && (t >= (uint32_t)s_title[n].at))
    {
        ++n;
    }
    for (int i = 0; i < SM_LEDS; ++i)
    {
        led(g, i, 0, 0, 0);
    }
    if (n == 0U)
    {
        return true;
    }
    const sm_bell_t *c = &s_title[n - 1U];
    const int k = sm_bell_fade(t - (uint32_t)c->at, (uint32_t)c->len);   /* 256 down to 0 */
    const int glow = (t < (TITLE_FOUND_MS + 100U)) ? 0 : (((t - (TITLE_FOUND_MS + 100U)) > 512U) ? 256 : (int)((t - (TITLE_FOUND_MS + 100U)) / 2U));
    const int phase = (int)((t / 11U) & 255U);
    const int breath = 12 + ((phase < 128) ? (phase / 5) : ((255 - phase) / 5));
    for (int i = 0; i < SM_LEDS; ++i)
    {
        int br = k;
        if (n > 2U)
        {
            /* along the row with the glass: bright where it is, a dim trail behind */
            const int pos = ((int)n - 3) * 8 * 256 / 6;
            const int off = iabs_((i * 256) - pos);
            const int reach = (n == TITLE_STEPS) ? 3072 : 360;
            const int near = (off >= reach) ? 0 : ((k * (reach - off)) / reach);
            const int trail = ((i * 256) < pos) ? 56 : 0;
            br = (near > trail) ? near : ((n == TITLE_STEPS) ? ((trail * k) / 256) : trail);
            br = (near > br) ? near : br;
        }
        const int green = (breath * glow) / 256;
        const int r = ((int)c->r * br) / 256;
        const int gr = ((int)c->g * br) / 256;
        const int b = ((int)c->b * br) / 256;
        led(g, i, r, (gr > (green * 2)) ? gr : (green * 2), (b > green) ? b : green);
    }
    return true;
}

/* ---- the magnifying glass ---- */

#define GLASS_Y (35)
#define GLASS_R (13)

/* 0..256 eased, for k of n */
static int ease_(int k, int n)
{
    const int u = (k <= 0) ? 0 : ((k >= n) ? 256 : ((k * 256) / n));
    return (u * u * (768 - (2 * u))) / 65536;
}

static int letter_mid(unsigned p)
{
    return (int)s_logo_x[p] + ((int)s_logo_w[p] / 2);
}

/* where the glass is: it's right over each letter as its note sounds */
static int glass_x(uint32_t t)
{
    const unsigned first = LOGO_TOP_PARTS;
    const int rest = letter_mid(LOGO_PARTS - 2U) - 2;
    if (t < TITLE_SWEEP_MS)
    {
        const int from = -20;
        return (t < (TITLE_SWEEP_MS - 400U)) ? from
               : (from + (((letter_mid(first) - from) * ease_((int)(t - (TITLE_SWEEP_MS - 400U)), 400)) / 256));
    }
    for (unsigned k = 0U; k + 1U < (LOGO_PARTS - first); ++k)
    {
        const uint32_t a = s_title[k + 2U].at;
        const uint32_t b = s_title[k + 3U].at;
        if (t < b)
        {
            const int xa = letter_mid(first + k);
            return xa + (((letter_mid(first + k + 1U) - xa) * (int)(t - a)) / (int)(b - a));
        }
    }
    const int last = letter_mid(LOGO_PARTS - 1U);
    if (t < TITLE_ROAM_MS)
    {
        return last + (((rest - last) * ease_((int)(t - TITLE_LAST_MS) - 200, 350)) / 256);
    }
    /* a slow drift over the letters and back */
    const int ph = (int)((t - TITLE_ROAM_MS) % 5800U);
    return rest - ((10 * ((ph < 2900) ? ease_(ph, 2900) : ease_(5800 - ph, 2900))) / 256);
}

/* one of the eyes in the glass */
static void glass_eye(sm_game_t *g, int cx, int cy, int look, bool shut)
{
    for (int y = -4; y <= 4; ++y)
    {
        for (int x = -4; x <= 4; ++x)
        {
            const int px_ = x - look;
            const bool pupil = ((px_ * px_) + (y * y)) <= 5;
            const bool shine = (px_ == -1) && (y == -1);
            if (shut ? (y == 0) : ((((x * x) + (y * y)) <= 18) && (!pupil || shine)))
            {
                px(g, cx + x, cy + y, C_WHITE);
            }
        }
    }
}

static void draw_glass(sm_game_t *g, uint32_t t)
{
    const int cx = glass_x(t);
    const bool found = t >= (TITLE_FOUND_MS);
    /* the handle first, with a dark edge, then the rim over it */
    for (int pass = 0; pass < 2; ++pass)
    {
        for (int y = 6; y <= 21; ++y)
        {
            for (int x = 6; x <= 21; ++x)
            {
                const int along = x + y;
                const int across = iabs_(x - y);
                if ((pass == 0) ? ((across <= 5) && (along >= 18) && (along <= 38)) : ((across <= 2) && (along >= 20) && (along <= 35)))
                {
                    px(g, cx + x, GLASS_Y + y, (pass == 0) ? C_BLACK : C_WHITE);
                }
            }
        }
    }
    for (int y = -(GLASS_R + 2); y <= (GLASS_R + 2); ++y)
    {
        for (int x = -(GLASS_R + 2); x <= (GLASS_R + 2); ++x)
        {
            const int d2 = (x * x) + (y * y);
            if ((d2 <= ((GLASS_R * GLASS_R) + 5)) && (d2 > ((GLASS_R - 2) * (GLASS_R - 2)) + 5))
            {
                px(g, cx + x, GLASS_Y + y, C_WHITE);
            }
            else if ((d2 <= (((GLASS_R + 2) * (GLASS_R + 2)) + 5)) && ((d2 > (GLASS_R * GLASS_R)) || found))
            {
                px(g, cx + x, GLASS_Y + y, C_BLACK);   /* a gap round the rim. Until it finds someone you see the name through it */
            }
        }
    }
    if (found)
    {
        static const int8_t looks[4] = { 0, -1, 0, 1 };
        const int look = (t < 3600U) ? 0 : (int)looks[(t / 833U) & 3U];
        const bool shut = (t < (TITLE_FOUND_MS + 100U)) || ((t >= TITLE_ROAM_MS) && (((t - TITLE_ROAM_MS) % 2600U) < 120U));
        glass_eye(g, cx - 5, GLASS_Y, look, shut);
        glass_eye(g, cx + 5, GLASS_Y, look, shut);
    }
}

/* ---- the border ---- */

/* the i-th dot round the edge of the screen, clockwise from the top left, with the corners cut */
#define EDGE_DOTS (368)
static void edge_dot(int i, int *x, int *y)
{
    if (i < 122) { *x = 3 + i; *y = 0; }
    else if (i < 124) { *x = 125 + (i - 122); *y = 1 + (i - 122); }
    else if (i < 182) { *x = 127; *y = 3 + (i - 124); }
    else if (i < 184) { *x = 126 - (i - 182); *y = 61 + (i - 182); }
    else if (i < 306) { *x = 124 - (i - 184); *y = 63; }
    else if (i < 308) { *x = 2 - (i - 306); *y = 62 - (i - 306); }
    else if (i < 366) { *x = 0; *y = 60 - (i - 308); }
    else { *x = 1 + (i - 366); *y = 2 - (i - 366); }
}

/* a signal in long and short dashes that travels round the frame, two dots thick */
static void draw_edge(sm_game_t *g, uint32_t t)
{
    const int move = (int)((t * 16U / 100U) % 384U);
    for (int i = 0; i < EDGE_DOTS; ++i)
    {
        const int u = ((((i * 5760) / EDGE_DOTS) + 384 - move) % 384) / 16;   /* 15 repeats of 24: long, short, short */
        if ((u < 9) || ((u >= 12) && (u < 15)) || ((u >= 18) && (u < 21)))
        {
            int x = 0;
            int y = 0;
            edge_dot(i, &x, &y);
            px(g, x, y, C_WHITE);
            px(g, x + ((x < 2) ? 1 : ((x > 125) ? -1 : 0)), y + ((y < 2) ? 1 : ((y > 61) ? -1 : 0)), C_WHITE);
        }
    }
}

/* START HUNT's letters are on rows 50 to 54; the round A button beside them is rows 48 to 56 */
#define TITLE_START_Y (50)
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

/* is this dot part of a letter? */
static bool logo_on(unsigned p, int x, int y)
{
    return (x >= 0) && (y >= 0) && (x < (int)s_logo_w[p]) && (y < LOGO_H) && (((s_logo[p][y] >> x) & 1U) != 0U);
}

static void draw_title(sm_game_t *g)
{
    const uint32_t t = g->now - g->screen_ms;
    for (unsigned p = 0U; p < LOGO_PARTS; ++p)
    {
        const bool top = p < LOGO_TOP_PARTS;
        const uint32_t at = s_title[top ? (p / 3U) : (p - 4U)].at;   /* BEA, CON, then B U D D I E S one by one */
        const bool lit = t >= at;
        const int hop = (!top && lit && ((t - at) < 70U)) ? 1 : 0;
        for (int y = 0; y < LOGO_H; ++y)
        {
            for (int x = 0; x < (int)s_logo_w[p]; ++x)
            {
                /* an empty letter is just its edge: a dot with a dark one anywhere beside it */
                bool edge = false;
                for (int k = 0; (k < 9) && !lit && !edge; ++k)
                {
                    edge = !logo_on(p, x + (k % 3) - 1, y + (k / 3) - 1);
                }
                if (logo_on(p, x, y) && (lit || edge))
                {
                    px(g, (int)s_logo_x[p] + x, ((top ? TITLE_TOP_Y : TITLE_BOT_Y) + y) - hop, C_WHITE);
                }
            }
        }
    }
    draw_glass(g, t);
    if ((t >= TITLE_DONE_MS) && ((((t - TITLE_DONE_MS) / 500U) & 1U) == 0U))
    {
        /* the A button and START HUNT, centred together */
        const int bw = (2 * TITLE_BTN_R) + 1;
        const int w = bw + TITLE_BTN_GAP + text_w("START HUNT", F_SMALL);
        const int x0 = (SM_W - w) / 2;
        title_a_button(g, x0 + TITLE_BTN_R, TITLE_START_Y + 2);
        (void)text(g, x0 + bw + TITLE_BTN_GAP, TITLE_START_Y, "START HUNT", F_SMALL, C_WHITE);
    }
    for (int y = 0; y < SM_H; ++y)
    {
        for (int x = 0; x < SM_W; ++x)
        {
            if ((x < 4) || (x >= (SM_W - 4)) || (y < 4) || (y >= (SM_H - 4)))
            {
                px(g, x, y, C_BLACK);   /* nothing else gets near the border */
            }
        }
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
