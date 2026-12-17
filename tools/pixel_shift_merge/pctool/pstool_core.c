/* Z5 pixel-shift PC merge tool: core (no UI).
 *
 * Same results as the camera module: 4 / 8 shots = the module's pxs_do_pairs (ideal positions, 8 = summed pairs),
 * 16 / 24 shots = pxs_hires_core.inc (measured shifts + drizzle, x sqrt 2 = 48 MP / x 2 = 96 MP) with the module's
 * window choice and checks (pxs_hires.inc), JPEG = pxs_jpeg.inc (Q98 4:4:4, tone curve, sharpening, shadow
 * chroma). The PC adds: all CPU cores, EXIF copied from the first NEF into DNG / JPG / TIFF, a 16-bit TIFF
 * (same rendering as the JPEG without sharpening), and grouping of NEFs into sets by capture time.
 * Build: build.cmd (MSVC). */
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "pstool.h"

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;

#ifdef _MSC_VER
#include <intrin.h>
static __inline unsigned pst_clz(unsigned v) { unsigned long i; _BitScanReverse(&i, v); return 31u - (unsigned)i; }
#define __builtin_clz pst_clz
#endif

#define PXR_FN
#define PXR_HAVE_S64
#define PXD_GATHER
#include "../hires/pxs_hires_core.inc"
#define PXJ_FN
#include "../jpeg/pxs_jpeg.inc"
#include "pstool_tables.h"

#define RAW_W 6040u
#define RAW_H 4032u
#define ROW_BYTES 10576u
#define RAW_BYTES (ROW_BYTES * RAW_H)
#define CROP_X 12u
#define CROP_Y 8u
#define OUT_W 6016u
#define OUT_H 4016u

/* ------------------------------------------------------------------ small helpers */
static u32 rd16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static u32 rd32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static void wr16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void wr32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }

static int fread_at(FILE *f, u64 off, void *dst, size_t n)
{
    if (_fseeki64(f, (__int64)off, SEEK_SET)) return 0;
    return fread(dst, 1, n, f) == n;
}

static const u32 TYPE_SIZE[13] = {0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8};

/* 14-bit packed row -> u16 (the module's PXS_UNPACK_BODY, portable). */
static void unpack_row(u16 *dst, const u8 *src, int add)
{
    for (u32 g = 0u; g < RAW_W / 4u; ++g, src += 7u, dst += 4u) {
        u32 a = (u32)src[0] | ((u32)src[1] << 8);
        u32 v0 = a & 0x3FFFu;
        u32 v1 = (((u32)src[1] >> 6) | ((u32)src[2] << 2) | ((u32)src[3] << 10)) & 0x3FFFu;
        u32 v2 = (((u32)src[3] >> 4) | ((u32)src[4] << 4) | ((u32)src[5] << 12)) & 0x3FFFu;
        u32 v3 = ((u32)src[5] >> 2) | ((u32)src[6] << 6);
        if (add) { dst[0] += (u16)v0; dst[1] += (u16)v1; dst[2] += (u16)v2; dst[3] += (u16)v3; }
        else     { dst[0] = (u16)v0; dst[1] = (u16)v1; dst[2] = (u16)v2; dst[3] = (u16)v3; }
    }
}

/* ------------------------------------------------------------------ NEF parsing */
typedef struct {
    u16 tag, type;
    u32 count;
    u8 *data;                    /* count * size bytes (malloc) */
} tag_t;

typedef struct {
    u64 strip_off;
    u32 black[3];
    u32 wb_ok, wb_num[4], wb_den[4];
    u32 orient;
    tag_t ifd0[16]; int n0;      /* copied IFD0 tags */
    tag_t exif[64]; int ne;      /* copied Exif tags */
} nef_t;

static void nef_free(nef_t *n)
{
    for (int i = 0; i < n->n0; ++i) free(n->ifd0[i].data);
    for (int i = 0; i < n->ne; ++i) free(n->exif[i].data);
    n->n0 = n->ne = 0;
}

static int ifd0_keep(u32 t) { return t == 0x010F || t == 0x0110 || t == 0x0132 || t == 0x013B || t == 0x8298; }
static int exif_keep(u32 t)
{
    switch (t) {
    case 0x829A: case 0x829D: case 0x8822: case 0x8827: case 0x8830: case 0x8832: case 0x9000: case 0x9003:
    case 0x9004: case 0x9010: case 0x9011: case 0x9012: case 0x9204: case 0x9205: case 0x9207: case 0x9208:
    case 0x9209: case 0x920A: case 0x9290: case 0x9291: case 0x9292: case 0xA000: case 0xA217: case 0xA300:
    case 0xA301: case 0xA401: case 0xA402: case 0xA403: case 0xA404: case 0xA405: case 0xA406: case 0xA407:
    case 0xA408: case 0xA409: case 0xA40A: case 0xA40C: case 0xA432: case 0xA433: case 0xA434:
        return 1;
    }
    return 0;   /* not copied: MakerNote, UserComment, serial numbers, sizes (rewritten), thumbnails */
}

/* Reads entry e (12 bytes) of an IFD: value bytes into a new buffer. */
static int read_tag(FILE *f, u64 base, const u8 *e, tag_t *t)
{
    t->tag = (u16)rd16(e); t->type = (u16)rd16(e + 2); t->count = rd32(e + 4);
    if (t->type == 0 || t->type > 12 || t->count > 65536u) return 0;
    u32 sz = TYPE_SIZE[t->type] * t->count;
    t->data = (u8 *)malloc(sz ? sz : 1);
    if (!t->data) return 0;
    if (sz <= 4) memcpy(t->data, e + 8, sz);
    else if (!fread_at(f, base + rd32(e + 8), t->data, sz)) { free(t->data); t->data = 0; return 0; }
    return 1;
}

/* ASCII tags the camera leaves empty (Artist, Copyright, LensMake: all NUL / spaces) are not copied. */
static int tag_blank(const tag_t *t)
{
    if (t->type != 2) return 0;
    for (u32 i = 0; i < t->count; ++i) if (t->data[i] && t->data[i] != ' ') return 0;
    return 1;
}

static u32 tag_u32(const tag_t *t)
{
    if (t->type == 3) return rd16(t->data);
    if (t->type == 4) return rd32(t->data);
    return 0;
}

/* Full parse: raw strip, black / WB from the MakerNote, tags to copy. full = 0: only what pst_scan needs. */
static int nef_parse(const wchar_t *path, nef_t *n, int full, pst_file_t *pf)
{
    memset(n, 0, sizeof *n);
    n->black[0] = n->black[1] = n->black[2] = 1008u;
    n->orient = 1u;
    FILE *f = _wfopen(path, L"rb");
    if (!f) return 0;
    u8 h[8], cnt[2];
    int ok = 0;
    if (!fread_at(f, 0, h, 8) || h[0] != 'I' || h[1] != 'I' || rd16(h + 2) != 42u) goto out;
    u32 ifd0 = rd32(h + 4);
    if (!fread_at(f, ifd0, cnt, 2)) goto out;
    u32 n0 = rd16(cnt);
    if (n0 > 200u) goto out;
    u8 *e0 = (u8 *)malloc(n0 * 12u);
    if (!e0 || !fread_at(f, ifd0 + 2u, e0, n0 * 12u)) { free(e0); goto out; }
    u32 sub_off = 0, sub_cnt = 0, exif_off = 0;
    for (u32 i = 0; i < n0; ++i) {
        const u8 *e = e0 + i * 12u;
        u32 tag = rd16(e), c = rd32(e + 4), v = rd32(e + 8);
        if (tag == 0x0112) n->orient = rd16(e + 8);
        else if (tag == 0x014A) { sub_cnt = c; sub_off = v; }
        else if (tag == 0x8769) exif_off = v;
        else if (full && ifd0_keep(tag) && n->n0 < 16 && read_tag(f, 0, e, &n->ifd0[n->n0])) {
            if (tag_blank(&n->ifd0[n->n0])) free(n->ifd0[n->n0].data); else n->n0++;
        }
    }
    free(e0);
    /* raw SubIFD: 6040 x 4032, 14 bit, uncompressed */
    u32 subs[4] = {0, 0, 0, 0};
    if (sub_cnt == 1) subs[0] = sub_off;
    else if (sub_cnt >= 2 && sub_cnt <= 4) {
        u8 b[16];
        if (fread_at(f, sub_off, b, sub_cnt * 4u)) for (u32 s = 0; s < sub_cnt; ++s) subs[s] = rd32(b + s * 4u);
    }
    for (u32 s = 0; s < 4 && !ok; ++s) {
        if (!subs[s] || !fread_at(f, subs[s], cnt, 2)) continue;
        u32 ns = rd16(cnt);
        if (ns > 100u) continue;
        u8 es[1200];
        if (!fread_at(f, subs[s] + 2u, es, ns * 12u)) continue;
        u32 w = 0, hh = 0, bps = 0, strip = 0, bytes = 0, comp = 0;
        for (u32 i = 0; i < ns; ++i) {
            const u8 *e = es + i * 12u;
            u32 tag = rd16(e), v = rd32(e + 8);
            if (tag == 0x0100) w = v;
            else if (tag == 0x0101) hh = v;
            else if (tag == 0x0102) bps = v & 0xFFFF;
            else if (tag == 0x0103) comp = v & 0xFFFF;
            else if (tag == 0x0111) strip = v;
            else if (tag == 0x0117) bytes = v;
        }
        if (w == RAW_W && hh == RAW_H && bps == 14 && bytes == RAW_BYTES && strip >= 1024u) {
            n->strip_off = strip;
            ok = 1;
        }
    }
    /* Exif IFD: capture time and exposure (scan), tags to copy, MakerNote black / WB (full) */
    if (exif_off && fread_at(f, exif_off, cnt, 2)) {
        u32 ne = rd16(cnt);
        u8 *ee = ne <= 200u ? (u8 *)malloc(ne * 12u) : 0;
        if (ee && fread_at(f, exif_off + 2u, ee, ne * 12u)) {
            char dt[20] = {0}, ss[8] = {0};
            u32 mn_off = 0;
            for (u32 i = 0; i < ne; ++i) {
                const u8 *e = ee + i * 12u;
                u32 tag = rd16(e);
                tag_t t;
                if (tag == 0x927C) { mn_off = rd32(e + 8); continue; }
                if (pf && (tag == 0x9003 || tag == 0x9291 || tag == 0x829A || tag == 0x8827 || tag == 0x829D ||
                           tag == 0x920A) && read_tag(f, 0, e, &t)) {
                    if (tag == 0x9003 && t.count >= 19) memcpy(dt, t.data, 19);
                    else if (tag == 0x9291 && t.type == 2) memcpy(ss, t.data, t.count < 7 ? t.count : 7);
                    else if (tag == 0x8827) pf->iso = tag_u32(&t);
                    else if (t.type == 5 && rd32(t.data + 4)) {
                        double v = (double)rd32(t.data) / rd32(t.data + 4);
                        if (tag == 0x829A) pf->exposure = v;
                        else if (tag == 0x829D) pf->fnum = v;
                        else pf->focal = v;
                    }
                    free(t.data);
                }
                if (full && exif_keep(tag) && n->ne < 64 && read_tag(f, 0, e, &n->exif[n->ne])) {
                    if (tag_blank(&n->exif[n->ne])) free(n->exif[n->ne].data); else n->ne++;
                }
            }
            if (pf && dt[0]) {
                int Y, M, D, hh, mm, sc;
                if (sscanf(dt, "%d:%d:%d %d:%d:%d", &Y, &M, &D, &hh, &mm, &sc) == 6) {
                    /* days from civil (Howard Hinnant), enough for ordering and gaps */
                    int y = Y - (M <= 2);
                    int era = (y >= 0 ? y : y - 399) / 400;
                    int yoe = y - era * 400;
                    int doy = (153 * (M + (M > 2 ? -3 : 9)) + 2) / 5 + D - 1;
                    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
                    double days = (double)era * 146097 + doe;
                    pf->t = days * 86400.0 + hh * 3600.0 + mm * 60.0 + sc;
                    if (ss[0]) pf->t += atof(ss) / pow(10.0, (double)strlen(ss));
                }
            }
            if (full && mn_off) {
                u8 mh[20];
                if (fread_at(f, mn_off, mh, 20) && mh[0] == 'N' && mh[1] == 'i') {
                    u32 nm = rd16(mh + 18);
                    if (nm > 300u) nm = 300u;
                    u8 *me = (u8 *)malloc(nm * 12u);
                    if (me && fread_at(f, mn_off + 20u, me, nm * 12u)) {
                        u32 blk_off = 0, wb_off = 0;
                        for (u32 i = 0; i < nm; ++i) {
                            const u8 *e = me + i * 12u;
                            u32 tag = rd16(e), v = rd32(e + 8);
                            if (tag == 0x003D) blk_off = v;
                            else if (tag == 0x000C) wb_off = v;
                        }
                        u8 b[32];
                        if (blk_off && fread_at(f, mn_off + 10u + blk_off, b, 8)) {
                            u32 b0 = rd16(b), b1 = rd16(b + 2), b2 = rd16(b + 4), b3 = rd16(b + 6);
                            if (b0 <= 2048u && b3 <= 2048u) { n->black[0] = b0; n->black[1] = (b1 + b2) >> 1; n->black[2] = b3; }
                        }
                        if (wb_off && fread_at(f, mn_off + 10u + wb_off, b, 32)) {
                            u32 valid = 1;
                            for (u32 c = 0; c < 4; ++c) {
                                n->wb_num[c] = rd32(b + c * 8u); n->wb_den[c] = rd32(b + c * 8u + 4u);
                                if (!n->wb_num[c] || !n->wb_den[c]) valid = 0;
                            }
                            n->wb_ok = valid;
                        }
                    }
                    free(me);
                }
            }
        }
        free(ee);
    }
out:
    fclose(f);
    if (!ok) nef_free(n);
    return ok;
}

/* ------------------------------------------------------------------ grouping */
static int cmp_file(const void *a, const void *b)
{
    const pst_file_t *x = (const pst_file_t *)a, *y = (const pst_file_t *)b;
    if (x->valid != y->valid) return y->valid - x->valid;           /* valid first */
    if (x->t != y->t) return x->t < y->t ? -1 : 1;
    return _wcsicmp(x->path, y->path);
}

static int same_dir(const wchar_t *a, const wchar_t *b)
{
    const wchar_t *sa = wcsrchr(a, L'\\'), *sb = wcsrchr(b, L'\\');
    size_t la = sa ? (size_t)(sa - a) : 0, lb = sb ? (size_t)(sb - b) : 0;
    return la == lb && !_wcsnicmp(a, b, la);
}

static int size_ok(int n) { return n == 4 || n == 8 || n == 16 || n == 24; }

static int split_run(const pst_file_t *fs, int a, int b, double (*thr)(double), pst_group_t *g, int maxg, int ng)
{
    int s = a;
    for (int i = a + 1; i <= b; ++i) {
        int brk = i == b;
        if (!brk) {
            double gap = fs[i].t - fs[i - 1].t;
            brk = gap > thr(fs[i - 1].exposure) || gap < 0 || !same_dir(fs[i].path, fs[i - 1].path) ||
                  fs[i].iso != fs[i - 1].iso || fabs(fs[i].exposure - fs[i - 1].exposure) > 1e-6 ||
                  fabs(fs[i].fnum - fs[i - 1].fnum) > 0.05 || fabs(fs[i].focal - fs[i - 1].focal) > 0.5;
        }
        if (brk) {
            if (ng < maxg) { memset(&g[ng], 0, sizeof g[ng]); g[ng].first = s; g[ng].count = i - s; g[ng].ok = size_ok(i - s); }
            ng++;
            s = i;
        }
    }
    return ng;
}
static double thr_main(double e) { double t = 2.0 * e + 2.5; return t > 3.0 ? t : 3.0; }
static double thr_fine(double e) { double t = 1.5 * e + 1.6; return t > 1.8 ? t : 1.8; }

int pst_scan(pst_file_t *files, int nfiles, pst_group_t *groups, int maxg, int force_n)
{
    for (int i = 0; i < nfiles; ++i) {
        nef_t n;
        pst_file_t *f = &files[i];
        f->t = 0; f->exposure = 0; f->iso = 0; f->fnum = 0; f->focal = 0;
        f->valid = nef_parse(f->path, &n, 0, f);
        nef_free(&n);
        const wchar_t *nm = wcsrchr(f->path, L'\\');
        nm = nm ? nm + 1 : f->path;
        f->num = 0;
        for (const wchar_t *p = nm; *p && *p != L'.'; ++p)
            if (*p >= L'0' && *p <= L'9') f->num = f->num * 10u + (u32)(*p - L'0');
    }
    qsort(files, (size_t)nfiles, sizeof *files, cmp_file);
    int nv = 0;
    while (nv < nfiles && files[nv].valid) ++nv;
    int ng = 0;
    if (!nv) return 0;
    if (force_n == 1) {
        for (; ng < nv && ng < maxg; ++ng) {
            memset(groups + ng, 0, sizeof *groups);
            groups[ng].first = ng;
            groups[ng].count = groups[ng].ok = 1;
        }
        return ng;
    }
    pst_group_t tmp[512];
    int nt = split_run(files, 0, nv, thr_main, tmp, 512, 0);
    if (nt > 512) nt = 512;
    for (int k = 0; k < nt; ++k) {
        const pst_group_t *t = &tmp[k];
        if (force_n) {                                   /* fixed set size: consecutive chunks */
            for (int s = t->first; s < t->first + t->count; s += force_n) {
                int c = t->first + t->count - s < force_n ? t->first + t->count - s : force_n;
                if (ng < maxg) { memset(&groups[ng], 0, sizeof groups[ng]); groups[ng].first = s; groups[ng].count = c; groups[ng].ok = c == force_n; }
                ng++;
            }
        } else if (t->ok) {
            if (ng < maxg) groups[ng] = *t;
            ng++;
        } else {                                         /* e.g. two sets shot back to back: split finer */
            ng = split_run(files, t->first, t->first + t->count, thr_fine, groups, maxg, ng);
        }
    }
    return ng < maxg ? ng : maxg;
}

/* ------------------------------------------------------------------ TIFF / EXIF building */
typedef struct { u16 tag, type; u32 count; const u8 *data; u32 inl; } ent_t;   /* data 0: inl holds the value */

typedef struct { ent_t e[64]; int n; } ifd_t;

static void ifd_add(ifd_t *d, u16 tag, u16 type, u32 count, const u8 *data, u32 inl)
{
    for (int i = 0; i < d->n; ++i) if (d->e[i].tag == tag) { d->e[i].type = type; d->e[i].count = count; d->e[i].data = data; d->e[i].inl = inl; return; }
    if (d->n < 64) { ent_t *e = &d->e[d->n++]; e->tag = tag; e->type = type; e->count = count; e->data = data; e->inl = inl; }
}
static int cmp_ent(const void *a, const void *b) { return (int)((const ent_t *)a)->tag - (int)((const ent_t *)b)->tag; }

static u32 ifd_size(const ifd_t *d)
{
    u32 s = 2u + (u32)d->n * 12u + 4u;
    for (int i = 0; i < d->n; ++i) { u32 sz = TYPE_SIZE[d->e[i].type] * d->e[i].count; if (sz > 4) s += (sz + 1u) & ~1u; }
    return s;
}

/* Writes the IFD at buf + off (offsets relative to buf = TIFF header); returns the end. next = next-IFD offset. */
static u32 ifd_write(ifd_t *d, u8 *buf, u32 off, u32 next)
{
    qsort(d->e, (size_t)d->n, sizeof d->e[0], cmp_ent);
    u32 pool = off + 2u + (u32)d->n * 12u + 4u;
    wr16(buf + off, (u32)d->n);
    for (int i = 0; i < d->n; ++i) {
        const ent_t *e = &d->e[i];
        u8 *p = buf + off + 2u + (u32)i * 12u;
        u32 sz = TYPE_SIZE[e->type] * e->count;
        wr16(p, e->tag); wr16(p + 2, e->type); wr32(p + 4, e->count);
        if (!e->data) {
            if (e->type == 3) { wr16(p + 8, e->inl); wr16(p + 10, 0); } else wr32(p + 8, e->inl);
        } else if (sz <= 4) {
            memset(p + 8, 0, 4); memcpy(p + 8, e->data, sz);
        } else {
            wr32(p + 8, pool); memcpy(buf + pool, e->data, sz);
            pool += sz; if (pool & 1u) buf[pool++] = 0;
        }
    }
    wr32(buf + off + 2u + (u32)d->n * 12u, next);
    return pool;
}

static const char SOFTWARE[] = "Z5 Pixel Shift Merge " PST_VERSION_A;

/* IFD0 extras + Exif IFD from the NEF; ow / oh rewritten. Builds into tiff (header at 0) starting at ifd0_off.
 * extra: caller's own IFD0 entries already in d0. Returns the total size. */
static u32 build_tiff_dir(ifd_t *d0, const nef_t *nef, u32 ow, u32 oh, u8 *buf, u32 ifd0_off, int with_colorspace)
{
    ifd_t ex;
    ex.n = 0;
    for (int i = 0; i < nef->n0; ++i) ifd_add(d0, nef->ifd0[i].tag, nef->ifd0[i].type, nef->ifd0[i].count, nef->ifd0[i].data, 0);
    ifd_add(d0, 0x0131, 2, (u32)sizeof SOFTWARE, (const u8 *)SOFTWARE, 0);
    ifd_add(d0, 0x0112, 3, 1, 0, nef->orient >= 1 && nef->orient <= 8 ? nef->orient : 1);
    for (int i = 0; i < nef->ne; ++i) ifd_add(&ex, nef->exif[i].tag, nef->exif[i].type, nef->exif[i].count, nef->exif[i].data, 0);
    if (with_colorspace) ifd_add(&ex, 0xA001, 3, 1, 0, 1);       /* sRGB */
    ifd_add(&ex, 0xA002, 4, 1, 0, ow);
    ifd_add(&ex, 0xA003, 4, 1, 0, oh);
    ifd_add(d0, 0x8769, 4, 1, 0, 0);                             /* patched below */
    u32 s0 = ifd_size(d0);
    u32 exif_off = (ifd0_off + s0 + 3u) & ~3u;
    ifd_add(d0, 0x8769, 4, 1, 0, exif_off);
    if (!buf) return exif_off + ifd_size(&ex);
    ifd_write(d0, buf, ifd0_off, 0);
    return ifd_write(&ex, buf, exif_off, 0);
}

/* ------------------------------------------------------------------ output files */
typedef struct {
    FILE *dng, *tif, *jpg;
    pxj_t *j;                    /* JPEG encoder (also the rendering parameters for the TIFF) */
    u8 *yb, *cb, *cr, *jout;
    u32 jcap;
    u16 *trow;                   /* one TIFF row */
    u32 ow, oh;
} outs_t;

static int write_all(FILE *f, const void *p, size_t n) { return fwrite(p, 1, n, f) == n; }

static void jpg_flush(outs_t *o) { if (o->j->n) { write_all(o->jpg, o->jout, o->j->n); o->j->n = 0; } }

/* 16-bit TIFF rendering: the JPEG's pipeline (WB, camera -> sRGB matrix, tone curve, shadow chroma) at 16 bits,
 * no sharpening. */
static void tif_convert(const pxj_t *j, const u16 *s, u16 *d, u32 w)
{
    const s32 g0 = j->gain[0], g1 = j->gain[1], g2 = j->gain[2];
    const s32 b0 = j->blk[0], b1 = j->blk[1], b2 = j->blk[2];
    const s32 *m = j->m;
    for (u32 x = 0; x < w; ++x, s += 3, d += 3) {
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
        s32 r16 = PST_TONE16[R], g16 = PST_TONE16[G], b16 = PST_TONE16[B];
        s32 Y = (19595 * r16 + 38470 * g16 + 7471 * b16 + 32768) >> 16;
        s32 cs = PST_CSAT[Y >> 8];
        if (cs == 255) cs = 256;
        r16 = Y + (((r16 - Y) * cs + 128) >> 8);
        g16 = Y + (((g16 - Y) * cs + 128) >> 8);
        b16 = Y + (((b16 - Y) * cs + 128) >> 8);
        d[0] = (u16)(r16 < 0 ? 0 : r16 > 65535 ? 65535 : r16);
        d[1] = (u16)(g16 < 0 ? 0 : g16 > 65535 ? 65535 : g16);
        d[2] = (u16)(b16 < 0 ? 0 : b16 > 65535 ? 65535 : b16);
    }
}

static int outs_rows(outs_t *o, const u16 *rows, u32 n)
{
    if (o->dng && !write_all(o->dng, rows, (size_t)n * o->ow * 6u)) return 0;
    for (u32 y = 0; y < n; ++y) {
        const u16 *row = rows + (size_t)y * o->ow * 3u;
        if (o->jpg) {
            pxj_row(o->j, row);
            if (o->j->rows_in == 16u) while (!pxj_encode(o->j)) jpg_flush(o);
            if (o->j->n > o->jcap / 2u) jpg_flush(o);
        }
        if (o->tif) {
            tif_convert(o->j, row, o->trow, o->ow);
            if (!write_all(o->tif, o->trow, (size_t)o->ow * 6u)) return 0;
        }
    }
    return 1;
}

static void make_name(wchar_t *dst, const wchar_t *dir, const wchar_t *stem, int nf, int k, const wchar_t *ext)
{
    if (nf == 1) {
        if (k) swprintf(dst, 520, L"%ls\\%ls_RAW_%d.%ls", dir, stem, k + 1, ext);
        else swprintf(dst, 520, L"%ls\\%ls_RAW.%ls", dir, stem, ext);
        return;
    }
    if (k) swprintf(dst, 520, L"%ls\\%ls_MRG%d_%d.%ls", dir, stem, nf, k + 1, ext);   /* X47: like the camera's NNNN_MRG */
    else swprintf(dst, 520, L"%ls\\%ls_MRG%d.%ls", dir, stem, nf, ext);
}

static int file_exists(const wchar_t *p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }

/* Opens the outputs (headers written). Names <dir>\<first NEF stem>_PS<n>[_k].DNG / .JPG / .TIF. */
static int outs_open(outs_t *o, pst_opts_t *op, const pst_file_t *first, int nf, const nef_t *nef, u32 ow, u32 oh,
                     u32 mul, int zero_black, char *err, int errlen)
{
    memset(o, 0, sizeof *o);
    o->ow = ow; o->oh = oh;
    wchar_t dir[520], stem[260];
    const wchar_t *slash = wcsrchr(first->path, L'\\');
    if (op->out_dir && op->out_dir[0]) wcsncpy(dir, op->out_dir, 519);
    else { size_t l = slash ? (size_t)(slash - first->path) : 0; wcsncpy(dir, first->path, l); dir[l] = 0; if (!l) wcscpy(dir, L"."); }
    dir[519] = 0;
    CreateDirectoryW(dir, 0);
    wcsncpy(stem, slash ? slash + 1 : first->path, 259); stem[259] = 0;
    wchar_t *dot = wcsrchr(stem, L'.'); if (dot) *dot = 0;
    if (wcslen(dir) + wcslen(stem) + 24 >= 520) { snprintf(err, errlen, "path too long"); return 0; }
    wchar_t pd[520], pj[520], pt[520];
    for (int k = 0; k < 1000; ++k) {
        make_name(pd, dir, stem, nf, k, L"DNG"); make_name(pj, dir, stem, nf, k, L"JPG"); make_name(pt, dir, stem, nf, k, L"TIF");
        if (!file_exists(pd) && !file_exists(pj) && !file_exists(pt)) break;
    }
    op->nwritten = 0;
    /* rendering parameters (JPEG encoder setup is used by the TIFF too) */
    u32 black[3], nn[3], nd[3];
    for (int c = 0; c < 3; ++c) black[c] = zero_black ? 0u : nef->black[c] * mul;
    u32 white = zero_black ? 16383u - nef->black[1] : 16383u * mul;
    if (nef->wb_ok) {
        nn[0] = nef->wb_den[0]; nd[0] = nef->wb_num[0];
        nn[1] = nef->wb_den[2]; nd[1] = nef->wb_num[2];
        nn[2] = nef->wb_den[1]; nd[2] = nef->wb_num[1];
    } else { nn[0] = 500; nd[0] = 1000; nn[1] = 1000; nd[1] = 1000; nn[2] = 650; nd[2] = 1000; }
    u32 wp = (ow + 15u) & ~15u;
    if (nf != 1) {
        o->jcap = 8u << 20;
        o->j = (pxj_t *)calloc(1, sizeof(pxj_t));
        o->yb = (u8 *)malloc(21u * wp); o->cb = (u8 *)malloc(21u * wp); o->cr = (u8 *)malloc(21u * wp);
        o->jout = (u8 *)malloc(o->jcap);
        o->trow = (u16 *)malloc((size_t)ow * 6u);
        if (!o->j || !o->yb || !o->cb || !o->cr || !o->jout || !o->trow) { snprintf(err, errlen, "out of memory"); return 0; }
        pxj_setup(o->j, ow, oh, black, white, nn, nd, o->yb, o->cb, o->cr, o->jout, o->jcap);
    }
    if (op->outputs & PST_OUT_DNG) {
        o->dng = _wfopen(pd, L"wbx");
        if (!o->dng) { snprintf(err, errlen, "cannot create DNG"); return 0; }
        wcscpy(op->written[op->nwritten++], pd);
        ifd_t d0; d0.n = 0;
        u8 bps[6]; wr16(bps, 16); wr16(bps + 2, 16); wr16(bps + 4, 16);
        u8 dv[4] = {1, 4, 0, 0};
        u8 bl[12], wl[12], cm[72], asn[24];
        for (int c = 0; c < 3; ++c) {
            wr32(bl + 4 * c, zero_black ? 0u : nef->black[c] * mul);
            wr32(wl + 4 * c, white);
        }
        static const s32 CM[9] = {8092, -2673, -647, -4789, 12770, 2236, -637, 1326, 6164};
        for (int i = 0; i < 9; ++i) { wr32(cm + 8 * i, (u32)CM[i]); wr32(cm + 8 * i + 4, 10000u); }
        for (int c = 0; c < 3; ++c) { wr32(asn + 8 * c, nn[c]); wr32(asn + 8 * c + 4, nd[c]); }
        const char *ucm = "NIKON Z 5";                 /* as the camera module writes it */
        ifd_add(&d0, 0x00FE, 4, 1, 0, 0);
        ifd_add(&d0, 0x0100, 4, 1, 0, ow);
        ifd_add(&d0, 0x0101, 4, 1, 0, oh);
        ifd_add(&d0, 0x0102, 3, 3, bps, 0);
        ifd_add(&d0, 0x0103, 3, 1, 0, 1);
        ifd_add(&d0, 0x0106, 3, 1, 0, 34892);
        ifd_add(&d0, 0x0111, 4, 1, 0, 0);                        /* patched */
        ifd_add(&d0, 0x0115, 3, 1, 0, 3);
        ifd_add(&d0, 0x0116, 4, 1, 0, oh);
        ifd_add(&d0, 0x0117, 4, 1, 0, ow * oh * 6u);
        ifd_add(&d0, 0x011C, 3, 1, 0, 1);
        ifd_add(&d0, 0xC612, 1, 4, dv, 0);
        ifd_add(&d0, 0xC613, 1, 4, dv, 0);
        ifd_add(&d0, 0xC614, 2, 10, (const u8 *)ucm, 0);
        ifd_add(&d0, 0xC61A, 4, 3, bl, 0);
        ifd_add(&d0, 0xC61D, 4, 3, wl, 0);
        ifd_add(&d0, 0xC621, 10, 9, cm, 0);
        ifd_add(&d0, 0xC628, 5, 3, asn, 0);
        ifd_add(&d0, 0xC65A, 3, 1, 0, 21);
        /* One frame: store the full RGGB mosaic, with the Z5 default crop as metadata only. */
        const u8 repeat[4] = {2,0,2,0};
        u8 levels[16], origin[8], crop[8];
        if (nf == 1) {
            for (int i = 0; i < 4; ++i) wr32(levels + i*4, nef->black[(i+1)/2]);
            wr32(origin, 12); wr32(origin+4, 8);
            wr32(crop, 6016); wr32(crop+4, 4016);
            ifd_add(&d0, 258, 3, 1, 0, 16);
            ifd_add(&d0, 262, 3, 1, 0, 32803);
            ifd_add(&d0, 277, 3, 1, 0, 1);
            ifd_add(&d0, 279, 4, 1, 0, ow*oh*2u);
            ifd_add(&d0, 33421, 3, 2, repeat, 0);
            ifd_add(&d0, 33422, 1, 4, 0, 0x02010100);
            ifd_add(&d0, 50713, 3, 2, repeat, 0);
            ifd_add(&d0, 50714, 4, 4, levels, 0);
            ifd_add(&d0, 50717, 4, 1, 0, 16383);
            ifd_add(&d0, 50719, 4, 2, origin, 0);
            ifd_add(&d0, 50720, 4, 2, crop, 0);
        }
        u32 hsz = (build_tiff_dir(&d0, nef, ow, oh, 0, 8, 0) + 4095u) & ~4095u;
        ifd_add(&d0, 0x0111, 4, 1, 0, hsz);
        u8 *hdr = (u8 *)calloc(1, hsz);
        if (!hdr) { snprintf(err, errlen, "out of memory"); return 0; }
        hdr[0] = 'I'; hdr[1] = 'I'; wr16(hdr + 2, 42); wr32(hdr + 4, 8);
        build_tiff_dir(&d0, nef, ow, oh, hdr, 8, 0);
        int ok = write_all(o->dng, hdr, hsz);
        free(hdr);
        if (!ok) { snprintf(err, errlen, "DNG write failed"); return 0; }
    }
    if (op->outputs & PST_OUT_TIF) {
        o->tif = _wfopen(pt, L"wb");
        if (!o->tif) { snprintf(err, errlen, "cannot create TIFF"); return 0; }
        ifd_t d0; d0.n = 0;
        u8 bps[6]; wr16(bps, 16); wr16(bps + 2, 16); wr16(bps + 4, 16);
        u8 res[8]; wr32(res, 300); wr32(res + 4, 1);
        ifd_add(&d0, 0x0100, 4, 1, 0, ow);
        ifd_add(&d0, 0x0101, 4, 1, 0, oh);
        ifd_add(&d0, 0x0102, 3, 3, bps, 0);
        ifd_add(&d0, 0x0103, 3, 1, 0, 1);
        ifd_add(&d0, 0x0106, 3, 1, 0, 2);
        ifd_add(&d0, 0x0111, 4, 1, 0, 0);
        ifd_add(&d0, 0x0115, 3, 1, 0, 3);
        ifd_add(&d0, 0x0116, 4, 1, 0, oh);
        ifd_add(&d0, 0x0117, 4, 1, 0, ow * oh * 6u);
        ifd_add(&d0, 0x011A, 5, 1, res, 0);
        ifd_add(&d0, 0x011B, 5, 1, res, 0);
        ifd_add(&d0, 0x011C, 3, 1, 0, 1);
        ifd_add(&d0, 0x0128, 3, 1, 0, 2);
        u32 hsz = (build_tiff_dir(&d0, nef, ow, oh, 0, 8, 1) + 4095u) & ~4095u;
        ifd_add(&d0, 0x0111, 4, 1, 0, hsz);
        u8 *hdr = (u8 *)calloc(1, hsz);
        hdr[0] = 'I'; hdr[1] = 'I'; wr16(hdr + 2, 42); wr32(hdr + 4, 8);
        build_tiff_dir(&d0, nef, ow, oh, hdr, 8, 1);
        int ok = write_all(o->tif, hdr, hsz);
        free(hdr);
        if (!ok) { snprintf(err, errlen, "TIFF write failed"); return 0; }
        wcscpy(op->written[op->nwritten++], pt);
    }
    if (op->outputs & PST_OUT_JPG) {
        o->jpg = _wfopen(pj, L"wb");
        if (!o->jpg) { snprintf(err, errlen, "cannot create JPG"); return 0; }
        ifd_t d0; d0.n = 0;
        u32 tsz = build_tiff_dir(&d0, nef, ow, oh, 0, 8, 1);
        if (tsz > 60000u) { d0.n = 0; tsz = 0; }
        u8 *app1 = (u8 *)calloc(1, tsz + 16u);
        u32 alen = 0;
        if (tsz) {
            app1[0] = 0xFF; app1[1] = 0xE1;
            app1[2] = (u8)((tsz + 8u) >> 8); app1[3] = (u8)(tsz + 8u);
            memcpy(app1 + 4, "Exif\0\0", 6);
            u8 *t = app1 + 10;
            t[0] = 'I'; t[1] = 'I'; wr16(t + 2, 42); wr32(t + 4, 8);
            d0.n = 0;
            build_tiff_dir(&d0, nef, ow, oh, t, 8, 1);
            alen = tsz + 10u;
        }
        pxj_header2(o->j, nef->orient >= 1 && nef->orient <= 8 ? nef->orient : 1, alen ? app1 : 0, alen);
        free(app1);
        jpg_flush(o);
        wcscpy(op->written[op->nwritten++], pj);
    }
    return 1;
}

static int outs_close(outs_t *o, int ok)
{
    if (o->jpg && ok) {
        pxj_t *j = o->j;
        while (pxj_flush_step(j))
            if (j->rows_in == 16u) while (!pxj_encode(j)) jpg_flush(o);
        if (j->rows_in) { pxj_pad(j); while (!pxj_encode(j)) jpg_flush(o); }
        pxj_finish(j);
        jpg_flush(o);
    }
    if (o->dng && fclose(o->dng)) ok = 0;
    if (o->tif && fclose(o->tif)) ok = 0;
    if (o->jpg && fclose(o->jpg)) ok = 0;
    free(o->j); free(o->yb); free(o->cb); free(o->cr); free(o->jout); free(o->trow);
    memset(o, 0, sizeof *o);
    return ok;
}

/* ------------------------------------------------------------------ threads */
typedef struct {
    volatile long next;
    long ntasks;
    void (*fn)(void *ctx, int worker, long task);
    void *ctx;
} pool_t;
typedef struct { pool_t *p; int w; } pool_arg_t;

static unsigned __stdcall pool_thread(void *a)
{
    pool_arg_t *pa = (pool_arg_t *)a;
    for (;;) {
        long t = InterlockedIncrement(&pa->p->next) - 1;
        if (t >= pa->p->ntasks) break;
        pa->p->fn(pa->p->ctx, pa->w, t);
    }
    return 0;
}

static void pool_run(int nthreads, long ntasks, void (*fn)(void *, int, long), void *ctx)
{
    pool_t p; p.next = 0; p.ntasks = ntasks; p.fn = fn; p.ctx = ctx;
    HANDLE h[64]; pool_arg_t a[64];
    if (nthreads > 64) nthreads = 64;
    int nh = 0;
    for (int i = 1; i < nthreads; ++i) {
        a[i].p = &p; a[i].w = i;
        h[nh] = (HANDLE)_beginthreadex(0, 0, pool_thread, &a[i], 0, 0);
        if (h[nh]) nh++;
    }
    a[0].p = &p; a[0].w = 0;
    pool_thread(&a[0]);
    if (nh) WaitForMultipleObjects((DWORD)nh, h, TRUE, INFINITE);
    for (int i = 0; i < nh; ++i) CloseHandle(h[i]);
}

static int cpu_count(void)
{
    SYSTEM_INFO si; GetSystemInfo(&si);
    int n = (int)si.dwNumberOfProcessors;
    return n < 1 ? 1 : n > 64 ? 64 : n;
}

/* ------------------------------------------------------------------ frame reader */
typedef struct {
    FILE *f[PST_MAX_FRAMES];
    nef_t nef[PST_MAX_FRAMES];
    int nf;
    u8 *pk;                      /* packed row scratch */
} frames_t;

static void frames_close(frames_t *fr)
{
    for (int k = 0; k < fr->nf; ++k) { if (fr->f[k]) fclose(fr->f[k]); nef_free(&fr->nef[k]); }
    free(fr->pk);
    memset(fr, 0, sizeof *fr);
}

static int frames_open(frames_t *fr, const pst_file_t *files, const pst_group_t *g, char *err, int errlen)
{
    memset(fr, 0, sizeof *fr);
    fr->nf = g->count;
    for (int k = 0; k < g->count; ++k) {
        if (!nef_parse(files[g->first + k].path, &fr->nef[k], k == 0, 0)) { snprintf(err, errlen, "frame %d: not a 14-bit uncompressed Z 5 NEF", k + 1); return 0; }
        fr->f[k] = _wfopen(files[g->first + k].path, L"rb");
        if (!fr->f[k]) { snprintf(err, errlen, "frame %d: cannot open", k + 1); return 0; }
        setvbuf(fr->f[k], 0, _IOFBF, 1 << 20);
    }
    return 1;
}

/* Unpacked rows y0 .. y0 + n of frame k into dst (row stride RAW_W). add: accumulate. */
static int frames_rows(frames_t *fr, int k, u32 y0, u32 n, u16 *dst, int add, u8 *pk)
{
    if (!n) return 1;
    if (!fread_at(fr->f[k], fr->nef[k].strip_off + (u64)y0 * ROW_BYTES, pk, (size_t)n * ROW_BYTES)) return 0;
    for (u32 i = 0; i < n; ++i) unpack_row(dst + (size_t)i * RAW_W, pk + (size_t)i * ROW_BYTES, add);
    return 1;
}

/* ------------------------------------------------------------------ 4 / 8 shots (module pxs_do_pairs) */
typedef struct {
    u16 *rows;                   /* [4][nr][RAW_W]: frame k rows sy+8+off_k .. */
    u32 nr, sy, n;
    u16 *out;
} m4_t;

static void m4_task(void *c, int w, long t)
{
    (void)w;
    m4_t *m = (m4_t *)c;
    u32 y = (u32)t;                                   /* local output row */
    const u16 *r0 = m->rows + ((size_t)0 * m->nr + y) * RAW_W;
    const u16 *r1 = m->rows + ((size_t)1 * m->nr + y) * RAW_W;
    const u16 *r2 = m->rows + ((size_t)2 * m->nr + y) * RAW_W;
    const u16 *r3 = m->rows + ((size_t)3 * m->nr + y) * RAW_W;
    u16 *dst = m->out + (size_t)y * OUT_W * 3u;
    if (((CROP_Y + m->sy + y) & 1u) == 0u) {
        for (u32 x = CROP_X; x < CROP_X + OUT_W; x += 2u, dst += 6) {
            dst[0] = r0[x];
            dst[1] = (u16)(((u32)r1[x - 1u] + (u32)r3[x] + 1u) >> 1);
            dst[2] = r2[x - 1u];
            dst[3] = r1[x];
            dst[4] = (u16)(((u32)r0[x + 1u] + (u32)r2[x] + 1u) >> 1);
            dst[5] = r3[x + 1u];
        }
    } else {
        for (u32 x = CROP_X; x < CROP_X + OUT_W; x += 2u, dst += 6) {
            dst[0] = r3[x];
            dst[1] = (u16)(((u32)r2[x - 1u] + (u32)r0[x] + 1u) >> 1);
            dst[2] = r1[x - 1u];
            dst[3] = r2[x];
            dst[4] = (u16)(((u32)r3[x + 1u] + (u32)r1[x] + 1u) >> 1);
            dst[5] = r0[x + 1u];
        }
    }
}

static int merge4(frames_t *fr, const pst_file_t *files, const pst_group_t *g, pst_opts_t *o, char *err, int errlen)
{
    const u32 rep = fr->nf == 8 ? 2u : 1u, B = 64u;
    m4_t m;
    m.nr = B;
    m.rows = (u16 *)malloc((size_t)4 * B * RAW_W * 2u);
    m.out = (u16 *)malloc((size_t)B * OUT_W * 6u);
    u8 *pk = (u8 *)malloc((size_t)B * ROW_BYTES);
    outs_t out;
    int ok = m.rows && m.out && pk;
    if (!ok) snprintf(err, errlen, "out of memory");
    if (ok) ok = outs_open(&out, o, &files[g->first], fr->nf, &fr->nef[0], OUT_W, OUT_H, rep, 0, err, errlen);
    int th = o->threads > 0 ? o->threads : cpu_count();
    for (u32 sy = 0; ok && sy < OUT_H; sy += B) {
        if (o->cancel && *o->cancel) { snprintf(err, errlen, "cancelled"); ok = 0; break; }
        u32 n = OUT_H - sy < B ? OUT_H - sy : B;
        for (u32 k = 0; k < 4u * rep && ok; ++k) {
            u32 y0 = CROP_Y + sy + ((k & 3u) >= 2u ? 1u : 0u);
            if (!frames_rows(fr, (int)k, y0, n, m.rows + (size_t)(k & 3u) * B * RAW_W, k >= 4u, pk)) { snprintf(err, errlen, "read error"); ok = 0; }
        }
        if (!ok) break;
        m.sy = sy; m.n = n;
        pool_run(th, (long)n, m4_task, &m);
        if (!outs_rows(&out, m.out, n)) { snprintf(err, errlen, "write error (disk full?)"); ok = 0; }
        if (o->progress) o->progress(o->ctx, -1, (int)((sy + n) * 100u / OUT_H));
    }
    if (out.j || out.dng || out.jpg || out.tif) ok = outs_close(&out, ok) && ok;
    free(m.rows); free(m.out); free(pk);
    return ok;
}

/* ------------------------------------------------------------------ 16 / 24 shots (module pxs_merge_hires) */
static int hr_load_window(frames_t *fr, pxr_t *r, int k, u16 *rows, u8 *pk)
{
    if (!frames_rows(fr, k, r->y0, PXR_WIN, rows, 0, pk)) return 0;
    for (u32 i = 0; i < PXR_WIN; ++i) pxr_load_row(r, rows + (size_t)i * RAW_W, r->y0 + i);
    return 1;
}

static void hr_measure(pxr_t *r) { pxr_measure_plane(r, 0u); pxr_measure_plane(r, 1u); }

typedef struct {
    pxd_t d[64];
    u8 *dmem[64];
    u16 *urows;                  /* [nf][rmax][RAW_W] */
    u32 rmax, nf;
    u32 lo[PST_MAX_FRAMES], hi[PST_MAX_FRAMES];
    const s32 *dx, *dy;
    const u32 *blk;
    u16 *band_out;
    volatile long rows;
    int gather;
    pxd_gtab_t *gt;              /* X51: per worker tables */
} hr_t;

static void hr_task(void *c, int w, long t)
{
    hr_t *h = (hr_t *)c;
    pxd_t *d = &h->d[w];
    u32 tx0 = (u32)t * PXD_TW;
    pxd_tile_begin(d, tx0);
    if (h->gather) {
        pxd_src_t src[PST_MAX_FRAMES];
        for (u32 k = 0; k < h->nf; ++k) {
            u32 xl, xh;
            pxd_cols_needed(d, h->dx[k], &xl, &xh);
            src[k].base = h->urows + (size_t)k * h->rmax * RAW_W + xl;
            src[k].stride = RAW_W; src[k].lo = h->lo[k]; src[k].hi = h->hi[k]; src[k].xl = xl; src[k].xh = xh;
            src[k].dx = h->dx[k]; src[k].dy = h->dy[k];
        }
        pxd_gather_tile(d, &h->gt[w], src, h->nf, h->blk);
    } else
    for (u32 k = 0; k < h->nf; ++k) {
        u32 xl, xh;
        pxd_cols_needed(d, h->dx[k], &xl, &xh);
        if (xh <= xl) continue;
        const u16 *base = h->urows + (size_t)k * h->rmax * RAW_W;
        for (u32 y = h->lo[k]; y < h->hi[k]; ++y)
            pxd_splat_span(d, base + (size_t)(y - h->lo[k]) * RAW_W + xl, xl, xh - xl, y, h->dx[k], h->dy[k], h->blk);
    }
    long n = (long)pxd_tile_end(d, h->band_out);
    InterlockedExchange(&h->rows, n);
}

static int merge_hires(frames_t *fr, const pst_file_t *files, const pst_group_t *g, pst_opts_t *o, char *err, int errlen)
{
    const u32 nf = (u32)fr->nf;
    const s32 s_q16 = nf >= 24u ? 131072 : nf >= 16u ? 92682 : 65536;   /* 4 / 8: measured shifts at x1 (24 MP) */
    const u32 ow = (u32)(((u64)OUT_W * (u32)s_q16 + 32768u) >> 16) & ~1u;
    const u32 oh = (u32)(((u64)OUT_H * (u32)s_q16 + 32768u) >> 16) & ~1u;
    int th = o->threads > 0 ? o->threads : cpu_count();
    if (th > 64) th = 64;
    s32 dx[PST_MAX_FRAMES] = {0}, dy[PST_MAX_FRAMES] = {0};
    int ok = 1;
    u8 *pk = (u8 *)malloc((size_t)(PXR_WIN + 2u) * ROW_BYTES);     /* texture pass reads 2 rows of history */
    u16 *wrows = (u16 *)malloc((size_t)PXR_WIN * RAW_W * 2u);
    pxr_t *r = (pxr_t *)calloc(1, sizeof(pxr_t));
    s32 *rmem = (s32 *)malloc((size_t)PXR_MEM_WORDS * 4u);
    if (!pk || !wrows || !r || !rmem) { snprintf(err, errlen, "out of memory"); ok = 0; }
    /* 1. texture score of the 12 candidate windows on frame 0 */
    if (ok) {
        pxr_setup(r, rmem);
        const u32 ylo = PXR_CAND_Y(0u), yhi = PXR_CAND_Y(2u) + PXR_WIN;
        for (u32 y = ylo; y < yhi && ok; y += PXR_WIN) {
            u32 n = yhi - y < PXR_WIN ? yhi - y : PXR_WIN;
            u16 *rows = (u16 *)malloc((size_t)(n + 2u) * RAW_W * 2u);
            if (!rows || !frames_rows(fr, 0, y >= ylo + 2u ? y - 2u : y, y >= ylo + 2u ? n + 2u : n, rows, 0, pk)) { free(rows); snprintf(err, errlen, "read error"); ok = 0; break; }
            const u32 o2 = y >= ylo + 2u ? 2u : 0u;
            for (u32 i = 0; i < n; ++i) {
                u32 yy = y + i;
                const u16 *cur = rows + (size_t)(i + o2) * RAW_W;
                const u16 *prev2 = yy >= ylo + 2u ? rows + (size_t)(i + o2 - 2u) * RAW_W : 0;
                pxr_score_row(r, cur, prev2, yy);
            }
            free(rows);
        }
        if (o->progress) o->progress(o->ctx, -1, 1);
    }
    /* 2. window: 3 best by texture / brightness, frame 1 must move 0.35 .. 3 px with both green planes agreeing */
    u32 order[3] = {0, 0, 0}, win_ok = 0, tries = 0;
    if (ok) {
        for (u32 t = 0; t < 3; ++t) {
            u32 best = 0xFF;
            for (u32 c = 0; c < 12; ++c) {
                if ((t > 0 && c == order[0]) || (t > 1 && c == order[1])) continue;
                if (best == 0xFF || pxr_norm_score(r, c) > pxr_norm_score(r, best)) best = c;
            }
            order[t] = best;
        }
        for (u32 t = 0; t < 3 && ok && !win_ok; ++t) {
            r->x0 = PXR_CAND_X(order[t] & 3u); r->y0 = PXR_CAND_Y(order[t] >> 2);
            tries = t + 1;
            if (!hr_load_window(fr, r, 0, wrows, pk)) { ok = 0; break; }
            pxr_set_ref(r);
            if (!hr_load_window(fr, r, 1, wrows, pk)) { ok = 0; break; }
            hr_measure(r);
            s32 ddx = r->dx_q16[0] - r->dx_q16[1], ddy = r->dy_q16[0] - r->dy_q16[1];
            s32 mx = (r->dx_q16[0] + r->dx_q16[1]) >> 1, my = (r->dy_q16[0] + r->dy_q16[1]) >> 1;
            s32 ax = mx < 0 ? -mx : mx, ay = my < 0 ? -my : my, am = ax > ay ? ax : ay;
            if (ddx < 0) ddx = -ddx;
            if (ddy < 0) ddy = -ddy;
            if (am >= 22938 && am <= 196608 && ddx <= 19661 && ddy <= 19661) win_ok = 1;
            dx[1] = mx; dy[1] = my;
            if (o->progress) o->progress(o->ctx, -1, 1 + (int)t);
        }
        if (ok && !win_ok && tries > 1) {
            r->x0 = PXR_CAND_X(order[0] & 3u); r->y0 = PXR_CAND_Y(order[0] >> 2);
            if (!hr_load_window(fr, r, 0, wrows, pk)) ok = 0;
            else {
                pxr_set_ref(r);
                if (!hr_load_window(fr, r, 1, wrows, pk)) ok = 0;
                else { hr_measure(r); dx[1] = (r->dx_q16[0] + r->dx_q16[1]) >> 1; dy[1] = (r->dy_q16[0] + r->dy_q16[1]) >> 1; }
            }
        }
        if (!ok) snprintf(err, errlen, "read error");
    }
    o->window = tries | (win_ok << 8) | (order[0] << 16) | (order[1] << 20) | (order[2] << 24);
    for (u32 k = 2; k < nf && ok; ++k) {
        if (o->cancel && *o->cancel) { snprintf(err, errlen, "cancelled"); ok = 0; break; }
        if (!hr_load_window(fr, r, (int)k, wrows, pk)) { snprintf(err, errlen, "read error"); ok = 0; break; }
        hr_measure(r);
        dx[k] = (r->dx_q16[0] + r->dx_q16[1]) >> 1;
        dy[k] = (r->dy_q16[0] + r->dy_q16[1]) >> 1;
        if (o->progress) o->progress(o->ctx, -1, 4 + (int)(k * 6u / nf));
    }
    for (u32 k = 0; k < nf; ++k) { o->dx_q16[k] = dx[k]; o->dy_q16[k] = dy[k]; }
    free(wrows); free(rmem); free(r); wrows = 0;
    /* 3. drizzle by bands, tiles spread over all cores */
    const u32 br = 64u;
    hr_t *h = ok ? (hr_t *)calloc(1, sizeof(hr_t)) : 0;
    outs_t out;
    memset(&out, 0, sizeof out);
    if (ok && !h) { snprintf(err, errlen, "out of memory"); ok = 0; }
    if (ok) {
        h->nf = nf; h->dx = dx; h->dy = dy; h->blk = fr->nef[0].black;
        h->gather = o->gather;
        h->gt = o->gather ? (pxd_gtab_t *)malloc(sizeof(pxd_gtab_t) * (size_t)th) : 0;
        if (o->gather && !h->gt) { snprintf(err, errlen, "out of memory"); ok = 0; }
        h->rmax = pxd_rows_max(br, s_q16);
        h->urows = (u16 *)malloc((size_t)nf * h->rmax * RAW_W * 2u);
        h->band_out = (u16 *)malloc((size_t)br * ow * 6u);
        free(pk);
        pk = (u8 *)malloc((size_t)h->rmax * ROW_BYTES);
        if (!h->urows || !h->band_out || !pk) { snprintf(err, errlen, "out of memory"); ok = 0; }
        for (int w = 0; w < th && ok; ++w) {
            h->dmem[w] = (u8 *)malloc(pxd_mem_bytes(ow, br) + 64u);
            if (!h->dmem[w]) { snprintf(err, errlen, "out of memory"); ok = 0; break; }
            pxd_setup(&h->d[w], ow, oh, s_q16, br, (u8 *)(((uintptr_t)h->dmem[w] + 63u) & ~(uintptr_t)63u));
            if (o->no_csmooth) h->d[w].csmooth = 0u;
        }
    }
    if (ok) ok = outs_open(&out, o, &files[g->first], (int)nf, &fr->nef[0], ow, oh, 1u, 1, err, errlen);
    const long ntiles = (long)((ow + PXD_TW - 1u) / PXD_TW);
    for (u32 b0 = 0; ok && b0 < oh; b0 += br) {
        if (o->cancel && *o->cancel) { snprintf(err, errlen, "cancelled"); ok = 0; break; }
        for (int w = 0; w < th; ++w) pxd_band_begin(&h->d[w], b0);
        for (u32 k = 0; k < nf && ok; ++k) {
            pxd_rows_needed(&h->d[0], dy[k], &h->lo[k], &h->hi[k]);
            if (h->hi[k] - h->lo[k] > h->rmax) h->hi[k] = h->lo[k] + h->rmax;
            if (!frames_rows(fr, (int)k, h->lo[k], h->hi[k] - h->lo[k], h->urows + (size_t)k * h->rmax * RAW_W, 0, pk)) { snprintf(err, errlen, "read error"); ok = 0; }
        }
        if (!ok) break;
        h->rows = 0;
        pool_run(th, ntiles, hr_task, h);
        if (!outs_rows(&out, h->band_out, (u32)h->rows)) { snprintf(err, errlen, "write error (disk full?)"); ok = 0; }
        if (o->progress) o->progress(o->ctx, -1, 10 + (int)((u64)(b0 + br > oh ? oh : b0 + br) * 89u / oh));
    }
    if (out.j || out.dng || out.jpg || out.tif) ok = outs_close(&out, ok) && ok;
    if (h) {
        for (int w = 0; w < th; ++w) free(h->dmem[w]);
        free(h->urows); free(h->band_out); free(h->gt); free(h);
    }
    free(pk);
    return ok;
}

static int restore_raw(frames_t *fr, const pst_file_t *file, pst_opts_t *o, char *err, int errlen)
{
    outs_t out;
    int ok = outs_open(&out, o, file, 1, fr->nef, RAW_W, RAW_H, 1, 0, err, errlen);
    u8 pk[ROW_BYTES];
    u16 row[RAW_W];
    for (u32 y = 0; ok && y < RAW_H; ++y) {
        if (o->cancel && *o->cancel) { snprintf(err, errlen, "cancelled"); ok = 0; break; }
        ok = frames_rows(fr, 0, y, 1, row, 0, pk) && write_all(out.dng, row, sizeof row);
        if (o->progress && y % 64 == 0) o->progress(o->ctx, -1, (int)(100*y/RAW_H));
    }
    ok = outs_close(&out, ok) && ok;
    if (!ok && !err[0]) snprintf(err, errlen, "RAW read or write failed");
    return ok;
}

int pst_merge_group(const pst_file_t *files, const pst_group_t *g, pst_opts_t *o, char *err, int errlen)
{
    LARGE_INTEGER f0, f1, fq;
    QueryPerformanceCounter(&f0); QueryPerformanceFrequency(&fq);
    err[0] = 0;
    o->nwritten = 0; o->window = 0;
    if (g->count == 1 && g->ok) o->outputs = PST_OUT_DNG;
    else if (!size_ok(g->count)) { snprintf(err, errlen, "%d frames (need 4, 8, 16 or 24)", g->count); return 1; }
    if (!(o->outputs & 7)) { snprintf(err, errlen, "no output chosen"); return 1; }
    frames_t *fr = (frames_t *)calloc(1, sizeof(frames_t));
    if (!fr) { snprintf(err, errlen, "out of memory"); return 1; }
    int ok = frames_open(fr, files, g, err, errlen);
    if (ok && g->count == 1) ok = restore_raw(fr, files + g->first, o, err, errlen);
    else if (ok) ok = (g->count <= 8 && o->ideal4) ? merge4(fr, files, g, o, err, errlen) : merge_hires(fr, files, g, o, err, errlen);
    frames_close(fr);
    free(fr);
    if (!ok) for (int i = 0; i < o->nwritten; ++i) DeleteFileW(o->written[i]);   /* no half files */
    if (!ok) o->nwritten = 0;
    QueryPerformanceCounter(&f1);
    o->seconds = (double)(f1.QuadPart - f0.QuadPart) / (double)fq.QuadPart;
    return ok ? 0 : 1;
}

/* ------------------------------------------------------------------ file collection */
static int add_file(pst_file_t **arr, int *n, int *cap, const wchar_t *p)
{
    for (int i = 0; i < *n; ++i) if (!_wcsicmp((*arr)[i].path, p)) return 1;
    if (*n == *cap) {
        int nc = *cap ? *cap * 2 : 256;
        pst_file_t *a = (pst_file_t *)realloc(*arr, (size_t)nc * sizeof **arr);
        if (!a) return 0;
        *arr = a; *cap = nc;
    }
    memset(&(*arr)[*n], 0, sizeof **arr);
    wcsncpy((*arr)[*n].path, p, 519);
    (*n)++;
    return 1;
}

static int is_nef(const wchar_t *p)
{
    size_t l = wcslen(p);
    return l > 4 && !_wcsicmp(p + l - 4, L".NEF");
}

static void collect_dir(const wchar_t *dir, pst_file_t **arr, int *n, int *cap, int depth)
{
    wchar_t pat[540];
    swprintf(pat, 540, L"%ls\\*", dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        wchar_t p[540];
        swprintf(p, 540, L"%ls\\%ls", dir, fd.cFileName);
        if (wcslen(p) >= 519) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (depth < 3) collect_dir(p, arr, n, cap, depth + 1); }
        else if (is_nef(p)) add_file(arr, n, cap, p);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

int pst_collect(const wchar_t *path, pst_file_t **arr, int *n, int *cap)
{
    wchar_t full[520];
    if (!GetFullPathNameW(path, 520, full, 0)) return 0;
    size_t l = wcslen(full);
    while (l > 3 && full[l - 1] == L'\\') full[--l] = 0;
    DWORD a = GetFileAttributesW(full);
    if (a == INVALID_FILE_ATTRIBUTES) return 0;
    int before = *n;
    if (a & FILE_ATTRIBUTE_DIRECTORY) collect_dir(full, arr, n, cap, 0);
    else if (is_nef(full)) add_file(arr, n, cap, full);
    return *n - before;
}
