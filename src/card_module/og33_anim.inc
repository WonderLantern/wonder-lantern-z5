/* D33: the shelved start-up animation (green rain, "WonderLantern" lights up; custom_disp/boot_anim.h) when the menu comes to our
 * tab. Drawn by the module task, one frame per 50 ms tick, straight into the monitor's display planes over the page beside the tab
 * bar; the menu's own picture is not touched. Our pixels carry alpha 0xFD: whatever the menu draws meanwhile stays, and at the end
 * only our pixels get their saved contents back. Any key or dial ends it at once. */
#define OG33_X   68u                        /* right of the tab bar and its strip */
#define OG33_W   652u
#define OG33_AW  0xFDFDFDFDu
#define OG33_MS  5000u
#define OG33_YC(y, cb, cr) ((u32)(y) | (u32)(y) << 8 | (u32)(cb) << 16 | (u32)(cr) << 24)
typedef struct {
    u32 state, in, due, start, frame, prng, save, alpha, color, sw[4], shown, refused, worst, flips, ended, first;
    u16 enc[6];
    signed short y[80];
    u8 len[80], spd[80], acc[80], seed[80], font[300];      /* 42 glyphs of 5 columns, then the 9 x 10 byte logo */
    u8 cell[3200];                          /* what stands in each cell, colour << 5 | glyph: only changes are drawn; 0 = empty */
    u32 stepped, tint[8], once;             /* D34: played since power-up or wake-up */
} og33_anim;

IMG_FN static u32 og33_rng(og33_anim *a)
{
    u32 x = a->prng ? a->prng : 0x5A351501u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return a->prng = x;
}

IMG_FN static u32 og33_keys(og33_anim *a, u32 take)          /* 1 = something is pressed or turned since take */
{
    u32 p = FW(read_fn, VUI_SW_SNAPSHOT)(0u), i, hit = 0u;
    if (p < RAM_LO || p >= RAM_HI - 0x9Cu || (p & 3u)) return 0u;
    for (i = 0u; i < 4u; i++) {
        u32 v = *(volatile u32 *)(p + 4u + 0x14u * i);
        if (take) a->sw[i] = v; else hit |= v & ~a->sw[i];
    }
    for (i = 0u; i < 6u; i++) {
        u16 v = *(volatile u16 *)(p + 0x64u + 8u * i);
        if (take) a->enc[i] = v; else hit |= v ^ a->enc[i];
    }
    return hit != 0u;
}

IMG_FN static u32 og33_planes(cm_t *c, pb_geom *g)
{
    u32 sel;
    if (!pb_geometry(c, g) || g->w != 720u) return 0u;
    sel = PB_R(0x2214);
    g->alpha = PB_R(0x24C0); g->color = PB_R(0x2440u + 4u * ((sel >> 8) & 3u));
    g->rot = 0u; g->x0 = 0u; g->y0 = 0u; g->bw = 720u; g->bh = 480u; g->lw = 720u; g->lh = 480u;
    if (!g->alpha || !g->color || ((g->alpha | g->color) & 31u)) return 0u;
    return pb_plane_ok(g, g->alpha, g->as) && pb_plane_ok(g, g->color, g->cs);
}

IMG_FN static void og33_flush(u32 alpha, u32 color)
{
    u32 y, p;
    for (y = 0u; y < 480u; y++) {
        for (p = (color + y * 1440u + OG33_X * 2u) & ~31u; p < color + y * 1440u + 1440u; p += 32u) PB_CLEAN_LINE(p);
        for (p = (alpha + y * 720u + OG33_X) & ~31u; p < alpha + y * 720u + 720u; p += 32u) PB_CLEAN_LINE(p);
    }
    PB_DSB();
}

/* four pixels at a time; save = colour words first, then alpha */
IMG_FN static void og33_back(og33_anim *a)
{
    u32 x, y;
    u32 *sc = (u32 *)a->save, *sa = (u32 *)(a->save + OG33_W * 480u * 2u);
    if (!a->save) return;
    for (y = 0u; y < 480u; y++) {
        volatile u32 *cp = (volatile u32 *)(a->color + y * 1440u + OG33_X * 2u), *ap = (volatile u32 *)(a->alpha + y * 720u + OG33_X);
        for (x = 0u; x < OG33_W / 4u; x++) if (ap[x] == OG33_AW) {
            cp[2u * x] = sc[(y * OG33_W / 4u + x) * 2u]; cp[2u * x + 1u] = sc[(y * OG33_W / 4u + x) * 2u + 1u];
            ap[x] = sa[y * OG33_W / 4u + x];
        }
    }
    og33_flush(a->alpha, a->color);
    FW(free_fn, FW_FREE)((void *)a->save);
    a->save = 0u;
}

IMG_FN static u32 og33_take(cm_t *c, og33_anim *a)
{
    pb_geom g;
    u32 x, y, *sc, *sa;
    if (!og33_planes(c, &g)) return 0u;
    a->save = (u32)FW(alloc_fn, FW_ALLOC)(OG33_W * 480u * 3u, 0);
    if (a->save < RAM_LO || a->save >= RAM_HI) { a->save = 0u; return 0u; }
    a->alpha = g.alpha; a->color = g.color;
    for (x = 0u; x < 3200u; x++) a->cell[x] = 0u;
    a->tint[1] = OG33_YC(0x45u, 0x76u, 0x5Eu); a->tint[2] = OG33_YC(0x79u, 0x67u, 0x40u); a->tint[3] = OG33_YC(0xA7u, 0x62u, 0x33u);
    a->tint[4] = a->tint[7] = OG33_YC(0xE1u, 0x7Au, 0x74u); a->tint[5] = OG33_YC(0xE0u, 0x7Au, 0x73u); a->tint[6] = OG33_YC(0xC4u, 0x6Du, 0x52u);
    sc = (u32 *)a->save; sa = (u32 *)(a->save + OG33_W * 480u * 2u);
    for (y = 0u; y < 480u; y++) {
        volatile u32 *cp = (volatile u32 *)(a->color + y * 1440u + OG33_X * 2u), *ap = (volatile u32 *)(a->alpha + y * 720u + OG33_X);
        for (x = 0u; x < OG33_W / 4u; x++) {
            *sc++ = cp[2u * x]; *sc++ = cp[2u * x + 1u]; *sa++ = ap[x];
            cp[2u * x] = cp[2u * x + 1u] = OG33_YC(0x20u, 0x82u, 0x76u);
            ap[x] = OG33_AW;
        }
    }
    return 1u;
}

IMG_FN static u32 og33_logo(const og33_anim *a, u32 col, u32 row)
{
    u32 l = col - 1u;
    if (col < 1u || col >= 78u || row < 15u || row >= 24u) return 0u;
    return (a->font[210u + (row - 15u) * 10u + (l >> 3)] >> (l & 7u)) & 1u;
}

/* one cell of 8 x 12: a 5 x 7 glyph in fg on bg; two words per 4 pixels, chroma of the pair from the glyph colour */
IMG_FN static void og33_cell(og33_anim *a, u32 col, u32 row, u32 glyph, u32 fg, u32 bg, u32 block)
{
    const u8 *f = a->font + glyph * 5u;
    u32 y, x;
    for (y = 0u; y < 12u; y++) {
        u32 at = (row * 12u + y) * 720u + 72u + col * 8u, bits = 0u;
        volatile u32 *cp = (volatile u32 *)(a->color + at * 2u), *ap = (volatile u32 *)(a->alpha + at);
        if (y >= 2u && y < 9u) for (x = 0u; x < 5u; x++) bits |= ((u32)f[x] >> (y - 2u) & 1u) << (x + 1u);
        for (x = 0u; x < 4u; x++) {
            u32 p = bits >> (2u * x) & 3u, back = block && y < 11u ? bg : OG33_YC(0x20u, 0x82u, 0x76u), v = back;
            if (ap[x >> 1] != OG33_AW) continue;                    /* the menu has drawn here */
            if (p) v = (block ? back & 0xFFFF0000u : fg & 0xFFFF0000u) | (p & 1u ? fg & 0xFFu : back & 0xFFu) | (p & 2u ? fg & 0xFF00u : back & 0xFF00u);
            cp[x] = v;
        }
    }
}

IMG_FN static void og33_frame(og33_anim *a)
{
    u32 k, r, n, f, now = *(volatile u32 *)CM_MS_CLOCK;
    for (n = 0u; n < 4u && (!a->frame || now - a->stepped >= 45u); n++) {       /* the rain falls by the clock */
        a->stepped = a->frame ? a->stepped + 45u : now;
        a->frame++;
        for (k = 0u; k < 80u; k++) {
            if (++a->acc[k] < a->spd[k]) continue;
            a->acc[k] = 0u;
            if (++a->y[k] - (s32_v)a->len[k] > 42) {
                u32 x = og33_rng(a);
                a->y[k] = (signed short)-(s32_v)(x & 15u); a->len[k] = (u8)(10u + (x >> 4 & 15u)); a->seed[k] = (u8)(x >> 16);
            }
        }
    }
    if (n == 4u) a->stepped = now;
    f = a->frame;
    for (k = 0u; k < 80u; k++) {
        s32_v head = a->y[k], len = a->len[k];
        for (r = 0u; r < 40u; r++) {
            s32_v d = head - (s32_v)r;
            u32 col = 0u, what;
            /* colours: 1 dim 2 middle 3 bright 4 head of a stream; letters: 5 lit 6 glint 7 just reached */
            if (og33_logo(a, k, r) && (d >= 0 || f > 16u)) col = d >= 0 && d <= 2 ? 7u : ((f + k + r) & 3u) ? 5u : 6u;
            else if (r >= 14u && r <= 24u) { if (d >= 0 && d <= len && ((k + r) & 1u)) col = 1u; }
            else if (d == 0) col = 4u;
            else if (d > 0 && d <= 3) col = 3u;
            else if (d > 3 && d <= 10 && d <= len) col = 2u;
            else if (d > 10 && d <= len) col = 1u;
            what = col ? col << 5 | ((a->seed[k] + r * 7u + ((f >> 1) & 31u)) & 31u) : 0u;
            if (a->cell[r * 80u + k] == what) continue;
            a->cell[r * 80u + k] = (u8)what;
            if (col >= 5u) og33_cell(a, k, r, what & 31u, OG33_YC(0x43u, 0x7Au, 0x73u), a->tint[col], 1u);
            else og33_cell(a, k, r, col ? what & 31u : 41u, a->tint[col], 0u, 0u);       /* 41 = blank */
        }
    }
    og33_flush(a->alpha, a->color);
}

/* module task, every 50 ms */
IMG_FN static void og33_anim_tick(cm_t *c)
{
    ogm_t *m = ogm_get();
    og32_t *t = og32_get();
    og33_anim *a = t ? (og33_anim *)t->anim : 0;
    u32 now = *(volatile u32 *)CM_MS_CLOCK, in, k;
    if (!a || !m) return;
    in = t->on && *(volatile u8 *)VUI_APP == 1u && *(volatile u16 *)(PAGE_PARENT + 0x16u) + *(volatile u16 *)(PAGE_PARENT + 0x18u) == 7u;
    if (a->state == 2u) {
        pb_geom g;
        u32 stay = in && now - a->start < OG33_MS && !og33_keys(a, 0u) && og33_planes(c, &g);
        if (stay && (g.alpha != a->alpha || g.color != a->color)) {  /* the monitor shows the other buffer now: move over */
            a->flips++;
            og33_back(a);
            stay = og33_take(c, a);
        }
        if (stay) { og33_frame(a); k = *(volatile u32 *)CM_MS_CLOCK - now; if (k > a->worst) a->worst = k; }
        else {                                                      /* ended: ms shown, bit 31 a key, bit 30 left, bit 29 no plane */
            a->ended = (now - a->start) | (og33_keys(a, 0u) ? 0x80000000u : 0u) | (in ? 0u : 0x40000000u) | (og33_planes(c, &g) ? 0u : 0x20000000u);
            og33_back(a); a->state = 0u;
        }
    } else if (in && !a->in) {
        a->state = m->anim_off || a->once ? 0u : 1u; a->due = now + 150u;      /* the page itself first */
    } else if (!in) a->state = 0u;
    else if (a->state == 1u && (s32_v)(now - a->due) >= 0) {
        a->state = 0u;
        if (FW(u32 (*)(void), 0x10451F3Eu)() != PAGE0 && og33_take(c, a)) {
            a->prng = now ^ 0xA5C35A19u; a->frame = 0u;
            for (k = 0u; k < 80u; k++) {
                u32 x = og33_rng(a);
                a->y[k] = (signed short)((s32_v)(x & 31u) - 4); a->len[k] = (u8)(10u + (x >> 5 & 15u));
                a->spd[k] = 1u; a->acc[k] = 0u; a->seed[k] = (u8)(x >> 16);
            }
            og33_keys(a, 1u);
            a->start = *(volatile u32 *)CM_MS_CLOCK; a->state = 2u; a->shown++; a->once = 1u;
            og33_frame(a);
            a->first = *(volatile u32 *)CM_MS_CLOCK - now;
        } else a->refused++;
    }
    a->in = in;
}
