/* ------------------------------------------------------------------ */
/* growing: every so often one of your buddies gets bigger by surprise */
/* ------------------------------------------------------------------ */

/* It's due once you've made enough catches since the last one (8 to 12, picked at random), and waits
   for a quiet moment on the radar, so it never gets in the way of a hunt or a catch. Any buddy that
   isn't mega yet can be the one. */
static void grow_check(sm_game_t *g)
{
    if ((g->screen != SC_RADAR) || target_ok(g) || (g->save.grow_at == 0U) || (g->save.total < g->save.grow_at) ||
        ((int32_t)(g->msg_until - g->now) > 0) || ((g->now - g->screen_ms) < SM_GROW_QUIET_MS))
    {
        return;
    }
    uint32_t can = 0U;
    for (int t = 0; t < SM_TYPES; ++t)
    {
        const sm_beast_t *b = slot_of(g, t);
        can += ((b != 0) && (stage_of(b) < 3U)) ? 1U : 0U;
    }
    grow_later(g);
    if (can == 0U)
    {
        return;   /* every one is mega already */
    }
    uint32_t pick = rnd(g) % can;
    for (int t = 0; t < SM_TYPES; ++t)
    {
        sm_beast_t *b = slot_of(g, t);
        if ((b == 0) || (stage_of(b) >= 3U))
        {
            continue;
        }
        if (pick == 0U)
        {
            start_grow(g, b);
            return;
        }
        pick--;
    }
}
