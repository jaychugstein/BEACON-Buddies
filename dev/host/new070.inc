    /* ---------------- 0.7.0 ---------------- */
    {
        /* another of a kind you have: compare, keep, swap, are you sure */
        #define CATCH_DUP(W) do { \
            go(&G, SC_RADAR); G.msg_until = G.now; G.next_ms = G.now; if (!target_ok(&G)) wait_target(400000, W); \
            if (!target_ok(&G)) { expect(0, "a buddy for the compare test"); break; } \
            const uint32_t id_ = G.target_id; const int ty_ = G.spot[G.target].type, ra_ = G.spot[G.target].radio; \
            sm_beast_t *o_ = &G.save.slots[ty_]; memset(o_, 0, sizeof *o_); o_->type = (uint8_t)ty_; o_->no = 2U; o_->level = 12U; o_->value = 12U; o_->pts[0] = 2U; o_->pts[1] = 10U; o_->pts[2] = 0U; o_->grown = 1U; \
            G.save.count[ty_] = 1U; kept = ty_; \
            for (int i = 0; i < 10; ++i) { sight(id_, ty_, ra_, -40); tick(200, "radar"); } \
            press(SM_BTN_A, "enc"); \
            for (int i = 0; i < 1200 && G.enc_phase != PH_MASH && G.screen == SC_ENCOUNTER; ++i) { sm_motion(&G, 0.0f); tick(50, "enc"); } \
            expect(G.radio_hold, "the radio stays put during a catch"); \
            for (int i = 0; i < 80 && G.screen == SC_ENCOUNTER; ++i) { press(SM_BTN_A, "mash"); tick(60, "mash"); } \
            expect(G.screen == SC_CAUGHT && !G.enc_new_type, "a kind you have: not a new kind"); \
            expect(G.save.slots[ty_].no == 2U, "yours isn't touched before you choose"); } while (0)
        int kept = -1;
        const sm_save_t keep = G.save;
        CATCH_DUP("dup1");
        tick(5000, "caught"); dump("15_caught_another");
        press(SM_BTN_UP, "no naming"); expect(G.screen == SC_CAUGHT, "no naming one you haven't kept");
        press(SM_BTN_DOWN, "learn dup"); tick(100, "learn dup"); expect(G.screen == SC_LEARN && kept_beast(&G, G.learn_slot) == &G.fresh, "down explains the new one"); press(SM_BTN_B, "learn dup");
        press(SM_BTN_A, "swap"); tick(100, "swap"); expect(G.screen == SC_SWAP && G.swap_sel == 0U, "the compare screen, yours picked"); dump("16_compare");
        press(SM_BTN_A, "swap"); expect(G.screen == SC_SWAP, "mashing A can't choose at once");
        tick(600, "swap"); press(SM_BTN_RIGHT, "swap"); tick(100, "swap"); dump("16b_compare_new");
        press(SM_BTN_A, "sure"); tick(100, "sure"); expect(G.screen == SC_SURE, "are you sure"); dump("16c_sure");
        press(SM_BTN_A, "sure"); expect(G.screen == SC_SURE, "a double press can't say yes");
        press(SM_BTN_B, "sure"); expect(G.screen == SC_SWAP && G.save.slots[kept].no == 2U, "B goes back, nothing lost");
        press(SM_BTN_LEFT, "swap"); tick(600, "swap"); press(SM_BTN_A, "swap");
        expect(G.screen == SC_RADAR && G.save.slots[kept].no == 2U && G.save.slots[kept].grown == 1U, "kept yours, at its size");
        tick(200, "kept"); dump("16d_kept");
        tick(2000, "kept");
        memset(G.save.places, 0, sizeof G.save.places); G.save.ids_count = 0; G.save.ids_head = 0;
        CATCH_DUP("dup2");
        G.save.slots[kept].grown = 2U; memset(G.save.slots[kept].nick, 'W', SM_NICK);
        tick(1600, "caught"); press(SM_BTN_A, "swap"); tick(600, "swap"); press(SM_BTN_RIGHT, "swap"); press(SM_BTN_A, "swap"); tick(900, "sure"); dump("16e_sure_mega");
        { const sm_beast_t nw = G.fresh; press(SM_BTN_A, "sure");
          expect(G.screen == SC_RADAR && memcmp(&G.save.slots[kept], &nw, sizeof nw) == 0 && nw.grown == 0U && nw.nick[0] == 0, "swapped: the new one's in, at its first size"); }
        expect(kept_count(&G) <= SM_TYPES && G.fresh.no == 0U, "still one per kind");
        G.save = keep;

        /* growing: due after enough catches, waits for a quiet moment, any buddy that isn't mega */
        go(&G, SC_RADAR); drop_target(&G); G.next_ms = G.now + 90000000U; fx_start(&G, FX_NONE); G.msg_until = G.now;
        memset(G.save.slots, 0, sizeof G.save.slots);
        sm_beast_t *w = &G.save.slots[SM_ROUTLET]; w->type = SM_ROUTLET; w->no = 5U; w->level = 31U; w->value = 31U;
        G.save.grow_at = G.save.total + 1U; tick(20000, "not due"); expect(G.screen == SC_RADAR && w->grown == 0U, "not before it's due");
        G.save.total++; go(&G, SC_RADAR); tick(7000, "quiet"); expect(G.screen == SC_RADAR, "it waits for a quiet moment"); tick(1200, "grow");
        expect(G.screen == SC_EVOLVE && w->grown == 1U && w->value == 31U && G.save.grow_at >= G.save.total + 8U && G.save.grow_at <= G.save.total + 12U, "it grows big, its value the same, the next in 8 to 12 catches");
        tick(1500, "evolve"); dump("17a_growing"); tick(2000, "evolve"); dump("17_grown_big"); tick(2000, "evolve"); press(SM_BTN_A, "evolve"); expect(G.screen == SC_RADAR, "back to the hunt");
        G.save.grow_at = G.save.total; tick(8300, "grow"); expect(G.screen == SC_EVOLVE && w->grown == 2U, "then mega"); tick(1500, "mega"); dump("17c_growing_mega"); tick(2300, "mega"); dump("17b_grown_mega");
        tick(18000, "mega"); expect(G.screen == SC_RADAR, "left alone, it goes back to the hunt by itself");
        G.save.grow_at = G.save.total; tick(9000, "all mega"); expect(G.screen == SC_RADAR && w->grown == 2U && G.save.grow_at > G.save.total, "nobody left to grow");
        /* with a buddy about, it waits */
        sm_beast_t *w2 = &G.save.slots[SM_VROOMY]; w2->type = SM_VROOMY; w2->no = 6U; w2->level = 10U; w2->value = 10U;
        bg_clear(); sight(holder(41000U, SM_FLIPPO), SM_FLIPPO, SM_RADIO_BLE, -80); G.next_ms = G.now; memset(G.save.places, 0, sizeof G.save.places); tick(1500, "hunt");
        G.save.grow_at = G.save.total; expect(target_ok(&G), "a hunt"); tick(10000, "hunt"); expect(G.screen == SC_RADAR && w2->grown == 0U, "never in the middle of a hunt");
        for (int i = 0; i < 12; ++i) sight(G.target_id, SM_FLIPPO, SM_RADIO_BLE, -30);
        press(SM_BTN_A, "enc"); expect(G.screen == SC_ENCOUNTER, "a catch"); tick(300, "enc"); expect(G.led_fx == FX_NONE && w2->grown == 0U, "or a catch");
        press(SM_BTN_B, "run"); expect(G.save.wait_s >= 60U, "the wait is written to the save"); G.save.grow_at = 0U;
        /* random: over a long time every one of them has its turn, 8 to 12 catches apart */
        { static sm_game_t q; sm_init(&q, NULL, 77U, 1000U); q.save.seen_help = 1U; for (int t = 0; t < 10; ++t) { q.save.slots[t].type = (uint8_t)t; q.save.slots[t].no = 1U; q.save.slots[t].value = 9U; q.save.slots[t].level = 9U; }
          q.save.total = 10U; grow_later(&q); go(&q, SC_RADAR); uint32_t t = 1000U, lastg = 10U; int grew = 0, lo = 99, hi = 0, order = 0, prev = -1; q.next_ms = t + 900000000U;
          while (grew < 20 && q.save.total < 400U) { q.save.total++; for (int i = 0; i < 100; ++i) { t += 100U; sm_tick(&q, t); q.tone_count = 0; if (q.screen == SC_EVOLVE && (t - q.screen_ms) < 100U) { const int gap = (int)(q.save.total - lastg); if (grew > 0) { lo = gap < lo ? gap : lo; hi = gap > hi ? gap : hi; } lastg = q.save.total; grew++; if ((int)q.grow_type < prev) order++; prev = q.grow_type; } } go(&q, SC_RADAR); for (int i = 0; i < 90; ++i) { t += 100U; sm_tick(&q, t); q.tone_count = 0; if (q.screen == SC_EVOLVE && (t - q.screen_ms) < 100U) { const int gap = (int)(q.save.total - lastg); if (grew > 0) { lo = gap < lo ? gap : lo; hi = gap > hi ? gap : hi; } lastg = q.save.total; grew++; if ((int)q.grow_type < prev) order++; prev = q.grow_type; } } if (q.screen == SC_EVOLVE) go(&q, SC_RADAR); }
          printf("10 buddies: %d growths in %u catches, %d to %d apart\n", grew, q.save.total - 10U, lo, hi); expect(grew == 20 && lo >= 8 && hi <= 12 && order >= 3, "20 growths make 10 megas, 8 to 12 apart, in no set order"); }
        G.msg_until = G.now;

        /* browsing lights: each rarity's colour, bright, and a heartbeat for mega */
        go(&G, SC_INDEX); fx_start(&G, FX_NONE);
        for (int t = 0; t < SM_TYPES; ++t) { sm_beast_t *b = &G.save.slots[t]; memset(b, 0, sizeof *b); b->type = (uint8_t)t; b->no = 1U; b->level = 5U; }
        { int last = -1; for (int p = 0; p < SM_TYPES; ++p) { const sm_beast_t *b = kept_beast(&G, p); const int r = s_types[b->type].rarity; expect(r >= last, "common to legend"); last = r; G.idx_pos = p; tick(50, "browse");
            const int mx = G.leds[0][0] > G.leds[0][1] ? (G.leds[0][0] > G.leds[0][2] ? G.leds[0][0] : G.leds[0][2]) : (G.leds[0][1] > G.leds[0][2] ? G.leds[0][1] : G.leds[0][2]); expect(mx >= 130, "bright enough to see"); } }
        G.idx_pos = 0; kept_beast(&G, 0)->grown = 2U;
        { int ups = 0, on = 0, lo = 999, hi = 0; for (int i = 0; i < 28 * 4; ++i) { T += 50; sm_tick(&G, T); const int v = G.leds[0][1]; lo = v < lo ? v : lo; hi = v > hi ? v : hi; if (v > 130 && !on) { ups++; on = 1; } if (v < 80) on = 0; } printf("mega heartbeat: %d beats in 4 cycles, %d to %d\n", ups, lo, hi); expect(ups >= 7 && ups <= 9, "two beats a cycle"); }
        { kept_beast(&G, 0)->grown = 1U; int lo = 999, hi = 0; for (int i = 0; i < 130; ++i) { T += 50; sm_tick(&G, T); const int v = G.leds[0][1]; lo = v < lo ? v : lo; hi = v > hi ? v : hi; } printf("big glow: %d to %d\n", lo, hi); expect(hi - lo > 80 && lo > 20, "big glows slowly"); }
        { const int p = G.idx_pos; sm_press(&G, SM_BTN_RIGHT, G.now, true); expect(G.idx_pos == p + 1, "holding RIGHT flips pages"); }
        /* a hunt always waits its turn: several presses that pile up all count */
        { static sm_game_t q; sm_init(&q, NULL, 1U, 1000U); q.screen = SC_ENCOUNTER; q.enc_phase = PH_MASH; for (int i = 0; i < 5; ++i) sm_press(&q, SM_BTN_A, 1000U + (uint32_t)i * 150U, false); expect(q.enc_presses == 5, "five piled-up presses all count"); }

        /* the first message may say little: a clearer one wins, never the other way */
        { static sm_game_t q; sm_init(&q, NULL, 1U, 1000U); sm_sighting_t a = {77U, SM_BLIPPET, SM_RADIO_BLE, 0, -50}; sm_sight(&q, &a); a.type = SM_CLACKER; sm_sight(&q, &a); expect(q.spot[0].type == SM_CLACKER, "mystery, then a keyboard"); a.type = SM_BLIPPET; sm_sight(&q, &a); expect(q.spot[0].type == SM_CLACKER, "stays a keyboard");
          a.id = 78U; a.type = SM_ROUTLET; a.radio = SM_RADIO_WIFI; sm_sight(&q, &a); a.type = SM_HACKLE; sm_sight(&q, &a); expect(q.spot[1].type == SM_HACKLE, "a Pineapple confirmed late is still a Pineapple"); }
        { const uint8_t ad[6] = {0}; const uint8_t k1[] = {3,3,0x12,0x18,3,0x19,0xC1,3}, m1[] = {3,3,0x12,0x18,3,0x19,0xC2,3}, p1[] = {3,3,0x12,0x18,3,0x19,0xC4,3}, h1[] = {3,3,0x2C,0xFE,3,0x19,0x43,9}, o1[] = {3,3,0x12,0x18}, x1[] = {3,3,0x12,0x18,3,0x19,0xC4,3,5,9,'X','b','o','x'};
          expect(sm_classify_ble(k1, 8, ad, false) == SM_CLACKER && sm_classify_ble(m1, 8, ad, false) == SM_SQUEAKS && sm_classify_ble(p1, 8, ad, false) == SM_PADDLER && sm_classify_ble(h1, 8, ad, false) == SM_CUPPLE && sm_classify_ble(o1, 4, ad, false) == SM_CLICKIT && sm_classify_ble(x1, 14, ad, false) == SM_BLINKPAD, "keyboard, mouse, gamepad, headphones, plain input, xbox pad"); }

        /* restarting can't skip the wait; closing and opening keeps exactly what's left */
        { static sm_game_t q; static sm_save_t sv; sm_init(&q, NULL, 5U, 1000U); wait_gap(&q); const uint32_t w0 = q.next_ms - q.now; sv = q.save; sm_save_seal(&sv); sm_init(&q, &sv, 6U, 500U); expect(q.next_ms - q.now >= w0 && q.next_ms - q.now <= w0 + 1500U, "power off and on: the wait starts again");
          sm_carry_t c; memset(&c, 0, sizeof c); c.next_ms = 500U + 45000U; sm_carry_in(&q, &c); expect(q.next_ms - 500U <= 45000U, "just reopened: what was left of it"); }
        /* your own phone, at home all day, with a new address every 15 minutes */
        { static sm_game_t q; sm_init(&q, NULL, 10U, 1000U); q.save.seen_help = 1U; uint32_t t = 1000U, ph = 500000U, na = t; const uint32_t end = t + 24U * 3600000U; int k = 0;
          while (t < end) { if (t >= na) { ph += 7919U; na = t + 900000U; } t += 100U; if (++k % 10 == 0) { sm_sighting_t s1 = {900001U, SM_ROUTLET, SM_RADIO_WIFI, 1, -40}, s2 = {ph, SM_BUZZBY, SM_RADIO_BLE, 0, -45}, s3 = {ph + 1U, SM_BUDDLE, SM_RADIO_BLE, 0, -45}; sm_sight(&q, &s1); sm_sight(&q, &s2); sm_sight(&q, &s3); }
            sm_motion(&q, 0.0f); sm_tick(&q, t); q.tone_count = 0;
            if (q.screen == SC_TITLE || q.screen == SC_CAUGHT || q.screen == SC_SWAP || q.screen == SC_FLED || q.screen == SC_DONE || (q.screen == SC_RADAR && target_ok(&q)) || (q.screen == SC_ENCOUNTER && q.enc_phase == PH_MASH)) sm_button(&q, SM_BTN_A); }
          printf("24 hours at home with one phone and earbuds: %u catches (phone %u, earbuds %u)\n", q.save.total, q.save.count[SM_BUZZBY], q.save.count[SM_BUDDLE]); expect(q.save.count[SM_BUZZBY] <= 1U && q.save.count[SM_BUDDLE] <= 1U && q.save.total >= 2U, "each kind once at a spot"); }

        /* a 0.6.1 save: the best of each kind, its name, big and mega looks, and the walk */
        { static sm_save_v4_t v4; memset(&v4, 0, sizeof v4); v4.magic = SM_MAGIC; v4.version = 4U; v4.sound = 1U; v4.seen_help = 1U; v4.total = 21U; v4.salt = 5U; v4.kept = 4U; v4.kept_head = 4U;
          v4.beasts[0] = (sm_old_beast_t){SM_INKLET, 3U, 1U, "BOB", 20U}; v4.beasts[1] = (sm_old_beast_t){SM_INKLET, 9U, 2U, "", 33U}; v4.beasts[2] = (sm_old_beast_t){SM_ROUTLET, 1U, 3U, "", 8U}; v4.beasts[3] = (sm_old_beast_t){SM_INKLET, 4U, 4U, "", 12U};
          v4.count[SM_INKLET] = 15U; v4.count[SM_ROUTLET] = 5U; v4.count[SM_FLIPPO] = 1U; v4.buddy = 3U; v4.buddy_steps = 640U; v4.steps = 5000U; v4.places[2].id = 88U; v4.places[2].caught = 3U; v4.places[2].rest_until = 24U;
          v4.check = sm_hash((const uint8_t *)&v4, (int)((const uint8_t *)&v4.check - (const uint8_t *)&v4), 0x5EEDU);
          expect(sizeof v4 == 3876U, "the 0.6.1 save's size"); static sm_save_t o; expect(sm_save_load(&v4, sizeof v4, &o), "a 0.6.1 save loads");
          const sm_beast_t *i = &o.slots[SM_INKLET], *rt = &o.slots[SM_ROUTLET], *f = &o.slots[SM_FLIPPO];
          expect((i->level & 63U) == 33U && i->look == 9U && strcmp(i->nick, "BOB") == 0 && stage_of(i) == 3U && i->value == 33U && i->pts[0] == SM_PTS_UNKNOWN, "the best printer, its friend's name, mega");
          expect(stage_of(rt) == 2U && o.grow_at == 0U, "a big router"); expect(f->no != 0U && f->level == 15U, "a kind whose page had gone still has its slot"); expect(o.slots[SM_NETTLE].no == 0U && o.total == 21U && o.places[2].caught == 3U && o.seen_help == 0U, "nothing extra, places kept, the new help shows once"); }
        /* a 0.7.1 save: same length, steps where the spare bytes are now */
        { static sm_save_t v5, o; v5 = keep; memset(v5.slots, 0, sizeof v5.slots); v5.version = 5U; v5.total = 40U; v5.grow_at = 4242U; v5.lights = 3U; const uint32_t st[3] = {4999U, 5000U, 16000U};
          for (int k = 0; k < 3; ++k) { sm_beast_t *b = &v5.slots[k]; b->type = (uint8_t)k; b->no = 7U; b->value = 22U; b->level = (uint8_t)(0x80U | 35U); b->pts[0] = 4U; strcpy(b->nick, "SAM"); ((uint8_t *)b)[20] = 99U; memcpy((uint8_t *)b + 24, &st[k], 4U); }
          sm_save_seal(&v5); expect(sizeof v5 == 5592U, "the 0.7.1 save's size"); expect(sm_save_load(&v5, sizeof v5, &o) && o.version == SM_VERSION && o.grow_at == 0U && o.total == 40U, "a 0.7.1 save loads");
          for (int k = 0; k < 3; ++k) { const sm_beast_t *b = &o.slots[k]; expect(b->grown == (uint8_t)k && b->value == 22U && b->level == (0x80U | 22U) && b->pts[0] == 4U && strcmp(b->nick, "SAM") == 0 && beast_radio(b) == SM_RADIO_BLE, "sizes, values, names and radios carry over"); }
          v5.total++; expect(!sm_save_load(&v5, sizeof v5, &o), "a changed 0.7.1 save is caught"); }
        /* a first-timer: any gadget will do, a miss is soon followed by another, and a waiting buddy comes to meet you */
        { static sm_game_t q; sm_init(&q, NULL, 9U, 1000U); q.save.seen_help = 1U; go(&q, SC_RADAR); uint32_t id = 4000U; while (holds_beast(&q, id, SM_ROUTLET)) id++;
          const int edge = s_types[SM_ROUTLET].catch_rssi - 7; sm_sighting_t a = {id, SM_ROUTLET, SM_RADIO_WIFI, 1, (int8_t)edge}; uint32_t t = 1000U; q.next_ms = t; while (!target_ok(&q) && t < 9000U) { t += 100U; sm_sight(&q, &a); sm_tick(&q, t); q.tone_count = 0; }
          expect(target_ok(&q), "a first-timer can catch from any gadget"); expect(target_heat(&q) < 1.0f, "not close enough at first"); const uint32_t t0 = t; while (target_ok(&q) && target_heat(&q) < 1.0f && t < t0 + 115000U) { t += 100U; sm_sight(&q, &a); sm_tick(&q, t); q.tone_count = 0; }
          printf("from the sidewalk, 7 dB short: ready after %u s of 120\n", (t - t0) / 1000U); expect(target_ok(&q) && target_heat(&q) >= 1.0f && t - t0 > 45000U, "it comes to meet you, in its own time");
          while (target_ok(&q)) { t += 100U; sm_sight(&q, &a); sm_tick(&q, t); q.tone_count = 0; } expect(q.next_ms - t <= 40000U, "then another soon"); q.save.total = 3U; go(&q, SC_RADAR); q.spot[0].retry_ms = t; q.next_ms = t; for (int i = 0; i < 100; ++i) { t += 100U; sm_sight(&q, &a); sm_tick(&q, t); q.tone_count = 0; } expect(!target_ok(&q), "after 3 catches the 1 in 4 rule is back"); }
        /* every compare and confirm screen fits, for every kind */
        for (int t = 0; t < SM_TYPES; ++t) { sm_beast_t *b = &G.save.slots[t]; b->grown = (uint8_t)(t % 3); b->level = 50U; b->value = 50U; b->pts[0] = b->pts[1] = b->pts[2] = (uint8_t)((t & 1) ? 10U : SM_PTS_UNKNOWN); memset(b->nick, (t & 2) ? 'W' : 0, SM_NICK); G.fresh = *b; G.fresh.pts[0] = 3U; G.fresh.value = 9U; G.enc_new_type = false; G.swap_sel = (uint8_t)(t & 1); go(&G, SC_SWAP); tick(50, "all compare"); go(&G, SC_SURE); tick(50, "all sure"); G.fresh.no = 1U; for (int pg = 0; pg < 2; ++pg) { go(&G, SC_LEARN); G.learn_slot = POS_FRESH; G.learn_page = pg; tick(50, "all stats"); } }
        G.save = keep; G.fresh.no = 0U; go(&G, SC_RADAR); fx_start(&G, FX_NONE); drop_target(&G); G.msg_until = G.now;
        for (int t = 0; t < SM_TYPES; ++t) if (G.save.slots[t].no == 0U && t < 6) { G.save.slots[t].no = 9U; G.save.slots[t].type = (uint8_t)t; G.save.slots[t].level = 20U; G.save.slots[t].value = 20U; G.save.count[t] = 1U; }
    }
