/* ---- sprites ---- */

enum { SP_NORMAL = 0, SP_SHADOW };

/* how big a buddy has grown, 1 as caught, 2 big, 3 mega */
static uint8_t stage_of(const sm_beast_t *b)
{
    return (b->grown >= 2U) ? 3U : (uint8_t)(b->grown + 1U);
}

/* animation: 0, 1, 0, 2 at about 4 frames a second, each creature a little out of step */
static int anim_frame(const sm_game_t *g, uint8_t type, int speed_ms)
{
    static const uint8_t seq[4] = {0U, 1U, 0U, 2U};
    return seq[((g->now / (uint32_t)speed_ms) + type) & 3U];
}

/* Every catch looks a little different. The look byte comes from the device's hashed id:
   bits 0-2 the pattern on its body, bits 3-5 nothing, bit 6 which way it faces. */
enum { PAT_NONE = 0, PAT_SPOTS, PAT_STRIPES, PAT_SLANTS, PAT_SPECKLES, PAT_ZIGZAG, PAT_DOTS, PAT_PLAIN2 };

static uint8_t look_of(uint32_t id)
{
    uint32_t h = id * 0x9E3779B1U;
    h ^= h >> 15;
    h *= 0x85EBCA77U;
    h ^= h >> 13;
    return (uint8_t)((h >> 8) & 0x7FU);
}

static bool pattern_on(uint8_t pat, int x, int y)
{
    /* only soft patterns: lines across a body made the small sprites hard to read */
    switch (pat)
    {
        case PAT_SPOTS: return (((x + (((y / 6) & 1) * 4)) % 8) < 2) && ((y % 6) < 2);
        case PAT_SPECKLES:
        {
            uint32_t h = (uint32_t)(x * 73856093) ^ (uint32_t)(y * 19349663);
            h ^= h >> 13;
            h *= 0x5BD1E995U;
            return ((h >> 7) % 9U) == 0U;
        }
        case PAT_DOTS: return ((x % 4) == 1) && ((y % 4) == 1);
        default: return false;
    }
}

/* Unpacks one frame of the packed art into two 32-row bitmaps: the lines and the filled outline.
   The last frame unpacked is kept, so drawing the same frame again costs nothing. */
static uint32_t s_spr_bits[32];
static uint32_t s_spr_shape[32];
static int s_spr_key = -1;

static void spr_unpack_(uint16_t off, uint8_t *px, bool delta)
{
    int i = 0;
    uint32_t p = off;
    while ((i < 1024) && (p < (uint32_t)sizeof(sm_spr_data)))
    {
        const uint8_t b = sm_spr_data[p];
        ++p;
        const uint8_t v = (uint8_t)(b >> 6);
        int len = (int)(b & 63U) + 1;
        while ((len > 0) && (i < 1024))
        {
            px[i] = delta ? (uint8_t)((px[i] + v) % 3U) : v;
            ++i;
            --len;
        }
    }
}

static void spr_frame_(uint8_t type, int fr, const uint32_t **bits, const uint32_t **shape)
{
    if ((fr < 0) || (fr > 2))
    {
        fr = 0;
    }
    const int key = ((int)type * 3) + fr;
    if (key != s_spr_key)
    {
        static uint8_t px[1024];
        spr_unpack_(sm_spr_off[type][0], px, false);
        if (fr > 0)
        {
            spr_unpack_(sm_spr_off[type][fr], px, true);
        }
        for (int r = 0; r < 32; ++r)
        {
            uint32_t lb = 0U;
            uint32_t sb = 0U;
            for (int c = 0; c < 32; ++c)
            {
                const uint8_t v = px[(r * 32) + c];
                const uint32_t bit = 1U << (31U - (uint32_t)c);
                if (v == 2U)
                {
                    lb |= bit;
                }
                if (v != 0U)
                {
                    sb |= bit;
                }
            }
            s_spr_bits[r] = lb;
            s_spr_shape[r] = sb;
        }
        s_spr_key = key;
    }
    *bits = s_spr_bits;
    *shape = s_spr_shape;
}

static bool spr_px(const uint32_t *rows, int x, int y)
{
    if ((x < 0) || (x > 31) || (y < 0) || (y > 31))
    {
        return false;
    }
    return ((rows[y] >> (31 - x)) & 1U) != 0U;
}

/* body pixels with plain body two pixels all round them: where the pattern goes, so it never
   crowds an outline, an eye or a mouth */
static bool spr_inside(const uint32_t *bits, const uint32_t *shape, int x, int y)
{
    for (int dy = -2; dy <= 2; ++dy)
    {
        for (int dx = -2; dx <= 2; ++dx)
        {
            if (!spr_px(shape, x + dx, y + dy) || spr_px(bits, x + dx, y + dy))
            {
                return false;
            }
        }
    }
    return true;
}

static void beast_draw(sm_game_t *g, uint8_t type, uint8_t look, int fr, int x, int y, int mode)
{
    if (type >= SM_TYPES)
    {
        return;
    }
    const uint32_t *bits;
    const uint32_t *shape;
    spr_frame_(type, fr, &bits, &shape);
    const bool flip = (look & 0x40U) != 0U;
    const uint8_t pat = (uint8_t)(look & 7U);
    for (int r = 0; r < 32; ++r)
    {
        for (int c = 0; c < 32; ++c)
        {
            const int sc = flip ? (31 - c) : c;
            if (!spr_px(shape, sc, r))
            {
                continue;
            }
            const bool edge = spr_px(bits, sc, r);
            int col;
            if (mode == SP_SHADOW)
            {
                /* a mystery shape: its lines solid, its inside lightly speckled */
                col = (edge || (((r * 3 + c) & 3) == 0)) ? C_WHITE : C_BLACK;
            }
            else if (edge)
            {
                col = C_WHITE;
            }
            else
            {
                col = (pattern_on(pat, sc, r) && spr_inside(bits, shape, sc, r)) ? C_WHITE : C_BLACK;
            }
            px(g, x + c, y + r, col);
        }
    }

}

/* a sparkle: a small plus */
static bool lit_at(const sm_game_t *g, int x, int y)
{
    if ((x < 0) || (x >= SM_W) || (y < 0) || (y >= SM_H))
    {
        return false;
    }
    return ((g->fb[(y >> 3) * SM_W + x] >> (y & 7)) & 1U) != 0U;
}

/* a sparkle only shows where it has a clear pixel all round it, and keeps off the frame's gap */
static void sparkle(sm_game_t *g, int x, int y, bool big)
{
    const int r = big ? 2 : 1;
    if ((x - r < 2) || (x + r > SM_W - 3) || (y - r < 2) || (y + r > SM_H - 3))
    {
        return;
    }
    for (int dy = -r - 1; dy <= r + 1; ++dy)
    {
        for (int dx = -r - 1; dx <= r + 1; ++dx)
        {
            if (lit_at(g, x + dx, y + dy))
            {
                return;
            }
        }
    }
    px(g, x, y, C_WHITE);
    px(g, x - 1, y, C_WHITE);
    px(g, x + 1, y, C_WHITE);
    px(g, x, y - 1, C_WHITE);
    px(g, x, y + 1, C_WHITE);
    if (big)
    {
        px(g, x - 2, y, C_WHITE);
        px(g, x + 2, y, C_WHITE);
        px(g, x, y - 2, C_WHITE);
        px(g, x, y + 2, C_WHITE);
    }
}

/* A grown buddy reaches a pixel past its 32x32 box. Big: a second line all round the outside, so it
   looks bold. Mega: lit up, its body solid white with dark lines, and a white edge round it. */
#define GR_M (2)                    /* spare pixels round the box */
#define GR_N (32 + 2 * GR_M)
static void grown_draw(sm_game_t *g, uint8_t type, uint8_t look, int fr, int x, int y, bool mega)
{
    static uint8_t out[GR_N][GR_N]; /* 1 = outside the buddy (not a gap inside it) */
    static int out_key = -1;
    const uint32_t *bits;
    const uint32_t *shape;
    spr_frame_(type, fr, &bits, &shape);
    const int key = ((int)type * 3) + fr;
    if (key != out_key)
    {
        /* spreads in from the edge until nothing changes */
        for (int r = 0; r < GR_N; ++r)
        {
            for (int c = 0; c < GR_N; ++c)
            {
                out[r][c] = ((r == 0) || (c == 0) || (r == GR_N - 1) || (c == GR_N - 1)) ? 1U : 0U;
            }
        }
        for (bool more = true; more;)
        {
            more = false;
            for (int pass = 0; pass < 2; ++pass)   /* down and right, then up and left */
            {
                for (int i = 0; i < GR_N * GR_N; ++i)
                {
                    const int k = (pass == 0) ? i : (GR_N * GR_N - 1 - i);
                    const int r = k / GR_N;
                    const int c = k % GR_N;
                    if ((out[r][c] != 0U) || spr_px(shape, c - GR_M, r - GR_M))
                    {
                        continue;
                    }
                    if ((out[r - 1][c] | out[r + 1][c] | out[r][c - 1] | out[r][c + 1]) != 0U)
                    {
                        out[r][c] = 1U;
                        more = true;
                    }
                }
            }
        }
        out_key = key;
    }
    const bool flip = (look & 0x40U) != 0U;
    if (!mega)
    {
        beast_draw(g, type, look, fr, x, y, SP_NORMAL);
    }
    for (int r = -1; r < 33; ++r)
    {
        for (int c = -1; c < 33; ++c)
        {
            const int sc = flip ? (31 - c) : c;
            bool on;
            if (mega)
            {
                on = false;
                for (int k = 0; (k < 9) && !on; ++k)
                {
                    on = spr_px(shape, sc + (k % 3) - 1, r + (k / 3) - 1);
                }
                on = on && !spr_px(bits, sc, r);
            }
            else
            {
                on = (out[r + GR_M][sc + GR_M] != 0U) &&
                     (spr_px(shape, sc + 1, r) || spr_px(shape, sc - 1, r) || spr_px(shape, sc, r + 1) || spr_px(shape, sc, r - 1));
            }
            if (on)
            {
                px(g, x + c, y + r, C_WHITE);
            }
        }
    }
}

/* a buddy at its size: 1 as caught, 2 big, 3 mega. Mega ones sparkle.
   rx: how far the sparkles reach out sideways from its middle */
static void creature_rx(sm_game_t *g, uint8_t type, uint8_t look, int x, int y, uint8_t stage, bool known, int rx)
{
    const int fr = anim_frame(g, type, 260);
    if (!known || (stage < 2U) || (type >= SM_TYPES))
    {
        beast_draw(g, type, look, fr, x, y, known ? SP_NORMAL : SP_SHADOW);
        return;
    }
    grown_draw(g, type, look, fr, x, y, stage >= 3U);
    if (stage < 3U)
    {
        return;
    }
    const int a = (int)((g->now / 90U) & 63U);
    const int ry = (rx < 20) ? 15 : 17;   /* with words close by, they stay off the line below too */
    for (int k = 0; k < 4; ++k)
    {
        const int aa = a + k * 16;
        sparkle(g, x + 16 + (sm_cos(aa) * rx) / 127, y + 16 + (sm_sin(aa) * ry) / 127, (k & 1) == 0);
    }
}

static void creature(sm_game_t *g, uint8_t type, uint8_t look, int x, int y, uint8_t stage, bool known)
{
    creature_rx(g, type, look, x, y, stage, known, 22);
}

