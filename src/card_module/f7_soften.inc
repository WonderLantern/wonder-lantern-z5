/* F7 skin softening for F2-paired JPEG-only shots: f7_core.h (fast guided filter, skin colour) per face.
 *
 * Level from the 磨皮 menu row (F5 menu, SKIN_F5): (c->date_stamp_drive >> 4) & 3, 0 = off (nothing runs).
 *   1 弱: strength 100/256, eps 150     2 中: 150/256, eps 220     3 强: 210/256, eps 320
 * (user 2026-12-05: lower strength; low and mid only fade blemishes). Block 4/8/16 and box radius from the face
 * width (f7_scale). The face box only locates the face: the ellipse is the box grown to 130 % (115 %, 100 % when
 * the budget is short) and the skin colour from CbCr decides which pixels change, so cheeks and forehead outside
 * the detector box are covered and hair, brows, eyes, lips edges and background are left.
 * Budget 900 ms per image (F12) at 220 (block 4) / 140 ms per Mpx (F11, from the F10 camera: S1 125-128 ms/Mpx).
 * S5/S4 previews after their S1, own budget.
 *
 * Memory: scratch 64 KiB at DIAG 0x08000, log at 0x18000 ('SKF7', 64 x 64 B records), F2/F1 rings from 0x1C000.
 * Record words as F5 except [8] = level | log2(B) << 8 | r << 12 | grow % << 16 | quality (0501: 3 JPEG, 0 RAW+JPEG)
 * << 24, [14] = Y pitch | CbCr pitch << 16. Header [8]/[9]: last shot key whose S5/S4 preview was softened.
 * Status 12: preview already softened for this shot.
 * Status: as F5 (0xD0 done, 7 no face fits, 8 MMU check failed, 10 preview skipped, 11 ratio). camera_verified: false.
 */
#if !defined(SKIN_F2) || !defined(SKIN_F5)
#error SKIN_F7 needs SKIN_F1, SKIN_F2 and SKIN_F5 (the 磨皮 menu row)
#endif
#define F7_LOG 0x18000u
#define F7_SCR DG_SIZE
#define F7_N 64u
#define F7_SZ 64u
#define F7_BUDGET (900u * 62500u)   /* f7_place cost units: ms x 62500; F12: user 2026-12-05 "放宽到0.9秒" */

#define s32 s32_v
#define u64 unsigned long long
#define F7_FN __attribute__((section(".z5img.cm"), noinline, used,                              optimize("O2", "no-tree-loop-distribute-patterns"))) static
#include "f7_core.h"
#undef F7_FN
#undef u64
#undef s32

IMG_FN static volatile u32 *f7_latch(cm_t *c, u32 key)
{
    volatile u32 *best = 0;
    for (u32 i = 0; i < F2_N; ++i) {
        volatile u32 *e = (volatile u32 *)(c->dg_buf + F2_OFF + i * F2_SZ);
        if (e[0] && e[2] == key && (!best || e[0] > best[0])) best = e;
    }
    return best;
}

/* Inputs are bounded before this check. Compare cross products at 2 percent. */
IMG_FN static u32 f7_same_ratio(u32 w, u32 h, u32 other_w, u32 other_h)
{
    u32 a = w * other_h, b = h * other_w;
    return 50u * (a > b ? a - b : b - a) < b;
}

/* Face boxes of the latch in image coordinates (H1: the grid covers the whole image). */
IMG_FN static u32 f7_boxes(const volatile u32 *l, u32 W, u32 H, s32_v (*b)[4])
{
    u32 gw = l[12] & 0xFFFFu, gh = l[12] >> 16, n = 0u, cnt = l[11];
    if (l[10] != 1u || (l[9] != 0x201u && l[9] != 0x203u) || !gw || !gh || cnt > 16u) return 0u;
    if (cnt > 4u) cnt = 4u;
    for (u32 i = 0; i < cnt; ++i) {
        u32 a = l[20u + 3u * i], p = l[21u + 3u * i], q = l[22u + 3u * i];
        s32_v cx = (short)p, cy = (short)(p >> 16), w = (short)q, h = (short)(q >> 16);
        u32 conf = a >> 16;
        if ((a & 255u) != 1u || !conf || conf > 1000u || w <= 0 || h <= 0 ||
            cx < 0 || cy < 0 || cx >= (s32_v)gw || cy >= (s32_v)gh) continue;
        s32_v x0 = cx - (w >> 1), y0 = cy - (h >> 1), x1 = x0 + w, y1 = y0 + h;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > (s32_v)gw) x1 = (s32_v)gw;
        if (y1 > (s32_v)gh) y1 = (s32_v)gh;
        x0 = (s32_v)f7_div((u32)x0 * W, gw);
        x1 = (s32_v)f7_div((u32)x1 * W + gw - 1u, gw);
        y0 = (s32_v)f7_div((u32)y0 * H, gh);
        y1 = (s32_v)f7_div((u32)y1 * H + gh - 1u, gh);
        if (x1 > (s32_v)W) x1 = (s32_v)W;
        if (y1 > (s32_v)H) y1 = (s32_v)H;
        if (x1 - x0 < 4 || y1 - y0 < 4) continue;
        b[n][0] = x0; b[n][1] = x1; b[n][2] = y0; b[n][3] = y1;
        ++n;
    }
    return n;
}

IMG_FN static u32 f7_preview(u32 site, u32 w, u32 h, u32 pitch)
{
    if (site == A42_S4)
        return (w == 640u && pitch == 640u && (h == 272u || h == 424u || h == 480u || h == 360u)) ||
               (w == 480u && h == 480u && pitch == 480u);
    return (w == 1620u && h == 1080u && pitch == 1664u) ||
           (w == 1080u && h == 1080u && pitch == 1088u) ||
           (w == 1440u && h == 1080u && pitch == 1440u) ||
           (w == 1920u && (h == 824u || h == 1080u) && pitch == 1920u);
}

/* Every 4 KiB page of [lo, hi) is mapped flat, writable and of the normal kind (as F4). */
IMG_FN static u32 f7_pages_ok(u32 lo, u32 hi)
{
    for (u32 i = lo & ~0xFFFu; i < hi; i += 0x1000u) {
        u32 par = jpeg_translate(i, 1u);
        if ((par & 0x7Du) || ((par & 2u) ? ((par ^ i) & 0xFF000000u) : ((par ^ i) & 0xFFFFF000u))) return 0u;
    }
    return 1u;
}

IMG_FN static void f7_soften(cm_t *c, const u32 *r)
{
    u32 site = r[7], ctx = r[4], level, info, d, seq, W, H, pitch, cpitch, yb, cb, n, gw, gh, t0, t1;
    u32 budget, changed = 0u, done = 0u, area = 0u;
    s32_v b[4][4];
    if (!c || !c->dg_buf || (site != A42_S1 && site != A42_S4 && site != A42_S5)) return;
    level = (c->date_stamp_drive >> 4) & 3u;
    if (!level) return;
    volatile u32 *h = (volatile u32 *)(c->dg_buf + F7_LOG);
    seq = h[1];
    volatile u32 *e = (volatile u32 *)(c->dg_buf + F7_LOG + 0x40u + (seq & (F7_N - 1u)) * F7_SZ);
    for (u32 i = 0; i < F7_SZ / 4u; ++i) e[i] = 0u;
    t0 = *(volatile u32 *)CM_MS_CLOCK;
    e[1] = t0; e[2] = site; e[8] = level; h[0] = 0x37464B53u; h[1] = e[0] = seq + 1u;
    e[4] = 2u;
    /* F9 (user 2026-12-05): JPEG only (3) and RAW+JPEG (0). In RAW+JPEG the S1 planes are shared with the NEF's
     * embedded JPEG (S2, A45/A46 camera records), so that preview is softened too; the RAW data is not touched. */
    u32 quality = *(const volatile u32 *)A42_JPEG_KIND;
    if (quality != 3u && quality != 0u) return;
    e[8] = level | quality << 24;
    e[4] = 3u;
    if ((ctx & 3u) || !JL_IN(ctx) || !JL_IN(ctx + 0x4C7u)) return;
    info = *(const volatile u32 *)(ctx + 0x4C4u);
    if ((info & 3u) || !JL_IN(info) || !JL_IN(info + 0x2614u)) return;
    u32 key = *(const volatile u32 *)(info + 0x2610u);
    e[3] = key;
    e[4] = 6u;
    if ((r[0] & 3u) || !JL_IN(r[0])) return;
    d = *(const volatile u32 *)r[0];
    if ((d & 3u) || !JL_IN(d) || !JL_IN(d + 0x1Fu)) return;
    const volatile u8 *desc = (const volatile u8 *)d;
    pitch = desc[2] | (u32)desc[3] << 8;
    cpitch = desc[4] | (u32)desc[5] << 8;   /* CbCr 4:2:2, interleaved, one row per Y row (as the date stamp) */
    W = desc[10] | (u32)desc[11] << 8; H = desc[12] | (u32)desc[13] << 8;
    yb = ((const volatile u32 *)desc)[5]; cb = ((const volatile u32 *)desc)[6];
    e[5] = W | H << 16; e[14] = pitch | cpitch << 16;
    if (desc[0] != 1u || ((yb | cb | W | pitch | cpitch) & 3u) || pitch < W || cpitch < W || !W || !H) return;
    if (site == A42_S1) {
        if (!size91(W,H) || !jpeg_main_pitch_ok(W, pitch) ||
            (yb != 0xF4C7D000u && yb != 0xF7AD8800u && yb != 0xFA934000u && yb != 0xB0CB0000u /* S101: Live Photo still in P3 */) || cb >= 0xFE000000u) return;
    } else {
        if (yb < 0xCE000000u || cb >= 0xD0000000u) return;
        /* A small preview is softened at most once per shot (header word 8 = S5, 9 = S4: last key done): RAW+JPEG
         * may encode the previews twice from shared planes (A45 skipped them for that reason). */
        e[4] = 12u;
        if (h[site == A42_S5 ? 8u : 9u] == key) return;
        e[4] = 10u;
        if (h[4] != key || !h[5] || !f7_preview(site, W, H, pitch) ||
            !f7_same_ratio(W, H, h[6] & 0xFFFFu, h[6] >> 16)) return;
    }
    e[4] = 6u;
    /* The main planes lie at 0xF4..., outside RAM_LO..RAM_HI: bound the chroma end as the Y checks do (F7 camera
     * 2026-12-05: a JL_IN test here refused every S1, status 6). */
    if (cpitch > 8192u || H > 4096u) return;
    if (yb + (H - 1u) * pitch + W > cb ||
        cb + (H - 1u) * cpitch + W > (site == A42_S1 ? 0xFE000000u : 0xD0000000u)) return;
    e[4] = 4u;
    const volatile u32 *l = f7_latch(c, key);
    if (!l) return;
    e[13] = l[12];
    gw = e[13] & 0xFFFFu; gh = e[13] >> 16;
    e[4] = 5u;
    if (!gw || !gh || gw > 4096u || gh > 4096u) return;
    e[4] = 11u;
    if (!f7_same_ratio(W, H, gw, gh)) return;
    n = f7_boxes(l, W, H, b);
    e[6] = n;
    e[4] = 8u;
    if (!n || !a42_short_mmu()) { if (!n) e[4] = 7u; return; }
    t1 = *(volatile u32 *)CM_MS_CLOCK;
    budget = F7_BUDGET;
    e[4] = 7u;
    for (u32 i = 0; i < n; ++i) {
        f7_place_t pk;
        f7_par par;
        u32 grow = 130u, placed = 0u;
        f7_scale((u32)(b[i][1] - b[i][0]), &par);
        par.k = level == 1u ? 100u : level == 2u ? 150u : 210u;   /* if-chains: a switch could become a table */
        par.eps = level == 1u ? 150u : level == 2u ? 220u : 320u;
        u32 rate = par.shift == 2u ? 220u : 140u;   /* F11: F10 camera, S1 block 8 125-128 ms/Mpx */
        for (; grow >= 100u; grow -= 15u)
            if (f7_place(W, H, b[i][0], b[i][1], b[i][2], b[i][3], grow, &par, rate, budget, &pk)) { placed = 1u; break; }
        if (!placed) continue;
        u32 base = yb + pk.top * pitch + pk.left, cbase = cb + pk.top * cpitch + pk.left;
        if (!f7_pages_ok(base, base + (pk.h - 1u) * pitch + pk.w) ||
            !f7_pages_ok(cbase, cbase + (pk.h - 1u) * cpitch + pk.w)) { e[4] = 8u; break; }
        changed += f7_region((volatile u8 *)base, pitch, (volatile u8 *)cbase, cpitch, pk.w, pk.h, &pk.e, &par,
                             (u8 *)(c->dg_buf + F7_SCR));
        if (!done) { e[15] = pk.w | pk.h << 16; e[8] = level | par.shift << 8 | par.r << 12 | grow << 16 | quality << 24; }
        budget -= pk.cost;
        area += pk.w * pk.h;
        ++done;
        e[4] = 0xD0u;
    }
    __asm__ volatile ("dsb sy" ::: "memory");
    e[7] = done; e[9] = changed; e[12] = area;
    e[10] = *(volatile u32 *)CM_MS_CLOCK - t1;
    e[11] = *(volatile u32 *)CM_MS_CLOCK - t0;
    if (site == A42_S1 && done) { h[4] = key; h[5] = 1u; h[6] = W | H << 16; }
    if (site != A42_S1 && done) h[site == A42_S5 ? 8u : 9u] = key;
}
