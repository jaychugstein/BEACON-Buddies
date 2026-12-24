/* ------------------------------------------------------------------ */
/* lights                                                              */
/* ------------------------------------------------------------------ */

/* Every light shows the same colour at the same moment. What changes is colour, brightness and
   speed: closer means warmer colours and a faster beat, a nervous beast flickers red, and a beast's
   rarity is its colour. While the radar listens, the two groups of lights (6 under the arrows,
   3 by the buttons) take turns in brightness. Only the parties (a catch, a milestone, a buddy
   going mega) twinkle light by light. */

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
                /* Listening, in one soft blue. The six lights under the arrows flare with each pulse
                   of the radar and fade as its ring spreads. The three by the buttons glow low, flare
                   when a gadget turns up for the first time (with its blip), and in the last few
                   seconds before a buddy could turn up they glow brighter and brighter.
                   A spot that's resting: all nine breathe slowly in a dim white. */
                const uint32_t per = idle_pulse_ms(g);
                const uint32_t age = g->now - g->ping_ms;
                const int k = (age < per) ? (255 - (int)((age * 255U) / per)) : 0;
                if (g->place_quiet)
                {
                    const int br = 6 + (k * k / 255) * 34 / 255;
                    for (int i = 0; i < SM_LEDS; ++i)
                    {
                        led(g, i, br, br, br);
                    }
                }
                else
                {
                    const int left = 12 + (k * k / 255) * 128 / 255;
                    int right = 12;
                    if (eager(g))
                    {
                        const int32_t due = (int32_t)(g->next_ms - g->now);
                        right = (due <= 0) ? 110 : (12 + (int)(((int32_t)SM_EAGER_MS - due) * 98 / (int32_t)SM_EAGER_MS));
                    }
                    const uint32_t told = g->now - g->told_ms;
                    if ((g->told_ms != 0U) && (told < 250U))
                    {
                        right = 255 - (int)(told * 120U / 250U);   /* somebody new */
                    }
                    for (int i = 0; i < SM_LEDS; ++i)
                    {
                        const int br = (i < 6) ? left : right;   /* 6 under the arrows, 3 by the buttons */
                        led(g, i, 0, br * 90 / 140, br);
                    }
                }
            }
            break;
        case SC_ENCOUNTER:
            if ((g->enc_phase == PH_SENSE) || (g->enc_phase == PH_ANALYZE))
            {
                /* step 1, all one colour: white while detecting, blue while analyzing (with quick white
                   blinks, like a scan), then its rarity's colour once that shows. The 6 under the arrows
                   brighten as the step fills up. The 3 by the buttons glow while the dot is in the circle
                   and drop low when it slips out. Getting scared turns them red, with a flicker. */
                const float prog = ((g->enc_phase == PH_ANALYZE) ? 0.5f : 0.0f) + sm_clampf(g->enc_lock, 0.0f, 1.0f) * 0.5f;
                const int left = 30 + (int)(prog * 220.0f);
                const int right = g->aim_out ? 45 : 200;
                const float sp = sm_clampf(g->enc_spook, 0.0f, 1.0f);
                const bool flick = (g->enc_spook > 0.15f) && ((((g->now / 70U) + (uint32_t)(g->enc_spook * 7.0f)) % 3U) == 0U);
                const bool scan = (g->enc_phase == PH_ANALYZE) && !g->enc_revealed && twinkle(0, g->now / 60U, 6U);
                int r0 = 160, g0 = 160, b0 = 160;   /* detecting: white */
                if (flick)
                {
                    r0 = 255; g0 = 0; b0 = 0;
                }
                else if (scan)
                {
                    r0 = 255; g0 = 255; b0 = 255;
                }
                else
                {
                    if ((g->enc_phase == PH_ANALYZE) && g->enc_revealed)
                    {
                        const uint8_t *rc = s_rarity_rgb[(g->enc_rarity < SM_RARITIES) ? g->enc_rarity : 0];
                        r0 = rc[0]; g0 = rc[1]; b0 = rc[2];
                    }
                    else if (g->enc_phase == PH_ANALYZE)
                    {
                        r0 = 0; g0 = 140; b0 = 255;
                    }
                    /* more scared, more red */
                    r0 = r0 + (int)((float)(255 - r0) * sp);
                    g0 = (int)((float)g0 * (1.0f - sp));
                    b0 = (int)((float)b0 * (1.0f - sp));
                }
                for (int i = 0; i < SM_LEDS; ++i)
                {
                    const int kb = (i < 6) ? left : right;   /* 6 under the arrows, 3 by the buttons */
                    led(g, i, r0 * kb / 255, g0 * kb / 255, b0 * kb / 255);
                }
            }
            else if (g->enc_phase == PH_MASH)
            {
                /* step 3, its rarity's colour. The 6 under the arrows brighten as the catch bar fills;
                   the 3 by the buttons flash with every press of A. All blink white near the end */
                const float m = sm_clampf(g->enc_meter / 100.0f, 0.0f, 1.0f);
                const bool blink = (m > 0.8f) && (((g->now / 100U) & 1U) == 0U);
                const uint32_t tap = g->now - g->enc_tap_ms;
                const int right = ((g->enc_tap_ms != 0U) && (tap < 140U)) ? (255 - (int)(tap * 150U / 140U)) : 70;
                for (int i = 0; i < SM_LEDS; ++i)
                {
                    if (blink)
                    {
                        led(g, i, 255, 255, 255);
                    }
                    else
                    {
                        rarity_led(g, i, g->enc_rarity, (i < 6) ? (50 + (int)(m * 205.0f)) : right);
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

