/* X27: in-camera JPEG writer for the pixel-shift merge (baseline, 4:2:0, integer only, strip by strip).
 *
 * Portable: builds into the card module (PXJ_FN = image section, no .rodata, no divide instruction / libgcc,
 * no function pointers) and on a PC (research/pixel-shift/jpeg/pxj_host.c) for checking against a decoder.
 *
 * X38: chroma 4:4:4 (full resolution).
 * Input: rows of 16-bit linear camera RGB as written to the PXS DNG (chunky R,G,B; black / white / AsShotNeutral
 * of that DNG). Per pixel: black subtract, white-balance + normalise to Q14 (clamped, so clipped highlights stay
 * white), camera RGB -> linear sRGB (Q12 matrix from the DNG ColorMatrix1), tone curve + sRGB encoding through a
 * 16384-entry LUT, JFIF YCbCr. 2x2 chroma averaging, libjpeg "islow" FDCT, quantisation by reciprocal multiply,
 * Annex K Huffman tables, minimal EXIF (Orientation).
 *
 * Use: pxj_setup() once, pxj_header(), then per 16 output rows pxj_rows() + pxj_encode() (returns 0 while the
 * output buffer needs a flush: write out[0..n), set n = 0, call again), finally pxj_finish().
 */
#ifndef PXJ_FN
#define PXJ_FN IMG_FN
#endif
#include "pxs_jpeg_tables.inc"

#define PXJ_LUT_N 16384u
#ifndef PXJ_SHARP
#define PXJ_SHARP 12u               /* X43: luma unsharp mask, radius 2, Q4 (12 = 0.75); PC: ink 50 -> 36 = camera */
#endif

typedef struct {
    u32 blob[(PXJ_BLOB_SZ + 3u) / 4u];
    u8  lut[PXJ_LUT_N];
    u16 co[4][256];             /* Huffman codes: 0 DC-L, 1 AC-L, 2 DC-C, 3 AC-C */
    u8  si[4][256];
    s32 gain[3];                /* Q16: (v - black) * gain >> 16 = white-balanced Q14 (16383 = clip) */
    s32 blk[3];
    s32 m[9];                   /* Q12 camera RGB -> linear sRGB */
    u32 w, h, wp;               /* image size, width padded to 16 */
    u32 rows_in;                /* rows of the current band (1..16) */
    u32 rows_valid;             /* X38: real rows of a padded last band (0 = 16) */
    u32 band;                   /* bands encoded so far */
    u32 mx;                     /* next MCU column of the current band (resume point) */
    s32 dc[3];
    u32 acc, nacc;              /* bit accumulator */
    u8 *out; u32 n, cap;        /* output buffer, bytes in it, capacity */
    u8 *yb, *cbb, *crb;         /* 16 x wp each band rows, then (X43) 5 ring rows each: 21 x wp per plane */
    u32 sharp;                  /* X43: luma unsharp mask strength, Q4 (0 = off, 8 = 0.5) */
    u32 nraw, slot, tail_done;  /* X43: rows converted so far, ring slot of the newest, tail rows emitted */
    u32 bytes_total;
} pxj_t;

/* Shift-subtract division (no divide instruction / libgcc in the image). */
PXJ_FN static u32 pxj_udiv(u32 a, u32 b)
{
    u32 q = 0u, r = 0u;
    if (!b) return 0xFFFFFFFFu;
    for (s32 i = 31; i >= 0; --i) {
        r = (r << 1) | ((a >> i) & 1u);
        if (r >= b) { r -= b; q |= 1u << i; }
    }
    return q;
}

PXJ_FN static u64 pxj_udiv64(u64 a, u32 b)
{
    u64 q = 0u, r = 0u;
    if (!b) return ~(u64)0;
    for (s32 i = 63; i >= 0; --i) {
        r = (r << 1) | ((a >> i) & 1u);
        if (r >= b) { r -= b; q |= (u64)1 << i; }
    }
    return q;
}

PXJ_FN static void pxj_huff(pxj_t *j, u32 t, const u8 *bits, const u8 *vals)
{
    u32 code = 0u, k = 0u;
    for (u32 i = 0u; i < 256u; ++i) { j->co[t][i] = 0u; j->si[t][i] = 0u; }
    for (u32 l = 1u; l <= 16u; ++l) {
        for (u32 i = 0u; i < bits[l - 1u]; ++i) {
            u32 s = vals[k++];
            j->co[t][s] = (u16)code;
            j->si[t][s] = (u8)l;
            code++;
        }
        code <<= 1;
    }
}

/* black[3]: DNG BlackLevel; white: DNG WhiteLevel; neutral num/den: DNG AsShotNeutral (R, G, B). */
PXJ_FN static void pxj_setup(pxj_t *j, u32 w, u32 h, const u32 *black, u32 white,
                             const u32 *neu_num, const u32 *neu_den, u8 *ybuf, u8 *cbbuf, u8 *crbuf, u8 *out, u32 cap)
{
    pxj_fill_blob(j->blob);
    const u8 *b = (const u8 *)j->blob;
    pxj_huff(j, 0u, b + PXJ_DCL_BITS, b + PXJ_DCL_VALS);
    pxj_huff(j, 1u, b + PXJ_ACL_BITS, b + PXJ_ACL_VALS);
    pxj_huff(j, 2u, b + PXJ_DCC_BITS, b + PXJ_DCC_VALS);
    pxj_huff(j, 3u, b + PXJ_ACC_BITS, b + PXJ_ACC_VALS);
    /* LUT from the 256 thresholds */
    const u16 *th = (const u16 *)(b + PXJ_TONE);
    u32 o = 0u;
    for (u32 x = 0u; x < PXJ_LUT_N; ++x) {
        while (o < 255u && x >= th[o + 1u]) ++o;
        j->lut[x] = (u8)o;
    }
    const s16 *mq = (const s16 *)(b + PXJ_RGB_CAM);
    for (u32 i = 0u; i < 9u; ++i) j->m[i] = mq[i];
    /* WB multipliers relative to green: mult_c = (1/neutral_c) / (1/neutral_G) = (den_c * num_G) / (num_c * den_G);
     * gain_c (Q16) = 16383 * mult_c / (white - black_c). */
    for (u32 c = 0u; c < 3u; ++c) {
        u32 range = white > black[c] ? white - black[c] : 1u;
        u64 mn = (u64)neu_den[c] * neu_num[1], md = (u64)neu_num[c] * neu_den[1];
        u32 mult_q12 = 4096u;
        if (mn && md) {
            while (md > 0xFFFFFFFFull) { md >>= 1; mn >>= 1; }
            mult_q12 = (u32)pxj_udiv64(mn << 12, (u32)md);
            if (mult_q12 > (64u << 12)) mult_q12 = 64u << 12;
        }
        j->gain[c] = (s32)pxj_udiv64((u64)16383u * mult_q12 << 4, range);
        j->blk[c] = (s32)black[c];
    }
    j->w = w; j->h = h; j->wp = (w + 15u) & ~15u;
    j->band = 0u; j->mx = 0u; j->rows_in = 0u; j->rows_valid = 0u;
    j->dc[0] = j->dc[1] = j->dc[2] = 0;
    j->acc = 0u; j->nacc = 0u;
    j->out = out; j->n = 0u; j->cap = cap;
    j->yb = ybuf; j->cbb = cbbuf; j->crb = crbuf;
    j->sharp = PXJ_SHARP; j->nraw = 0u; j->slot = 4u; j->tail_done = 0u;
    j->bytes_total = 0u;
}

PXJ_FN static void pxj_b(pxj_t *j, u32 v) { j->out[j->n++] = (u8)v; }
PXJ_FN static void pxj_w16(pxj_t *j, u32 v) { pxj_b(j, v >> 8); pxj_b(j, v); }

/* X45: app1 = a complete APP1 segment (marker included) from the caller (PC tool: full EXIF), or 0 for the
 * built-in one (Orientation only, as in the camera). */
PXJ_FN static void pxj_header2(pxj_t *j, u32 orient, const u8 *app1, u32 app1_len)
{
    const u8 *b = (const u8 *)j->blob;
    pxj_w16(j, 0xFFD8u);
    if (app1) {
        for (u32 i = 0u; i < app1_len; ++i) pxj_b(j, app1[i]);
    } else {
    /* APP1 Exif: TIFF II, IFD0 with Orientation only */
    pxj_w16(j, 0xFFE1u); pxj_w16(j, 2u + 6u + 8u + 2u + 12u + 4u);
    pxj_b(j, 'E'); pxj_b(j, 'x'); pxj_b(j, 'i'); pxj_b(j, 'f'); pxj_b(j, 0u); pxj_b(j, 0u);
    pxj_b(j, 'I'); pxj_b(j, 'I'); pxj_b(j, 42u); pxj_b(j, 0u); pxj_b(j, 8u); pxj_b(j, 0u); pxj_b(j, 0u); pxj_b(j, 0u);
    pxj_b(j, 1u); pxj_b(j, 0u);                                   /* 1 entry */
    pxj_b(j, 0x12u); pxj_b(j, 0x01u); pxj_b(j, 3u); pxj_b(j, 0u); /* 0x0112 SHORT */
    pxj_b(j, 1u); pxj_b(j, 0u); pxj_b(j, 0u); pxj_b(j, 0u);       /* count 1 */
    pxj_b(j, (orient >= 1u && orient <= 8u) ? orient : 1u); pxj_b(j, 0u); pxj_b(j, 0u); pxj_b(j, 0u);
    pxj_b(j, 0u); pxj_b(j, 0u); pxj_b(j, 0u); pxj_b(j, 0u);       /* next IFD 0 */
    }
    /* DQT x2 */
    for (u32 t = 0u; t < 2u; ++t) {
        pxj_w16(j, 0xFFDBu); pxj_w16(j, 67u); pxj_b(j, t);
        for (u32 k = 0u; k < 64u; ++k) pxj_b(j, b[(t ? PXJ_DQT_C : PXJ_DQT_L) + k]);
    }
    /* SOF0 */
    pxj_w16(j, 0xFFC0u); pxj_w16(j, 17u); pxj_b(j, 8u); pxj_w16(j, j->h); pxj_w16(j, j->w); pxj_b(j, 3u);
    pxj_b(j, 1u); pxj_b(j, 0x11u); pxj_b(j, 0u);   /* X38: 4:4:4 (user 2026-12-12), was 0x22 = 4:2:0 */
    pxj_b(j, 2u); pxj_b(j, 0x11u); pxj_b(j, 1u);
    pxj_b(j, 3u); pxj_b(j, 0x11u); pxj_b(j, 1u);
    /* DHT x4: (class << 4 | id), bits offset, vals offset, nvals */
    for (u32 t = 0u; t < 4u; ++t) {
        u32 bo = t == 0u ? PXJ_DCL_BITS : t == 1u ? PXJ_ACL_BITS : t == 2u ? PXJ_DCC_BITS : PXJ_ACC_BITS;
        u32 vo = t == 0u ? PXJ_DCL_VALS : t == 1u ? PXJ_ACL_VALS : t == 2u ? PXJ_DCC_VALS : PXJ_ACC_VALS;
        u32 nv = 0u;
        for (u32 i = 0u; i < 16u; ++i) nv += b[bo + i];
        pxj_w16(j, 0xFFC4u); pxj_w16(j, 2u + 1u + 16u + nv);
        pxj_b(j, ((t & 1u) << 4) | (t >> 1));
        for (u32 i = 0u; i < 16u; ++i) pxj_b(j, b[bo + i]);
        for (u32 i = 0u; i < nv; ++i) pxj_b(j, b[vo + i]);
    }
    /* SOS */
    pxj_w16(j, 0xFFDAu); pxj_w16(j, 12u); pxj_b(j, 3u);
    pxj_b(j, 1u); pxj_b(j, 0x00u); pxj_b(j, 2u); pxj_b(j, 0x11u); pxj_b(j, 3u); pxj_b(j, 0x11u);
    pxj_b(j, 0u); pxj_b(j, 63u); pxj_b(j, 0u);
}

PXJ_FN static void pxj_header(pxj_t *j, u32 orient) { pxj_header2(j, orient, 0, 0u); }

/* X29: rows are added one at a time (streaming from the merge, no DNG read-back). pxj_row converts one row of
 * camera RGB (3 x u16 per pixel) into row j->rows_in of the band buffers; when j->rows_in reaches 16 the caller
 * runs pxj_encode until it returns 1. pxj_pad repeats the last row for a short final band. */
PXJ_FN static void pxj_convert(pxj_t *j, const u16 *s, u8 *yo, u8 *cbo, u8 *cro)
{
    const s32 g0 = j->gain[0], g1 = j->gain[1], g2 = j->gain[2];
    const s32 b0 = j->blk[0], b1 = j->blk[1], b2 = j->blk[2];
    const s32 *m = j->m;
    const u8 *lut = j->lut;
    const u8 *csat = (const u8 *)j->blob + PXJ_CSAT;
    for (u32 x = 0u; x < j->w; ++x, s += 3) {
        s32 r = (s32)s[0] - b0, g = (s32)s[1] - b1, bl = (s32)s[2] - b2;
        if (r < 0) r = 0;
        if (g < 0) g = 0;
        if (bl < 0) bl = 0;
        r = (s32)(((u64)(u32)r * (u32)g0) >> 16); if (r > 16383) r = 16383;
        g = (s32)(((u64)(u32)g * (u32)g1) >> 16); if (g > 16383) g = 16383;
        bl = (s32)(((u64)(u32)bl * (u32)g2) >> 16); if (bl > 16383) bl = 16383;
        s32 R = (m[0] * r + m[1] * g + m[2] * bl) >> 12;
        s32 G = (m[3] * r + m[4] * g + m[5] * bl) >> 12;
        s32 B = (m[6] * r + m[7] * g + m[8] * bl) >> 12;
        R = R < 0 ? 0 : R > 16383 ? 16383 : R;
        G = G < 0 ? 0 : G > 16383 ? 16383 : G;
        B = B < 0 ? 0 : B > 16383 ? 16383 : B;
        s32 r8 = lut[R], g8 = lut[G], b8 = lut[B];
        yo[x]  = (u8)((19595 * r8 + 38470 * g8 + 7471 * b8 + 32768) >> 16);
        s32 cb = ((-11059 * r8 - 21709 * g8 + 32768 * b8 + 32768) >> 16) + 128;
        s32 cr = ((32768 * r8 - 27439 * g8 - 5329 * b8 + 32768) >> 16) + 128;
        s32 cs = csat[yo[x]];                                   /* X44: less chroma in the shadows */
        if (cs == 255) cs = 256;                                /* table 255 = 1.0 */
        cb = 128 + (((cb - 128) * cs + 128) >> 8);
        cr = 128 + (((cr - 128) * cs + 128) >> 8);
        cbo[x] = (u8)(cb < 0 ? 0 : cb > 255 ? 255 : cb);
        cro[x] = (u8)(cr < 0 ? 0 : cr > 255 ? 255 : cr);
    }
    for (u32 x = j->w; x < j->wp; ++x) { yo[x] = yo[j->w - 1u]; cbo[x] = cbo[j->w - 1u]; cro[x] = cro[j->w - 1u]; }
}


/* X43: ring row r of plane base (rows 16..20 after the band rows). */
#define PXJ_RING(j, base, slot) ((base) + (16u + (slot)) * (j)->wp)
#define PXJ_SLOT_BACK(s, n) (((s) + 5u - (n)) >= 5u ? ((s) + 5u - (n)) - 5u : ((s) + 5u - (n)))

/* Emit ring row cs into band row rows_in: luma unsharp mask with a radius-2 (dilated 1-2-1 x 1-2-1) blur from
 * rows ps (two above) and ns (two below). At 48 / 96 MP a 3 x 3 kernel only touched 1-2 px detail (X43 PC test:
 * strokes 4-6 px wide barely changed); radius 2 is about the camera's 24 MP sharpening scaled up. */
PXJ_FN static void pxj_emit(pxj_t *j, u32 ps, u32 cs, u32 ns)
{
    const u32 wp = j->wp, w = j->w, k = j->sharp;
    const u8 *pr = PXJ_RING(j, j->yb, ps), *cr = PXJ_RING(j, j->yb, cs), *nr = PXJ_RING(j, j->yb, ns);
    u8 *yo = j->yb + j->rows_in * wp, *cbo = j->cbb + j->rows_in * wp, *cro = j->crb + j->rows_in * wp;
    const u8 *cbs = PXJ_RING(j, j->cbb, cs), *crs = PXJ_RING(j, j->crb, cs);
    for (u32 x = 0u; x < wp; ++x) { cbo[x] = cbs[x]; cro[x] = crs[x]; }
    if (!k) {
        for (u32 x = 0u; x < wp; ++x) yo[x] = cr[x];
    } else {
        for (u32 x = 0u; x < w; ++x) {
            u32 xl = x >= 2u ? x - 2u : 0u, xr = x + 2u < w ? x + 2u : w - 1u;
            s32 blur = (s32)(pr[xl] + 2u * pr[x] + pr[xr] + 2u * (cr[xl] + 2u * cr[x] + cr[xr]) + nr[xl] + 2u * nr[x] + nr[xr]);
            s32 c = cr[x];
            s32 d = c * 16 - blur;                                 /* x16 */
            s32 v = c + ((s32)k * d + (d >= 0 ? 128 : -128)) / 256;  /* c + k/16 * (c - blur) */
            yo[x] = (u8)(v < 0 ? 0 : v > 255 ? 255 : v);
        }
        for (u32 x = w; x < wp; ++x) yo[x] = yo[w - 1u];
    }
    j->rows_in++;
    j->mx = 0u;
}

/* One row of camera RGB (3 x u16 per pixel): converted into the 5-row ring; the row two before it is emitted
 * (sharpened) into band row j->rows_in. When rows_in reaches 16 the caller runs pxj_encode until it returns 1. */
PXJ_FN static void pxj_row(pxj_t *j, const u16 *s)
{
    u32 sl = j->slot == 4u ? 0u : j->slot + 1u;
    pxj_convert(j, s, PXJ_RING(j, j->yb, sl), PXJ_RING(j, j->cbb, sl), PXJ_RING(j, j->crb, sl));
    j->slot = sl;
    j->nraw++;
    if (j->nraw >= 3u) {
        u32 cs = PXJ_SLOT_BACK(sl, 2u);                       /* row nraw-3 */
        u32 ps = j->nraw >= 5u ? PXJ_SLOT_BACK(sl, 4u) : (j->nraw == 4u ? PXJ_SLOT_BACK(sl, 3u) : cs);
        pxj_emit(j, ps, cs, sl);
    }
}

/* End of image: the last (up to two) converted rows are still in the ring. Each call emits one of them (rows below
 * them = the last row) and returns 1; 0 when none is left. The caller encodes whenever rows_in reaches 16. */
PXJ_FN static u32 pxj_flush_step(pxj_t *j)
{
    const u32 n = j->nraw, tot = n >= 2u ? 2u : n;
    if (j->tail_done >= tot) return 0u;
    const u32 t = tot - j->tail_done;                         /* row n - t: 2 back, then 1 back */
    const u32 last = j->slot, cs = PXJ_SLOT_BACK(last, t - 1u), r = n - t;
    const u32 ps = r >= 2u ? PXJ_SLOT_BACK(cs, 2u) : (r == 1u ? PXJ_SLOT_BACK(cs, 1u) : cs);
    pxj_emit(j, ps, cs, last);
    j->tail_done++;
    return 1u;
}

PXJ_FN static void pxj_pad(pxj_t *j)
{
    const u32 n = j->rows_in ? j->rows_in : 1u;
    j->rows_valid = n;
    const u8 *ys = j->yb + (n - 1u) * j->wp, *cs = j->cbb + (n - 1u) * j->wp, *rs = j->crb + (n - 1u) * j->wp;
    for (u32 y = n; y < 16u; ++y) {
        u8 *yo = j->yb + y * j->wp, *cbo = j->cbb + y * j->wp, *cro = j->crb + y * j->wp;
        for (u32 x = 0u; x < j->wp; ++x) { yo[x] = ys[x]; cbo[x] = cs[x]; cro[x] = rs[x]; }
    }
    j->rows_in = 16u;
    j->mx = 0u;
}


/* libjpeg jfdctint.c (islow): in-place on 64 ints, output scaled up by 8. */
#define PXJ_FIX_0_298631336 2446
#define PXJ_FIX_0_390180644 3196
#define PXJ_FIX_0_541196100 4433
#define PXJ_FIX_0_765366865 6270
#define PXJ_FIX_0_899976223 7373
#define PXJ_FIX_1_175875602 9633
#define PXJ_FIX_1_501321110 12299
#define PXJ_FIX_1_847759065 15137
#define PXJ_FIX_1_961570560 16069
#define PXJ_FIX_2_053119869 16819
#define PXJ_FIX_2_562915447 20995
#define PXJ_FIX_3_072711026 25172
#define PXJ_DESCALE(x, n) (((x) + (1 << ((n) - 1))) >> (n))

PXJ_FN static void pxj_fdct(s32 *d)
{
    s32 t0, t1, t2, t3, t4, t5, t6, t7, t10, t11, t12, t13, z1, z2, z3, z4, z5;
    s32 *p = d;
    for (u32 r = 0u; r < 8u; ++r, p += 8) {          /* rows: CONST_BITS 13, PASS1_BITS 2 */
        t0 = p[0] + p[7]; t7 = p[0] - p[7]; t1 = p[1] + p[6]; t6 = p[1] - p[6];
        t2 = p[2] + p[5]; t5 = p[2] - p[5]; t3 = p[3] + p[4]; t4 = p[3] - p[4];
        t10 = t0 + t3; t13 = t0 - t3; t11 = t1 + t2; t12 = t1 - t2;
        p[0] = (t10 + t11) << 2; p[4] = (t10 - t11) << 2;
        z1 = (t12 + t13) * PXJ_FIX_0_541196100;
        p[2] = PXJ_DESCALE(z1 + t13 * PXJ_FIX_0_765366865, 11);
        p[6] = PXJ_DESCALE(z1 - t12 * PXJ_FIX_1_847759065, 11);
        z1 = t4 + t7; z2 = t5 + t6; z3 = t4 + t6; z4 = t5 + t7;
        z5 = (z3 + z4) * PXJ_FIX_1_175875602;
        t4 *= PXJ_FIX_0_298631336; t5 *= PXJ_FIX_2_053119869; t6 *= PXJ_FIX_3_072711026; t7 *= PXJ_FIX_1_501321110;
        z1 *= -PXJ_FIX_0_899976223; z2 *= -PXJ_FIX_2_562915447; z3 *= -PXJ_FIX_1_961570560; z4 *= -PXJ_FIX_0_390180644;
        z3 += z5; z4 += z5;
        p[7] = PXJ_DESCALE(t4 + z1 + z3, 11); p[5] = PXJ_DESCALE(t5 + z2 + z4, 11);
        p[3] = PXJ_DESCALE(t6 + z2 + z3, 11); p[1] = PXJ_DESCALE(t7 + z1 + z4, 11);
    }
    p = d;
    for (u32 c = 0u; c < 8u; ++c, ++p) {             /* columns */
        t0 = p[0] + p[56]; t7 = p[0] - p[56]; t1 = p[8] + p[48]; t6 = p[8] - p[48];
        t2 = p[16] + p[40]; t5 = p[16] - p[40]; t3 = p[24] + p[32]; t4 = p[24] - p[32];
        t10 = t0 + t3; t13 = t0 - t3; t11 = t1 + t2; t12 = t1 - t2;
        p[0] = PXJ_DESCALE(t10 + t11, 2); p[32] = PXJ_DESCALE(t10 - t11, 2);
        z1 = (t12 + t13) * PXJ_FIX_0_541196100;
        p[16] = PXJ_DESCALE(z1 + t13 * PXJ_FIX_0_765366865, 15);
        p[48] = PXJ_DESCALE(z1 - t12 * PXJ_FIX_1_847759065, 15);
        z1 = t4 + t7; z2 = t5 + t6; z3 = t4 + t6; z4 = t5 + t7;
        z5 = (z3 + z4) * PXJ_FIX_1_175875602;
        t4 *= PXJ_FIX_0_298631336; t5 *= PXJ_FIX_2_053119869; t6 *= PXJ_FIX_3_072711026; t7 *= PXJ_FIX_1_501321110;
        z1 *= -PXJ_FIX_0_899976223; z2 *= -PXJ_FIX_2_562915447; z3 *= -PXJ_FIX_1_961570560; z4 *= -PXJ_FIX_0_390180644;
        z3 += z5; z4 += z5;
        p[56] = PXJ_DESCALE(t4 + z1 + z3, 15); p[40] = PXJ_DESCALE(t5 + z2 + z4, 15);
        p[24] = PXJ_DESCALE(t6 + z2 + z3, 15); p[8] = PXJ_DESCALE(t7 + z1 + z4, 15);
    }
}

PXJ_FN static void pxj_bits(pxj_t *j, u32 code, u32 size)
{
    j->acc = (j->acc << size) | (code & ((1u << size) - 1u));
    j->nacc += size;
    while (j->nacc >= 8u) {
        u32 byte = (j->acc >> (j->nacc - 8u)) & 0xFFu;
        j->out[j->n++] = (u8)byte;
        if (byte == 0xFFu) j->out[j->n++] = 0u;
        j->nacc -= 8u;
    }
    j->acc &= (1u << j->nacc) - 1u;
}

PXJ_FN static u32 pxj_nbits(u32 v) { return v ? 32u - (u32)__builtin_clz(v) : 0u; }

/* Encode one 8x8 block of level-shifted samples (blk, natural order); comp 0 = Y, 1/2 = chroma. */
PXJ_FN static void pxj_block(pxj_t *j, s32 *blk, u32 comp)
{
    const u8 *b = (const u8 *)j->blob;
    const u16 *rq = (const u16 *)(b + (comp ? PXJ_RQ_C : PXJ_RQ_L));
    const u8 *zz = b + PXJ_ZZ;
    const u32 td = comp ? 2u : 0u, ta = comp ? 3u : 1u;
    pxj_fdct(blk);
    s32 q[64];
    for (u32 i = 0u; i < 64u; ++i) {
        s32 v = blk[i];
        u32 r = rq[i];
        q[i] = v < 0 ? -(s32)(((u32)(-v) * r + 32768u) >> 16) : (s32)(((u32)v * r + 32768u) >> 16);
    }
    s32 diff = q[0] - j->dc[comp];
    j->dc[comp] = q[0];
    u32 a = (u32)(diff < 0 ? -diff : diff), nb = pxj_nbits(a);
    pxj_bits(j, j->co[td][nb], j->si[td][nb]);
    if (nb) pxj_bits(j, diff < 0 ? (u32)(diff - 1) : (u32)diff, nb);
    u32 run = 0u;
    for (u32 k = 1u; k < 64u; ++k) {
        s32 v = q[zz[k]];
        if (!v) { ++run; continue; }
        while (run > 15u) { pxj_bits(j, j->co[ta][0xF0], j->si[ta][0xF0]); run -= 16u; }
        a = (u32)(v < 0 ? -v : v); nb = pxj_nbits(a);
        u32 sym = (run << 4) | nb;
        pxj_bits(j, j->co[ta][sym], j->si[ta][sym]);
        pxj_bits(j, v < 0 ? (u32)(v - 1) : (u32)v, nb);
        run = 0u;
    }
    if (run) pxj_bits(j, j->co[ta][0x00], j->si[ta][0x00]);
}

/* Encode the current band from MCU column j->mx on. Returns 1 when the band is done, 0 when the output buffer
 * needs a flush first (j->n bytes in j->out; write them, set j->n = 0, call again). */
PXJ_FN static u32 pxj_encode(pxj_t *j)
{
    /* X38: 4:4:4 - an MCU is one 8 x 8 block of Y, Cb and Cr; a 16-row band holds two MCU rows (one if the padded
     * last band has <= 8 real rows, so no MCU row lies wholly below the image). j->mx runs over both MCU rows. */
    s32 blk[64];
    const u32 wp = j->wp, n8 = wp >> 3;
    const u32 valid = j->rows_valid ? j->rows_valid : 16u;
    const u32 total = valid > 8u ? 2u * n8 : n8;
    while (j->mx < total) {
        if (j->n + 4096u > j->cap) return 0u;   /* worst case of one MCU is far below 4 KiB */
        const u32 sub = j->mx >= n8 ? 1u : 0u;
        const u32 x0 = (j->mx - sub * n8) << 3, y0 = sub << 3;
        for (u32 c = 0u; c < 3u; ++c) {
            const u8 *s = (c == 0u ? j->yb : c == 1u ? j->cbb : j->crb) + y0 * wp + x0;
            for (u32 y = 0u; y < 8u; ++y, s += wp)
                for (u32 x = 0u; x < 8u; ++x) blk[y * 8u + x] = (s32)s[x] - 128;
            pxj_block(j, blk, c);
        }
        j->mx++;
    }
    j->band++;
    j->rows_in = 0u;
    j->rows_valid = 0u;
    return 1u;
}

/* Pad the last bits with ones, write EOI. Needs <= 4 bytes of room. */
PXJ_FN static void pxj_finish(pxj_t *j)
{
    if (j->nacc) pxj_bits(j, 0x7Fu, 8u - j->nacc);
    pxj_w16(j, 0xFFD9u);
}
