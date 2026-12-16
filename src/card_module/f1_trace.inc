/* F1 (2026-12-03, readout only, camera_verified: false): skin-softening capture diagnostics for the camera's
 * current set (B65 firmware + B56 module). Nothing is written to the image or to any firmware structure.
 *
 * Two rings inside the DIAG record (the generic event ring is shortened to end at 0x1E000):
 *   0x1E000 header (0x200):
 *     [0] 'SKF1'  [1] version 1  [2] S1 dumps taken  [3] timeline events taken  [4] S1 lock  [5] timeline lock
 *     [6] S1 skipped (busy)  [7] timeline skipped (busy)  [8..13] kind-17 calls per site S1, S2, S3, S4, S5, other
 *     [14] last key code logged  [32..63] last logged ms per kind  [64..95] calls per kind (all, also unlogged)
 *     [96..127] last call ms per kind (kinds 19..31)
 *   0x1E200 timeline: 256 x 64 bytes. Key events (kind 8, every new key code or 100 ms apart), every JPEG call
 *     (kind 17), NEF crd (kind 18), and kinds 19..31 only on the first call after 500 ms without a call of that
 *     kind (several of them run every live-view frame; this logs when such activity starts again):
 *     [0] seq  [1] ms  [2] kind  [3..5] r[0..2]  [6] r[7]  [7] detector frame  [8] mode  [9] valid  [10] count
 *     [11..15] first detector record bytes 0x00-0x13 (type at +4, box at +6)
 *   0x23000 S1 dumps: 32 x 0x800 bytes, one per main JPEG (kind 17 from 0x100AE756, r[7] = 0x100AE75B):
 *     [0] seq  [1] ms  [2] r[7]  [3] argument block  [4] capture context  [5] info = [context + 0x4C4]
 *     [6] plane descriptor  [7] JPEG width | height << 16  [8] quality setting 0xC252856C
 *     [9] detector frame before the copy  [10] after  [11] stack return addresses found  [12] saved-register address
 *     [13] copied blocks: 1 context, 2 descriptor, 4 detector, 8 info low, 16 info high
 *     0x040 saved r0 r1 r2 r3 r4 r5 r12 lr
 *     0x060 stack scan: 24 x {byte offset from saved block, value}, odd values inside MAIN code
 *     0x120 detector table 0xC25A02C4, 0x1C0 bytes (header 0x3C + 6 records of 0x40)
 *     0x2E0 context + 0x4C0, 0x20 bytes
 *     0x300 info + 0x000, 0x400 bytes
 *     0x700 info + 0x2580, 0x100 bytes (orientation +0x260D and date +0x261C live here)
 * Every copy checks alignment and the module RAM window first; a block that fails stays zero and its bit clear. */
#define F1_OFF      0x1E000u
#define F1_TL       0x1E200u
#define F1_TL_N     256u
#define F1_TL_SZ    64u
#define F1_S1       0x23000u
#define F1_S1_N     32u
#define F1_S1_SZ    0x800u
#define F1_MAGIC    0x31464B53u     /* 'SKF1' */
#define F1_DET      0xC25A02C4u     /* live detector table, 384 x 256 grid */
#define F1_QUALITY  0xC252856Cu     /* setting 0x0501, 3 = JPEG only */
#define F1_S1_LR    0x100AE75Bu
#define F1_CODE_LO  0x10020000u
#define F1_CODE_HI  0x10760000u     /* MAIN code ends before the font region 0x1076D2E9 */
#define F1_SCAN     0x600u          /* bytes of stack above the saved block searched for return addresses */
#ifndef F1_S1_EXTRA
#define F1_S1_EXTRA(c, e, info) ((void)0)   /* F2: pair the S1 dump with a latched shot */
#endif
#ifndef F1_ALWAYS_LOG
#define F1_ALWAYS_LOG(kind) 0                /* F2: kinds that skip the 500 ms rule */
#endif

IMG_FN static u32 f1_copy(volatile u32 *dst, u32 src, u32 bytes)
{
    u32 i;
    if ((src & 3u) || !JL_IN(src) || !JL_IN(src + bytes - 1u)) return 0u;
    for (i = 0; i < bytes / 4u; i++) dst[i] = ((const volatile u32 *)src)[i];
    return 1u;
}

IMG_FN static void f1_s1(cm_t *c, const u32 *r)
{
    volatile u32 *h, *e;
    u32 seq, i, n = 0u, ok = 0u, a = r[0], ctx = r[4], info = 0u, d = 0u, site = r[7];
    if (!c->dg_buf) return;
    h = (volatile u32 *)(c->dg_buf + F1_OFF);
    h[8u + (site == F1_S1_LR ? 0u : site == 0x100AE8B9u ? 1u : site == 0x100AEAF5u ? 2u :
            site == 0x100AEC69u ? 3u : site == 0x100AEE01u ? 4u : 5u)] += 1u;
    if (site != F1_S1_LR) return;
    if (__sync_lock_test_and_set(&h[4], 1u)) { h[6] += 1u; return; }
    seq = h[2];
    e = (volatile u32 *)(c->dg_buf + F1_S1 + (seq & (F1_S1_N - 1u)) * F1_S1_SZ);
    for (i = 0; i < F1_S1_SZ / 4u; i++) e[i] = 0u;
    e[1] = *(volatile u32 *)CM_MS_CLOCK;
    e[2] = site; e[3] = a; e[4] = ctx; e[12] = (u32)r;
    for (i = 0; i < 8u; i++) e[16u + i] = r[i];
    if (!(ctx & 3u) && JL_IN(ctx) && JL_IN(ctx + 0x4E0u)) {
        info = *(const volatile u32 *)(ctx + 0x4C4u);
        ok |= f1_copy(e + 0x2E0u / 4u, ctx + 0x4C0u, 0x20u);
    }
    e[5] = info;
    if (!(a & 3u) && JL_IN(a)) d = *(const volatile u32 *)a;
    e[6] = d;
    if (!(d & 3u) && JL_IN(d) && JL_IN(d + 0x20u)) {
        e[7] = (u32)*(const volatile u16 *)(d + 0xAu) | (u32)*(const volatile u16 *)(d + 0xCu) << 16;
        ok |= 2u;
    }
    e[8] = *(const volatile u32 *)F1_QUALITY;
    e[9] = *(const volatile u32 *)F1_DET;
    ok |= f1_copy(e + 0x120u / 4u, F1_DET, 0x1C0u) << 2;
    e[10] = *(const volatile u32 *)F1_DET;
    ok |= f1_copy(e + 0x300u / 4u, info, 0x400u) << 3;
    ok |= f1_copy(e + 0x700u / 4u, info + 0x2580u, 0x100u) << 4;
    for (i = 8u; i < 8u + F1_SCAN / 4u && n < 24u; i++) {
        u32 p = (u32)(r + i), v;
        if (!JL_IN(p)) break;
        v = *(const volatile u32 *)p;
        if ((v & 1u) && v >= F1_CODE_LO && v < F1_CODE_HI) {
            e[0x60u / 4u + 2u * n] = i * 4u;
            e[0x60u / 4u + 2u * n + 1u] = v;
            n++;
        }
    }
    e[11] = n; e[13] = ok;
    F1_S1_EXTRA(c, e, info);
    e[0] = seq + 1u;
    h[0] = F1_MAGIC; h[1] = 1u; h[2] = seq + 1u;
    __sync_lock_release(&h[4]);
}

IMG_FN static void f1_event(cm_t *c, u32 kind, const u32 *r)
{
    volatile u32 *h, *e;
    const volatile u32 *det = (const volatile u32 *)F1_DET;
    u32 now, seq, i, key = 0u;
    if (!c || !c->dg_buf || kind >= 32u || (kind < 17u && kind != 8u)) return;
    h = (volatile u32 *)(c->dg_buf + F1_OFF);
    h[64u + kind] += 1u;
    now = *(volatile u32 *)CM_MS_CLOCK;
    if (kind == 8u) {
        if (!r || !JL_IN((u32)r) || !r[0]) return;
        key = r[0];
        if (key == h[14] && now - h[32u + kind] < 100u) return;
    } else if (kind > 18u && !F1_ALWAYS_LOG(kind)) {
        u32 prev = h[96u + kind];
        h[96u + kind] = now;
        if (prev && now - prev < 500u) return;
    }
    if (__sync_lock_test_and_set(&h[5], 1u)) { h[7] += 1u; return; }
    seq = h[3];
    e = (volatile u32 *)(c->dg_buf + F1_TL + (seq & (F1_TL_N - 1u)) * F1_TL_SZ);
    for (i = 0; i < F1_TL_SZ / 4u; i++) e[i] = 0u;
    e[1] = now; e[2] = kind;
    if (r && !((u32)r & 3u) && JL_IN((u32)r) && JL_IN((u32)(r + 7))) {
        e[3] = r[0]; e[4] = r[1]; e[5] = r[2]; e[6] = r[7];
    }
    e[7] = det[0]; e[8] = det[1]; e[9] = det[0x34u / 4u]; e[10] = det[0x38u / 4u];
    for (i = 0; i < 5u; i++) e[11u + i] = det[0x3Cu / 4u + i];
    if (kind == 8u) h[14] = key;
    h[32u + kind] = now;
    e[0] = seq + 1u;
    h[0] = F1_MAGIC; h[1] = 1u; h[3] = seq + 1u;
    __sync_lock_release(&h[5]);
}
