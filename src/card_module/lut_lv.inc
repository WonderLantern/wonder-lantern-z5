/* B108 LUT live-view preview (-DLUT_LV; user 2026-12-06 "LUT有可能做取景界面预览吗" / "直接开始").
 * Firmware B108 (research/lut/build_lutlv_fw.py) calls kind 58 after the stock live-view parameter apply
 * 0x100D16C2 returned 0, only from the five live-view / movie return sites: r[0] = MIPU handle (byte +4 = instance
 * 0/1), r[1] = parameter struct, r[2] = result. Still capture is not hooked: photos keep the exact 3D LUT at encode.
 *
 * lut_load (menu / boot, normal task) fits the selected table and strength once (lut_lv.h: 3x3 matrix A + three
 * 17-point curves U). Here, per instance:
 *   - whenever the stock passes them, the stock CMAT (params +0x54, s16[10]) and the six TONE tables (+0x5C, six
 *     pointers, u16[206], slot i = bank i & 1, channel i >> 1) are copied (the stock passes TONE only at live-view
 *     start and on Picture Control changes, CMAT with white balance);
 *   - LUT on: CMAT' = A x stock, TONE'_i = U_(i>>1) after stock_i, written with the stock writers 0x10125ED4 /
 *     0x10125F84 when the stock just wrote its own or the LUT changed;
 *   - LUT switched off: the copies are written back once.
 * Nothing here reads files or waits. Readout 'LVPV' at DIAG LV_LOG: [1] calls [2] TONE passes seen [3] CMAT passes
 * seen [4] CMAT writes [5] TONE writes [6] restores [7] gen | on << 16 [8] have bits inst 0 | inst 1 << 16
 * [9] last ms [10..18] A. camera_verified: false.
 */
#define LV_KIND 58u
#define LV_LOG  0x1BF00u
#ifdef LUT_POP_PROBE
#error "LUT_LV readout shares DIAG space with the pop probe maps"
#endif
#define LV_CMAT_W 0x10125ED5u   /* (handle, s16[10]) */
#define LV_TONE_W 0x10125F85u   /* (handle, bank, channel, u16[206]) */
#define LV_G60_W  0x10126365u   /* (handle, index 0..2, u16[66 / 66 / 130]) */
#define LV_G64_W  0x10126173u   /* (handle, r1, r2, u16[66]) */

#define s32 s32_v
#define s64 long long
#define LUT_FN __attribute__((section(".z5img.cm"), noinline, used, \
                              optimize("O2", "no-tree-loop-distribute-patterns"))) static
#include "lut_lv.h"
#undef LUT_FN

typedef struct {
    s16 cm[10];
    u16 have;                   /* bits 0-5 tone slots, bit 8 cmat */
    u16 pad;
    u32 applied;
    u16 tone[6][206];
    u16 tmp[206];
    s16 tcm[10];
#ifdef LV_REFRESH
    /* B125: our own parameter block (only +0x00 global config and +0x5C tone tables) for an extra stock apply */
    u16 otone[6][206];
    u32 optr[6], own[0xD0u / 4u], refresh, refreshes;
#endif
#ifdef LV_PROBE
    /* B121 diagnostic: stock params +0x60 (three tables: 66, 66, 130 u16) and +0x64 (six tables of 66 u16, slot i =
     * r1 i & 1, r2 i >> 1 as the TONE writer), copied whenever passed; bits = written with our curve. */
    u16 g60[3][130], g64[6][66], have60, have64, dirty60, dirty64, mono60, mono64, pad2[2];
    u32 seen60, seen64;
#endif
    u16 y84[258]; s16 h84[2][32];
} lv_inst_t;

typedef struct {
    volatile u32 gen, on;
    s16 A[10];
    u16 U[3 * LV_N + 1];
    u32 calls, tone_seen, cm_seen, cm_writes, tone_writes, restores;
    lv_inst_t inst[2];
#ifdef LV_MIST
    /* B120: the LUT fit lives here; A / U above are the curves written (LUT after the soft-focus curve), rebuilt
     * only in the live-view callback when the LUT generation or the soft-focus mode changes. */
    s16 AL[10];
    u16 UL[3 * LV_N + 1];
    volatile u32 lut_on, lut_gen;
    u32 lut_seen, mist, mist_rebuilds;
#endif
#ifdef LV_RESEND
    /* B123: tone tables latch only inside the stock setup apply (message 0x42190802). After a change the callback
     * asks; the module task re-posts the stock's last setup message (same parameter block). */
    volatile u32 resend_req;
    u32 resend_done, resend_calls, resend_ms, resends, resend_skips;
#endif
#ifdef LV_PCKICK
    /* B126: after a change the module task re-selects the current Picture Control (stock 0x1045653C, setting
     * 0x525), which makes the stock re-send the full live-view parameters; if no table frame follows within
     * 300 ms it selects a neighbour and switches back. Counters for PTP. */
    volatile u32 kick_req;
    u32 kick_done, kick_stage, kick_ms, kick_tone, kick_idx, kicks, kick_ok, kick_toggles;
#ifdef LV_PCKICK_FAST
    u32 kick_back_ms, kick_retries, kick_misses;
#endif
#endif
#ifdef LV_REFRESH
    u8 cfg[0x80];
    volatile u32 have_cfg, refresh_req;
#endif
#ifdef LV_DIAG
    /* B124 readout: [0] ordinary frame, [1] frame where the stock passed TONE (+0x5C). Non-null fields of the
     * parameter block (+0x00..+0xFC, bit = offset / 4), params[0] pointer and its first 64 bytes, call count. */
    u32 dg_mask[2][2], dg_p0[2], dg_n[2];
    u8 dg_b0[2][64];
#endif
    s16 fit84[274]; u32 active84,ny84,nh84,nt84;
    volatile u32 adl; u32 adl_ms;   /* S97 */
} lv_t;
#include "lv84.inc"

#ifdef LV_MIST
/* Soft-focus tone curve (17 points, Q12, display domain), a global stand-in for the photo blend (soft_core.h):
 * white  y' = y + k/256 (G - y), G ~ mu + rho (y - mu) -> y + k (1 - rho)/256 (mu - y), rho 0.6, mu 1767 (110/255);
 * black  y' = y + k G (1 - y) / 2^20 (Q4 G of the highlight measure h = (y - 176) 826 / 256), G ~ 16 h + 64 (a global
 *        curve has no neighbourhood, so the pixel's own highlight stands in for the blurred one, plus a small veil).
 * camera_verified: false; the photo keeps the spatial filter. */
IMG_FN static void lv_mist_curve(u32 mode, u32 k, u16 *M)
{
    for (u32 i = 0; i < LV_N; ++i) {
        s32 y = (s32)(i * 256u), o = y;
        if (mode && mode <= 3u) {
            o = y + (((s32)k * 102 * (1767 - y)) >> 16);
        } else if (mode) {
            s32 y8 = (y * 255 + 2048) >> 12, h = ((y8 - 176) * 826) >> 8;
            if (h < 0) h = 0;
            if (h > 255) h = 255;
            s32 g16 = h * 16 + 64;
            o = y + (((s32)k * g16 * (4096 - y)) >> 20);
        }
        if (o < 0) o = 0;
        if (o > 4096) o = 4096;
        if (i && o < (s32)M[i - 1u]) o = M[i - 1u];
        M[i] = (u16)o;
    }
}

/* S97: Active D-Lighting stand-in, 17 points Q12 (volatile stores: no constant table). level 1 low .. 4 extra high */
IMG_FN __attribute__((noinline)) static void s97_lift(u32 level, u16 *D)
{
    volatile u32 w[5];
    w[0] = 0x1B140800u; w[1] = 0x18191B1Cu; w[2] = 0x0D111416u; w[3] = 0x01020508u; w[4] = 0u;
    u32 k = (0x1A15100Au >> (((level - 1u) & 3u) * 8u)) & 255u;   /* 10, 16, 21, 26 sixteenths */
    u32 prev = 0u;
    for (u32 i = 0u; i < LV_N; ++i) {
        u32 y = i * 256u + ((w[i >> 2] >> ((i & 3u) * 8u)) & 255u) * k;   /* delta * 16 (8 bit -> Q12) * k / 16 */
        if (y > 4096u) y = 4096u;
        if (y < prev) y = prev;
        D[i] = (u16)y;
        prev = y;
    }
}

/* U = base after M per channel; base is the LUT curve or the identity. Also A = LUT matrix or identity. */
IMG_FN static void lv_mist_rebuild(lv_t *L, u32 mode, u32 k)
{
    u16 M[LV_N];
    lv_mist_curve(mode & 255u, k, M);
    if (mode >> 8) {                                     /* S97: M after the lift */
        u16 D[LV_N], S[LV_N];
        s97_lift(mode >> 8, D);
        for (u32 i = 0; i < LV_N; ++i) S[i] = M[i];
        for (u32 i = 0; i < LV_N; ++i) {
            u32 seg = (u32)D[i] >> 8, f = D[i] & 255u;
            M[i] = seg >= LV_N - 1u ? S[LV_N - 1u] : (u16)(S[seg] + ((((s32)S[seg + 1u] - (s32)S[seg]) * (s32)f) >> 8));
        }
    }
    for (u32 i = 0; i < 10u; ++i) L->A[i] = L->lut_on ? L->AL[i] : (s16)(i == 0u || i == 4u || i == 8u ? 1024 : 0);
    if (!L->lut_on) L->A[9] = 0;
    for (u32 c = 0; c < 3u; ++c)
        for (u32 i = 0; i < LV_N; ++i) {
            u32 x = M[i], seg = x >> 8, f = x & 255u;
            s32 a, b;
            if (L->lut_on) {
                a = L->UL[c * LV_N + (seg < LV_N ? seg : LV_N - 1u)];
                b = L->UL[c * LV_N + (seg + 1u < LV_N ? seg + 1u : LV_N - 1u)];
            } else {
                a = (s32)(seg * 256u); b = (s32)((seg + 1u) * 256u);
            }
            L->U[c * LV_N + i] = (u16)(seg >= LV_N - 1u ? (L->lut_on ? a : 4096) : a + (((b - a) * (s32)f) >> 8));
        }
}
#endif

#ifdef LV_PROBE
/* Monotonic, non-trivial u16 curve of n entries? A trailing 0 is an end mark (B121 camera: +0x64 = 0, 64 .. 4095, 0). */
IMG_FN static u32 lv_is_curve(const u16 *t, u32 n)
{
    if (n > 2u && !t[n - 1u]) --n;
    if (t[n - 1u] < 256u || t[n - 1u] <= t[0]) return 0u;
    for (u32 i = 1; i < n; ++i) if (t[i] < t[i - 1u]) return 0u;
    return 1u;
}

/* out = M17 (Q12) after st, scaled to st's own maximum (st[n-1]), every entry. */
IMG_FN static void lv_curve_n(const u16 *st, u32 n, const u16 *u, u16 *out)
{
    if (n > 2u && !st[n - 1u]) { out[n - 1u] = 0u; --n; }
    u32 M = st[n - 1u], prev = 0u;
    for (u32 i = 0; i < n; ++i) {
        u32 v = st[i] > M ? M : st[i];
        u32 pos = lv_udiv(v << 16, M), k = pos >> 12, f = pos & 4095u;
        s32 y = k >= LV_N - 1 ? (s32)u[LV_N - 1] * 16 : (s32)u[k] * 16 + ((((s32)u[k + 1] - (s32)u[k]) * (s32)f) >> 8);
        u32 o = ((u32)y * M + 32768u) >> 16;
        if (o < prev) o = prev;
        if (o > M) o = M;
        out[i] = (u16)o;
        prev = o;
    }
}
#endif

#ifdef LV_MIST
IMG_FN static lv_t *lut_lv_alloc(custom_disp_state *s)
{
    if (!s->lv_mem) {
        lv_t *n = (lv_t *)FW(alloc_fn, FW_ALLOC)(sizeof(lv_t), 0);
        if (!n) return 0;
        u32 *w = (u32 *)n;
        for (u32 i = 0; i < sizeof(lv_t) / 4u; ++i) w[i] = 0u;
        __asm__ volatile ("dsb sy" ::: "memory");
        s->lv_mem = (u32)n;
    }
    return (lv_t *)s->lv_mem;
}

/* lut_load: the LUT is off (or about to change). The callback rebuilds A / U. */
IMG_FN static void lut_lv_off(custom_disp_state *s)
{
    lv_t *L = lut_lv_alloc(s);
    if (!L) return;
    L->lut_on = 0u;
    __asm__ volatile ("dsb sy" ::: "memory");
    L->lut_gen = L->lut_gen + 1u;
}
#else
/* lut_load: the LUT is off (or about to change). */
IMG_FN static void lut_lv_off(custom_disp_state *s)
{
    lv_t *L = (lv_t *)s->lv_mem;
    if (!L) return;
    L->on = 0u;
    __asm__ volatile ("dsb sy" ::: "memory");
    L->gen = L->gen + 1u;
}
#endif

/* lut_load: table t (WL3L u16 data) loaded with strength `str` (256 = 100 %). */
IMG_FN static void lut_lv_fit(custom_disp_state *s, const u16 *t, u32 str)
{
#ifdef LV_MIST
    lv_t *M = lut_lv_alloc(s);
    if (!M) return;
    M->lut_on = 0u;
    __asm__ volatile ("dsb sy" ::: "memory");
    M->active84=lv84_load(M,s);
    if (!M->active84) lv_fit(t, str, M->AL, M->UL);
    __asm__ volatile ("dsb sy" ::: "memory");
    M->lut_on = 1u;
    M->lut_gen = M->lut_gen + 1u;
    return;
#endif
    if (!s->lv_mem) {
        lv_t *n = (lv_t *)FW(alloc_fn, FW_ALLOC)(sizeof(lv_t), 0);
        if (!n) return;
        u32 *w = (u32 *)n;
        for (u32 i = 0; i < sizeof(lv_t) / 4u; ++i) w[i] = 0u;
        __asm__ volatile ("dsb sy" ::: "memory");
        s->lv_mem = (u32)n;
    }
    lv_t *L = (lv_t *)s->lv_mem;
    L->on = 0u;
    __asm__ volatile ("dsb sy" ::: "memory");
    lv_fit(t, str, L->A, L->U);
    __asm__ volatile ("dsb sy" ::: "memory");
    L->on = 1u;
    L->gen = L->gen + 1u;
}

IMG_FN static u32 lut_lv_mipu(cm_t *c, u32 *r)
{
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    if (!s || !s->lv_mem || r[2]) return LV_KIND;
    lv_t *L = (lv_t *)s->lv_mem;
    u32 h = r[0];
    const u32 *p = (const u32 *)r[1];
    if (!h || !p || (h & 3u) || ((u32)p & 3u)) return LV_KIND;
    u32 k = *(const volatile u8 *)(h + 4u);
    if (k > 1u) return LV_KIND;
    lv_inst_t *I = &L->inst[k];
    ++L->calls;
#ifdef LV_DIAG
    {
        u32 w = p[0x5Cu / 4u] ? 1u : 0u, m0 = 0u, m1 = 0u;
        for (u32 i = 0; i < 32u; ++i) { if (p[i]) m0 |= 1u << i; if (p[32u + i]) m1 |= 1u << i; }
        L->dg_mask[w][0] = m0; L->dg_mask[w][1] = m1; L->dg_p0[w] = p[0]; ++L->dg_n[w];
        const u8 *b0 = (const u8 *)p[0];
        if (b0 && (u32)b0 >= 0xC0000000u && (u32)b0 < 0xD0000000u)
            for (u32 i = 0; i < 64u; ++i) L->dg_b0[w][i] = b0[i];
    }
#endif
#ifdef LV_MIST
    {
        u32 want = s->soft_mode <= 6u && !vui_video(c) ? s->soft_mode : 0u, lg = L->lut_gen;
        if (!vui_video(c)) want |= L->adl << 8;          /* S97 */
        if (lg != L->lut_seen || want != L->mist) {
            L->on = 0u;
            L->lut_seen = lg;
            L->mist = want;
#ifdef LV_PROBE
            lv_mist_rebuild(L, want, want ? soft_k(want && want <= 3u ? 3u : want) : 0u);
#else
            lv_mist_rebuild(L, want, (want & 255u) ? soft_k(want & 255u) : 0u);
#endif
            ++L->mist_rebuilds;
            L->on = L->lut_on || want;
            L->gen = L->gen + 1u;
#ifdef LV_RESEND
            if (!p[0x5Cu / 4u]) L->resend_req = L->resend_req + 1u;   /* not a table pass: the writes will not stick */
#endif
#ifdef LV_PCKICK
            if (!p[0x5Cu / 4u]) L->kick_req = L->kick_req + 1u;
#endif
#ifdef LV_REFRESH
            if (!p[0x5Cu / 4u]) L->refresh_req = L->refresh_req + 1u;
#endif
        }
    }
#endif
    u32 fresh = 0u;
    const u32 *tp = (const u32 *)p[0x5Cu / 4u];
    if (tp && !((u32)tp & 3u)) {
        ++L->tone_seen;
        for (u32 i = 0; i < 6u; ++i) {
            const u32 *src = (const u32 *)tp[i];
            if (!src || ((u32)src & 3u)) continue;
            u32 *dst = (u32 *)I->tone[i];
            for (u32 w = 0; w < 103u; ++w) dst[w] = src[w];
            I->have |= (u16)(1u << i);
            fresh |= 1u << i;
        }
    }
    const s16 *cm = (const s16 *)p[0x54u / 4u];
    if (cm && !((u32)cm & 1u)) {
        ++L->cm_seen;
        for (u32 i = 0; i < 10u; ++i) I->cm[i] = cm[i];
        I->have |= 0x100u;
    }
#ifdef LV_PROBE
    {
        const u32 *g = (const u32 *)p[0x60u / 4u];
        if (g && !((u32)g & 3u)) {
            ++I->seen60;
            for (u32 i = 0; i < 3u; ++i) {
                const u16 *src = (const u16 *)g[i];
                u32 n = i == 2u ? 130u : 66u;
                if (!src || ((u32)src & 3u)) continue;
                for (u32 w = 0; w < n; ++w) I->g60[i][w] = src[w];
                I->have60 |= (u16)(1u << i);
                if (lv_is_curve(I->g60[i], n)) I->mono60 |= (u16)(1u << i); else I->mono60 &= (u16)~(1u << i);
                I->dirty60 &= (u16)~(1u << i);
            }
        }
        g = (const u32 *)p[0x64u / 4u];
        if (g && !((u32)g & 3u)) {
            ++I->seen64;
            for (u32 i = 0; i < 6u; ++i) {
                const u16 *src = (const u16 *)g[i];
                if (!src || ((u32)src & 3u)) continue;
                for (u32 w = 0; w < 66u; ++w) I->g64[i][w] = src[w];
                I->have64 |= (u16)(1u << i);
                if (lv_is_curve(I->g64[i], 66u)) I->mono64 |= (u16)(1u << i); else I->mono64 &= (u16)~(1u << i);
                I->dirty64 &= (u16)~(1u << i);
            }
        }
        /* white weak -> +0x60 only, white medium -> +0x64 only, white strong -> all; always the strong white curve */
        u32 m = L->mist, want60 = L->on && (m == 1u || m == 3u), want64 = L->on && (m == 2u || m == 3u);
        if (L->gen != I->applied || g || p[0x60u / 4u]) {
            for (u32 i = 0; i < 3u; ++i) {
                u32 n = i == 2u ? 130u : 66u;
                if (!(I->have60 & (1u << i))) continue;
                if (want60 && (I->mono60 & (1u << i))) {
                    lv_curve_n(I->g60[i], n, L->U, I->tmp);
                    ((void (*)(u32, u32, const u16 *))LV_G60_W)(h, i, I->tmp);
                    I->dirty60 |= (u16)(1u << i);
                } else if (I->dirty60 & (1u << i)) {
                    ((void (*)(u32, u32, const u16 *))LV_G60_W)(h, i, I->g60[i]);
                    I->dirty60 &= (u16)~(1u << i);
                }
            }
            for (u32 i = 0; i < 6u; ++i) {
                if (!(I->have64 & (1u << i))) continue;
                if (want64 && (I->mono64 & (1u << i))) {
                    lv_curve_n(I->g64[i], 66u, L->U + (i >> 1) * LV_N, I->tmp);
                    ((void (*)(u32, u32, u32, const u16 *))LV_G64_W)(h, i & 1u, i >> 1, I->tmp);
                    I->dirty64 |= (u16)(1u << i);
                } else if (I->dirty64 & (1u << i)) {
                    ((void (*)(u32, u32, u32, const u16 *))LV_G64_W)(h, i & 1u, i >> 1, I->g64[i]);
                    I->dirty64 &= (u16)~(1u << i);
                }
            }
        }
    }
#endif
#ifdef LV_REFRESH
    {
        const u8 *g0 = (const u8 *)p[0];
        if (g0 && p[0x5Cu / 4u] && (u32)g0 >= 0xC0000000u && (u32)g0 < 0xD0000000u) {
            for (u32 i = 0; i < 0x80u; ++i) L->cfg[i] = g0[i];
            L->have_cfg = 1u;
        }
    }
#endif
    u32 gen = L->gen, on = L->on, changed = gen != I->applied;
#ifdef LV_PROBE
    if (on && (L->mist == 1u || L->mist == 2u) && !L->lut_on) {
        if (changed) {                                  /* TONE stays stock for these two test levels */
            for (u32 i = 0; i < 6u; ++i)
                if (I->have & (1u << i)) ((void (*)(u32, u32, u32, const u16 *))LV_TONE_W)(h, i & 1u, i >> 1, I->tone[i]);
        }
    } else
#endif
    if (on) {
        if ((I->have & 0x100u) && (cm || changed)) {
            lv_cmat(L->A, I->cm, I->tcm);
            ((void (*)(u32, const s16 *))LV_CMAT_W)(h, I->tcm);
            ++L->cm_writes;
        }
        for (u32 i = 0; i < 6u; ++i) {
            if (!(I->have & (1u << i)) || !((fresh >> i) & 1u || changed)) continue;
            if (L->lut_on && L->active84 && !L->mist) {
                lv84_tone(I->tone[i],L->fit84+10u+(i>>1)*65u,I->tmp);
                L->nt84++;
            } else lv_tone(I->tone[i], L->U + (i >> 1) * LV_N, I->tmp);
            ((void (*)(u32, u32, u32, const u16 *))LV_TONE_W)(h, i & 1u, i >> 1, I->tmp);
            ++L->tone_writes;
        }
    } else if (changed) {
        if (I->have & 0x100u) ((void (*)(u32, const s16 *))LV_CMAT_W)(h, I->cm);
        for (u32 i = 0; i < 6u; ++i)
            if (I->have & (1u << i)) ((void (*)(u32, u32, u32, const u16 *))LV_TONE_W)(h, i & 1u, i >> 1, I->tone[i]);
        ++L->restores;
    }
    if (on && L->lut_on && L->active84) lv84_color(L,h,p,I);
    I->applied = gen;
#ifdef LV_REFRESH
    /* A level change outside a table frame: one extra stock apply with the global config and our tone tables. */
    if (L->refresh_req != I->refresh && !p[0x5Cu / 4u] && L->have_cfg && (I->have & 0x3Fu) == 0x3Fu) {
        I->refresh = L->refresh_req;
        for (u32 i = 0; i < 6u; ++i) {
            if (on) lv_tone(I->tone[i], L->U + (i >> 1) * LV_N, I->otone[i]);
            else for (u32 w = 0; w < 206u; ++w) I->otone[i][w] = I->tone[i][w];
            I->optr[i] = (u32)I->otone[i];
        }
        for (u32 i = 0; i < 0xD0u / 4u; ++i) I->own[i] = 0u;
        I->own[0] = (u32)L->cfg;
        I->own[0x5Cu / 4u] = (u32)I->optr;
        __asm__ volatile ("dsb sy" ::: "memory");
        ((u32 (*)(u32, const u32 *, u32, u32))0x100D16C3u)(h, I->own, 0u, 0u);
        ++I->refreshes;
    }
#endif
    if (c->dg_buf) {
        volatile u32 *d = (volatile u32 *)(c->dg_buf + LV_LOG);
        d[0] = 0x5650564Cu;   /* 'LVPV' */
        d[1] = L->calls; d[2] = L->tone_seen; d[3] = L->cm_seen; d[4] = L->cm_writes; d[5] = L->tone_writes;
        d[6] = L->restores; d[7] = gen | on << 16;
        d[8] = (u32)L->inst[0].have | (u32)L->inst[1].have << 16;
        d[9] = *(volatile u32 *)CM_MS_CLOCK;
        d[21]=L->nt84; d[22]=L->ny84; d[23]=L->nh84;
        for (u32 i = 0; i < 9u; ++i) d[10u + i] = (u32)(s32)L->A[i];
#ifdef LV_MIST
        d[19] = L->mist | L->lut_on << 8 | L->mist_rebuilds << 16;   /* B120 */
#endif
#ifdef LV_RESEND
        d[20] = L->resends | L->resend_skips << 16;                  /* B123 */
#endif
    }
    return LV_KIND;
}
#ifdef LV_RESEND
#define LV_SETUP_BASE 0x100B2FCCu   /* ROM literal: stock setup block (C1.50: 0xC236FB98), 0x100B2C4E */
#define LV_SETUP_POST 0x100D1FCBu   /* (message node) queue send for index 0 */
#define LV_SETUP_MSG  0x42190802u
/* Module task (burst_task): re-post the stock's last live-view setup message once per change. */
IMG_FN static void lut_lv_resend(cm_t *c)
{
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    if (!s || !s->lv_mem) return;
    lv_t *L = (lv_t *)s->lv_mem;
    u32 req = L->resend_req;
    if (req == L->resend_done) return;
    u32 now = *(const volatile u32 *)CM_MS_CLOCK, ui = *(const volatile u8 *)VUI_UI;
    if (now - L->resend_ms < 300u || *(const volatile u8 *)VUI_APP != 3u || (ui && ui != 3u)) return;
    if (L->calls == L->resend_calls) return;          /* no live-view frame since the last post: wait */
    u32 base = *(const u32 *)LV_SETUP_BASE;
    L->resend_done = req;
    if (base < 0xC0000000u || base >= 0xD0000000u || (base & 3u) ||
        *(const volatile u32 *)(base + 0x28u) != LV_SETUP_MSG || *(const volatile u32 *)(base + 0x2Cu) != base + 0x34u) {
        ++L->resend_skips;
        return;
    }
    L->resend_calls = L->calls;
    L->resend_ms = now;
    ++L->resends;
    ((void (*)(u32))LV_SETUP_POST)(base + 0x18u);
}
#endif
#ifdef LV_PCKICK
#define LV_PC_INDEX  0x10456515u   /* () -> current photo Picture Control index (setting 0x525) */
#define LV_PC_SELECT 0x1045653Du   /* (index) -> stock select, as the menu rows 0x104E3214.. */
#ifdef LV_PCKICK_FAST
/* B127 (B126 camera: a same-index re-select triggered 1 of 10, the neighbour toggle 9 of 10): toggle at once,
 * switch back after 80 ms, check for a table frame within 500 ms, else retry once with 150 ms. */
#define LV_KICK_BACK_MS  80u
#define LV_KICK_RETRY_MS 150u
/* S97: module task: which lift the live view should have (0 = none) */
IMG_FN __attribute__((noinline)) static void s97_poll(cm_t *c, lv_t *L, u32 now)
{
    if (L->adl_ms && now - L->adl_ms < 250u) return;
    L->adl_ms = now | 1u;
    lp_t *p = (BTP(c) && BTP(c)->lp_mem) ? (lp_t *)BTP(c)->lp_mem : 0;
    u32 v = 0u;
    if (p && p->enabled && (*(const volatile u32 *)LP_RAM_168C_ADDR & 0xFFu) == 0u)
        v = ((u32 (*)(u32))(LP_FN_MENU_GET | 1u))(0x527u) & 0xFFu;
    if (p) p->diag_lv_pack = 0xAD00u | (v & 15u);
    L->adl = (v >= 2u && v <= 5u) ? v - 1u : (v == 10u ? 2u : 0u);
}

IMG_FN static void lut_lv_kick_start(lv_t *L, u32 now, u32 back)
{
    L->kick_back_ms = back;
    L->kick_ms = now;
    L->kick_stage = 2u;
    ((u32 (*)(u32))LV_PC_SELECT)(L->kick_idx ? 0u : 1u);
}

IMG_FN static void lut_lv_kick(cm_t *c)
{
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    if (!s || !s->lv_mem) return;
    lv_t *L = (lv_t *)s->lv_mem;
    u32 now = *(const volatile u32 *)CM_MS_CLOCK, ui = *(const volatile u8 *)VUI_UI;
    u32 live = *(const volatile u8 *)VUI_APP == 3u && (!ui || ui == 3u);
    s97_poll(c, L, now);
    if (L->kick_stage == 2u) {                      /* on the neighbour: switch back */
        if (now - L->kick_ms < L->kick_back_ms) return;
        if (((u32 (*)(void))LV_PC_INDEX)() != (L->kick_idx ? 0u : 1u)) {
            L->kick_stage=0u; return;
        }
        L->kick_stage = 3u;
        L->kick_ms = now;
        L->kick_tone = L->tone_seen;                 /* count only table frames after the switch back */
        ++L->kick_toggles;
        ((u32 (*)(u32))LV_PC_SELECT)(L->kick_idx);
        return;
    }
    if (L->kick_stage == 3u) {                      /* back: did a table frame come? */
        if (L->tone_seen != L->kick_tone) { L->kick_stage = 0u; ++L->kick_ok; return; }
        if (now - L->kick_ms < 500u) return;
        if (L->kick_back_ms == LV_KICK_BACK_MS && live) {   /* first try missed: once more, slower */
            ++L->kick_retries;
            lut_lv_kick_start(L, now, LV_KICK_RETRY_MS);
            return;
        }
        ++L->kick_misses;
        L->kick_stage = 0u;
        return;
    }
    u32 req = L->kick_req;
    if (req == L->kick_done || !live) return;
    s32 idx = ((s32 (*)(void))LV_PC_INDEX)();
    L->kick_done = req;
    if (idx < 0 || idx > 0x24) return;
    L->kick_idx = (u32)idx;
    L->kick_tone = L->tone_seen;
    ++L->kicks;
    lut_lv_kick_start(L, now, LV_KICK_BACK_MS);
}
#else
/* Module task (burst_task, every 50 ms). */
IMG_FN static void lut_lv_kick(cm_t *c)
{
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    if (!s || !s->lv_mem) return;
    lv_t *L = (lv_t *)s->lv_mem;
    u32 now = *(const volatile u32 *)CM_MS_CLOCK, ui = *(const volatile u8 *)VUI_UI;
    u32 live = *(const volatile u8 *)VUI_APP == 3u && (!ui || ui == 3u);
    if (L->kick_stage == 1u) {                      /* waiting for the table frame after the re-select */
        if (L->tone_seen != L->kick_tone) { L->kick_stage = 0u; ++L->kick_ok; return; }
        if (now - L->kick_ms < 300u) return;
        if (!live) { L->kick_stage = 0u; return; }
        u32 other = L->kick_idx ? 0u : 1u;            /* a neighbour among the standard controls */
        L->kick_stage = 2u;
        L->kick_ms = now;
        ((u32 (*)(u32))LV_PC_SELECT)(other);
        return;
    }
    if (L->kick_stage == 2u) {                      /* switch back */
        if (now - L->kick_ms < 150u) return;
        L->kick_stage = 0u;
        ++L->kick_toggles;
        ((u32 (*)(u32))LV_PC_SELECT)(L->kick_idx);
        return;
    }
    u32 req = L->kick_req;
    if (req == L->kick_done || !live || now - L->kick_ms < 200u) return;
    s32 idx = ((s32 (*)(void))LV_PC_INDEX)();
    L->kick_done = req;
    if (idx < 0 || idx > 0x24) return;
    L->kick_idx = (u32)idx;
    L->kick_tone = L->tone_seen;
    L->kick_ms = now;
    L->kick_stage = 1u;
    ++L->kicks;
    ((u32 (*)(u32))LV_PC_SELECT)((u32)idx);
}
#endif
#endif
#undef s64
#undef s32
