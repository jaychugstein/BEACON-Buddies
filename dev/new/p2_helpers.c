
/* ------------------------------------------------------------------ */
/* little helpers (no C library)                                       */
/* ------------------------------------------------------------------ */

static void sm_zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
    {
        *b++ = 0U;
    }
}

static void sm_copy(void *d, const void *s, uint32_t n)
{
    uint8_t *o = (uint8_t *)d;
    const uint8_t *i = (const uint8_t *)s;
    while (n--)
    {
        *o++ = *i++;
    }
}

static int sm_len(const char *s)
{
    int n = 0;
    while (s[n] != '\0')
    {
        n++;
    }
    return n;
}

/* appends text to a buffer of size cap; returns the new length */
static int sm_cat(char *buf, int cap, int at, const char *s)
{
    while ((*s != '\0') && (at < cap - 1))
    {
        buf[at++] = *s++;
    }
    buf[at] = '\0';
    return at;
}

static int sm_cat_int(char *buf, int cap, int at, int v)
{
    char t[12];
    int n = 0;
    bool neg = v < 0;
    unsigned u = neg ? (unsigned)(-v) : (unsigned)v;
    do
    {
        t[n++] = (char)('0' + (u % 10U));
        u /= 10U;
    } while ((u > 0U) && (n < 11));
    if (neg && (at < cap - 1))
    {
        buf[at++] = '-';
    }
    while ((n > 0) && (at < cap - 1))
    {
        buf[at++] = t[--n];
    }
    buf[at] = '\0';
    return at;
}

static float sm_clampf(float v, float lo, float hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

uint32_t sm_hash(const uint8_t *data, int len, uint32_t salt)
{
    uint32_t h = 2166136261U ^ salt;
    for (int i = 0; i < len; ++i)
    {
        h = (h ^ data[i]) * 16777619U;
    }
    return (h == 0U) ? 1U : h;
}

/* sine of a = 0..63 (one turn), times 127 */
static const int8_t s_sin64[64] = {
    0, 12, 25, 37, 49, 60, 71, 81, 90, 98, 106, 112, 117, 122, 125, 126,
    127, 126, 125, 122, 117, 112, 106, 98, 90, 81, 71, 60, 49, 37, 25, 12,
    0, -12, -25, -37, -49, -60, -71, -81, -90, -98, -106, -112, -117, -122, -125, -126,
    -127, -126, -125, -122, -117, -112, -106, -98, -90, -81, -71, -60, -49, -37, -25, -12};
static int sm_sin(int a) { return s_sin64[a & 63]; }
static int sm_cos(int a) { return s_sin64[(a + 16) & 63]; }

const char *sm_type_name(uint8_t type)
{
    return (type < SM_TYPES) ? s_types[type].name : "?";
}

/* ------------------------------------------------------------------ */
/* drawing                                                             */
/* ------------------------------------------------------------------ */

enum { C_BLACK = 0, C_WHITE = 1, C_INVERT = 2 };

/* while a ring is drawn round a beast, it stays a pixel away from what was there before it */
static uint8_t s_under[SM_W * SM_H / 8];
static bool s_apart = false;

static bool lit_under(int x, int y)
{
    if ((x < 0) || (x >= SM_W) || (y < 0) || (y >= SM_H))
    {
        return false;
    }
    return ((s_under[(y >> 3) * SM_W + x] >> (y & 7)) & 1U) != 0U;
}

static bool near_under(int x, int y)
{
    for (int dy = -1; dy <= 1; ++dy)
    {
        for (int dx = -1; dx <= 1; ++dx)
        {
            if (lit_under(x + dx, y + dy))
            {
                return true;
            }
        }
    }
    return false;
}

static void apart_begin(const sm_game_t *g)
{
    sm_copy(s_under, g->fb, sizeof(s_under));
    s_apart = true;
}

static void apart_end(void)
{
    s_apart = false;
}

static void px(sm_game_t *g, int x, int y, int c)
{
    if ((x < 0) || (x >= SM_W) || (y < 0) || (y >= SM_H))
    {
        return;
    }
    if (s_apart && (c == C_WHITE) && near_under(x, y))
    {
        return;
    }
    uint8_t *b = &g->fb[(y >> 3) * SM_W + x];
    const uint8_t bit = (uint8_t)(1U << (y & 7));
    if (c == C_WHITE)
    {
        *b |= bit;
    }
    else if (c == C_BLACK)
    {
        *b &= (uint8_t)~bit;
    }
    else
    {
        *b ^= bit;
    }
}

static void hline(sm_game_t *g, int x, int y, int w, int c)
{
    for (int i = 0; i < w; ++i)
    {
        px(g, x + i, y, c);
    }
}

static void vline(sm_game_t *g, int x, int y, int h, int c)
{
    for (int i = 0; i < h; ++i)
    {
        px(g, x, y + i, c);
    }
}

static void rect(sm_game_t *g, int x, int y, int w, int h, int c)
{
    hline(g, x, y, w, c);
    hline(g, x, y + h - 1, w, c);
    vline(g, x, y + 1, h - 2, c);
    vline(g, x + w - 1, y + 1, h - 2, c);
}

static void fill(sm_game_t *g, int x, int y, int w, int h, int c)
{
    for (int j = 0; j < h; ++j)
    {
        hline(g, x, y + j, w, c);
    }
}


/* a circle; dotted draws every other point */
static void circle(sm_game_t *g, int cx, int cy, int r, int c, bool dotted)
{
    int x = r, y = 0, err = 1 - r, n = 0;
    while (x >= y)
    {
        if (!dotted || ((n++ & 1) == 0))
        {
            px(g, cx + x, cy + y, c);
            px(g, cx - x, cy + y, c);
            px(g, cx + x, cy - y, c);
            px(g, cx - x, cy - y, c);
            px(g, cx + y, cy + x, c);
            px(g, cx - y, cy + x, c);
            px(g, cx + y, cy - x, c);
            px(g, cx - y, cy - x, c);
        }
        y++;
        if (err < 0)
        {
            err += 2 * y + 1;
        }
        else
        {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

/* the frame every screen sits in (nothing else comes within a pixel of it) */
static void frame_border(sm_game_t *g)
{
    rect(g, 0, 0, SM_W, SM_H, C_WHITE);
}

/* ---- text ---- */

enum { F_SMALL = 0, F_BIG = 1, F_HUGE = 2 };

static int glyph_w(char ch, int font)
{
    const uint8_t c = (uint8_t)ch;
    if (font == F_SMALL)
    {
        return ((c >= 32U) && (c < 128U)) ? sm_font_small[c - 32U][0] : 3;
    }
    return (font == F_HUGE) ? 10 : 5;
}

static int text_w(const char *s, int font)
{
    int w = 0;
    for (; *s != '\0'; ++s)
    {
        w += glyph_w(*s, font) + ((font == F_HUGE) ? 2 : 1);
    }
    return (w > 0) ? (w - ((font == F_HUGE) ? 2 : 1)) : 0;
}

static int text(sm_game_t *g, int x, int y, const char *s, int font, int c)
{
    const int x0 = x;
    for (; *s != '\0'; ++s)
    {
        uint8_t ch = (uint8_t)*s;
        if (font == F_SMALL)
        {
            if ((ch < 32U) || (ch >= 128U))
            {
                ch = '?';
            }
            const uint8_t *gl = sm_font_small[ch - 32U];
            const int w = gl[0];
            for (int r = 0; r < 5; ++r)
            {
                for (int col = 0; col < w; ++col)
                {
                    if ((gl[1 + r] & (0x10U >> col)) != 0U)
                    {
                        px(g, x + col, y + r, c);
                    }
                }
            }
            x += w + 1;
        }
        else
        {
            if ((ch >= 'a') && (ch <= 'z'))
            {
                ch = (uint8_t)(ch - 32U);
            }
            if ((ch < 32U) || (ch > 90U))
            {
                ch = '?';
            }
            const uint8_t *gl = sm_font_big[ch - 32U];
            const int sc = (font == F_HUGE) ? 2 : 1;
            for (int col = 0; col < 5; ++col)
            {
                for (int r = 0; r < 7; ++r)
                {
                    if ((gl[col] & (1U << r)) != 0U)
                    {
                        if (sc == 1)
                        {
                            px(g, x + col, y + r, c);
                        }
                        else
                        {
                            fill(g, x + col * 2, y + r * 2, 2, 2, c);
                        }
                    }
                }
            }
            x += 5 * sc + sc;
        }
    }
    return x - x0;
}

static void text_c(sm_game_t *g, int cx, int y, const char *s, int font, int c)
{
    (void)text(g, cx - text_w(s, font) / 2, y, s, font, c);
}

/* word-wraps small text into lines at most w wide; returns the y after the last line */
/* word-wraps small text into lines w wide; with draw false it only measures. Returns the y
   after the last line */
static int wrap_core(sm_game_t *g, int x, int y, int w, const char *s, int c, bool draw)
{
    char line_buf[40];
    line_buf[0] = '\0';   /* start empty: stack leftovers showed up as stray words */
    int n = 0;
    const char *p = s;
    while (*p != '\0')
    {
        /* next word */
        const char *q = p;
        while ((*q != '\0') && (*q != ' '))
        {
            q++;
        }
        char word[32];
        int wl = 0;
        for (const char *k = p; (k < q) && (wl < 31); ++k)
        {
            word[wl++] = *k;
        }
        word[wl] = '\0';
        char trial[40];
        int tl = 0;
        trial[0] = '\0';
        tl = sm_cat(trial, 40, tl, line_buf);
        if (n > 0)
        {
            tl = sm_cat(trial, 40, tl, " ");
        }
        (void)sm_cat(trial, 40, tl, word);
        if ((n > 0) && (text_w(trial, F_SMALL) > w))
        {
            if (draw)
            {
                (void)text(g, x, y, line_buf, F_SMALL, c);
            }
            y += 7;
            n = sm_cat(line_buf, 40, 0, word);
        }
        else
        {
            n = sm_cat(line_buf, 40, 0, trial);
        }
        p = (*q == ' ') ? q + 1 : q;
        if (n == 0)
        {
            line_buf[0] = '\0';
        }
    }
    if (n > 0)
    {
        if (draw)
            {
                (void)text(g, x, y, line_buf, F_SMALL, c);
            }
        y += 7;
    }
    return y;
}


static int text_wrap(sm_game_t *g, int x, int y, int w, const char *s, int c)
{
    return wrap_core(g, x, y, w, s, c, true);
}

/* word-wrapped small text, centred up and down between rows top and bottom */
static void text_wrap_mid(sm_game_t *g, int x, int top, int bottom, int w, const char *s, int c)
{
    const int h = wrap_core(g, x, 0, w, s, c, false) - 2;   /* 7 a line, less the gap under the last */
    const int y = top + ((bottom - top + 1) - h) / 2;
    (void)text_wrap(g, x, (y > top) ? y : top, w, s, c);
}

