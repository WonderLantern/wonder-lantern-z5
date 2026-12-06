/* LUT live-view preview math (B108; lut_lv_model.py is the reference, bit for bit). The live-view ISP cannot run a 3D
 * table; it has a 3x3 colour matrix on linear RGB (CMAT, Q10) followed by per-channel tone tables (TONE, 206 points
 * from linear to display). The LUT is approximated as
 *     out_c = U_c( S( (A * S^-1(in))_c ) )
 * with S ~ display gamma (here l = (4x^2 + x^3) / 5), U_c the LUT's neutral axis per channel (17 points, Q12) and A a
 * 3x3 matrix with rows summing to 1 (neutrals stay on U), fitted by weighted least squares over the 17^3 nodes.
 * On the camera: CMAT' = A * stock CMAT, TONE'_c = U_c after the stock TONE_c (scaled to the stock maximum).
 *
 * lv_fit:  WL3L table (u16, red fastest, 65535 = 1) + strength (256 = 100 %) -> A (s16[9], Q10), U (u16[3][17], Q12)
 * lv_tone: stock u16[206] + U_c -> u16[206]
 * lv_cmat: A (s16[9]) x stock s16[10] -> s16[10] (element 9 copied)
 * The includer defines u8, u16, u32, s16, s32, s64 and LUT_FN. Hardware divide only (Cortex-A7 sdiv/udiv); no tables
 * in .rodata, no library calls, no 64-bit shifts by a variable.
 */
#define LV_N 17

static inline __attribute__((always_inline)) s32 lv_sdiv(s32 n, s32 d)
{
    s32 q;
    __asm__ (".arch_extension idiv\n\tsdiv %0, %1, %2" : "=r"(q) : "r"(n), "r"(d));
    return q;
}

static inline __attribute__((always_inline)) u32 lv_udiv(u32 n, u32 d)
{
    u32 q;
    __asm__ (".arch_extension idiv\n\tudiv %0, %1, %2" : "=r"(q) : "r"(n), "r"(d));
    return q;
}

LUT_FN s32 lv_lin(s32 x)
{
    s32 x2 = (x * x) >> 12, x3 = (x2 * x) >> 12;
    return ((4 * x2 + x3) * 13107) >> 16;
}

/* Node value (Q12, 0..4096) of channel ch at node n, blended with the node input by the strength. */
LUT_FN s32 lv_node(const u16 *t, u32 n, u32 ch, s32 in, s32 strength)
{
    s32 v = (s32)((t[3u * n + ch] + (t[3u * n + ch] >> 12)) >> 4);
    return in + ((strength * (v - in) + 128) >> 8);
}

LUT_FN s32 lv_uinv(const u16 *u, s32 y)
{
    if (y <= (s32)u[0]) return 0;
    if (y >= (s32)u[LV_N - 1]) return 4096;
    s32 k = 0;
    while (k < LV_N - 2 && y >= (s32)u[k + 1]) ++k;
    s32 a = u[k], b = u[k + 1];
    if (b <= a) return k * 256;
    return k * 256 + lv_sdiv((y - a) * 256, b - a);
}

LUT_FN void lv_fit(const u16 *t, u32 strength, s16 *A, u16 *U)
{
    s32 L[LV_N];
    for (s32 k = 0; k < LV_N; ++k) L[k] = lv_lin(k * 256);
    for (u32 c = 0; c < 3u; ++c) {
        s32 prev = 0;
        for (s32 k = 0; k < LV_N; ++k) {
            s32 v = lv_node(t, (u32)((k * LV_N + k) * LV_N + k), c, k * 256, (s32)strength);
            if (v < prev) v = prev;
            if (v > 4096) v = 4096;
            U[c * LV_N + (u32)k] = (u16)v;
            prev = v;
        }
    }
    for (u32 c = 0; c < 3u; ++c) {
        u32 a = c == 0u ? 1u : 0u, b = c == 2u ? 1u : 2u;
        s64 S11 = 0, S12 = 0, S22 = 0, B1 = 0, B2 = 0;
        const u16 *u = U + c * LV_N;
        u32 n = 0;
        for (s32 bi = 0; bi < LV_N; ++bi)
            for (s32 gi = 0; gi < LV_N; ++gi)
                for (s32 ri = 0; ri < LV_N; ++ri, ++n) {
                    s32 idx[3] = { ri, gi, bi };
                    s32 hi = ri > gi ? ri : gi, lo = ri < gi ? ri : gi;
                    if (bi > hi) hi = bi;
                    if (bi < lo) lo = bi;
                    s32 w = hi - lo <= 8 ? 4 : 1;
                    s32 lc = L[idx[c]];
                    s32 d1 = L[idx[a]] - lc, d2 = L[idx[b]] - lc;
                    s32 tc = lv_lin(lv_uinv(u, lv_node(t, n, c, idx[c] * 256, (s32)strength)));
                    s32 e = tc - lc;
                    S11 += (s64)(w * d1) * d1; S12 += (s64)(w * d1) * d2; S22 += (s64)(w * d2) * d2;
                    B1 += (s64)(w * d1) * e; B2 += (s64)(w * d2) * e;
                }
        /* Bring every sum below 2^15 (shifting all by the same amount keeps the solution). */
        for (;;) {
            s64 m = S11 > S22 ? S11 : S22;
            s64 p = B1 < 0 ? -B1 : B1, q = B2 < 0 ? -B2 : B2, r = S12 < 0 ? -S12 : S12;
            if (p > m) m = p;
            if (q > m) m = q;
            if (r > m) m = r;
            if (m < 32768) break;
            S11 >>= 1; S12 >>= 1; S22 >>= 1; B1 >>= 1; B2 >>= 1;
        }
        s32 s11 = (s32)S11, s12 = (s32)S12, s22 = (s32)S22, b1 = (s32)B1, b2 = (s32)B2;
        s32 det = (s11 * s22 - s12 * s12) >> 12;
        s32 x1 = 0, x2 = 0;
        if (det >= 64) {
            x1 = lv_sdiv(b1 * s22 - b2 * s12, det);
            x2 = lv_sdiv(s11 * b2 - s12 * b1, det);
            if (x1 > 8192) x1 = 8192;
            if (x1 < -8192) x1 = -8192;
            if (x2 > 8192) x2 = 8192;
            if (x2 < -8192) x2 = -8192;
        }
        s32 qa = (x1 + 2) >> 2, qb = (x2 + 2) >> 2;
        A[3u * c + a] = (s16)qa;
        A[3u * c + b] = (s16)qb;
        A[3u * c + c] = (s16)(1024 - qa - qb);
    }
}

LUT_FN void lv_tone(const u16 *st, const u16 *u, u16 *out)
{
    u32 M = st[204];
    if (M < 256u) {
        for (u32 i = 0; i < 206u; ++i) out[i] = st[i];
        return;
    }
    u32 prev = 0;
    for (u32 i = 0; i < 205u; ++i) {
        u32 v = st[i] > M ? M : st[i];
        u32 pos = lv_udiv(v << 16, M);          /* 0..65536 */
        u32 k = pos >> 12, f = pos & 4095u;
        s32 y = k >= LV_N - 1 ? (s32)u[LV_N - 1] * 16 : (s32)u[k] * 16 + ((((s32)u[k + 1] - (s32)u[k]) * (s32)f) >> 8);
        u32 o = ((u32)y * M + 32768u) >> 16;     /* y <= 65536, M <= 65535: no overflow */
        if (o < prev) o = prev;
        if (o > M) o = M;
        out[i] = (u16)o;
        prev = o;
    }
    out[205] = st[205];
}

LUT_FN void lv_cmat(const s16 *A, const s16 *st, s16 *out)
{
    for (u32 r = 0; r < 3u; ++r)
        for (u32 c = 0; c < 3u; ++c) {
            s32 v = (A[3u * r] * st[c] + A[3u * r + 1u] * st[3u + c] + A[3u * r + 2u] * st[6u + c] + 512) >> 10;
            if (v > 4095) v = 4095;
            if (v < -4096) v = -4096;
            out[3u * r + c] = (s16)v;
        }
    out[9] = st[9];
}
