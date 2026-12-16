/* F7 skin softening core: f7_model.soften in place, one face region at a time.
 *
 * Fast guided filter on Y over a coarse grid (block B = 4, 8 or 16), skin weight from the 4:2:2 CbCr plane
 * (Cb at even, Cr at odd bytes, one chroma row per luma row), ellipse weight, strength k. Three coarse levels
 * are produced in order as rings: L0 (means, skin) -> L1 (box, a/b, weights -> A, Bq) -> L2 (box of A, Bq).
 * Output row y = A(y, x) * Y + Bq(y, x), A and Bq bilinear from L2. Every coarse row is produced before the
 * output row that overwrites any image row it reads (L0 runs 2r + 1 coarse rows ahead).
 *
 * Image and chroma are read as aligned 32-bit words (planes are uncached); changed words are stored whole.
 * Region left, width, pitches multiples of 4 and the width a multiple of B. The includer defines u8, u16, u32,
 * s32, F7_FN; u64 multiplies only (UMULL), no division instruction, no tables, no library calls.
 */
#include <arm_acle.h>   /* __usada8, __uxtb16, __smlad, __uqadd16 (ARMv7-A SIMD32, no library code) */
#define F7_SCRATCH  0x10000u
#define F7_MAXR     6u
#define F7_RING     (2u * F7_MAXR + 2u)

typedef struct { s32 x0, x1, y0, y1, s, u0, t, v0; } f7_ell;          /* coarse cells, as f3_model.alpha */
typedef struct { u32 shift, r, eps, k; } f7_par;                       /* shift = log2 B (2..4), r 1..6 */

typedef struct {
    volatile u8 *img, *cbcr;
    u32 pitch, cpitch, w, h, sh, b, sw, sht, r, eps, k, nring, recip;
    const f7_ell *e;
    u16 *mi, *mii, *skin;      /* L0 ring: nring rows */
    u16 *a1, *b1;              /* L1 ring: nring rows */
    u16 *a2, *b2;              /* L2 ring: 3 rows */
    s32 *va, *vb;              /* vertical blend of two L2 rows */
    u32 *vs, *vs2;             /* L0 block sums */
    u32 *c1a, *c1b, *c2a, *c2b;   /* running column sums of the L1 and L2 boxes */
    u32 *row;                  /* one image row, copied in and out in 8-word bursts (the planes are uncached) */
    s32 n0, n1, n2;            /* next row to produce at each level */
    s32 lo2[3], hi2[3];        /* L2: cells that change the image */
} f7_ctx;

#define F7_CTX_BYTES ((sizeof(f7_ctx) + 15u) & ~15u)

F7_FN u32 f7_div(u32 n, u32 d)   /* floor(n / d), d > 0 */
{
    u32 q = 0u, rem = 0u;
    for (s32 i = 31; i >= 0; --i) {
        rem = (rem << 1) | ((n >> i) & 1u);
        if (rem >= d) { rem -= d; q |= 1u << i; }
    }
    return q;
}

/* floor((v << 12) / (v + eps)) for v < 2^16, eps >= 1: the quotient fits 13 bits and (v << 12) >> 13 < v + eps. */
F7_FN u32 f7_ratio(u32 v, u32 d)
{
    u32 n = v << 12, rem = n >> 13, q = 0u;
    for (s32 i = 12; i >= 0; --i) {
        rem = (rem << 1) | ((n >> i) & 1u);
        q <<= 1;
        if (rem >= d) { rem -= d; q |= 1u; }
    }
    return q;
}

F7_FN u32 f7_scratch_bytes(u32 w, u32 shift, u32 r)
{
    u32 sw = w >> shift, cw = (sw + 1u) & ~1u, n = 2u * r + 2u;
    return F7_CTX_BYTES + n * cw * 2u * 3u + n * cw * 2u * 2u + 3u * cw * 2u * 2u + 2u * cw * 4u + 2u * cw * 4u +
           4u * cw * 4u + ((w + 31u) & ~31u);
}

/* Copy `words` words between an uncached plane and the cached row buffer, 8 words per LDM/STM pair (as the film
 * grain, A41: one pass over a 24 Mpx plane in about 0.32 s), the tail word by word. */
F7_FN void f7_copyin(u32 *dst, const volatile u32 *src, u32 words)
{
    u32 n8 = words & ~7u;
    for (u32 i = 0; i < n8; i += 8u)
        __asm__ volatile ("ldmia %0, {r2-r8, r12}\n\tstmia %1, {r2-r8, r12}"
                          :: "r"(src + i), "r"(dst + i) : "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r12", "memory");
    for (u32 i = n8; i < words; ++i) dst[i] = src[i];
}

F7_FN void f7_copyout(volatile u32 *dst, const u32 *src, u32 words)
{
    u32 n8 = words & ~7u;
    for (u32 i = 0; i < n8; i += 8u)
        __asm__ volatile ("ldmia %1, {r2-r8, r12}\n\tstmia %0, {r2-r8, r12}"
                          :: "r"(dst + i), "r"(src + i) : "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r12", "memory");
    for (u32 i = n8; i < words; ++i) dst[i] = src[i];
}

F7_FN u32 f7_slot(u32 m, u32 n)   /* m mod n for the small ring sizes (m < 65536) */
{
    while (m >= 8u * n) m -= 8u * n;
    while (m >= n) m -= n;
    return m;
}

F7_FN u32 f7_ramp(s32 v, s32 lo, s32 hi, s32 d, s32 mul)
{
    s32 t = v - lo + d, u = hi - v + d;
    if (u < t) t = u;
    t *= mul;
    return t < 0 ? 0u : t > 256 ? 256u : (u32)t;
}

/* L0 row j: mean Y x16, mean Y^2, skin weight. */
F7_FN void f7_l0(f7_ctx *c, s32 j)
{
    u32 slot = f7_slot((u32)j, c->nring), cw = (c->sw + 1u) & ~1u, words = c->b >> 2;
    u16 *mi = c->mi + slot * cw, *mii = c->mii + slot * cw, *sk = c->skin + slot * cw;
    u32 sh4 = 2u * c->sh - 4u, half4 = sh4 ? 1u << (sh4 - 1u) : 0u, half2 = 1u << (2u * c->sh - 1u);
    u32 *si = c->vs, *sii = c->vs2;
    for (u32 i = 0; i < c->sw; ++i) si[i] = sii[i] = 0u;
    u32 nw = c->w >> 2;
    const u32 *src = c->row;
    for (u32 dy = 0; dy < c->b; ++dy) {
        u32 yy = ((u32)j << c->sh) + dy;
        if (yy > c->h - 1u) yy = c->h - 1u;
        f7_copyin(c->row, (const volatile u32 *)(c->img + yy * c->pitch), nw);
        for (u32 i = 0, wi = 0; i < c->sw; ++i) {
            u32 s1 = si[i], s2 = sii[i];
            for (u32 q = 0; q < words; ++q, ++wi) {
                u32 wd = src[wi], lo = __uxtb16(wd), hi = __uxtb16(wd >> 8);
                s1 = __usada8(wd, 0u, s1);
                s2 = (u32)__smlad((s32)lo, (s32)lo, (s32)s2);
                s2 = (u32)__smlad((s32)hi, (s32)hi, (s32)s2);
            }
            si[i] = s1; sii[i] = s2;
        }
    }
    u32 mid = ((u32)j << c->sh) + (c->b >> 1);
    if (mid > c->h - 1u) mid = c->h - 1u;
    f7_copyin(c->row, (const volatile u32 *)(c->cbcr + mid * c->cpitch), nw);
    for (u32 i = 0, wi = 0; i < c->sw; ++i) {
        u32 cbs = 0u, crs = 0u;
        for (u32 q = 0; q < words; ++q, ++wi) {
            u32 wd = src[wi];
            cbs += __uxtb16(wd);          /* Cb in both halves; < 2^16 each for B <= 16 */
            crs += __uxtb16(wd >> 8);
        }
        cbs = (cbs & 0xFFFFu) + (cbs >> 16);
        crs = (crs & 0xFFFFu) + (crs >> 16);
        u32 m4 = sh4 ? (si[i] + half4) >> sh4 : si[i];
        mi[i] = (u16)m4;
        mii[i] = (u16)((sii[i] + half2) >> (2u * c->sh));
        s32 cb = (s32)(cbs >> (c->sh - 1u)), cv = (s32)(crs >> (c->sh - 1u)), ym = (s32)(m4 >> 4);
        u32 a = f7_ramp(cb, 77, 127, 8, 32), b = f7_ramp(cv, 133, 173, 8, 32), y = f7_ramp(ym, 60, 255, 16, 16);
        if (b < a) a = b;
        if (y < a) a = y;
        sk[i] = (u16)a;
    }
}

/* Box (2r+1)^2 with edge replication over ring rows j-r..j+r of two u16 planes, divided by the reciprocal.
 * Called for j = 0, 1, 2, ... in order: the column sums cp/cq are kept and moved by one row each call. */
F7_FN void f7_box(f7_ctx *c, const u16 *p, const u16 *q, s32 j, u32 *cp, u32 *cq, u32 *outp, u32 *outq)
{
    u32 cw = (c->sw + 1u) & ~1u, sw = c->sw;
    s32 r = (s32)c->r, last = (s32)c->sht - 1;
    if (!j) {
        for (u32 i = 0; i < sw; ++i) cp[i] = cq[i] = 0u;
        for (s32 d = -r; d <= r; ++d) {
            s32 m = d < 0 ? 0 : d > last ? last : d;
            u32 slot = f7_slot((u32)m, c->nring);
            const u16 *rp = p + slot * cw, *rq = q + slot * cw;
            for (u32 i = 0; i < sw; ++i) { cp[i] += rp[i]; cq[i] += rq[i]; }
        }
    } else {
        s32 add = j + r > last ? last : j + r, sub = j - r - 1 < 0 ? 0 : j - r - 1;
        if (add != sub) {
            u32 sa = f7_slot((u32)add, c->nring) * cw, ss = f7_slot((u32)sub, c->nring) * cw;
            const u16 *ap = p + sa, *aq = q + sa, *bp = p + ss, *bq = q + ss;
            for (u32 i = 0; i < sw; ++i) { cp[i] += (u32)ap[i] - bp[i]; cq[i] += (u32)aq[i] - bq[i]; }
        }
    }
    u32 hp = cp[0] * (u32)(r + 1), hq = cq[0] * (u32)(r + 1);
    for (s32 k = 1; k <= r; ++k) {
        u32 x = (u32)k < sw ? (u32)k : sw - 1u;
        hp += cp[x]; hq += cq[x];
    }
    u32 rec = c->recip;
    for (u32 i = 0; i < sw; ++i) {
        outp[i] = (u32)(((u64)hp * rec) >> 32);
        outq[i] = (u32)(((u64)hq * rec) >> 32);
        u32 ad = i + (u32)r + 1u, sb = i >= (u32)r ? i - (u32)r : 0u;
        if (ad > sw - 1u) ad = sw - 1u;
        hp += cp[ad] - cp[sb];
        hq += cq[ad] - cq[sb];
    }
}

/* L1 row j: guided-filter a/b from the boxed means, weights, A and Bq. Needs L0 rows up to j + r. */
F7_FN void f7_l1(f7_ctx *c, s32 j)
{
    u32 cw = (c->sw + 1u) & ~1u, slot = f7_slot((u32)j, c->nring);
    u16 *A = c->a1 + slot * cw, *Bq = c->b1 + slot * cw;
    const u16 *sk = c->skin + f7_slot((u32)j, c->nring) * cw;
    u32 *bi = (u32 *)c->va, *bii = (u32 *)c->vb;
    f7_box(c, c->mi, c->mii, j, c->c1a, c->c1b, bi, bii);
    const f7_ell *e = c->e;
    s32 v = 0, inrow = j >= e->y0 && j < e->y1;
    if (inrow) v = (e->v0 + (j - e->y0) * e->t) >> 12;
    for (u32 i = 0; i < c->sw; ++i) {
        s32 ew = 0;
        if (inrow && (s32)i >= e->x0 && (s32)i < e->x1) {
            s32 u = (e->u0 + ((s32)i - e->x0) * e->s) >> 12;
            ew = (4096 - ((u * u + v * v) >> 12)) >> 2;
            if (ew < 0) ew = 0;
            if (ew > 256) ew = 256;
        }
        u32 wgt = (((c->k * sk[i]) >> 8) * (u32)ew) >> 8;
        if (!wgt) { A[i] = 4096u; Bq[i] = 0u; continue; }
        s32 m = (s32)bi[i], var = (s32)bii[i] - ((m * m + 128) >> 8);
        if (var < 0) var = 0;
        u32 a = f7_ratio((u32)var, (u32)var + c->eps);
        u32 b = ((u32)m * (4096u - a) + 2048u) >> 12;
        A[i] = (u16)(4096u - ((wgt * (4096u - a) + 128u) >> 8));
        Bq[i] = (u16)((wgt * b + 128u) >> 8);
    }
}

/* L2 row j (ring of 3): box of A and Bq; records which cells differ from the identity (4096, 0). */
F7_FN void f7_l2(f7_ctx *c, s32 j)
{
    u32 cw = (c->sw + 1u) & ~1u, slot = f7_slot((u32)j, 3u);
    u16 *A = c->a2 + slot * cw, *Bq = c->b2 + slot * cw;
    u32 *ba = (u32 *)c->va, *bb = (u32 *)c->vb;
    f7_box(c, c->a1, c->b1, j, c->c2a, c->c2b, ba, bb);
    s32 lo = (s32)c->sw, hi = -1;
    for (u32 i = 0; i < c->sw; ++i) {
        A[i] = (u16)ba[i]; Bq[i] = (u16)bb[i];
        if (ba[i] != 4096u || bb[i]) { if (lo > (s32)i) lo = (s32)i; hi = (s32)i; }
    }
    c->lo2[slot] = lo; c->hi2[slot] = hi;
}

/* Produce every level up to L2 row j. */
F7_FN void f7_need(f7_ctx *c, s32 j)
{
    s32 last = (s32)c->sht - 1, r = (s32)c->r;
    while (c->n2 <= j) {
        s32 want1 = c->n2 + r > last ? last : c->n2 + r;
        while (c->n1 <= want1) {
            s32 want0 = c->n1 + r > last ? last : c->n1 + r;
            while (c->n0 <= want0) f7_l0(c, c->n0++);
            f7_l1(c, c->n1++);
        }
        f7_l2(c, c->n2++);
    }
}

F7_FN u32 f7_region(volatile u8 *img, u32 pitch, volatile u8 *cbcr, u32 cpitch, u32 w, u32 h,
                    const f7_ell *e, const f7_par *par, u8 *scr)
{
    u32 changed = 0u;
    if (par->shift < 2u || par->shift > 4u || par->r < 1u || par->r > F7_MAXR || par->k > 256u || !par->eps ||
        par->eps > 65536u || w < (4u << par->shift) || h < 4u || (w & ((1u << par->shift) - 1u)) ||
        ((pitch | cpitch | (u32)img | (u32)cbcr | (u32)scr) & 3u) || w > 6016u ||
        f7_scratch_bytes(w, par->shift, par->r) > F7_SCRATCH)
        return 0u;
    f7_ctx *c = (f7_ctx *)scr;
    c->img = img; c->cbcr = cbcr; c->pitch = pitch; c->cpitch = cpitch; c->w = w; c->h = h; c->e = e;
    c->sh = par->shift; c->b = 1u << par->shift; c->sw = w >> par->shift; c->sht = (h + c->b - 1u) >> par->shift;
    c->r = par->r; c->eps = par->eps; c->k = par->k; c->nring = 2u * par->r + 2u;
    c->recip = f7_div(0xFFFFFFFFu, (2u * par->r + 1u) * (2u * par->r + 1u)) + 1u;
    u32 cw = (c->sw + 1u) & ~1u, n = c->nring;
    u8 *p = scr + F7_CTX_BYTES;
    c->mi = (u16 *)p; p += n * cw * 2u;
    c->mii = (u16 *)p; p += n * cw * 2u;
    c->skin = (u16 *)p; p += n * cw * 2u;
    c->a1 = (u16 *)p; p += n * cw * 2u;
    c->b1 = (u16 *)p; p += n * cw * 2u;
    c->a2 = (u16 *)p; p += 3u * cw * 2u;
    c->b2 = (u16 *)p; p += 3u * cw * 2u;
    c->va = (s32 *)p; p += cw * 4u;
    c->vb = (s32 *)p; p += cw * 4u;
    c->vs = (u32 *)p; p += cw * 4u;
    c->vs2 = (u32 *)p; p += cw * 4u;
    c->c1a = (u32 *)p; p += cw * 4u;
    c->c1b = (u32 *)p; p += cw * 4u;
    c->c2a = (u32 *)p; p += cw * 4u;
    c->c2b = (u32 *)p; p += cw * 4u;
    c->row = (u32 *)p;
    c->n0 = c->n1 = c->n2 = 0;

    s32 den = (s32)(2u * c->b), last = (s32)c->sw - 1, sh2 = (s32)(2u * (c->sh + 1u)), half = 1 << (sh2 - 1);
    for (u32 y = 0; y < h; ++y) {
        s32 v = 2 * (s32)y + 1 + (s32)c->b, j = (v >> (c->sh + 1u)) - 1, fy = v & (den - 1);
        s32 jt = j < 0 ? 0 : j > (s32)c->sht - 1 ? (s32)c->sht - 1 : j;
        s32 jb = j + 1 < 0 ? 0 : j + 1 > (s32)c->sht - 1 ? (s32)c->sht - 1 : j + 1;
        f7_need(c, jb);
        u32 st = f7_slot((u32)jt, 3u), sb = f7_slot((u32)jb, 3u);
        s32 lo = c->lo2[st] < c->lo2[sb] ? c->lo2[st] : c->lo2[sb];
        s32 hi = c->hi2[st] > c->hi2[sb] ? c->hi2[st] : c->hi2[sb];
        if (hi < 0) continue;
        const u16 *at = c->a2 + st * cw, *ab = c->a2 + sb * cw, *bt = c->b2 + st * cw, *bb = c->b2 + sb * cw;
        s32 i0 = lo - 1 < 0 ? 0 : lo - 1, i1 = hi + 1 > last ? last : hi + 1;
        for (s32 i = i0; i <= i1; ++i) {
            c->va[i] = at[i] * (den - fy) + ab[i] * fy;
            c->vb[i] = bt[i] * (den - fy) + bb[i] * fy;
        }
        /* Pixels outside [i0 B, (i1 + 1) B) blend identity cells only. One coefficient pair per word (its second
         * pixel), a8 = (A + 8) >> 4, b8 = 16 Bq + 128; two pixels per 16-bit lane pair: no carry between lanes
         * (255 x 256 + 65408 saturates at 65535 in UQADD16). */
        u32 xs = (u32)i0 << c->sh, xe = ((u32)i1 + 1u) << c->sh;
        if (xe > w) xe = w;
        u32 nwd = (xe - xs) >> 2, *buf = c->row;
        volatile u32 *row = (volatile u32 *)(img + y * pitch) + (xs >> 2);
        f7_copyin(buf, row, nwd);
        u32 anyc = 0u;
        for (u32 k = 0; k < nwd; ++k) {
            s32 qq = 2 * (s32)(xs + 4u * k + 1u) + 1 + (s32)c->b, bx = (qq >> (c->sh + 1u)) - 1, fx = qq & (den - 1);
            s32 l = bx < i0 ? i0 : bx > i1 ? i1 : bx, rr = bx + 1 < i0 ? i0 : bx + 1 > i1 ? i1 : bx + 1;
            s32 au = (c->va[l] * (den - fx) + c->va[rr] * fx + half) >> sh2;
            s32 bu = (c->vb[l] * (den - fx) + c->vb[rr] * fx + half) >> sh2;
            u32 a8 = (u32)(au + 8) >> 4, b8 = (u32)bu * 16u + 128u, bb = b8 | b8 << 16;
            if (a8 == 256u && b8 == 128u) continue;   /* identity */
            u32 wd = buf[k];
            u32 lo = __uqadd16(__uxtb16(wd) * a8, bb), hi = __uqadd16(__uxtb16(wd >> 8) * a8, bb);
            u32 nw = ((lo >> 8) & 0x00FF00FFu) | (hi & 0xFF00FF00u), d = nw ^ wd;
            if (d) {
                buf[k] = nw; anyc = 1u;
                changed += ((d & 0xFFu) != 0u) + ((d & 0xFF00u) != 0u) + ((d & 0xFF0000u) != 0u) + ((d >> 24) != 0u);
            }
        }
        if (anyc) f7_copyout(row, buf, nwd);
    }
    return changed;
}

typedef struct { u32 left, top, w, h, cost; f7_ell e; } f7_place_t;

/* Block shift and box radius for a face box width (f7_model.f7_block / f7_radius). */
F7_FN void f7_scale(u32 face_w, f7_par *p)
{
    p->shift = face_w < 900u ? 2u : face_w < 1800u ? 3u : 4u;
    u32 b = 1u << p->shift, r = f7_div(face_w * 5u + 100u * b, 200u * b);
    p->r = r < 1u ? 1u : r > F7_MAXR ? F7_MAXR : r;
}

/* Region of a face box grown by `grow` percent: the grown box + 2 r B margin, left and width multiples of B, the
 * ellipse in coarse cells, cost (w * h / 16) * rate. Returns 0 when it does not fit (size, scratch, budget). */
F7_FN u32 f7_place(u32 W, u32 H, s32 x0, s32 x1, s32 y0, s32 y1, u32 grow, const f7_par *p, u32 rate, u32 budget,
                   f7_place_t *o)
{
    if (x0 < 0 || y0 < 0 || x1 <= x0 || y1 <= y0 || x1 > (s32)W || y1 > (s32)H) return 0u;
    s32 b = 1 << p->shift, m = 2 * (s32)p->r * b;
    s32 bw = (s32)f7_div((u32)(x1 - x0) * grow, 100u), bh = (s32)f7_div((u32)(y1 - y0) * grow, 100u);
    s32 left = ((x0 + x1 - bw) >> 1) - m, top = ((y0 + y1 - bh) >> 1) - m;
    left = left < 0 ? 0 : (left >> p->shift) << p->shift;
    if (top < 0) top = 0;
    s32 right = ((((x0 + x1 + bw) >> 1) + m + b - 1) >> p->shift) << p->shift, wcap = (s32)((W >> p->shift) << p->shift);
    s32 bottom = ((y0 + y1 + bh) >> 1) + m;
    if (right > wcap) right = wcap;
    if (bottom > (s32)H) bottom = (s32)H;
    if (right - left < 4 * b || bottom - top < 4 || right - left > 6016) return 0u;
    u32 w = (u32)(right - left), h = (u32)(bottom - top);
    if (f7_scratch_bytes(w, p->shift, p->r) > F7_SCRATCH) return 0u;
    u32 cost = ((w * h) >> 4) * rate;
    if (cost > budget) return 0u;
    s32 cx2 = x0 + x1 - 2 * left, cy2 = y0 + y1 - 2 * top;
    s32 ex0 = (cx2 - bw) >> (p->shift + 1u), ey0 = (cy2 - bh) >> (p->shift + 1u);
    s32 ew = bw >> p->shift, eh = bh >> p->shift;
    if (ew < 4) ew = 4;
    if (eh < 4) eh = 4;
    u32 s = f7_div(1u << 25, (u32)ew), t = f7_div(1u << 25, (u32)eh);
    o->left = (u32)left; o->top = (u32)top; o->w = w; o->h = h; o->cost = cost;
    o->e.x0 = ex0; o->e.x1 = ex0 + ew; o->e.y0 = ey0; o->e.y1 = ey0 + eh;
    o->e.s = (s32)s; o->e.u0 = -(s32)(((u32)(ew - 1) * s) >> 1);
    o->e.t = (s32)t; o->e.v0 = -(s32)(((u32)(eh - 1) * t) >> 1);
    return 1u;
}
