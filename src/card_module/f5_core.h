/* F5 skin softening core: scheme B of f4_tune_rows.filtered_rows, in place, one face region at a time.
 *
 * 4x4 block means -> `passes` rounds of 4-neighbour edge-preserving smoothing on the small image -> the
 * difference is interpolated back bilinearly, weighted by the feathered ellipse and an edge gate, Y only.
 * Rows are produced top-down and written back over the input; the ring sizes and the order of every row
 * request copy the Python model, whose assertions prove no input row is read after it was overwritten.
 *
 * The image planes are uncached on the camera, so the image is only read as aligned 32-bit words: the
 * region's left edge, width and pitch are multiples of 4 (f5_pick aligns the region). Changed pixels are
 * stored as bytes.
 *
 * The includer defines u8, u16, u32, s16, s32 and F5_FN (function attributes). No runtime division
 * instruction, no tables, no library calls. Scratch: f5_scratch_bytes(w, passes) <= 0x4000 for w <= 1024.
 */
#define F5_BLOCK 4
#define F5_MAX_W 1024u
#define F5_SCRATCH 0x4000u
#define F5_MOD3(j) ((j) - 3u * (((j) * 43691u) >> 17))   /* exact for j < 32768 (checked by the test) */

typedef struct { s32 x0, x1, y0, y1, s, u0, t, v0; } f5_ell;   /* region-local, as f3_model.alpha */

typedef struct {
    volatile u8 *img;
    u32 pitch, w, h, sw, sh, cw, fw, passes, thr, no;
    u8 *orig, *stage[3], *raw, *alpha, *grad;
    s16 *delta;
    s32 otag[9], stag[3][3], dtag[2], rtag[4];
} f5_ctx;

F5_FN u32 f5_scratch_bytes(u32 w, u32 passes)
{
    u32 cw = (((w + 3u) >> 2) + 3u) & ~3u, fw = (w + 3u) & ~3u;
    return (2u * passes + 3u) * cw + passes * 3u * cw + 2u * 2u * cw + 4u * fw + fw + 3u * fw;
}

F5_FN u8 *f5_orig(f5_ctx *c, s32 j)
{
    u32 slot = (u32)j;
    while (slot >= c->no) slot -= c->no;   /* no runtime division: c->no is 5, 7 or 9 */
    u8 *row = c->orig + slot * c->cw;
    if (c->otag[slot] != j) {
        u32 y0 = (u32)j << 2;
        for (u32 bx = 0; bx < c->sw; ++bx) {   /* w is a multiple of 4: one word per block row */
            u32 sum = 0;
            for (u32 dy = 0; dy < 4u; ++dy) {
                u32 yy = y0 + dy < c->h ? y0 + dy : c->h - 1u;
                u32 wd = ((const volatile u32 *)(c->img + yy * c->pitch))[bx];
                sum += (wd & 255u) + ((wd >> 8) & 255u) + ((wd >> 16) & 255u) + (wd >> 24);
            }
            row[bx] = (u8)((sum + 8u) >> 4);
        }
        c->otag[slot] = j;
    }
    return row;
}

F5_FN u8 *f5_stage(f5_ctx *c, u32 s, s32 j);

F5_FN u8 *f5_prev(f5_ctx *c, u32 s, s32 j)
{
    return s ? f5_stage(c, s, j) : f5_orig(c, j);
}

F5_FN u8 *f5_stage(f5_ctx *c, u32 s, s32 j)
{
    u32 slot = F5_MOD3((u32)j);
    u8 *row = c->stage[s - 1u] + slot * c->cw;
    if (c->stag[s - 1u][slot] != j) {
        const u8 *top = f5_prev(c, s - 1u, j > 0 ? j - 1 : 0);
        const u8 *mid = f5_prev(c, s - 1u, j);
        const u8 *bot = f5_prev(c, s - 1u, j + 1 < (s32)c->sh ? j + 1 : (s32)c->sh - 1);
        s32 thr = (s32)c->thr;
        for (u32 x = 0; x < c->sw; ++x) {
            s32 m = mid[x], acc = 0, d;
            s32 l = x ? mid[x - 1u] : mid[0], r = x + 1u < c->sw ? mid[x + 1u] : mid[c->sw - 1u];
            d = top[x] - m; if (d <= thr && d >= -thr) acc += d;
            d = bot[x] - m; if (d <= thr && d >= -thr) acc += d;
            d = l - m;      if (d <= thr && d >= -thr) acc += d;
            d = r - m;      if (d <= thr && d >= -thr) acc += d;
            row[x] = (u8)(acc >= 0 ? m + ((acc + 2) >> 2) : m - ((2 - acc) >> 2));
        }
        c->stag[s - 1u][slot] = j;
    }
    return row;
}

F5_FN s16 *f5_delta(f5_ctx *c, s32 j)
{
    u32 slot = (u32)j & 1u;
    s16 *row = c->delta + slot * c->cw;
    if (c->dtag[slot] != j) {
        const u8 *fin = f5_prev(c, c->passes, j);
        const u8 *org = f5_orig(c, j);
        for (u32 x = 0; x < c->sw; ++x) row[x] = (s16)(fin[x] - org[x]);
        c->dtag[slot] = j;
    }
    return row;
}

F5_FN u8 *f5_raw(f5_ctx *c, s32 j)
{
    u32 slot = (u32)j & 3u;
    u8 *row = c->raw + slot * c->fw;
    if (c->rtag[slot] != j) {
        const volatile u32 *src = (const volatile u32 *)(c->img + (u32)j * c->pitch);
        for (u32 x = 0; x < c->w >> 2; ++x) ((u32 *)row)[x] = src[x];
        c->rtag[slot] = j;
    }
    return row;
}

/* Floor of n / 24 for 0 <= n <= 6132 (checked exhaustively by the test). */
#define F5_DIV24(n) (((u32)(n) * 43691u) >> 20)

/* Ellipse weight of f3_model.alpha with the region rim forced to 0. Returns 1 when the row has any weight. */
F5_FN u32 f5_alpha_row(f5_ctx *c, const f5_ell *e, s32 y)
{
    u32 any = 0;
    for (u32 x = 0; x < c->w; ++x) c->alpha[x] = 0;
    if (y <= 0 || y + 1 >= (s32)c->h || y < e->y0 || y >= e->y1) return 0;
    s32 v = (e->v0 + (y - e->y0) * e->t) >> 12;
    for (s32 x = e->x0; x < e->x1; ++x) {
        if (x <= 0 || x + 1 >= (s32)c->w) continue;
        s32 u = (e->u0 + (x - e->x0) * e->s) >> 12;
        s32 r2 = (u * u + v * v) >> 12;
        if (r2 < 4096) {
            s32 a = ((4096 - r2) * 8000) >> 16;
            if (a > 255) a = 255;
            if (a) { c->alpha[x] = (u8)a; any = 1; }
        }
    }
    return any;
}

F5_FN u32 f5_region(volatile u8 *img, u32 pitch, u32 w, u32 h, const f5_ell *e,
                    u32 passes, u32 thr, u32 k, u8 *scr)
{
    f5_ctx c;
    u32 changed = 0;
    if (w < 4u || h < 4u || w > F5_MAX_W || ((w | pitch | (u32)img | (u32)scr) & 3u) || passes < 1u ||
        passes > 3u || f5_scratch_bytes(w, passes) > F5_SCRATCH)
        return 0;
    c.img = img; c.pitch = pitch; c.w = w; c.h = h; c.passes = passes; c.thr = thr;
    c.sw = (w + 3u) >> 2; c.sh = (h + 3u) >> 2;
    c.cw = (c.sw + 3u) & ~3u; c.fw = (w + 3u) & ~3u; c.no = 2u * passes + 3u;
    u8 *p = scr;
    c.orig = p; p += c.no * c.cw;
    for (u32 s = 0; s < 3u; ++s) { c.stage[s] = p; if (s < passes) p += 3u * c.cw; }
    c.delta = (s16 *)p; p += 2u * 2u * c.cw;
    c.raw = p; p += 4u * c.fw;
    c.alpha = p; p += c.fw;
    c.grad = p;
    for (u32 i = 0; i < 9u; ++i) c.otag[i] = -1;
    for (u32 s = 0; s < 3u; ++s) for (u32 i = 0; i < 3u; ++i) c.stag[s][i] = -1;
    c.dtag[0] = c.dtag[1] = -1;
    for (u32 i = 0; i < 4u; ++i) c.rtag[i] = -1;

    for (s32 r = 0; r < (s32)h; ++r) {
        s32 v = 2 * r + 1 - F5_BLOCK + 8, j = (v >> 3) - 1, fy = v & 7;
        const s16 *a = f5_delta(&c, j > 0 ? j : 0);
        const s16 *b = f5_delta(&c, j + 1 < (s32)c.sh ? j + 1 : (s32)c.sh - 1);
        const u8 *row[4];
        for (s32 i = 0; i < 4; ++i) {
            s32 q = r - 1 + i;
            row[i] = f5_raw(&c, q < 0 ? 0 : q >= (s32)h ? (s32)h - 1 : q);
        }
        if (!f5_alpha_row(&c, e, r)) continue;
        for (u32 pair = 0; pair < 3u; ++pair) {
            const u8 *uu = row[pair], *vv = row[pair + 1u];
            u8 *g = c.grad + pair * c.fw;
            for (u32 x = 0; x < w; ++x) {
                s32 d = vv[x] - uu[x], n = x + 1u < w ? uu[x + 1u] - uu[x] : 0;
                if (d < 0) d = -d;
                if (n < 0) n = -n;
                g[x] = (u8)(d > n ? d : n);
            }
        }
        const u8 *cur = row[1];
        volatile u8 *dst = img + (u32)r * pitch;
        for (u32 x = 0; x < w; ++x) {
            s32 al = c.alpha[x];
            if (!al) continue;
            s32 edge = 0;
            for (u32 pair = 0; pair < 3u; ++pair) {
                const u8 *g = c.grad + pair * c.fw;
                s32 m = g[x];
                if (x && g[x - 1u] > m) m = g[x - 1u];
                if (x + 1u < w && g[x + 1u] > m) m = g[x + 1u];
                if (m > edge) edge = m;
            }
            s32 gate = 44 - edge;
            if (gate < 0) gate = 0;
            if (gate > 24) gate = 24;
            s32 op = (s32)F5_DIV24(al * gate + 12);
            s32 q = 2 * (s32)x + 1 - F5_BLOCK + 8, bx = (q >> 3) - 1, fx = q & 7;
            s32 lft = bx < 0 ? 0 : bx > (s32)c.sw - 1 ? (s32)c.sw - 1 : bx;
            s32 rgt = bx + 1 < 0 ? 0 : bx + 1 > (s32)c.sw - 1 ? (s32)c.sw - 1 : bx + 1;
            s32 ha = a[lft] * (8 - fx) + a[rgt] * fx;
            s32 hb = b[lft] * (8 - fx) + b[rgt] * fx;
            s32 lin = ha * (8 - fy) + hb * fy;
            s32 res = lin >= 0 ? (lin + 32) >> 6 : -((32 - lin) >> 6);
            s32 mag = res >= 0 ? res : -res;
            s32 adj = (mag * op * (s32)k + 32768) >> 16;
            if (res < 0) adj = -adj;
            s32 out = cur[x] + adj;
            if (out < 0) out = 0;
            if (out > 255) out = 255;
            if (out != cur[x]) { dst[x] = (u8)out; ++changed; }
        }
    }
    return changed;
}

/* Bitwise floor division, d > 0 (the core has no hardware divide). */
F5_FN u32 f5_div(u32 n, u32 d)
{
    u32 q = 0u, rem = 0u;
    for (s32 i = 31; i >= 0; --i) {
        rem = (rem << 1) | ((n >> i) & 1u);
        if (rem >= d) { rem -= d; q |= 1u << i; }
    }
    return q;
}

#define F5_HALO 16          /* BLOCK * (3 passes + 1): the halo of the strongest level, used for every level */
#define F5_MS_PER_MPX 474u  /* f4_tune_rows.estimate_ms at 3 passes: 320 * (1.25 + 3.7 / 16) */

typedef struct { u32 left, top, w, h, scale, cost; f5_ell e; } f5_pick_t;

/* The work region of one face box (image coordinates, 0 <= x0 < x1 <= W, likewise y): the ellipse is
 * the box scaled by the largest scale in 100..75 percent whose region, widened by the halo and aligned
 * to 4 columns, is at most 1024 wide and whose time estimate (cost = w * h * 474, i.e. ms * 1e6) fits
 * the budget. W must be a multiple of 4. Returns 0 when no scale fits. */
F5_FN u32 f5_pick(u32 W, u32 H, s32 x0, s32 x1, s32 y0, s32 y1, u32 budget, f5_pick_t *o)
{
    if (x0 < 0 || y0 < 0 || x1 <= x0 || y1 <= y0 || x1 > (s32)W || y1 > (s32)H || (W & 3u)) return 0;
    for (u32 scale = 100u; scale >= 75u; --scale) {
        s32 bw = (s32)f5_div((u32)(x1 - x0) * scale, 100u), bh = (s32)f5_div((u32)(y1 - y0) * scale, 100u);
        s32 x = (x0 + x1 - bw) >> 1, y = (y0 + y1 - bh) >> 1;
        s32 left = x - F5_HALO > 0 ? (x - F5_HALO) & ~3 : 0, top = y - F5_HALO > 0 ? y - F5_HALO : 0;
        s32 right = (x + bw + F5_HALO + 3) & ~3, bottom = y + bh + F5_HALO;
        if (right > (s32)W) right = (s32)W;
        if (bottom > (s32)H) bottom = (s32)H;
        u32 w = (u32)(right - left), h = (u32)(bottom - top);
        if (w > F5_MAX_W || w < 4u || h < 4u || bw < 4 || bh < 4) continue;
        u32 cost = w * h * F5_MS_PER_MPX;
        if (cost > budget) continue;
        u32 s = f5_div(1u << 25, (u32)bw), t = f5_div(1u << 25, (u32)bh);
        o->left = (u32)left; o->top = (u32)top; o->w = w; o->h = h; o->scale = scale; o->cost = cost;
        o->e.x0 = x - left; o->e.x1 = x - left + bw; o->e.y0 = y - top; o->e.y1 = y - top + bh;
        o->e.s = (s32)s; o->e.u0 = -(s32)(((u32)(bw - 1) * s) >> 1);
        o->e.t = (s32)t; o->e.v0 = -(s32)(((u32)(bh - 1) * t) >> 1);
        return 1;
    }
    return 0;
}
