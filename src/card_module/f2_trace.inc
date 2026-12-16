/* F2 (2026-12-03, readout only, camera_verified: false): latch the detector state when the F2 firmware hook
 * (f2_shot_hook.S, kind 31) reports the shutter count of a new shot, then pair it at S1 by info + 0x2610.
 * Everything from F1 (f1_trace.inc) stays; F2 adds:
 *   F1 header (0x1E000) words: [15] latches taken  [16] latch lock  [17] latch skipped (busy)
 *                              [18] S1 paired  [19] S1 without a latch  [20] S1 with a refused info
 *   0x1C000 latch ring: 64 x 128 bytes, one per kind-31 call:
 *     [0] seq  [1] ms  [2] shutter count (sl, = info + 0x2610)  [3] r6 (= info + 0x2614 value)  [4] context r4
 *     [5] info (r8 - 0x2610, or [context + 0x4C4])  [6] r8  [7] r7
 *     [8] detector frame  [9] mode  [10] valid  [11] subject count  [12] grid w | h << 16
 *     [13] info + 0x260D | info + 0x21F << 8 | info + 0x231 << 16 (orientation candidates)
 *     [14..16] crop info + 0x202: 6 u16  [17] paired S1 seq (0 = not yet)  [18] that S1's ms  [19] frame lr
 *     [20..31] first 4 detector records, 3 words each: type | (+0x12) << 16, cx | cy << 16, w | h << 16
 *   S1 dump words [14] paired latch seq (0 = none)  [15] S1 ms - latch ms. */
#define F2_OFF     0x1C000u
#define F2_N       64u
#define F2_SZ      128u
#define F2_KIND    31u

IMG_FN static void f2_shot(cm_t *c, const u32 *r)
{
    volatile u32 *h, *e;
    const volatile u8 *det = (const volatile u8 *)F1_DET;
    u32 seq, i, ctx = r[4], info = 0u;
    if (!c || !c->dg_buf) return;
    h = (volatile u32 *)(c->dg_buf + F1_OFF);
    if (__sync_lock_test_and_set(&h[16], 1u)) { h[17] += 1u; return; }
    seq = h[15];
    e = (volatile u32 *)(c->dg_buf + F2_OFF + (seq & (F2_N - 1u)) * F2_SZ);
    for (i = 0; i < F2_SZ / 4u; i++) e[i] = 0u;
    e[1] = *(volatile u32 *)CM_MS_CLOCK;
    e[2] = r[10]; e[3] = r[6]; e[4] = ctx; e[6] = r[8]; e[7] = r[7]; e[19] = r[13];
    if (r[8] && !(r[8] & 3u) && JL_IN(r[8]))
        info = r[8] - 0x2610u;
    else if (!(ctx & 3u) && JL_IN(ctx) && JL_IN(ctx + 0x4C7u))
        info = *(const volatile u32 *)(ctx + 0x4C4u);
    if ((info & 3u) || !JL_IN(info) || !JL_IN(info + 0x2614u)) info = 0u;
    e[5] = info;
    e[8] = *(const volatile u32 *)F1_DET;
    e[9] = *(const volatile u32 *)(F1_DET + 4u);
    e[10] = *(const volatile u32 *)(F1_DET + 0x34u);
    e[11] = *(const volatile u32 *)(F1_DET + 0x38u);
    e[12] = (u32)*(const volatile u16 *)(F1_DET + 0xAu) | (u32)*(const volatile u16 *)(F1_DET + 0xCu) << 16;
    for (i = 0; i < 4u; i++) {
        const volatile u8 *rec = det + 0x3Cu + i * 0x40u;
        const volatile u16 *b = (const volatile u16 *)(rec + 6u);
        e[20u + 3u * i] = (u32)rec[4] | (u32)*(const volatile u16 *)(rec + 0x12u) << 16;
        e[21u + 3u * i] = (u32)b[0] | (u32)b[1] << 16;
        e[22u + 3u * i] = (u32)b[2] | (u32)b[3] << 16;
    }
    if (info) {
        const volatile u16 *crop = (const volatile u16 *)(info + 0x202u);
        e[13] = (u32)*(const volatile u8 *)(info + 0x260Du) | (u32)*(const volatile u8 *)(info + 0x21Fu) << 8 |
                (u32)*(const volatile u8 *)(info + 0x231u) << 16;
        for (i = 0; i < 3u; i++) e[14u + i] = (u32)crop[2u * i] | (u32)crop[2u * i + 1u] << 16;
    }
    e[0] = seq + 1u;
    h[0] = F1_MAGIC; h[1] = 1u; h[15] = seq + 1u;
    __sync_lock_release(&h[16]);
}

/* Called from f1_s1 (lock h[4] held) after the S1 dump is filled. */
IMG_FN static void f2_match(cm_t *c, volatile u32 *s, u32 info)
{
    volatile u32 *h = (volatile u32 *)(c->dg_buf + F1_OFF), *e, *best = 0;
    u32 i, key;
    if ((info & 3u) || !JL_IN(info) || !JL_IN(info + 0x2614u)) { h[20] += 1u; return; }
    key = *(const volatile u32 *)(info + 0x2610u);
    for (i = 0; i < F2_N; i++) {
        e = (volatile u32 *)(c->dg_buf + F2_OFF + i * F2_SZ);
        if (e[0] && e[2] == key && (!best || e[0] > best[0])) best = e;
    }
    if (!best) { h[19] += 1u; return; }
    s[14] = best[0];
    s[15] = s[1] - best[1];
    best[17] = s[0] ? s[0] : h[2] + 1u;
    best[18] = s[1];
    h[18] += 1u;
}
