/* Soft focus core (B109; soft_model.py is the reference, bit for bit). The includer defines u8, u16, u32, s32 and
 * LUT_FN. No division, no tables in .rodata, no library calls.
 *
 * soft_plan:  plane width -> lb (cell 2^lb), blur passes, sample step s, samples per cell side n
 * soft_acc:   add one sampled row's n samples per cell into acc[gw] (black mist: highlights only)
 * soft_cell:  acc -> one grid row (Q4), clears acc
 * soft_blur:  p passes [1 2 1] across and down the grid (edges repeated); tmp >= max(gw, gh) u16
 * soft_xtab:  per column: grid index i | fraction << 16 (bilinear, edge clamped)
 * soft_rowv:  grid row for image row y (vertical bilinear), Q4
 * soft_row:   mix one luma row in place: mode 1 white (blend), 2 black (screen glow); k = strength (Q8); lb as plan
 */
#define SOFT_T_HI 176

LUT_FN void soft_plan(u32 W, u32 *lb, u32 *passes, u32 *s, u32 *n)
{
    u32 l = 5u;
    while (l && (W >> l) < 150u) --l;
    u32 gw = W >> l, p = (gw * gw * 118u + (1u << 19)) >> 20;
    u32 B = 1u << l, st = B >> 3;
    if (!st) st = 1u;
    *lb = l; *passes = p ? p : 1u; *s = st; *n = B >= 8u ? 8u : B;   /* = B / st */
}

LUT_FN void soft_acc(u32 *acc, const u8 *row, u32 W, u32 lb, u32 s, u32 n, u32 black)
{
    u32 gw = (W + (1u << lb) - 1u) >> lb;
    for (u32 g = 0; g < gw; ++g) {
        u32 x = (g << lb) + (s >> 1), sum = 0;
        for (u32 j = 0; j < n; ++j, x += s) {
            s32 v = row[x < W ? x : W - 1u];
            if (black) {
                v = ((v - SOFT_T_HI) * 826) >> 8;
                if (v < 0) v = 0;
                if (v > 255) v = 255;
            }
            sum += (u32)v;
        }
        acc[g] += sum;
    }
}

LUT_FN void soft_cell(u32 *acc, u16 *grow, u32 gw, u32 n)
{
    u32 sh = 0;
    while ((1u << sh) < n) ++sh;
    sh <<= 1;
    for (u32 g = 0; g < gw; ++g) { grow[g] = (u16)((acc[g] << 4) >> sh); acc[g] = 0; }
}

LUT_FN void soft_blur(u16 *g, u32 gw, u32 gh, u32 passes, u16 *tmp)
{
    for (u32 y = 0; y < gh; ++y) {
        u16 *r = g + y * gw;
        for (u32 p = 0; p < passes; ++p) {
            for (u32 x = 0; x < gw; ++x) tmp[x] = r[x];
            for (u32 x = 0; x < gw; ++x) {
                u32 a = tmp[x ? x - 1u : 0], c = tmp[x + 1u < gw ? x + 1u : gw - 1u];
                r[x] = (u16)((a + 2u * tmp[x] + c + 2u) >> 2);
            }
        }
    }
    for (u32 x = 0; x < gw; ++x) {
        for (u32 p = 0; p < passes; ++p) {
            for (u32 y = 0; y < gh; ++y) tmp[y] = g[y * gw + x];
            for (u32 y = 0; y < gh; ++y) {
                u32 a = tmp[y ? y - 1u : 0], c = tmp[y + 1u < gh ? y + 1u : gh - 1u];
                g[y * gw + x] = (u16)((a + 2u * tmp[y] + c + 2u) >> 2);
            }
        }
    }
}

LUT_FN u32 soft_coord(u32 v, u32 lb, u32 gn)
{
    s32 c = (s32)((((2u * v + 1u) << 7) >> lb)) - 128;
    if (c < 0) c = 0;
    u32 i = (u32)c >> 8, f = (u32)c & 255u;
    if (i >= gn - 1u) { i = gn - 1u; f = 0; }
    return i | f << 16;
}

LUT_FN void soft_xtab(u32 *xt, u32 W, u32 lb, u32 gw)
{
    for (u32 x = 0; x < W; ++x) xt[x] = soft_coord(x, lb, gw);
}

LUT_FN void soft_rowv(const u16 *g, u32 gw, u32 gh, u32 lb, u32 y, u16 *rv)
{
    u32 c = soft_coord(y, lb, gh), i = c & 0xFFFFu, f = c >> 16, j = i + 1u < gh ? i + 1u : gh - 1u;
    const u16 *a = g + i * gw, *b = g + j * gw;
    for (u32 x = 0; x < gw; ++x) rv[x] = (u16)((a[x] * (256u - f) + b[x] * f) >> 8);
}

/* Mix one pixel run with a linear grid value: acc = 256 G + 128 at the first pixel, + dacc per pixel. */
static inline __attribute__((always_inline)) void soft_run(u8 *p, u32 cnt, s32 acc, s32 dacc, u32 mode, s32 k)
{
    /* Q4 grid <=4080. White is convex, black gain <=224*4080/2^20.
     * A zero black-mist cell is identity. */
    if (mode != 1u && (acc>>8)==0 && !dacc) return;
    if (mode == 1u) {
        #pragma GCC unroll 4
        for (u32 t = 0; t < cnt; ++t, acc += dacc) {
            s32 y = p[t], G = acc >> 8;
            y += (k * (G - 16 * y) + 2048) >> 12;
            p[t] = (u8)y;
        }
    } else {
        #pragma GCC unroll 4
        for (u32 t = 0; t < cnt; ++t, acc += dacc) {
            s32 y = p[t], G = acc >> 8;
            y += (k * G * (255 - y)) >> 20;
            p[t] = (u8)y;
        }
    }
}

/* Same values as G = (rv[i] (256 - f) + rv[j] f + 128) >> 8 per pixel (xt): inside a cell f grows by 256 >> lb
 * per pixel (exact for lb <= 7), so G is linear there; the edge columns (f = 0) are runs with dacc = 0. */
LUT_FN void soft_row(u8 *row, u32 W, const u16 *rv, const u32 *xt, u32 gw, u32 mode, u32 k, u32 lb)
{
    u32 st = 256u >> lb, sh = 8u - lb, x = 0;
    while (x < W) {
        u32 c = xt[x], i = c & 0xFFFFu, f = c >> 16, j = i + 1u < gw ? i + 1u : gw - 1u;
        s32 a = rv[i], d = (s32)rv[j] - a;
        u32 cnt;
        if (i + 1u >= gw) { cnt = W - x; d = 0; }                  /* right edge: constant to the end */
        else if (!f && (x + 1u >= W || xt[x + 1u] == c)) {         /* left edge: constant while xt repeats */
            cnt = 1u;
            while (x + cnt < W && xt[x + cnt] == c) ++cnt;
            d = 0;
        } else {
            cnt = (256u - f + st - 1u) >> sh;                       /* pixels left in this cell */
            if (cnt > W - x) cnt = W - x;
        }
        soft_run(row + x, cnt, a * 256 + d * (s32)f + 128, d * (s32)st, mode, (s32)k);
        x += cnt;
    }
}
