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
} lv_inst_t;

typedef struct {
    volatile u32 gen, on;
    s16 A[10];
    u16 U[3 * LV_N + 1];
    u32 calls, tone_seen, cm_seen, cm_writes, tone_writes, restores;
    lv_inst_t inst[2];
} lv_t;

/* lut_load: the LUT is off (or about to change). */
IMG_FN static void lut_lv_off(custom_disp_state *s)
{
    lv_t *L = (lv_t *)s->lv_mem;
    if (!L) return;
    L->on = 0u;
    __asm__ volatile ("dsb sy" ::: "memory");
    L->gen = L->gen + 1u;
}

/* lut_load: table t (WL3L u16 data) loaded with strength `str` (256 = 100 %). */
IMG_FN static void lut_lv_fit(custom_disp_state *s, const u16 *t, u32 str)
{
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
    u32 gen = L->gen, on = L->on, changed = gen != I->applied;
    if (on) {
        if ((I->have & 0x100u) && (cm || changed)) {
            lv_cmat(L->A, I->cm, I->tcm);
            ((void (*)(u32, const s16 *))LV_CMAT_W)(h, I->tcm);
            ++L->cm_writes;
        }
        for (u32 i = 0; i < 6u; ++i) {
            if (!(I->have & (1u << i)) || !((fresh >> i) & 1u || changed)) continue;
            lv_tone(I->tone[i], L->U + (i >> 1) * LV_N, I->tmp);
            ((void (*)(u32, u32, u32, const u16 *))LV_TONE_W)(h, i & 1u, i >> 1, I->tmp);
            ++L->tone_writes;
        }
    } else if (changed) {
        if (I->have & 0x100u) ((void (*)(u32, const s16 *))LV_CMAT_W)(h, I->cm);
        for (u32 i = 0; i < 6u; ++i)
            if (I->have & (1u << i)) ((void (*)(u32, u32, u32, const u16 *))LV_TONE_W)(h, i & 1u, i >> 1, I->tone[i]);
        ++L->restores;
    }
    I->applied = gen;
    if (c->dg_buf) {
        volatile u32 *d = (volatile u32 *)(c->dg_buf + LV_LOG);
        d[0] = 0x5650564Cu;   /* 'LVPV' */
        d[1] = L->calls; d[2] = L->tone_seen; d[3] = L->cm_seen; d[4] = L->cm_writes; d[5] = L->tone_writes;
        d[6] = L->restores; d[7] = gen | on << 16;
        d[8] = (u32)L->inst[0].have | (u32)L->inst[1].have << 16;
        d[9] = *(volatile u32 *)CM_MS_CLOCK;
        for (u32 i = 0; i < 9u; ++i) d[10u + i] = (u32)(s32)L->A[i];
    }
    return LV_KIND;
}
#undef s64
#undef s32
