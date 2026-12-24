/* ------------------------------------------------------------------ */
/* the loop                                                            */
/* ------------------------------------------------------------------ */

void sm_init(sm_game_t *g, const sm_save_t *save, uint32_t seed, uint32_t now_ms)
{
    sm_zero(g, sizeof(*g));
    g->rng = (seed != 0U) ? seed : 0x1234567U;
    if (sm_save_valid(save))
    {
        g->save = *save;
    }
    else
    {
        g->save.magic = SM_MAGIC;
        g->save.version = SM_VERSION;
        g->save.sound = 1U;
        g->save.salt = ((seed != 0U) ? seed : 0x9E3779B9U) | 1U;
    }
    g->save.plays++;
    g->save_dirty = true;
    g->now = now_ms;
    g->start_ms = now_ms;
    g->screen_ms = now_ms;
    /* every timer starts at now, so a clock that has run for weeks (or wraps) can't fool them */
    g->msg = "";
    g->msg_until = now_ms;
    g->banner_until = now_ms;
    g->ping_ms = now_ms;
    g->restless_next = now_ms;
    g->tick_next = now_ms;
    /* the first buddy: 10, 15 or 18 seconds after you reach the radar, so you see it listen first (0.9.8) */
    {
        static const uint32_t first[3] = {10000U, 15000U, 18000U};
        g->next_ms = now_ms + first[rnd(g) % 3U];
    }
    g->first_ms = g->next_ms;
    if (g->save.wait_s != 0U)
    {
        /* a wait was running when the POOM went off: it starts again */
        const uint32_t most = SM_GAP_MAX / 1000U + 1U;
        const uint32_t w = ((uint32_t)g->save.wait_s > most) ? most : (uint32_t)g->save.wait_s;
        const uint32_t until = now_ms + w * 1000U;
        g->next_ms = ((int32_t)(until - g->next_ms) > 0) ? until : g->next_ms;
    }
    if (g->save.lights >= LT_KINDS)
    {
        g->save.lights = LT_ASK;
    }
    g->screen = (g->save.lights == LT_ASK) ? SC_ASK : SC_TITLE;   /* asked once, before anything flashes */
    g->target = -1;
    g->focus_radio = SM_RADIO_NONE;
    g->radio_now = SM_RADIO_NONE;
    g->imu_ok = true;
}

void sm_button(sm_game_t *g, uint8_t btn)
{
    sm_press(g, btn, g->now, false);
}

/* holding an arrow down repeats it, but only where that just moves about: flipping pages, the
   menu and picking letters. Anything that changes something needs its own press. */
static bool repeat_ok(const sm_game_t *g, uint8_t btn)
{
    const bool sideways = (btn == SM_BTN_LEFT) || (btn == SM_BTN_RIGHT);
    switch (g->screen)
    {
        case SC_INDEX: return sideways;
        case SC_MENU: return (btn == SM_BTN_UP) || (btn == SM_BTN_DOWN);
        case SC_NAME: return sideways || (btn == SM_BTN_UP) || (btn == SM_BTN_DOWN);
        default: return false;
    }
}

void sm_press(sm_game_t *g, uint8_t btn, uint32_t at_ms, bool held)
{
    if (held && !repeat_ok(g, btn))
    {
        return;
    }
    switch (g->screen)
    {
        case SC_ASK:
            /* a moment first, so the press that opened the game can't answer it */
            if (((btn == SM_BTN_A) || (btn == SM_BTN_B)) && ((g->now - g->screen_ms) > 700U))
            {
                g->save.lights = (btn == SM_BTN_A) ? LT_MEDIUM : LT_OFF;
                g->save_dirty = true;
                go(g, SC_TITLE);
            }
            break;
        case SC_TITLE:
            if (btn == SM_BTN_A)
            {
                snd_click(g, 1600U);
                if ((g->save.cheered == 0U) && (kinds_caught(g) >= SM_TYPES))
                {
                    start_done(g);   /* the last catch was saved but the ending never showed (the power went off) */
                }
                else if (g->save.seen_help == 0U)
                {
                    g->help_page = 0;
                    go(g, SC_HELP);
                }
                else
                {
                    go(g, SC_RADAR);
                }
            }
            else if (btn == SM_BTN_B)
            {
                g->quit = true;
            }
            break;
        case SC_HELP:
            if ((btn == SM_BTN_A) || (btn == SM_BTN_RIGHT))
            {
                if (g->help_page < help_pages(g) - 1)
                {
                    g->help_page++;
                }
                else
                {
                    if (g->save.seen_help == 0U)
                    {
                        g->save.seen_help = 1U;
                        g->save_dirty = true;
                    }
                    go(g, SC_RADAR);
                }
                snd_click(g, 1600U);
            }
            else if ((btn == SM_BTN_LEFT) && (g->help_page > 0))
            {
                g->help_page--;
                snd_click(g, 1800U);
            }
            else if (btn == SM_BTN_B)
            {
                go(g, (g->save.seen_help != 0U) ? SC_MENU : SC_TITLE);
            }
            break;
        case SC_RADAR:
            if (btn == SM_BTN_A)
            {
                if (target_ok(g) && (target_heat(g) >= 1.0f))
                {
                    start_encounter(g);
                }
                else if (target_ok(g))
                {
                    flash_msg(g, "GET CLOSER", 1200U);
                    snd_click(g, 700U);
                }
                else
                {
                    flash_msg(g, g->place_quiet ? "TRY ELSEWHERE" : "NOTHING YET", 1200U);
                }
            }
            else if (btn == SM_BTN_B)
            {
                g->menu_sel = 0;
                go(g, SC_MENU);
            }
            break;
        case SC_MENU:
            if (btn == SM_BTN_UP)
            {
                g->menu_sel = (g->menu_sel + MENU_ITEMS - 1) % MENU_ITEMS;
                snd_click(g, 1800U);
            }
            else if (btn == SM_BTN_DOWN)
            {
                g->menu_sel = (g->menu_sel + 1) % MENU_ITEMS;
                snd_click(g, 1800U);
            }
            else if (btn == SM_BTN_B)
            {
                go(g, SC_RADAR);
            }
            else if (btn == SM_BTN_A)
            {
                switch (g->menu_sel)
                {
                    case 0: go(g, SC_RADAR); break;
                    case 1: g->idx_pos = 0; go(g, SC_INDEX); break;
                    case 2: g->help_page = 0; go(g, SC_HELP); break;
                    case 3:
                        g->save.sound = (uint8_t)(g->save.sound ? 0U : 1U);
                        g->save_dirty = true;
                        snd_click(g, 1600U);
                        break;
                    case MENU_LIGHTS:
                        /* down a step each press, then round to the brightest */
                        g->save.lights = (uint8_t)((g->save.lights <= LT_OFF) ? LT_HIGH : (g->save.lights - 1U));
                        g->save_dirty = true;
                        snd_click(g, 1600U);
                        break;
                    default: g->quit = true; break;
                }
            }
            break;
        case SC_INDEX:
        {
            const int kept = kept_count(g);
            if ((btn == SM_BTN_LEFT) && (kept > 0))
            {
                g->idx_pos = (g->idx_pos + kept - 1) % kept;
                snd_click(g, 1800U);
            }
            else if ((btn == SM_BTN_RIGHT) && (kept > 0))
            {
                g->idx_pos = (g->idx_pos + 1) % kept;
                snd_click(g, 1800U);
            }
            else if ((btn == SM_BTN_A) && (kept > 0))
            {
                start_learning(g, g->idx_pos, SC_INDEX);
            }
            else if ((btn == SM_BTN_UP) && (kept > 0))
            {
                start_naming(g, g->idx_pos, SC_INDEX);
            }
            else if (btn == SM_BTN_B)
            {
                g->menu_sel = 1;
                go(g, SC_MENU);
            }
            break;
        }
        case SC_LEARN:
            if ((btn == SM_BTN_RIGHT) || ((btn == SM_BTN_A) && (g->learn_page + 1 < LEARN_PAGES)))
            {
                g->learn_page = (g->learn_page + 1) % LEARN_PAGES;
                snd_click(g, 2000U);
            }
            else if (btn == SM_BTN_LEFT)
            {
                g->learn_page = (g->learn_page + LEARN_PAGES - 1) % LEARN_PAGES;
                snd_click(g, 1800U);
            }
            else if ((btn == SM_BTN_A) || (btn == SM_BTN_B))
            {
                go(g, g->learn_back);
                if (g->learn_back == SC_CAUGHT)
                {
                    g->screen_ms = g->now - 5000U;   /* no counting up again */
                }
            }
            break;
        case SC_NAME:
        {
            const int nchars = (int)sizeof(s_name_chars) - 1;
            const int ci = name_char_index(g->name_buf[g->name_pos]);
            if (btn == SM_BTN_UP) { g->name_buf[g->name_pos] = s_name_chars[(ci + 1) % nchars]; snd_click(g, 2200U); }
            else if (btn == SM_BTN_DOWN) { g->name_buf[g->name_pos] = s_name_chars[(ci + nchars - 1) % nchars]; snd_click(g, 2000U); }
            else if (btn == SM_BTN_LEFT) { g->name_pos = (g->name_pos + SM_NICK - 1) % SM_NICK; }
            else if (btn == SM_BTN_RIGHT) { g->name_pos = (g->name_pos + 1) % SM_NICK; }
            else if (btn == SM_BTN_A) { finish_naming(g, true); }
            else if (btn == SM_BTN_B) { finish_naming(g, false); }
            break;
        }
        case SC_ENCOUNTER:
            if (btn == SM_BTN_B)
            {
                /* B once asks; B again soon after runs away. A slip of the thumb can't lose it */
                if ((g->enc_run_ms != 0U) && ((g->now - g->enc_run_ms) < SM_RUN_AGAIN_MS))
                {
                    fled(g);
                    flash_msg(g, "", 0U);
                }
                else
                {
                    g->enc_run_ms = (g->now == 0U) ? 1U : g->now;
                    snd_click(g, 700U);
                }
            }
            else if ((btn == SM_BTN_A) && ((g->enc_phase == PH_SENSE) || (g->enc_phase == PH_ANALYZE)))
            {
                g->enc_nag_ms = (g->now == 0U) ? 1U : g->now;   /* too soon: say so, kindly */
                snd_not_yet(g);
            }
            else if ((btn == SM_BTN_A) &&
                     ((g->enc_phase == PH_MASH) || ((g->enc_phase == PH_INTRO) && ((g->now - g->enc_phase_ms) >= 600U))) &&
                     ((g->enc_presses == 0) || ((at_ms - g->enc_press_ms) >= 35U)))
            {
                /* one count per real press: a bouncy button can't count twice in the same moment. It goes
                   by when the button went down, so presses that pile up for a moment all count. Presses
                   while it shows itself (step 2) count too, so a quick start is never wasted */
                g->enc_press_ms = at_ms;
                g->enc_tap_ms = g->now;
                g->enc_meter += s_press_add[g->enc_rarity];
                g->enc_presses++;
                tone(g, (uint16_t)(500U + (unsigned)(sm_clampf(g->enc_meter, 0.0f, 100.0f) * 12.0f)), 14U);
            }
            break;
        case SC_CAUGHT:
            if ((btn == SM_BTN_UP) && ((g->now - g->screen_ms) > 800U) && g->enc_new_type)
            {
                start_naming(g, POS_FRESH, SC_CAUGHT);
            }
            else if ((btn == SM_BTN_DOWN) && ((g->now - g->screen_ms) > 800U))
            {
                start_learning(g, POS_FRESH, SC_CAUGHT);
            }
            else if ((btn == SM_BTN_A) && ((g->now - g->screen_ms) > 1500U))   /* mashing A can't skip the level */
            {
                if (!g->enc_new_type)
                {
                    start_swap(g);
                }
                else if (g->enc_all)
                {
                    start_done(g);
                }
                else if (g->enc_mile != 0U)
                {
                    start_mile(g);
                }
                else
                {
                    go(g, SC_RADAR);
                    fx_start(g, FX_NONE);
                }
            }
            break;
        case SC_EVOLVE:
            if (((btn == SM_BTN_A) || (btn == SM_BTN_B)) && ((g->now - g->screen_ms) > 3000U))
            {
                go(g, SC_RADAR);
                fx_start(g, FX_NONE);
            }
            break;
        case SC_SWAP:
            if ((btn == SM_BTN_LEFT) || (btn == SM_BTN_RIGHT))
            {
                g->swap_sel = (btn == SM_BTN_RIGHT) ? 1U : 0U;
                snd_click(g, (btn == SM_BTN_RIGHT) ? 2000U : 1800U);
            }
            else if ((btn == SM_BTN_A) && ((g->now - g->screen_ms) > 500U))
            {
                if (g->swap_sel == 0U)
                {
                    finish_swap(g, false);
                }
                else
                {
                    go(g, SC_SURE);
                    snd_click(g, 1200U);
                }
            }
            break;
        case SC_SURE:
            if ((btn == SM_BTN_A) && ((g->now - g->screen_ms) > 800U))   /* a double press can't say yes */
            {
                finish_swap(g, true);
            }
            else if (btn == SM_BTN_B)
            {
                go(g, SC_SWAP);
                snd_click(g, 1800U);
            }
            break;
        case SC_DONE:
            if (((btn == SM_BTN_A) || (btn == SM_BTN_B)) && (g->done_mile != 0U) && ((g->now - g->screen_ms) > MILE_KEY_MS))
            {
                g->done_mile = 0U;
                go(g, SC_RADAR);   /* a milestone: back to the hunt */
                fx_start(g, FX_NONE);
            }
            else if (((btn == SM_BTN_A) || (btn == SM_BTN_B)) && (g->done_mile == 0U) && ((g->now - g->screen_ms) > DONE_KEY_MS))
            {
                go(g, SC_TITLE);
                fx_start(g, FX_NONE);
            }
            break;
        case SC_FLED:
            if (((btn == SM_BTN_A) || (btn == SM_BTN_B)) && ((g->now - g->screen_ms) > 800U))
            {
                go(g, SC_RADAR);
                fx_start(g, FX_NONE);
            }
            break;
        default:
            break;
    }
}


static void carry_add(uint32_t *ids, uint32_t *until, uint32_t now, uint32_t id, uint32_t t)
{
    if ((id == 0U) || ((int32_t)(t - now) <= 0))
    {
        return;
    }
    int slot = -1;
    for (int k = 0; k < SM_AWAY; ++k)
    {
        if (ids[k] == id)
        {
            if ((int32_t)(t - until[k]) > 0)
            {
                until[k] = t;
            }
            return;
        }
    }
    for (int k = 0; (k < SM_AWAY) && (slot < 0); ++k)
    {
        if (ids[k] == 0U)
        {
            slot = k;
        }
    }
    if (slot < 0)
    {
        /* full: drop the one whose rest ends soonest, if this one's ends later */
        slot = 0;
        for (int k = 1; k < SM_AWAY; ++k)
        {
            if ((int32_t)(until[k] - until[slot]) < 0)
            {
                slot = k;
            }
        }
        if ((int32_t)(t - until[slot]) <= 0)
        {
            return;
        }
    }
    ids[slot] = id;
    until[slot] = t;
}

void sm_carry_out(const sm_game_t *g, sm_carry_t *c)
{
    sm_zero(c, sizeof(*c));
    c->next_ms = g->next_ms;
    for (int k = 0; k < SM_AWAY; ++k)
    {
        carry_add(c->away_id, c->away_until, g->now, g->away_id[k], g->away_until[k]);
    }
    for (int i = 0; i < SM_SPOTS; ++i)
    {
        if (g->spot[i].used)
        {
            carry_add(c->away_id, c->away_until, g->now, g->spot[i].id, g->spot[i].retry_ms);
        }
    }
    if (g->screen == SC_ENCOUNTER)
    {
        /* closed in the middle of a catch: that counts as it getting away */
        carry_add(c->away_id, c->away_until, g->now, g->enc_id, g->now + SM_RETRY_MS);
        if ((int32_t)((g->now + SM_GAP_MIN) - c->next_ms) > 0)
        {
            c->next_ms = g->now + SM_GAP_MIN;
        }
    }
}

void sm_carry_in(sm_game_t *g, const sm_carry_t *c)
{
    /* the app never closed, so it knows just how much of the wait is left: at least the start's own,
       and never more than the longest wait, in case the clock jumped */
    const uint32_t most = g->now + SM_GAP_MAX;
    g->next_ms = ((int32_t)(c->next_ms - g->first_ms) > 0) ? c->next_ms : g->first_ms;
    if ((int32_t)(g->next_ms - most) > 0)
    {
        g->next_ms = most;
    }
    for (int k = 0; k < SM_AWAY; ++k)
    {
        if ((c->away_id[k] != 0U) && ((int32_t)(c->away_until[k] - g->now) > 0) &&
            ((int32_t)(c->away_until[k] - (g->now + SM_RETRY_MS)) <= 0))
        {
            g->away_id[k] = c->away_id[k];
            g->away_until[k] = c->away_until[k];
        }
    }
}
