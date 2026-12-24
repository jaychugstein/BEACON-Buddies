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
    /* which way is down, smoothed over about a third of a second */
    for (int k = 0; k < 3; ++k)
    {
        s->lp[k] = s->lp_ok ? (s->lp[k] + (acc[k] - s->lp[k]) * 0.15f) : acc[k];
    }
    s->lp_ok = true;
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

static void update_encounter(sm_game_t *g, float dt)
{
    const uint32_t in = g->now - g->enc_phase_ms;
    const uint8_t rar = g->enc_rarity;
    if ((g->enc_phase == PH_SENSE) || (g->enc_phase == PH_ANALYZE))
    {
        const bool sense = g->enc_phase == PH_SENSE;
        g->enc_table_ms += g->on_table ? (uint32_t)(dt * 1000.0f + 0.5f) : 0U;
        const float need_s = (float)(sense ? s_sense_ms[rar] : s_analyze_ms[rar]) / 1000.0f;
        const bool settling = sense && (in < SM_SETTLE_MS);   /* the press that started it, and getting a grip */
        aim_step(g, dt, rar, settling);
        const float far = aim_far(g, rar);
        const bool inside = far <= 1.0f;
        if (!settling)
        {
            g->enc_dev_sum += dt * sm_clampf(far, 0.0f, 1.5f);
            g->enc_dev_s += dt;
            if (!inside)
            {
                g->enc_spook += dt / s_aim_out_s[rar];
                if (!g->aim_out && ((g->now - g->aim_out_ms) >= 1200U))
                {
                    g->aim_out_ms = g->now;
                    snd_nervous(g);   /* it slipped out: a little warning */
                }
            }
            else
            {
                g->enc_spook -= dt * 0.3f;
            }
            g->aim_out = !inside;
        }
        g->enc_spook = sm_clampf(g->enc_spook, 0.0f, 1.0f);
        if (inside || settling)
        {
            g->enc_lock += dt / need_s;
        }
        else
        {
            g->enc_lock -= dt * 0.25f / need_s;   /* out of the circle: it slips back a little */
        }
        g->enc_lock = sm_clampf(g->enc_lock, 0.0f, 1.0f);
        if (g->enc_spook > g->enc_spook_peak)
        {
            g->enc_spook_peak = g->enc_spook;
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
                g->enc_meter = 10.0f;   /* step 2: presses while getting ready already count */
                g->enc_revealed = true;
                snd_appear(g, rar);
                fx_start(g, FX_REVEAL);
            }
        }
        else if (in > (uint32_t)(need_s * 8000.0f) + 20000U)
        {
            /* far too long with the dot going in and out: it wandered off */
            fled(g);
        }
        return;
    }
    if (g->enc_phase == PH_INTRO)
    {
        if (in >= SM_REVEAL_MS)
        {
            g->enc_phase = PH_MASH;
            g->enc_phase_ms = g->now;   /* the meter keeps any early presses made while getting ready */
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
