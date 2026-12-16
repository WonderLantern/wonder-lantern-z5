/* In-camera 3D LUT core (lut_model.py is the reference, byte for byte).
 *
 * lut_build: WL3L 17^3 RGB table (u16, red fastest) + strength -> C[256] (neutral Y curve), P[17^3] (Cb' | Cr' << 16)
 *            and D[17^3] (Y' - C[node Y]) over a YCbCr grid with nodes min(255, 16 k).
 * lut_row:   one row of 4:2:2 full-range YCbCr in cached buffers (Y words, CbCr words Cb0 Cr0 Cb1 Cr1): per pixel
 *            pair a tetrahedral interpolation (4-bit fractions) gives d, Cb', Cr'; each pixel Y' = clamp(C[Y] + d).
 * The includer defines u8, u16, u32, s16, s32 and LUT_FN. No division, no tables in .rodata, no library calls.
 */
#include <arm_acle.h>   /* __usat */
#define LUT_N    17
#define LUT_NODES (LUT_N * LUT_N * LUT_N)

LUT_FN void lut_ycc2rgb(s32 y, s32 cb, s32 cr, s32 *o)
{
    cb -= 128; cr -= 128;
    s32 r = y + ((91881 * cr + 32768) >> 16);
    s32 g = y - ((22554 * cb + 46802 * cr + 32768) >> 16);
    s32 b = y + ((116130 * cb + 32768) >> 16);
    o[0] = r < 0 ? 0 : r > 255 ? 255 : r;
    o[1] = g < 0 ? 0 : g > 255 ? 255 : g;
    o[2] = b < 0 ? 0 : b > 255 ? 255 : b;
}

LUT_FN void lut_rgb2ycc(s32 r, s32 g, s32 b, s32 *o)
{
    s32 y = (19595 * r + 38470 * g + 7471 * b + 32768) >> 16;
    s32 cb = 128 + ((-11059 * r - 21709 * g + 32768 * b + 32768) >> 16);
    s32 cr = 128 + ((32768 * r - 27439 * g - 5329 * b + 32768) >> 16);
    o[0] = y < 0 ? 0 : y > 255 ? 255 : y;
    o[1] = cb < 0 ? 0 : cb > 255 ? 255 : cb;
    o[2] = cr < 0 ? 0 : cr > 255 ? 255 : cr;
}

LUT_FN s32 lut_lerp(s32 a, s32 b, s32 f) { return (a * (256 - f) + b * f + 128) >> 8; }

/* Trilinear on the u16 table, 8-bit RGB in and out. */
LUT_FN void lut_rgb(const u16 *t, const s32 *in, s32 *out)
{
    s32 i[3], f[3];
    for (u32 k = 0; k < 3u; ++k) {
        s32 p = (in[k] * 4096 + 127) / 255;
        i[k] = p >> 8;
        if (i[k] > LUT_N - 2) i[k] = LUT_N - 2;
        f[k] = p - (i[k] << 8);
    }
    const u16 *b0 = t + 3 * ((i[2] * LUT_N + i[1]) * LUT_N + i[0]);
    for (u32 ch = 0; ch < 3u; ++ch) {
        const u16 *p = b0 + ch;
#define LT(db, dg, dr) ((s32)p[3 * (((db) * LUT_N + (dg)) * LUT_N + (dr))])
        s32 y0 = lut_lerp(lut_lerp(LT(0, 0, 0), LT(0, 0, 1), f[0]), lut_lerp(LT(0, 1, 0), LT(0, 1, 1), f[0]), f[1]);
        s32 y1 = lut_lerp(lut_lerp(LT(1, 0, 0), LT(1, 0, 1), f[0]), lut_lerp(LT(1, 1, 0), LT(1, 1, 1), f[0]), f[1]);
#undef LT
        s32 v = (lut_lerp(y0, y1, f[2]) + 128) / 257;
        out[ch] = v > 255 ? 255 : v;
    }
}

LUT_FN void lut_node(const u16 *t, s32 s, s32 y, s32 cb, s32 cr, s32 *o)
{
    s32 rgb[3], m[3], ycc[3];
    lut_ycc2rgb(y, cb, cr, rgb);
    lut_rgb(t, rgb, m);
    lut_rgb2ycc(m[0], m[1], m[2], ycc);
    o[0] = y + ((s * (ycc[0] - y) + 128) >> 8);
    o[1] = cb + ((s * (ycc[1] - cb) + 128) >> 8);
    o[2] = cr + ((s * (ycc[2] - cr) + 128) >> 8);
}

LUT_FN void lut_build(const u16 *t, u32 strength, u8 *C, u32 *P, s16 *D)
{
    s32 o[3];
    for (s32 v = 0; v < 256; ++v) { lut_node(t, (s32)strength, v, 128, 128, o); C[v] = (u8)o[0]; }
    u32 n = 0;
    for (s32 a = 0; a < LUT_N; ++a)
        for (s32 b = 0; b < LUT_N; ++b)
            for (s32 cc = 0; cc < LUT_N; ++cc, ++n) {
                s32 yv = a * 16 > 255 ? 255 : a * 16, bv = b * 16 > 255 ? 255 : b * 16, rv = cc * 16 > 255 ? 255 : cc * 16;
                lut_node(t, (s32)strength, yv, bv, rv, o);
                D[n] = (s16)(o[0] - C[yv]);
                P[n] = (u32)o[1] | (u32)o[2] << 16;
            }
}

/* One pixel pair: returns d in *dout and the packed Cb' | Cr' << 8 (low 16 bits). */
static inline __attribute__((always_inline)) u32 lut_pair(u32 ya, u32 cb, u32 cr, const u32 *P, const s16 *D, s32 *dout)
{
    u32 f0 = ya & 15u, f1 = cb & 15u, f2 = cr & 15u;
    u32 s0 = LUT_N * LUT_N, s1 = LUT_N, s2 = 1u, t;
    u32 base = (ya >> 4) * (LUT_N * LUT_N) + (cb >> 4) * LUT_N + (cr >> 4);
    if (ya>=248u) f0++;
    if (cb>=248u) f1++;
    if (cr>=248u) f2++;
    /* sort the fractions descending, carrying their grid steps  */
if (f1 > f0) { t = f0; f0 = f1; f1 = t; t = s0; s0 = s1; s1 = t; }
    if (f2 > f1) { t = f1; f1 = f2; f2 = t; t = s1; s1 = s2; s2 = t; }
    if (f1 > f0) { t = f0; f0 = f1; f1 = t; t = s0; s0 = s1; s1 = t; }
    const u32 *pb = P + base;
    const s16 *db = D + base;
    u32 c1 = s0, c2 = c1 + s1, c3 = c2 + s2;
    u32 w0 = 16u - f0, w1 = f0 - f1, w2 = f1 - f2, w3 = f2;
    u32 acc = w0 * pb[0] + w1 * pb[c1] + w2 * pb[c2] + w3 * pb[c3];
    s32 ds = (s32)w0 * db[0] + (s32)w1 * db[c1] + (s32)w2 * db[c2] + (s32)w3 * db[c3];
    *dout = (ds + 8) >> 4;
    acc += 0x00080008u;   /* round both lanes: each lane < 4096 + 8, no carry */
    return ((acc >> 4) & 0xFFu) | ((acc >> 12) & 0xFF00u);
}

/* words: Y words of the row (4 pixels each); the CbCr row has the same number of words. */
LUT_FN void lut_row(u32 *yw, u32 *cw, u32 words, const u8 *C, const u32 *P, const s16 *D)
{
    for (u32 k = 0; k < words; ++k) {
        u32 y = yw[k], c = cw[k];
        u32 p0 = y & 255u, p1 = (y >> 8) & 255u, p2 = (y >> 16) & 255u, p3 = y >> 24;
        s32 d0, d1;
        u32 ca = lut_pair((p0 + p1 + 1u) >> 1, c & 255u, (c >> 8) & 255u, P, D, &d0);
        u32 cbb = lut_pair((p2 + p3 + 1u) >> 1, (c >> 16) & 255u, c >> 24, P, D, &d1);
        u32 q0 = (u32)__usat((s32)C[p0] + d0, 8), q1 = (u32)__usat((s32)C[p1] + d0, 8);
        u32 q2 = (u32)__usat((s32)C[p2] + d1, 8), q3 = (u32)__usat((s32)C[p3] + d1, 8);
        yw[k] = q0 | q1 << 8 | q2 << 16 | q3 << 24;
        cw[k] = ca | cbb << 16;
    }
}
