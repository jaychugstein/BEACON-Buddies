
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

    /* The wait for the first buddy starts when you reach the radar, not when the game opens. Time on
       the title, the flashing question and the first HOW TO PLAY pages doesn't count, or a buddy
       could be waiting the moment you start (0.9.8) */
    if (!g->hunt_on && (g->screen == SC_RADAR))
    {
        const uint32_t late = now_ms - g->start_ms;
        g->hunt_on = true;
        g->next_ms += late;
        g->first_ms += late;
    }
    if (g->hunt_on && ((g->screen == SC_RADAR) || (g->screen == SC_MENU) || (g->screen == SC_INDEX) || (g->screen == SC_HELP) || (g->screen == SC_LEARN)))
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
        else if ((g->screen == SC_RADAR) && ((int32_t)(g->now - g->ping_ms) >= (int32_t)idle_pulse_ms(g)))
        {
            /* nothing about yet: a pulse now and then so you know it's listening. In the last few
               seconds before a buddy could turn up, each pulse has a soft low thrum */
            g->ping_ms = g->now;
            const int32_t due = (int32_t)(g->next_ms - g->now);
            if (eager(g) && (due > -2500) && (g->tone_count == 0U) && ((int32_t)(g->msg_until - g->now) <= 0))
            {
                g->thrum_ms = g->now;
                bell(g, (due > 3000) ? 330U : 392U, 160U);
            }
        }
        /* a gadget heard for the first time: a tiny blip, its pitch by radio (one each pulse at most,
           so a busy street doesn't chatter) */
        if ((g->screen == SC_RADAR) && !target_ok(g) && (g->arrive_ms != 0U) && ((g->now - g->arrive_ms) < 300U) &&
            ((g->now - g->told_ms) >= idle_pulse_ms(g)) && (g->tone_count == 0U) && (g->thrum_ms != g->ping_ms) &&
            ((int32_t)(g->msg_until - g->now) <= 0) && ((int32_t)(g->banner_until - g->now) <= 0))
        {
            static const uint16_t blip[3] = {1568U, 2093U, 2637U};
            g->told_ms = g->now;
            bell(g, blip[(g->arrive_radio < 3U) ? g->arrive_radio : 0U], 70U);
        }
    }
    /* how many gadgets it can hear on each radio */
    {
        uint8_t n[3] = {0U, 0U, 0U};
        for (int i = 0; i < SM_SPOTS; ++i)
        {
            if (spot_live(g, &g->spot[i]) && (g->spot[i].radio < 3U))
            {
                n[g->spot[i].radio]++;
            }
        }
        for (int r = 0; r < 3; ++r)
        {
            g->heard_n[r] = n[r];
        }
    }
    if (g->screen == SC_ENCOUNTER)
    {
        update_encounter(g, dt);
    }
    else if ((g->screen == SC_HELP) && (g->help_page == HELP_TRY))
    {
        aim_step(g, dt, SM_COMMON, false);   /* the practice dot (it starts in the middle) */
    }
    else
    {
        g->aim_set = false;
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
    if (g->screen == SC_TITLE)
    {
        draw_edge(g, g->now - g->screen_ms);   /* the title has its own, moving one */
    }
    else
    {
        frame_border(g);
    }
    lights(g);
}
