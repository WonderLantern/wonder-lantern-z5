/* F5 skin softening for F2-paired JPEG-only shots: scheme B (f5_core.h) on each face region, Y plane only.
 *
 * Level from the 磨皮 menu row: (c->date_stamp_drive >> 4) & 3, 0 = off (nothing runs, nothing logged).
 *   1 弱: 2 passes, threshold 18, strength 160   2 中: 2, 23, 216   3 强: 3, 27, 256
 * Faces: the F2 latch for this shutter count, mapped with H1 (detector grid -> whole image; the F4 camera
 * batch found H1 on all four aspect ratios), at most 4. Each face gets a region from f5_pick; the faces share
 * one budget per image, (300 - 45) ms at the F4 rate estimate. S5/S4 previews are softened only after their
 * S1 was, with the same level, so playback matches the main image.
 *
 * Memory: scratch 16 KiB at DIAG 0x14000, log at 0x18000 (header 64 B, then 64 x 64 B records), F2/F1 rings
 * from 0x1C000 as before. Record words: [0] seq [1] start ms [2] site [3] shutter key [4] status
 * [5] W | H << 16 [6] faces [7] faces done [8] level [9] changed px [10] soften ms [11] total ms
 * [12] area px [13] detector grid [14] Y pitch [15] first region w | h << 16.
 * Status: 2 not JPEG-only, 3 bad context, 6 bad plane, 4 no latch, 5 bad grid, 11 image/grid ratio differs,
 * 10 preview skipped (its S1 was not softened, or an unknown size), 7 no face fits, 8 MMU check failed,
 * 0xD0 done. camera_verified: false.
 */
#if !defined(SKIN_F2)
#error SKIN_F5 needs SKIN_F1 and SKIN_F2
#endif
#define F5_LOG 0x18000u
#define F5_SCR 0x14000u
#define F5_N 64u
#define F5_SZ 64u
#define F5_BUDGET 255000000u   /* f5_pick cost units: ms x 1e6 */

#define s32 s32_v
#define F5_FN IMG_FN static
#include "f5_core.h"
#undef F5_FN
#undef s32

IMG_FN static volatile u32 *f5_latch(cm_t *c, u32 key)
{
    volatile u32 *best = 0;
    for (u32 i = 0; i < F2_N; ++i) {
        volatile u32 *e = (volatile u32 *)(c->dg_buf + F2_OFF + i * F2_SZ);
        if (e[0] && e[2] == key && (!best || e[0] > best[0])) best = e;
    }
    return best;
}

/* Inputs are bounded before this check. Compare cross products at 2 percent. */
IMG_FN static u32 f5_same_ratio(u32 w, u32 h, u32 other_w, u32 other_h)
{
    u32 a = w * other_h, b = h * other_w;
    return 50u * (a > b ? a - b : b - a) < b;
}

/* Face boxes of the latch in image coordinates (H1: the grid covers the whole image). */
IMG_FN static u32 f5_boxes(const volatile u32 *l, u32 W, u32 H, s32_v (*b)[4])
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
        x0 = (s32_v)f5_div((u32)x0 * W, gw);
        x1 = (s32_v)f5_div((u32)x1 * W + gw - 1u, gw);
        y0 = (s32_v)f5_div((u32)y0 * H, gh);
        y1 = (s32_v)f5_div((u32)y1 * H + gh - 1u, gh);
        if (x1 > (s32_v)W) x1 = (s32_v)W;
        if (y1 > (s32_v)H) y1 = (s32_v)H;
        if (x1 - x0 < 4 || y1 - y0 < 4) continue;
        b[n][0] = x0; b[n][1] = x1; b[n][2] = y0; b[n][3] = y1;
        ++n;
    }
    return n;
}

IMG_FN static u32 f5_preview(u32 site, u32 w, u32 h, u32 pitch)
{
    if (site == A42_S4)
        return (w == 640u && pitch == 640u && (h == 424u || h == 480u || h == 360u)) ||
               (w == 480u && h == 480u && pitch == 480u);
    return (w == 1620u && h == 1080u && pitch == 1664u) ||
           (w == 1080u && h == 1080u && pitch == 1088u) ||
           (w == 1440u && h == 1080u && pitch == 1440u) ||
           (w == 1920u && h == 1080u && pitch == 1920u);
}

/* Every 4 KiB page of [lo, hi) is mapped flat, writable and of the normal kind (as F4). */
IMG_FN static u32 f5_pages_ok(u32 lo, u32 hi)
{
    for (u32 i = lo & ~0xFFFu; i < hi; i += 0x1000u) {
        u32 par = jpeg_translate(i, 1u);
        if ((par & 0x7Du) || ((par & 2u) ? ((par ^ i) & 0xFF000000u) : ((par ^ i) & 0xFFFFF000u))) return 0u;
    }
    return 1u;
}

IMG_FN static void f5_soften(cm_t *c, const u32 *r)
{
    u32 site = r[7], ctx = r[4], level, info, d, seq, W, H, pitch, yb, cb, n, gw, gh, t0, t1;
    u32 passes, thr, k, budget, changed = 0u, done = 0u, area = 0u;
    s32_v b[4][4];
    if (!c || !c->dg_buf || (site != A42_S1 && site != A42_S4 && site != A42_S5)) return;
    level = (c->date_stamp_drive >> 4) & 3u;
    if (!level) return;
    passes = level == 3u ? 3u : 2u;   /* if-chains: a switch could become a .rodata table */
    thr = level == 1u ? 18u : level == 2u ? 23u : 27u;
    k = level == 1u ? 160u : level == 2u ? 216u : 256u;
    volatile u32 *h = (volatile u32 *)(c->dg_buf + F5_LOG);
    seq = h[1];
    volatile u32 *e = (volatile u32 *)(c->dg_buf + F5_LOG + 0x40u + (seq & (F5_N - 1u)) * F5_SZ);
    for (u32 i = 0; i < F5_SZ / 4u; ++i) e[i] = 0u;
    t0 = *(volatile u32 *)CM_MS_CLOCK;
    e[1] = t0; e[2] = site; e[8] = level; h[0] = 0x35464B53u; h[1] = e[0] = seq + 1u;
    e[4] = 2u;
    if (*(const volatile u32 *)A42_JPEG_KIND != 3u) return;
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
    W = desc[10] | (u32)desc[11] << 8; H = desc[12] | (u32)desc[13] << 8;
    yb = ((const volatile u32 *)desc)[5]; cb = ((const volatile u32 *)desc)[6];
    e[5] = W | H << 16; e[14] = pitch;
    if (desc[0] != 1u || ((yb | W | pitch) & 3u) || pitch < W || !W || !H) return;
    if (site == A42_S1) {
        if (W < 3008u || W > 6016u || H < 2008u || H > 4016u || !jpeg_main_pitch_ok(W, pitch) ||
            (yb != 0xF4C7D000u && yb != 0xF7AD8800u && yb != 0xFA934000u && yb != 0xB0CB0000u /* S101: Live Photo still in P3 */) || cb >= 0xFE000000u) return;
    } else {
        if (yb < 0xCE000000u || cb >= 0xD0000000u) return;
        e[4] = 10u;
        if (h[4] != key || !h[5] || !f5_preview(site, W, H, pitch) ||
            !f5_same_ratio(W, H, h[6] & 0xFFFFu, h[6] >> 16)) return;
    }
    e[4] = 6u;
    if (yb + (H - 1u) * pitch + W > cb) return;
    e[4] = 4u;
    const volatile u32 *l = f5_latch(c, key);
    if (!l) return;
    e[13] = l[12];
    gw = e[13] & 0xFFFFu; gh = e[13] >> 16;
    e[4] = 5u;
    if (!gw || !gh || gw > 4096u || gh > 4096u) return;
    e[4] = 11u;
    if (!f5_same_ratio(W, H, gw, gh)) return;
    n = f5_boxes(l, W, H, b);
    e[6] = n;
    e[4] = 8u;
    if (!n || !a42_short_mmu()) { if (!n) e[4] = 7u; return; }
    t1 = *(volatile u32 *)CM_MS_CLOCK;
    budget = F5_BUDGET;
    e[4] = 7u;
    for (u32 i = 0; i < n; ++i) {
        f5_pick_t pk;
        if (!f5_pick(W, H, b[i][0], b[i][1], b[i][2], b[i][3], budget, &pk)) continue;
        u32 base = yb + pk.top * pitch + pk.left;
        if (!f5_pages_ok(base, base + (pk.h - 1u) * pitch + pk.w)) { e[4] = 8u; break; }
        changed += f5_region((volatile u8 *)base, pitch, pk.w, pk.h, &pk.e, passes, thr, k,
                             (u8 *)(c->dg_buf + F5_SCR));
        if (!done) e[15] = pk.w | pk.h << 16;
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
}
