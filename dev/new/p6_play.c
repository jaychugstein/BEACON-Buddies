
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
    const bool blink = ((g->now / 150U) & 1U) == 0U;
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
        if ((in < 150U) || ((in > 300U) && (in < 400U)))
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
    const int wob = (((g->now / 90U) & 1U) == 0U) ? amp : -amp;
    creature(g, t, g->enc_look, cx - 16 + wob, cy - 16, 1U, true);
    apart_begin(g);   /* the rings break round the beast instead of touching it */
    circle(g, cx, cy, 21, C_WHITE, false);
    circle(g, cx, cy, 23, C_WHITE, true);
    apart_end();
    const bool shaky = mash_shaky(g);
    if (shaky || (g->enc_spook > 0.25f))
    {
        if (blink)
        {
            (void)text(g, 62, 5, "KEEP STILL!", F_SMALL, C_WHITE);
        }
    }
    else
    {
        (void)text(g, 62, 5, "MASH A!", F_BIG, C_WHITE);
        title_a_button(g, 114, 12);   /* the A button, with a ring pulsing round it */
        if (((g->now / 160U) & 1U) == 0U)
        {
            circle(g, 114, 12, 7, C_WHITE, true);
        }
    }
    (void)text(g, 62, 16, "REEL IT IN", F_SMALL, C_WHITE);
    draw_bar(g, 62, 23, 60, g->enc_meter / 100.0f);
    const uint32_t lim = s_mash_ms[g->enc_rarity];
    const float left = (in < lim) ? (float)(lim - in) / (float)lim : 0.0f;
    (void)text(g, 62, 32, "TIME", F_SMALL, C_WHITE);
    draw_bar(g, 92, 32, 30, left);
    if (g->imu_ok)
    {
        (void)text(g, 62, 41, "SCARED", F_SMALL, C_WHITE);
        draw_bar(g, 92, 41, 30, g->enc_spook);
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
        const uint32_t period = 400U - (in * 120U) / 1000U;
        const bool newer = ((in / ((period > 40U) ? period : 40U)) & 1U) != 0U;
        creature(g, t, bst->look, 48, 20, newer ? g->enc_stage_after : g->enc_stage_before, true);
        int n = sm_cat(b, 28, 0, beast_name(bst));
        (void)sm_cat(b, 28, n, " IS GROWING!");
        text_c(g, 64, 5, b, F_SMALL, C_WHITE);
        if (in > 2600U)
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
