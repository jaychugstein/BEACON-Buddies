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

/* a soft bell: it fades away over ms, or stops when the next sound comes */
static void bell(sm_game_t *g, uint16_t f, uint16_t ms)
{
    tone(g, f, (uint16_t)(ms | SM_BELL));
}

/* how loud a bell is (and how bright its light), t ms into its len: 256 down to 0 */
int sm_bell_fade(uint32_t t, uint32_t len)
{
    if ((len == 0U) || (t >= len))
    {
        return 0;
    }
    const uint32_t left = ((len - t) * 256U) / len;
    return (int)((left * left * left) / 65536U);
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

/* A pressed too soon: two soft low notes, a gentle "not yet" */
static void snd_not_yet(sm_game_t *g)
{
    tune_start(g);
    tone(g, 494U, 45U);
    tone(g, 0U, 35U);
    tone(g, 392U, 70U);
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
