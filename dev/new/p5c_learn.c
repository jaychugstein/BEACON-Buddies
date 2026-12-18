/* ---- learn: a beast's stats, what it is and how it was found ---- */

#define LEARN_PAGES (4)

static void start_learning(sm_game_t *g, int pos, uint8_t back)
{
    if (kept_beast(g, pos) == 0)
    {
        return;
    }
    g->learn_slot = pos;
    g->learn_page = 0;
    g->learn_back = back;
    go(g, SC_LEARN);
    snd_click(g, 2400U);
}

static void draw_learn(sm_game_t *g)
{
    const sm_beast_t *bst = kept_beast(g, g->learn_slot);
    if (bst == 0)
    {
        return;
    }
    const uint8_t t = bst->type;
    const uint8_t radio = beast_radio(bst);   /* the radio it was really heard on */
    char b[32];
    int n;
    /* top line: what this page is, and which page */
    const char *head = (g->learn_page == 0) ? beast_name(bst)
                     : ((g->learn_page == 1) ? "ITS STORY"
                     : ((g->learn_page == 2) ? "WHAT IT IS" : "HOW THE POOM KNEW"));
    (void)text(g, 5, 4, head, F_SMALL, C_WHITE);
    n = sm_cat_int(b, 32, 0, g->learn_page + 1);
    n = sm_cat(b, 32, n, "/");
    (void)sm_cat_int(b, 32, n, LEARN_PAGES);
    (void)text(g, 122 - text_w(b, F_SMALL), 4, b, F_SMALL, C_WHITE);
    hline(g, 4, 11, 120, C_WHITE);
    if (g->learn_page == 0)
    {
        /* its size and rarity, its value and the scores that made it */
        creature(g, t, bst->look, 4, 18, stage_of(bst), true);
        const int x = 42;
        const uint8_t st = stage_of(bst);
        n = sm_cat(b, 32, 0, (st >= 3U) ? "MEGA, " : ((st == 2U) ? "BIG, " : ""));
        (void)sm_cat(b, 32, n, s_rarity_name[s_types[t].rarity]);
        (void)text(g, x, 15, b, F_SMALL, C_WHITE);
        n = sm_cat(b, 32, 0, "VALUE ");
        n = sm_cat_int(b, 32, n, (int)bst->value);
        (void)sm_cat(b, 32, n, "/50");
        (void)text(g, x, 22, b, F_SMALL, C_WHITE);
        static const char *const what[3] = {"SIGNAL ", "STEADY ", "SPEED "};
        for (int k = 0; k < 3; ++k)
        {
            n = sm_cat(b, 32, 0, what[k]);
            if (bst->pts[k] == SM_PTS_UNKNOWN)
            {
                (void)sm_cat(b, 32, n, "?");
            }
            else
            {
                n = sm_cat_int(b, 32, n, (int)bst->pts[k]);
                (void)sm_cat(b, 32, n, "/10");
            }
            (void)text(g, x, 31 + k * 7, b, F_SMALL, C_WHITE);
        }
    }
    else if (g->learn_page == 1)
    {
        /* how you caught it and how big it has grown */
        n = sm_cat(b, 32, 0, "CATCH NO. ");
        n = sm_cat_int(b, 32, n, bst->no);
        n = sm_cat(b, 32, n, " ON ");
        (void)sm_cat(b, 32, n, (radio == SM_RADIO_WIFI) ? "WI-FI" : ((radio == SM_RADIO_BLE) ? "BLUETOOTH" : "ZIGBEE"));
        (void)text(g, 5, 19, b, F_SMALL, C_WHITE);
        n = sm_cat(b, 32, 0, "THIS KIND CAUGHT: ");
        (void)sm_cat_int(b, 32, n, g->save.count[t]);
        (void)text(g, 5, 30, b, F_SMALL, C_WHITE);
        const uint8_t st = stage_of(bst);
        (void)text(g, 5, 41, (st >= 3U) ? "IT'S MEGA: FULLY GROWN" : ((st == 2U) ? "IT'S BIG, AND COULD GO MEGA" : "IT COULD GROW ONE DAY"), F_SMALL, C_WHITE);
    }
    else if (g->learn_page == 2)
    {
        text_wrap_mid(g, 5, 13, 54, 118, s_learn[t][0], C_WHITE);
    }
    else
    {
        text_wrap_mid(g, 5, 13, 54, 118, s_learn[t][1], C_WHITE);
    }
    (void)text(g, 5, 56, (g->learn_page + 1 < LEARN_PAGES) ? "A NEXT" : "A DONE", F_SMALL, C_WHITE);
    text_c(g, 64, 56, "< >", F_SMALL, C_WHITE);
    (void)text(g, 122 - text_w("B BACK", F_SMALL), 56, "B BACK", F_SMALL, C_WHITE);
}
