/* X28: in-camera high-resolution pixel-shift merge core (16 shots -> ~48 MP, 24 shots -> ~96 MP).
 *
 * Portable integer code (card module image section, or a PC test harness): no .rodata, no divide instruction /
 * libgcc calls, no function pointers. The caller does all file I/O and hands in unpacked 14-bit sensor rows
 * (6040 u16, black included).
 *
 * 1. Shift measurement (pxr_*): the IBIS half steps do not land at half a pixel, so every frame's real content shift
 *    is measured against frame 0, as on the PC (pc_merge/register.py --planes): the two green CFA planes of a
 *    512 x 512 sensor window (256 x 256 plane pixels, Hann window) -> fixed-point FFT -> normalised cross-power
 *    spectrum -> inverse FFT -> integer peak -> upsampled DFT on a 24 x 24 grid of 1/16 plane pixel around it ->
 *    parabola. PC prototype (reg_proto.py): max 0.053 px, mean 0.018 px from the 1024-window reference.
 *    The window is the most textured of 12 candidates in frame 0 (pxr_score_row).
 * 2. Drizzle (pxd_*): every raw sample is placed where it landed (sensor pixel p of frame k sees scene point
 *    p - d_k) on an output grid `scale` times finer, per colour with bilinear 8-bit weights, in bands of output
 *    rows (+2 apron rows each side for the 5 x 5 fill of weak cells), then divided by the weight. Output: camera
 *    RGB, black subtracted (as pc_merge/drizzle.py).
 */
#ifndef PXR_FN
#define PXR_FN IMG_FN
#endif
#ifndef PXR_HAVE_S64
typedef signed long long s64;   /* the card SDK has u64 but no s64 */
#define PXR_HAVE_S64
#endif
#include "pxs_hires_tables.inc"

#define PXR_N     256u
#define PXR_LOG   8u
#define PXR_UP    16u                /* PXR_N * PXR_UP = 4096 = sine table period */
#define PXR_REG   24u
#define PXR_WIN   (2u * PXR_N)       /* sensor rows / columns of the window */
#define PXS_HR_CROP_X 12
#define PXS_HR_CROP_Y 8
#define PXS_HR_RAW_W  6040u
#define PXS_HR_RAW_H  4032u

/* ---------- shared helpers ---------- */
PXR_FN static u64 pxr_udiv64(u64 a, u64 b)
{
    u64 q = 0u, r = 0u;
    if (!b) return ~(u64)0;
    for (s32 i = 63; i >= 0; --i) {
        r = (r << 1) | ((a >> i) & 1u);
        if (r >= b) { r -= b; q |= (u64)1 << i; }
    }
    return q;
}

PXR_FN static s64 pxr_sdiv64(s64 a, s64 b)
{
    u32 neg = (a < 0) ^ (b < 0);
    u64 q = pxr_udiv64((u64)(a < 0 ? -a : a), (u64)(b < 0 ? -b : b));
    return neg ? -(s64)q : (s64)q;
}

PXR_FN static u32 pxr_isqrt64(u64 v)
{
    u64 r = 0u, bit = (u64)1 << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; } else r >>= 1;
        bit >>= 2;
    }
    return (u32)r;
}

/* ---------- 1. shift measurement ---------- */
typedef struct {
    u32 qs[(PXR_QSIN_N + 1u) / 2u];  /* quarter sine, Q15 (s16 pairs) */
    s16 hann[PXR_N];                 /* Q15 */
    s32 *ref[2];                     /* reference spectra (G1, G2), interleaved re/im, PXR_N^2 complex */
    s32 *buf[2];                     /* work planes */
    s32 *corr;                       /* correlation surface (inverse FFT of a copy of F) */
    s32 *tmp;                        /* PXR_REG x PXR_N complex (s32 pairs) for the upsampled DFT */
    u32 x0, y0;                      /* window origin (sensor; x0 % 4 == 0, y0 even) */
    u64 score[12];                   /* texture of the 12 candidate windows (sum |same-colour differences|) */
    u64 bright[12];                  /* X33: sum of the pixel values seen for each candidate */
    s32 dx_q16[2], dy_q16[2];        /* last measurement per green plane (sensor px, content shift) */
    s32 peak[2];
    s32 tw[PXR_N / 2u][2];           /* FFT twiddles cos/sin(2 pi k / N), Q15 */
    s32 tws[PXR_N][2];               /* upsampled-DFT twiddles of the current column */
    s32 twr[PXR_N][PXR_REG][2];      /* X32: row twiddles [ky][ry] (48 KB, read in order) */
    s64 accq[PXR_REG][PXR_N / 4u][2];/* X32: accumulators for one quarter of the kx columns (24.6 KB, L1) */
    s64 gv[PXR_REG][PXR_REG];        /* fine correlation grid */
    s32 col[4u * PXR_N * 2u];        /* X29: 4 FFT columns, contiguous */
} pxr_t;

#define PXR_CAND_X(i) (760u + (i) * 1152u)    /* 760 1912 3064 4216; + 512 <= 6040 */
#define PXR_CAND_Y(j) (600u + (j) * 1100u)    /* 600 1700 2800;      + 512 <= 4032 */

PXR_FN static s32 pxr_sin(const pxr_t *r, u32 a)   /* sin(2 pi a / 4096), Q15 */
{
    const s16 *q = (const s16 *)r->qs;
    a &= 4095u;
    u32 i = a & 1023u, quad = a >> 10;
    s32 v = (quad & 1u) ? q[1024u - i] : q[i];
    return (quad & 2u) ? -v : v;
}
PXR_FN static s32 pxr_cos(const pxr_t *r, u32 a) { return pxr_sin(r, a + 1024u); }

#define PXR_MEM_WORDS (5u * PXR_N * PXR_N * 2u + PXR_REG * PXR_N * 2u)
PXR_FN static void pxr_setup(pxr_t *r, s32 *mem)   /* mem: PXR_MEM_WORDS s32 (~2.6 MB) */
{
    pxr_fill_qsin(r->qs);
    for (u32 k = 0u; k < PXR_N / 2u; ++k) {
        r->tw[k][0] = pxr_cos(r, k * (4096u / PXR_N));
        r->tw[k][1] = pxr_sin(r, k * (4096u / PXR_N));
    }
    for (u32 i = 0u; i < PXR_N; ++i)   /* Hann: 0.5 - 0.5 cos(2 pi i / N) */
        r->hann[i] = (s16)((32768 - pxr_cos(r, i * (4096u / PXR_N))) >> 1);
    const u32 pl = PXR_N * PXR_N * 2u;
    r->ref[0] = mem; r->ref[1] = mem + pl; r->buf[0] = mem + 2u * pl; r->buf[1] = mem + 3u * pl;
    r->corr = mem + 4u * pl;
    r->tmp = mem + 5u * pl;
    for (u32 i = 0u; i < 12u; ++i) { r->score[i] = 0u; r->bright[i] = 0u; }
    r->x0 = PXR_CAND_X(1u); r->y0 = PXR_CAND_Y(1u);
}

/* Window choice: feed frame 0 rows y = PXR_CAND_Y(0) .. PXR_CAND_Y(2) + 512 with the same-colour row two above
 * (prev2, or 0 for the first two). Sums |horizontal| + |vertical| same-colour differences per candidate. */
PXR_FN static void pxr_score_row(pxr_t *r, const u16 *row, const u16 *prev2, u32 y)
{
    for (u32 j = 0u; j < 3u; ++j) {
        u32 cy = PXR_CAND_Y(j);
        if (y < cy || y >= cy + PXR_WIN) continue;
        for (u32 i = 0u; i < 4u; ++i) {
            u32 cx = PXR_CAND_X(i);
            u64 s = 0u, b = 0u;
            for (u32 x = cx; x < cx + PXR_WIN - 2u; ++x) {
                s32 d = (s32)row[x + 2u] - (s32)row[x];
                s += (u32)(d < 0 ? -d : d);
                b += row[x];
                if (prev2) { d = (s32)row[x] - (s32)prev2[x]; s += (u32)(d < 0 ? -d : d); }
            }
            r->score[j * 4u + i] += s;
            r->bright[j * 4u + i] += b;
        }
    }
}

/* X33 (X31/X32 camera: bright out-of-focus areas won because photon noise grows with brightness): rank by
 * texture^2 / brightness - pure shot noise gives about the same value everywhere, real detail stands out.
 * Scores are scaled down first so the squares fit 64 bits. */
PXR_FN static u64 pxr_norm_score(const pxr_t *r, u32 k)
{
    u64 s = r->score[k] >> 12, b = (r->bright[k] >> 20) + 1u;
    return pxr_udiv64(s * s, b);
}

PXR_FN static void pxr_pick_window(pxr_t *r)
{
    u32 best = 5u;
    for (u32 k = 0u; k < 12u; ++k) if (pxr_norm_score(r, k) > pxr_norm_score(r, best)) best = k;
    r->x0 = PXR_CAND_X(best & 3u);
    r->y0 = PXR_CAND_Y(best >> 2);
}

/* Load one sensor row (y in [y0, y0 + 512)) of the window into buf[0] (G1: even rows, odd columns) or buf[1]
 * (G2: odd rows, even columns) as raw values (imag 0). RGGB with the window origin on an R site. */
PXR_FN static void pxr_load_row(pxr_t *r, const u16 *row, u32 y)
{
    u32 ry = y - r->y0, g = ry & 1u, py = ry >> 1;
    s32 *d = r->buf[g] + py * PXR_N * 2u;
    const u16 *s = row + r->x0 + (g ? 0u : 1u);
    for (u32 j = 0u; j < PXR_N; ++j) { d[2u * j] = s[2u * j]; d[2u * j + 1u] = 0; }
}

/* Mean removal + Hann window, scaled to <= 2^13. */
PXR_FN static void pxr_finish_plane(pxr_t *r, s32 *p)
{
    s64 sum = 0;
    for (u32 i = 0u; i < PXR_N * PXR_N; ++i) sum += p[2u * i];
    s32 mean = (s32)(sum >> 16);   /* PXR_N^2 = 65536 */
    for (u32 y = 0u; y < PXR_N; ++y)
        for (u32 x = 0u; x < PXR_N; ++x) {
            s32 v = p[2u * (y * PXR_N + x)] - mean;
            v = (s32)(((s64)v * r->hann[y]) >> 15);
            v = (s32)(((s64)v * r->hann[x]) >> 16);   /* >> 1 more: |v| <= 2^13 */
            p[2u * (y * PXR_N + x)] = v;
        }
}

/* In-place radix-2 complex FFT of n = 256 points with stride (in complex elements); inv: conjugate twiddles. */
PXR_FN static void pxr_fft1(const pxr_t *r, s32 *a, u32 stride, u32 inv)   /* twiddles from r->tw */
{
    const u32 n = PXR_N;
    for (u32 i = 1u, j = 0u; i < n; ++i) {   /* bit reversal */
        u32 bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j |= bit;
        if (i < j) {
            s32 *pi = a + 2u * i * stride, *pj = a + 2u * j * stride, t;
            t = pi[0]; pi[0] = pj[0]; pj[0] = t;
            t = pi[1]; pi[1] = pj[1]; pj[1] = t;
        }
    }
    for (u32 len = 2u, lg = 1u; len <= n; len <<= 1, ++lg) {
        u32 step = n >> lg;                    /* n / len without a divide */
        for (u32 i = 0u; i < n; i += len)
            for (u32 k = 0u; k < (len >> 1); ++k) {
                s32 wr = r->tw[k * step][0], wi = r->tw[k * step][1];
                if (!inv) wi = -wi;   /* forward: e^{-i theta} */
                s32 *u = a + 2u * (i + k) * stride, *v = a + 2u * (i + k + (len >> 1)) * stride;
                s32 vr = (s32)(((s64)v[0] * wr - (s64)v[1] * wi) >> 15);
                s32 vi = (s32)(((s64)v[0] * wi + (s64)v[1] * wr) >> 15);
                v[0] = u[0] - vr; v[1] = u[1] - vi;
                u[0] += vr; u[1] += vi;
            }
    }
}

/* X29: columns go through a contiguous copy (r->col): a 2 KB stride missed the L1 cache on every access
 * (camera: 90 s for 16 frames in X28; the Z5 has no L2). */
PXR_FN static void pxr_fft2(pxr_t *r, s32 *p, u32 inv)
{
    for (u32 y = 0u; y < PXR_N; ++y) pxr_fft1(r, p + 2u * y * PXR_N, 1u, inv);
    s32 *col = r->col;
    for (u32 x0 = 0u; x0 < PXR_N; x0 += 4u) {            /* 4 columns per pass: one 32-byte line of each row */
        for (u32 y = 0u; y < PXR_N; ++y) {
            const s32 *s = p + 2u * (y * PXR_N + x0);
            for (u32 c = 0u; c < 4u; ++c) { col[2u * (c * PXR_N + y)] = s[2u * c]; col[2u * (c * PXR_N + y) + 1u] = s[2u * c + 1u]; }
        }
        for (u32 c = 0u; c < 4u; ++c) pxr_fft1(r, col + 2u * c * PXR_N, 1u, inv);
        for (u32 y = 0u; y < PXR_N; ++y) {
            s32 *d = p + 2u * (y * PXR_N + x0);
            for (u32 c = 0u; c < 4u; ++c) { d[2u * c] = col[2u * (c * PXR_N + y)]; d[2u * c + 1u] = col[2u * (c * PXR_N + y) + 1u]; }
        }
    }
}

/* After loading frame 0's rows: finish + transform both planes and keep them as reference. */
PXR_FN static void pxr_set_ref(pxr_t *r)   /* (non-const: pxr_fft2 uses r->col) */
{
    for (u32 g = 0u; g < 2u; ++g) {
        pxr_finish_plane(r, r->buf[g]);
        pxr_fft2(r, r->buf[g], 0u);
        for (u32 i = 0u; i < PXR_N * PXR_N * 2u; ++i) r->ref[g][i] = r->buf[g][i];
    }
}

/* Signed frequency of bin k. */
PXR_FN static s32 pxr_kf(u32 k) { return k < PXR_N / 2u ? (s32)k : (s32)k - (s32)PXR_N; }

/* Measure plane g of the frame whose rows were loaded: returns 1 and sets dx_q16[g], dy_q16[g]. */
PXR_FN static u32 pxr_measure_plane(pxr_t *r, u32 g)
{
    s32 *b = r->buf[g];
    const s32 *a = r->ref[g];
    pxr_finish_plane(r, b);
    pxr_fft2(r, b, 0u);
    /* normalised cross power F = A conj(B) / |A conj(B)|, Q14 */
    for (u32 i = 0u; i < PXR_N * PXR_N; ++i) {
        s64 ar = a[2u * i], ai = a[2u * i + 1u], br = b[2u * i], bi = b[2u * i + 1u];
        s64 re = ar * br + ai * bi, im = ai * br - ar * bi;
        u64 m = (u64)(re < 0 ? -re : re) | (u64)(im < 0 ? -im : im);
        u32 sh = 0u;
        while ((m >> sh) >= ((u64)1 << 30)) ++sh;
        s64 rs = re >> sh, is = im >> sh;
        u64 mag = pxr_isqrt64((u64)(rs * rs) + (u64)(is * is));
        if (!mag) { b[2u * i] = 0; b[2u * i + 1u] = 0; continue; }
        u64 rec = pxr_udiv64((u64)1 << 44, mag);            /* Q44 / mag */
        b[2u * i]      = (s32)((rs * (s64)rec) >> 30);       /* Q14 */
        b[2u * i + 1u] = (s32)((is * (s64)rec) >> 30);
    }
    /* correlation surface from a copy (F stays in b for the upsampled DFT) */
    s32 *c = r->corr;
    for (u32 i = 0u; i < PXR_N * PXR_N * 2u; ++i) c[i] = b[i];
    pxr_fft2(r, c, 1u);
    u32 best = 0u;
    for (u32 i = 1u; i < PXR_N * PXR_N; ++i) if (c[2u * i] > c[2u * best]) best = i;
    r->peak[g] = c[2u * best];
    s32 sy = pxr_kf(best >> PXR_LOG), sx = pxr_kf(best & (PXR_N - 1u));
    /* upsampled DFT: g(ry, cx) = Re sum F[ky][kx] e^{+i 2 pi (ky' Y + kx' X) / N}, Y = sy + (ry - REG/2) / UP.
     * Angle index (period 4096 = N * UP): ky' * (sy * UP + ry - REG/2). */
    s32 *t = r->tmp;
    /* T[ry][kx] = sum_ky F[ky][kx] e^{i ang(ky, ry)}. X32: one pass over F per quarter of the columns with all
     * 24 rows' accumulators in L1 (was 24 passes over the 512 KB F). Same integer sums. */
    for (u32 ky = 0u; ky < PXR_N; ++ky)
        for (u32 ry = 0u; ry < PXR_REG; ++ry) {
            s32 yy = sy * (s32)PXR_UP + (s32)ry - (s32)(PXR_REG / 2u);
            u32 ang = (u32)(pxr_kf(ky) * yy);
            r->twr[ky][ry][0] = pxr_cos(r, ang); r->twr[ky][ry][1] = pxr_sin(r, ang);
        }
    for (u32 q = 0u; q < 4u; ++q) {
        const u32 kq = q * (PXR_N / 4u);
        for (u32 ry = 0u; ry < PXR_REG; ++ry)
            for (u32 k = 0u; k < PXR_N / 4u; ++k) { r->accq[ry][k][0] = 0; r->accq[ry][k][1] = 0; }
        for (u32 ky = 0u; ky < PXR_N; ++ky) {
            const s32 *f = b + 2u * (ky * PXR_N + kq);
            for (u32 ry = 0u; ry < PXR_REG; ++ry) {
                const s32 wr = r->twr[ky][ry][0], wi = r->twr[ky][ry][1];
                s64 (*ac)[2] = r->accq[ry];
                for (u32 k = 0u; k < PXR_N / 4u; ++k) {
                    s32 fr = f[2u * k], fi = f[2u * k + 1u];
                    ac[k][0] += (s64)fr * wr - (s64)fi * wi;
                    ac[k][1] += (s64)fr * wi + (s64)fi * wr;
                }
            }
        }
        for (u32 ry = 0u; ry < PXR_REG; ++ry)
            for (u32 k = 0u; k < PXR_N / 4u; ++k) {
                t[2u * (ry * PXR_N + kq + k)] = (s32)(r->accq[ry][k][0] >> 15);
                t[2u * (ry * PXR_N + kq + k) + 1u] = (s32)(r->accq[ry][k][1] >> 15);
            }
    }
    s64 gbest = 0; s32 by = -1, bx = -1;
    for (u32 cx = 0u; cx < PXR_REG; ++cx) {
        s32 xx = sx * (s32)PXR_UP + (s32)cx - (s32)(PXR_REG / 2u);
        for (u32 kx = 0u; kx < PXR_N; ++kx) {
            u32 ang = (u32)(pxr_kf(kx) * xx);
            r->tws[kx][0] = pxr_cos(r, ang); r->tws[kx][1] = pxr_sin(r, ang);
        }
        for (u32 ry = 0u; ry < PXR_REG; ++ry) {
            s64 acc = 0;
            const s32 *tr = t + 2u * ry * PXR_N;
            for (u32 kx = 0u; kx < PXR_N; ++kx)
                acc += (s64)tr[2u * kx] * r->tws[kx][0] - (s64)tr[2u * kx + 1u] * r->tws[kx][1];
            r->gv[ry][cx] = acc;
            if (by < 0 || acc > gbest) { gbest = acc; by = (s32)ry; bx = (s32)cx; }
        }
    }
    if (by < 1) by = 1;
    if (by > (s32)PXR_REG - 2) by = (s32)PXR_REG - 2;
    if (bx < 1) bx = 1;
    if (bx > (s32)PXR_REG - 2) bx = (s32)PXR_REG - 2;
    /* parabola: frac = 0.5 (a - d) / (a - 2b + d), in Q16 of a fine step */
    s64 fa = r->gv[by - 1][bx], fb = r->gv[by][bx], fd = r->gv[by + 1][bx];
    s64 den = fa - 2 * fb + fd;
    s64 fy = den ? pxr_sdiv64((fa - fd) * 32768, den) : 0;      /* 0.5 * 65536 = 1 << 15 */
    fa = r->gv[by][bx - 1]; fd = r->gv[by][bx + 1]; den = fa - 2 * fb + fd;
    s64 fx = den ? pxr_sdiv64((fa - fd) * 32768, den) : 0;
    if (fy > 65536) fy = 65536;
    if (fy < -65536) fy = -65536;
    if (fx > 65536) fx = 65536;
    if (fx < -65536) fx = -65536;
    /* plane shift (Q16) = s + (fine - REG/2 + frac) / UP; sensor content shift = -2 * plane shift */
    s64 py = ((s64)sy * 65536) + ((((s64)by - (s64)(PXR_REG / 2u)) * 65536) + fy) / (s64)PXR_UP;
    s64 px = ((s64)sx * 65536) + ((((s64)bx - (s64)(PXR_REG / 2u)) * 65536) + fx) / (s64)PXR_UP;
    r->dy_q16[g] = (s32)(-2 * py);
    r->dx_q16[g] = (s32)(-2 * px);
    return 1u;
}

/* ---------- 2. drizzle (X32: L1-resident tiles) ----------
 * X31 camera: splatting full-width band rows cost ~4.8 ms per sensor row (the accumulators of two output rows,
 * 150 KB, stream through a 32 KB L1 with no L2). Now the band is processed in tiles of PXD_TW output columns
 * (+2 apron columns each side for the 5 x 5 fill): one tile's accumulators (rows x 68 x 3 x 6 B ~ 24 KB) stay in
 * L1 while every frame's rows splat their matching column span into it. Integer sums -> same output as before. */
#define PXD_APRON 3u                 /* X48: 3 (was 2): a finished 1-px border around each tile for the colour filter */
#ifndef PXD_TW
#define PXD_TW    64u
#endif
#define PXD_TWA   (PXD_TW + 2u * PXD_APRON)
#define PXD_RECIP_N 16384u
#define PXD_WEAK 38u                 /* 0.15 * 256 (PC drizzle.py threshold) */
typedef struct {
    u32 ow, oh;                      /* output size */
    s32 s_q16, inv_q16;              /* scale and 1 / scale, Q16 */
    u32 br;                          /* band rows written per band */
    s32 r0;                          /* first output row held in the band (band start - apron) */
    u32 rows;                        /* br + 2 * apron */
    s32 c0;                          /* first output column held in the tile (tile start - apron) */
    u32 *acc;                        /* rows * PXD_TWA * 3 */
    u16 *wsum;                       /* rows * PXD_TWA * 3 */
    u32 *recip;                      /* floor(2^32 / w), w < PXD_RECIP_N */
    u32 holes;
    u32 *fin;                        /* X48: finished values of the tile + 1-px border, (br + 2) x (PXD_TW + 2) x 3 */
    u32 csmooth;                     /* X48: 1 = smooth R-G / B-G over 3 x 3 (default), 0 = off */
} pxd_t;

PXR_FN static u32 pxd_mem_bytes(u32 ow, u32 br)
{
    (void)ow;
    return (br + 2u * PXD_APRON) * PXD_TWA * 3u * 6u + PXD_RECIP_N * 4u + 64u + (br + 2u) * (PXD_TW + 2u) * 3u * 4u;
}

/* Most sensor rows one frame needs per band (for the caller's row buffers). */
PXR_FN static u32 pxd_rows_max(u32 br, s32 s_q16)
{
    u32 inv = (u32)pxr_udiv64((u64)1 << 32, (u64)s_q16);
    return (u32)((((u64)(br + 2u * PXD_APRON + 2u)) * inv) >> 16) + 5u;
}

PXR_FN static void pxd_setup(pxd_t *d, u32 ow, u32 oh, s32 s_q16, u32 br, u8 *mem)
{
    d->ow = ow; d->oh = oh; d->s_q16 = s_q16;
    d->inv_q16 = (s32)pxr_udiv64((u64)1 << 32, (u64)s_q16);
    d->br = br; d->rows = br + 2u * PXD_APRON;
    u32 n = d->rows * PXD_TWA * 3u;
    d->acc = (u32 *)mem;
    d->wsum = (u16 *)(mem + n * 4u);
    d->recip = (u32 *)(mem + ((n * 6u + 3u) & ~3u));   /* mem is word aligned */
    d->recip[0] = 0u;
    for (u32 w = 1u; w < PXD_RECIP_N; ++w) d->recip[w] = (u32)pxr_udiv64((u64)1 << 32, w);
    d->fin = d->recip + PXD_RECIP_N;
    d->csmooth = 1u;
    d->holes = 0u;
}

PXR_FN static void pxd_band_begin(pxd_t *d, u32 b0) { d->r0 = (s32)b0 - (s32)PXD_APRON; }

PXR_FN static void pxd_tile_begin(pxd_t *d, u32 tx0)
{
    d->c0 = (s32)tx0 - (s32)PXD_APRON;
    u32 n = d->rows * PXD_TWA * 3u;
    for (u32 i = 0u; i < n; ++i) d->acc[i] = 0u;
    for (u32 i = 0u; i < n; ++i) d->wsum[i] = 0u;
}

/* Sensor rows of a frame (content shift dy) that can reach the current band: [*lo, *hi). */
PXR_FN static void pxd_rows_needed(const pxd_t *d, s32 dy_q16, u32 *lo, u32 *hi)
{
    s64 a = ((s64)(d->r0 - 1) * d->inv_q16) - ((s64)1 << 16) + dy_q16;            /* (r0 - 1)/s - 1 + dy */
    s64 b = ((s64)(d->r0 + (s32)d->rows + 1) * d->inv_q16) + ((s64)1 << 16) + dy_q16;
    s32 l = (s32)(a >> 16) + PXS_HR_CROP_Y, h = (s32)((b + 65535) >> 16) + PXS_HR_CROP_Y + 1;
    if (l < 0) l = 0;
    if (h > (s32)PXS_HR_RAW_H) h = (s32)PXS_HR_RAW_H;
    *lo = (u32)l; *hi = (u32)(h > l ? h : l);
}

/* Sensor columns of a frame (content shift dx) that can reach the current tile: [*lo, *hi), lo even. */
PXR_FN static void pxd_cols_needed(const pxd_t *d, s32 dx_q16, u32 *lo, u32 *hi)
{
    s64 a = ((s64)(d->c0 - 1) * d->inv_q16) - ((s64)1 << 16) + dx_q16;
    s64 b = ((s64)(d->c0 + (s32)PXD_TWA + 1) * d->inv_q16) + ((s64)1 << 16) + dx_q16;
    s32 l = (s32)(a >> 16) + PXS_HR_CROP_X, h = (s32)((b + 65535) >> 16) + PXS_HR_CROP_X + 1;
    if (l < 0) l = 0;
    l &= ~1;
    if (h > (s32)PXS_HR_RAW_W) h = (s32)PXS_HR_RAW_W;
    *lo = (u32)l; *hi = (u32)(h > l ? h : l);
}

/* Splat sensor row ys, columns xs0 .. xs0 + n - 1 (span[i] = pixel xs0 + i) of a frame with content shift
 * (dx, dy) into the current tile. black: per channel R, G, B. */
PXR_FN static void pxd_splat_span(pxd_t *d, const u16 *span, u32 xs0, u32 n, u32 ys, s32 dx_q16, s32 dy_q16,
                                  const u32 *black)
{
    /* Y = (ys - CROP_Y - dy + 0.5) * s - 0.5 - r0 */
    s64 yq = ((s64)((s32)ys - PXS_HR_CROP_Y) * 65536) - dy_q16 + 32768;
    s64 Y = ((yq * d->s_q16) >> 16) - 32768 - ((s64)d->r0 * 65536);
    s32 iy = (s32)(Y >> 16);
    u32 fy = (u32)(Y >> 8) & 255u;
    if (iy < -1 || iy >= (s32)d->rows) return;
    const u32 wy0 = 256u - fy, wy1 = fy;
    const u32 odd = ys & 1u;                   /* RGGB: even rows R G, odd rows G B */
    const u32 tw = PXD_TWA;
    u32 *a0 = iy >= 0 ? d->acc + (u32)iy * tw * 3u : 0;
    u16 *w0 = iy >= 0 ? d->wsum + (u32)iy * tw * 3u : 0;
    u32 *a1 = iy + 1 < (s32)d->rows ? d->acc + (u32)(iy + 1) * tw * 3u : 0;
    u16 *w1 = iy + 1 < (s32)d->rows ? d->wsum + (u32)(iy + 1) * tw * 3u : 0;
    const u32 b0 = black[0], b1 = black[1], b2 = black[2];
    /* X(x) = (x - CROP_X - dx + 0.5) * s - 0.5 - c0 */
    s64 xq0 = ((s64)((s32)xs0 - PXS_HR_CROP_X) * 65536) - dx_q16 + 32768;
    s64 X = ((xq0 * d->s_q16) >> 16) - 32768 - ((s64)d->c0 * 65536);
    const s32 stp = d->s_q16;
    for (u32 i = 0u; i < n; ++i, X += stp) {
        s32 ix = (s32)(X >> 16);
        if (ix < -1 || ix >= (s32)tw) continue;
        u32 x = xs0 + i;
        u32 c = odd ? ((x & 1u) ? 2u : 1u) : ((x & 1u) ? 1u : 0u);
        u32 bl = c == 0u ? b0 : c == 1u ? b1 : b2;
        s32 v = (s32)span[i] - (s32)bl;
        if (v < 0) v = 0;
        u32 fx = (u32)(X >> 8) & 255u, wx0 = 256u - fx, wx1 = fx;
        u32 w;
        if (ix >= 0) {
            u32 o = (u32)ix * 3u + c;
            if (a0) { w = (wy0 * wx0) >> 8; a0[o] += (u32)v * w; w0[o] += (u16)w; }
            if (a1) { w = (wy1 * wx0) >> 8; a1[o] += (u32)v * w; w1[o] += (u16)w; }
        }
        if (ix + 1 < (s32)tw) {
            u32 o = (u32)(ix + 1) * 3u + c;
            if (a0) { w = (wy0 * wx1) >> 8; a0[o] += (u32)v * w; w0[o] += (u16)w; }
            if (a1) { w = (wy1 * wx1) >> 8; a1[o] += (u32)v * w; w1[o] += (u16)w; }
        }
    }
}

#ifdef PXD_GATHER   /* X51: research only (PC tool --gather, armbench); not in the camera build */
/* X51 gather (offline report 2026-12-13, X49-A): the same sums as pxd_splat_span, built per output cell instead of
 * per source sample. Per tile and frame, a row table and a column table list for every buffer row / column the (at
 * most 2, since s >= 1) source rows / columns that pxd_splat_span would add there, with the same integer weights
 * (wy, wx; term weight (wy * wx) >> 8, same black clamp). Each cell's 3 channels are summed over all frames in
 * registers and written once; integer sums do not depend on order, so acc / wsum - and with the unchanged
 * pxd_tile_end every output byte - equal the splat result. Source rows / columns are limited to the same
 * [lo, hi) x [xl, xh) ranges the splat path reads. */
typedef struct {
    const u16 *base;                 /* value at sensor (ys, x) = base[(ys - lo) * stride + (x - xl)] */
    u32 stride, lo, hi, xl, xh;
    s32 dx, dy;
} pxd_src_t;
#define PXD_GMAXF 24u
typedef struct {                     /* per core, ~19 KB */
    u8  rn[PXD_GMAXF][PXD_TW + 2u * PXD_APRON + 16u];     /* row entries per buffer row (rows <= TWA + 16) */
    u16 ro[PXD_GMAXF][PXD_TW + 2u * PXD_APRON + 16u][2];  /* (ys - lo) << 1 | (ys & 1) */
    u16 rw[PXD_GMAXF][PXD_TW + 2u * PXD_APRON + 16u][2];
    u8  cn[PXD_GMAXF][PXD_TWA];
    u16 co[PXD_GMAXF][PXD_TWA][2];                       /* (x - xl) << 1 | (x & 1) */
    u16 cw[PXD_GMAXF][PXD_TWA][2];
} pxd_gtab_t;

PXR_FN static void pxd_gather_tile(pxd_t *d, pxd_gtab_t *t, const pxd_src_t *src, u32 nf, const u32 *black)
{
    const u32 tw = PXD_TWA, rows = d->rows;
    const s32 stp = d->s_q16;
    for (u32 k = 0u; k < nf; ++k) {
        const pxd_src_t *sk = &src[k];
        for (u32 r = 0u; r < rows; ++r) t->rn[k][r] = 0u;
        for (u32 x = 0u; x < tw; ++x) t->cn[k][x] = 0u;
        for (u32 ys = sk->lo; ys < sk->hi; ++ys) {          /* rows exactly as pxd_splat_span */
            s64 yq = ((s64)((s32)ys - PXS_HR_CROP_Y) * 65536) - sk->dy + 32768;
            s64 Y = ((yq * d->s_q16) >> 16) - 32768 - ((s64)d->r0 * 65536);
            s32 iy = (s32)(Y >> 16);
            u32 fy = (u32)(Y >> 8) & 255u;
            if (iy < -1 || iy >= (s32)rows) continue;
            u16 tag = (u16)(((ys - sk->lo) << 1) | (ys & 1u));
            if (iy >= 0) { u32 r = (u32)iy, n = t->rn[k][r]++; t->ro[k][r][n] = tag; t->rw[k][r][n] = (u16)(256u - fy); }
            if (iy + 1 < (s32)rows) { u32 r = (u32)(iy + 1), n = t->rn[k][r]++; t->ro[k][r][n] = tag; t->rw[k][r][n] = (u16)fy; }
        }
        if (sk->xh > sk->xl) {                              /* columns exactly as pxd_splat_span (X stepped from xl) */
            s64 xq0 = ((s64)((s32)sk->xl - PXS_HR_CROP_X) * 65536) - sk->dx + 32768;
            s64 X = ((xq0 * d->s_q16) >> 16) - 32768 - ((s64)d->c0 * 65536);
            for (u32 i = 0u; i < sk->xh - sk->xl; ++i, X += stp) {
                s32 ix = (s32)(X >> 16);
                if (ix < -1 || ix >= (s32)tw) continue;
                u32 fx = (u32)(X >> 8) & 255u;
                u16 tag = (u16)((i << 1) | ((sk->xl + i) & 1u));
                if (ix >= 0) { u32 c = (u32)ix, n = t->cn[k][c]++; t->co[k][c][n] = tag; t->cw[k][c][n] = (u16)(256u - fx); }
                if (ix + 1 < (s32)tw) { u32 c = (u32)(ix + 1), n = t->cn[k][c]++; t->co[k][c][n] = tag; t->cw[k][c][n] = (u16)fx; }
            }
        }
    }
    u32 bl[3];
    bl[0] = black[0]; bl[1] = black[1]; bl[2] = black[2];
    for (u32 r = 0u; r < rows; ++r) {
        u32 *ar = d->acc + r * tw * 3u;
        u16 *wr = d->wsum + r * tw * 3u;
        for (u32 x = 0u; x < tw; ++x) {
            u32 a0 = 0u, a1 = 0u, a2 = 0u, w0 = 0u, w1 = 0u, w2 = 0u;
            for (u32 k = 0u; k < nf; ++k) {
                u32 nr = t->rn[k][r], nc = t->cn[k][x];
                if (!nr || !nc) continue;
                const u16 *b = src[k].base;
                const u32 st = src[k].stride;
                for (u32 a = 0u; a < nr; ++a) {
                    u32 rt = t->ro[k][r][a], wy = t->rw[k][r][a];
                    const u16 *rp = b + (rt >> 1) * st;
                    u32 py = rt & 1u;
                    for (u32 e = 0u; e < nc; ++e) {
                        u32 ct = t->co[k][x][e];
                        u32 w = (wy * t->cw[k][x][e]) >> 8;
                        u32 c = py + (ct & 1u);                 /* RGGB: 0 R, 1 G, 2 B */
                        s32 v = (s32)rp[ct >> 1] - (s32)bl[c];
                        if (v < 0) v = 0;
                        if (c == 0u) { a0 += (u32)v * w; w0 += w; }
                        else if (c == 1u) { a1 += (u32)v * w; w1 += w; }
                        else { a2 += (u32)v * w; w2 += w; }
                    }
                }
            }
            ar[x * 3u + 0u] = a0; ar[x * 3u + 1u] = a1; ar[x * 3u + 2u] = a2;
            wr[x * 3u + 0u] = (u16)w0; wr[x * 3u + 1u] = (u16)w1; wr[x * 3u + 2u] = (u16)w2;
        }
    }
}

/* X51 v2: same sums, parity-slotted. For a cell, its (<= 2) source rows have different row parity and its (<= 2)
 * source columns different column parity (consecutive sensor rows / columns, since s >= 1). Slot 0 = even, 1 = odd,
 * a missing source gets weight 0 (and a valid offset), so the four terms of a frame are always R (even, even),
 * G (even, odd), G (odd, even), B (odd, odd): no colour branches. Zero-weight terms add 0 to acc and wsum. */
typedef struct {
    u32 col[PXD_GMAXF][PXD_TWA][2];  /* (x - xl) | wx << 16, slot = x & 1 */
    const u16 *rp[PXD_GMAXF][2];     /* current buffer row: row pointers, slot = ys & 1 */
    u32 wy[PXD_GMAXF][2];
    u8  rn[PXD_GMAXF][PXD_TW + 2u * PXD_APRON + 16u];
    u16 ro[PXD_GMAXF][PXD_TW + 2u * PXD_APRON + 16u][2];   /* ys - lo per slot */
    u16 rw[PXD_GMAXF][PXD_TW + 2u * PXD_APRON + 16u][2];   /* weight per slot (0 = none) */
} pxd_gtab2_t;

PXR_FN static void pxd_gather_tile2(pxd_t *d, pxd_gtab2_t *t, const pxd_src_t *src, u32 nf, const u32 *black)
{
    const u32 tw = PXD_TWA, rows = d->rows;
    const s32 stp = d->s_q16;
    for (u32 k = 0u; k < nf; ++k) {
        const pxd_src_t *sk = &src[k];
        for (u32 r = 0u; r < rows; ++r) { t->ro[k][r][0] = t->ro[k][r][1] = 0u; t->rw[k][r][0] = t->rw[k][r][1] = 0u; }
        for (u32 x = 0u; x < tw; ++x) { t->col[k][x][0] = 0u; t->col[k][x][1] = 0u; }
        for (u32 ys = sk->lo; ys < sk->hi; ++ys) {
            s64 yq = ((s64)((s32)ys - PXS_HR_CROP_Y) * 65536) - sk->dy + 32768;
            s64 Y = ((yq * d->s_q16) >> 16) - 32768 - ((s64)d->r0 * 65536);
            s32 iy = (s32)(Y >> 16);
            u32 fy = (u32)(Y >> 8) & 255u, sl = ys & 1u;
            if (iy < -1 || iy >= (s32)rows) continue;
            if (iy >= 0) { t->ro[k][iy][sl] = (u16)(ys - sk->lo); t->rw[k][iy][sl] = (u16)(256u - fy); }
            if (iy + 1 < (s32)rows) { t->ro[k][iy + 1][sl] = (u16)(ys - sk->lo); t->rw[k][iy + 1][sl] = (u16)fy; }
        }
        if (sk->xh > sk->xl) {
            s64 xq0 = ((s64)((s32)sk->xl - PXS_HR_CROP_X) * 65536) - sk->dx + 32768;
            s64 X = ((xq0 * d->s_q16) >> 16) - 32768 - ((s64)d->c0 * 65536);
            for (u32 i = 0u; i < sk->xh - sk->xl; ++i, X += stp) {
                s32 ix = (s32)(X >> 16);
                if (ix < -1 || ix >= (s32)tw) continue;
                u32 fx = (u32)(X >> 8) & 255u, sl = (sk->xl + i) & 1u;
                if (ix >= 0) t->col[k][ix][sl] = i | ((256u - fx) << 16);
                if (ix + 1 < (s32)tw) t->col[k][ix + 1][sl] = i | (fx << 16);
            }
        }
    }
    const s32 b0 = (s32)black[0], b1 = (s32)black[1], b2 = (s32)black[2];
    for (u32 r = 0u; r < rows; ++r) {
        for (u32 k = 0u; k < nf; ++k) {
            const u16 *b = src[k].base;
            t->rp[k][0] = b + t->ro[k][r][0] * src[k].stride; t->wy[k][0] = t->rw[k][r][0];
            t->rp[k][1] = b + t->ro[k][r][1] * src[k].stride; t->wy[k][1] = t->rw[k][r][1];
        }
        u32 *ar = d->acc + r * tw * 3u;
        u16 *wr = d->wsum + r * tw * 3u;
        for (u32 x = 0u; x < tw; ++x) {
            u32 aR = 0u, aG = 0u, aB = 0u, wR = 0u, wG = 0u, wB = 0u;
            for (u32 k = 0u; k < nf; ++k) {
                const u32 c0 = t->col[k][x][0], c1 = t->col[k][x][1];
                const u16 *e = t->rp[k][0], *o = t->rp[k][1];
                const u32 ye = t->wy[k][0], yo = t->wy[k][1];
                const u32 xe = c0 >> 16, xo = c1 >> 16, ie = c0 & 0xFFFFu, io = c1 & 0xFFFFu;
                u32 w; s32 v;
                w = (ye * xe) >> 8; v = (s32)e[ie] - b0; v &= ~(v >> 31); aR += (u32)v * w; wR += w;
                w = (ye * xo) >> 8; v = (s32)e[io] - b1; v &= ~(v >> 31); aG += (u32)v * w; wG += w;
                w = (yo * xe) >> 8; v = (s32)o[ie] - b1; v &= ~(v >> 31); aG += (u32)v * w; wG += w;
                w = (yo * xo) >> 8; v = (s32)o[io] - b2; v &= ~(v >> 31); aB += (u32)v * w; wB += w;
            }
            ar[x * 3u + 0u] = aR; ar[x * 3u + 1u] = aG; ar[x * 3u + 2u] = aB;
            wr[x * 3u + 0u] = (u16)wR; wr[x * 3u + 1u] = (u16)wG; wr[x * 3u + 2u] = (u16)wB;
        }
    }
}

#endif /* PXD_GATHER */

/* Normalise the tile's core columns of the band's br rows into out (u16 RGB, ow per row, band row 0 = r0 + APRON).
 * Returns the band rows that exist (<= br). */
/* Finished value of buffer row r, image column gx (inside the image), channel c: weighted mean, or for a weak cell
 * the 5 x 5 neighbourhood of the same channel. */
PXR_FN static u32 pxd_cell(pxd_t *d, u32 r, s32 gx, u32 c, u32 count)
{
    const u32 tw = PXD_TWA;
    u32 i = r * tw * 3u + (u32)(gx - d->c0) * 3u + c;
    u32 wt = d->wsum[i];
    if (wt >= PXD_WEAK)
        return wt < PXD_RECIP_N ? (u32)(((u64)d->acc[i] * d->recip[wt]) >> 32) : (u32)pxr_udiv64(d->acc[i], wt);
    u64 sa = 0u; u32 sw = 0u;
    for (s32 dy = -2; dy <= 2; ++dy) {
        const u32 *aa = d->acc + (u32)((s32)r + dy) * tw * 3u;
        const u16 *ww = d->wsum + (u32)((s32)r + dy) * tw * 3u;
        for (s32 dxx = -2; dxx <= 2; ++dxx) {
            s32 g2 = gx + dxx;                           /* clamp at the image edges */
            if (g2 < 0) g2 = 0;
            if (g2 >= (s32)d->ow) g2 = (s32)d->ow - 1;
            u32 xx = (u32)(g2 - d->c0);
            sa += aa[xx * 3u + c]; sw += ww[xx * 3u + c];
        }
    }
    if (count) d->holes++;
    return sw ? (u32)pxr_udiv64(sa, sw) : 0u;
}

/* X48 (X47 camera, 4 shots: luma clean, a pixel-period colour checkerboard and thin fringes along edges - the colour
 * samples land between grid points): the finished tile + 1-px border goes to d->fin, then R and B are rebuilt as
 * G + the 3 x 3 [1 2 1] mean of R - G / B - G. G (most of the detail) is untouched. */
PXR_FN static u32 pxd_tile_end(pxd_t *d, u16 *out)
{
    const u32 x0 = (u32)(d->c0 + (s32)PXD_APRON);
    const u32 xn = d->ow - x0 < PXD_TW ? d->ow - x0 : PXD_TW;
    u32 n = 0u;
    while (n < d->br && d->r0 + (s32)(PXD_APRON + n) < (s32)d->oh) ++n;
    if (!n) return 0u;
    const u32 fw = xn + 2u;
    for (u32 sr = 0u; sr < n + 2u; ++sr) {
        s32 oy = d->r0 + (s32)(PXD_APRON + sr) - 1;
        if (oy < 0) oy = 0;
        if (oy >= (s32)d->oh) oy = (s32)d->oh - 1;
        u32 r = (u32)(oy - d->r0);
        u32 inner_r = sr >= 1u && sr <= n;
        for (u32 sc = 0u; sc < fw; ++sc) {
            s32 gx = (s32)x0 + (s32)sc - 1;
            if (gx < 0) gx = 0;
            if (gx >= (s32)d->ow) gx = (s32)d->ow - 1;
            u32 cnt = inner_r && sc >= 1u && sc <= xn;
            u32 *f = d->fin + (sr * fw + sc) * 3u;
            f[0] = pxd_cell(d, r, gx, 0u, cnt);
            f[1] = pxd_cell(d, r, gx, 1u, cnt);
            f[2] = pxd_cell(d, r, gx, 2u, cnt);
        }
    }
    for (u32 y = 0u; y < n; ++y) {
        u16 *o = out + y * d->ow * 3u + x0 * 3u;
        for (u32 x = 0u; x < xn; ++x, o += 3) {
            const u32 *c = d->fin + ((y + 1u) * fw + x + 1u) * 3u;
            s32 g = (s32)c[1], rr = (s32)c[0], bb = (s32)c[2];
            if (d->csmooth) {
                s32 sr = 0, sb = 0;
                for (u32 dy = 0u; dy < 3u; ++dy) {
                    const u32 *q = d->fin + ((y + dy) * fw + x) * 3u;
                    s32 wy = dy == 1u ? 2 : 1;
                    sr += wy * (((s32)q[0] - (s32)q[1]) + 2 * ((s32)q[3] - (s32)q[4]) + ((s32)q[6] - (s32)q[7]));
                    sb += wy * (((s32)q[2] - (s32)q[1]) + 2 * ((s32)q[5] - (s32)q[4]) + ((s32)q[8] - (s32)q[7]));
                }
                rr = g + ((sr + 8) >> 4);
                bb = g + ((sb + 8) >> 4);
            }
            o[0] = (u16)(rr < 0 ? 0 : rr > 65535 ? 65535 : rr);
            o[1] = (u16)(g > 65535 ? 65535 : g);
            o[2] = (u16)(bb < 0 ? 0 : bb > 65535 ? 65535 : bb);
        }
    }
    return n;
}
