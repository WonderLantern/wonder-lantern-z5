/* X28: in-camera high-resolution merge of a 16-shot (~48 MP, 8508 x 5678) or 24-shot (~96 MP, 12032 x 8032) set.
 * Glue between the card file system and pxs_hires_core.inc (shift measurement + drizzle), then DNG + JPEG.
 * Included from pxs_merge.inc (after the streaming JPEG writer). X29: DNG and/or JPG as chosen in the menu, the
 * JPEG fed from the drizzle bands (no DNG read-back); progress in p->merge_pct; per-phase tick counters. */
#define PXR_FN __attribute__((section(".z5img.cm"), noinline, used, \
                              optimize("no-tree-loop-distribute-patterns", "no-jump-tables", "no-tree-switch-conversion")))
/* X52 (cache model, armbench/cache.py): 64-column tiles keep a 27.7 KB accumulator block that the streamed packed
 * rows push out of the 32 KB L1 (no L2) - 60 % of the misses. 32 columns (15 KB) fit; output is identical. */
#define PXD_TW 32u
#include "pxs_hires_core.inc"

#define PXS_HR_MAXF   24u
#define PXS_HR_RB_ROWS 32u              /* packed rows per read (row buffer) */
#define PXS_HR_SPAN    256u             /* X32: unpacked columns of one tile span (16-pixel groups) */

typedef struct {
    u32 fh[PXS_HR_MAXF][16];            /* persistent NEF handles */
    pxs_nef_info_t info[PXS_HR_MAXF];
    char npath[PXS_HR_MAXF][48];
    u32 nf, persist, direct;
    u8 *rb;                             /* PXS_HR_RB_ROWS packed rows */
    u16 *ur[3];                         /* unpacked rows (ring of 3 for the texture score) */
    u32 *ms;
} pxs_hr_io_t;

/* Read n packed sensor rows y0.. of frame k into dst (io->rb holds PXS_HR_RB_ROWS). */
IMG_FN static u32 pxs_hr_read_to(pxs_hr_io_t *io, u32 k, u32 y0, u32 n, u8 *dst)
{
    u32 off = io->info[k].strip_off + y0 * PXS_ROW_BYTES, len = n * PXS_ROW_BYTES;
    if (io->persist) {
        if (io->direct && pxs_read_direct(io->fh[k], dst, off, len)) return 1u;
        return pxs_fs_read(io->fh[k], dst, off, len);
    }
    u32 f[16];
    zero_words(f, 16u);
    FW(bind_fn, FW_BIND)(f, io->npath[k]);
    if ((u32)FW(open_fn, FW_OPEN)(f, 0u, 0u) != FS_OPEN_OK) return 0u;
    u32 ok = (io->direct && pxs_read_direct(f, dst, off, len)) ? 1u : pxs_fs_read(f, dst, off, len);
    FW(close_fn, FW_CLOSE)(f);
    return ok;
}
#define pxs_hr_read(io, k, y0, n) pxs_hr_read_to((io), (k), (y0), (n), (io)->rb)

/* X32: unpack 16-pixel groups g0 .. g1 - 1 of one packed row (row start word aligned) to dst[0 ..]. Group 377 is
 * the 8-pixel tail (6032 .. 6039). */
IMG_FN static void pxs_unpack_groups(u16 *dst, const u8 *row, u32 g0, u32 g1)
{
    for (u32 g = g0; g < g1; ++g, dst += 16) {
        if (g < PXS_RAW_W / 16u) {
            const u32 *w = (const u32 *)(row + g * 28u);
            u32 w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3], w4 = w[4], w5 = w[5], w6 = w[6];
            dst[0]  = (u16)(w0 & 0x3FFFu);
            dst[1]  = (u16)((w0 >> 14) & 0x3FFFu);
            dst[2]  = (u16)(((w0 >> 28) | (w1 << 4)) & 0x3FFFu);
            dst[3]  = (u16)((w1 >> 10) & 0x3FFFu);
            dst[4]  = (u16)(((w1 >> 24) | (w2 << 8)) & 0x3FFFu);
            dst[5]  = (u16)((w2 >> 6) & 0x3FFFu);
            dst[6]  = (u16)(((w2 >> 20) | (w3 << 12)) & 0x3FFFu);
            dst[7]  = (u16)((w3 >> 2) & 0x3FFFu);
            dst[8]  = (u16)((w3 >> 16) & 0x3FFFu);
            dst[9]  = (u16)(((w3 >> 30) | (w4 << 2)) & 0x3FFFu);
            dst[10] = (u16)((w4 >> 12) & 0x3FFFu);
            dst[11] = (u16)(((w4 >> 26) | (w5 << 6)) & 0x3FFFu);
            dst[12] = (u16)((w5 >> 8) & 0x3FFFu);
            dst[13] = (u16)(((w5 >> 22) | (w6 << 10)) & 0x3FFFu);
            dst[14] = (u16)((w6 >> 4) & 0x3FFFu);
            dst[15] = (u16)((w6 >> 18) & 0x3FFFu);
        } else {
            const u8 *src = row + (PXS_RAW_W / 16u) * 28u;
            for (u32 q = 0u; q < 2u; ++q, src += 7u) {
                dst[4u * q + 0u] = (u16)(((u32)src[0] | ((u32)src[1] << 8)) & 0x3FFFu);
                dst[4u * q + 1u] = (u16)((((u32)src[1] >> 6) | ((u32)src[2] << 2) | ((u32)src[3] << 10)) & 0x3FFFu);
                dst[4u * q + 2u] = (u16)((((u32)src[3] >> 4) | ((u32)src[4] << 4) | ((u32)src[5] << 12)) & 0x3FFFu);
                dst[4u * q + 3u] = (u16)(((u32)src[5] >> 2) | ((u32)src[6] << 6));
            }
        }
    }
}

/* Load the registration window of frame k into r (both green planes). */
IMG_FN static u32 pxs_hr_load_window(pxs_hr_io_t *io, pxr_t *r, u32 k)
{
    for (u32 y = r->y0; y < r->y0 + PXR_WIN; y += PXS_HR_RB_ROWS) {
        if (!pxs_hr_read(io, k, y, PXS_HR_RB_ROWS)) return 0u;
        for (u32 i = 0u; i < PXS_HR_RB_ROWS; ++i) {
            pxs_unpack_row(io->ur[0], io->rb + i * PXS_ROW_BYTES);
            pxr_load_row(r, io->ur[0], y + i);
        }
    }
    return 1u;
}

IMG_FN static void pxs_hr_close(pxs_hr_io_t *io)
{
    if (io->persist) for (u32 k = 0u; k < io->nf; ++k) FW(close_fn, FW_CLOSE)(io->fh[k]);
    io->persist = 0u;
}

/* ---------- X35: CPU0 + CPU1 work sharing ----------
 * X34 camera: during the merge CPU0 runs ~3x slower than when idle (benchmarks at arm time vs merge start:
 * dependent MLA 8 vs 17 ns, L1 RMW 16 vs 56 ns: the camera's own work after a burst and live view share CPU0),
 * while CPU1 (own worker Z5PXW1) is idle and full speed. Drizzle tiles are handed out from one atomic counter to
 * both cores; the two green planes' correlations run one per core. */
IMG_FN static u32 pxs_atomic_inc(volatile u32 *a)
{
    u32 old, nw, fail;
    do {
        __asm__ volatile ("ldrex %0, [%3]\n\tadd %1, %0, #1\n\tstrex %2, %1, [%3]"
                          : "=&r"(old), "=&r"(nw), "=&r"(fail) : "r"(a) : "memory");
    } while (fail);
    __asm__ volatile ("dmb sy" ::: "memory");
    return old;
}

#define PXS_TILE_MAGIC 0x5054494Cu
#define PXS_CORR_MAGIC 0x50434F52u
typedef struct {
    u32 magic;
    volatile u32 *next;                 /* shared tile counter */
    u32 ntiles, nf, rmax, ow, clean;
    pxd_t *d;                           /* this core's tile accumulators (band r0 set by the caller) */
    u16 *span;
    const u8 *pk;
    u16 *band_out;
    const u32 *lo, *hi, *blk;
    const s32 *dx, *dy;
    volatile u32 rows, tiles, tk;       /* results: band rows, tiles done, ticks */
} pxs_tile_job_t;

typedef struct { u32 magic; pxr_t *r; u32 g; } pxs_corr_job_t;
/* X50 (report X49-P0): what CPU1 can still reference after a 0x7A timeout lives in the workspace (kept then), not on
 * the merge function's stack. */
typedef struct {
    pxs_tile_job_t j0, j1;
    volatile u32 next;
    u32 lo[24], hi[24];
} pxs_hr_jobs_t;
#define JOBS_SZ (((sizeof(pxs_hr_jobs_t) + 63u) & ~63u) + 64u)

IMG_FN static void pxs_hr_tiles_run(pxs_tile_job_t *j)
{
    u32 t0 = pxs_ticks();
    for (;;) {
        u32 t = pxs_atomic_inc(j->next);
        if (t >= j->ntiles) break;
        u32 tx0 = t * PXD_TW;
        pxd_tile_begin(j->d, tx0);
        for (u32 k = 0u; k < j->nf; ++k) {
            u32 xl, xh;
            pxd_cols_needed(j->d, j->dx[k], &xl, &xh);
            if (xh <= xl) continue;
            u32 g0 = xl >> 4, g1 = (xh + 15u) >> 4;
            if ((g1 - g0) * 16u > PXS_HR_SPAN) g1 = g0 + PXS_HR_SPAN / 16u;
            const u8 *rowp = j->pk + k * j->rmax * PXS_ROW_BYTES;
            for (u32 y = j->lo[k]; y < j->lo[k] + 2u && y < j->hi[k]; ++y)        /* X52: first two rows */
                for (u32 b = g0 * 28u; b < g1 * 28u + 63u; b += 64u)
                    __builtin_prefetch(rowp + (y - j->lo[k]) * PXS_ROW_BYTES + b);
            for (u32 y = j->lo[k]; y < j->hi[k]; ++y, rowp += PXS_ROW_BYTES) {
                if (y + 2u < j->hi[k])     /* X52: PLD row y + 2 while row y is splatted (stride hides the ~340-cycle miss) */
                    for (u32 b = g0 * 28u; b < g1 * 28u + 63u; b += 64u)
                        __builtin_prefetch(rowp + 2u * PXS_ROW_BYTES + b);
                pxs_unpack_groups(j->span, rowp, g0, g1);
                pxd_splat_span(j->d, j->span + (xl - g0 * 16u), xl, xh - xl, y, j->dx[k], j->dy[k], j->blk);
            }
        }
        u32 n = pxd_tile_end(j->d, j->band_out);
        j->rows = n;
        if (j->clean) {                 /* CPU1: push its output columns out for the card DMA / CPU0 */
            u32 cw = j->ow - tx0 < PXD_TW ? j->ow - tx0 : PXD_TW;
            for (u32 r = 0u; r < n; ++r) pxs_dcache_clean(j->band_out + (r * j->ow + tx0) * 3u, cw * 6u);
        }
        j->tiles++;
    }
    j->tk += pxs_ticks() - t0;
}

IMG_FN static void pxs_hr_tiles_job(u32 job) { pxs_hr_tiles_run((pxs_tile_job_t *)job); }
IMG_FN static void pxs_hr_corr_job(u32 job)
{
    pxs_corr_job_t *j = (pxs_corr_job_t *)job;
    pxr_measure_plane(j->r, j->g);
    pxs_dcache_clean(j->r, sizeof(pxr_t));
}

/* X38: read one band's packed rows of every frame (rows from d's band origin). */
IMG_FN static u32 pxs_hr_read_band(pxs_hr_io_t *io, pxs_t *p, const pxd_t *d, u32 nf, u32 rmax, u8 *pk,
                                   u32 *lo, u32 *hi)
{
    u32 tk = pxs_ticks();
    for (u32 k = 0u; k < nf; ++k) {
        pxd_rows_needed(d, p->hr_dy[k], &lo[k], &hi[k]);
        if (hi[k] - lo[k] > rmax) hi[k] = lo[k] + rmax;      /* cannot happen (rows_max has margin) */
        p->hr_rows_read += hi[k] - lo[k];
        if (hi[k] > lo[k] && !pxs_hr_read_to(io, k, lo[k], hi[k] - lo[k], pk + k * rmax * PXS_ROW_BYTES)) return 0x78u;
    }
    p->hr_tk[2] += pxs_ticks() - tk;                          /* card reads */
    return 0u;
}

/* X38: wait for the CPU1 job seq (0 = none). Returns 1 when done. */
IMG_FN static u32 pxs_hr_wait(pxs_t *p, u32 seq)
{
    if (!seq) return 1u;
    u32 m0 = *(volatile u32 *)CM_MS_CLOCK;
    while (p->w_done != seq && *(volatile u32 *)CM_MS_CLOCK - m0 < 20000u) { }
    __asm__ volatile ("dmb sy" ::: "memory");
    return p->w_done == seq;
}

/* Both green planes of the loaded frame: G1 on CPU0, G2 on CPU1 (r1 shares r's plane buffers). */
/* X50 (offline report 2026-12-13 X49-P0): a timed-out CPU1 job is never redone here - the late job would still be
 * writing r1 and the shared plane buffers. Returns 0 then; the caller stops with 0x7B and keeps the workspace. */
IMG_FN static u32 pxs_hr_measure2(pxs_t *p, cm_t *c, pxr_t *r, pxr_t *r1, pxs_corr_job_t *cj, u32 dual)
{
    u32 seq = dual ? pxs_smp_post(p, BTP(c)->pxs_job_fn, (u32)cj) : 0u;
    pxr_measure_plane(r, 0u);
    if (seq) {
        u32 m0 = *(volatile u32 *)CM_MS_CLOCK;
        while (p->w_done != seq && *(volatile u32 *)CM_MS_CLOCK - m0 < 20000u) { }
        __asm__ volatile ("dmb sy" ::: "memory");
    }
    if (seq && p->w_done != seq) return 0u;                   /* worker hung: do not touch r1 / planes */
    if (!seq) pxr_measure_plane(r1, 1u);                      /* no worker: do it here */
    r->dx_q16[1] = r1->dx_q16[1]; r->dy_q16[1] = r1->dy_q16[1];
    return 1u;
}

IMG_FN static u32 pxs_merge_hires(cm_t *c, pxs_t *p, u32 folder, u32 first_num, u32 nshots)
{
    const u32 nf = nshots > PXS_HR_MAXF ? PXS_HR_MAXF : nshots;
    /* x2 -> 96 MP, x sqrt 2 -> 48 MP; X46: 4 / 8 shots at x1 (24 MP) by measured shifts too (X44 camera: the IBIS
     * square lands ~1.15-1.5 px and axis-swapped since X23, the ideal-position merge gave zipper edges) */
    const s32 s_q16 = nf >= 24u ? 131072 : nf >= 16u ? 92682 : 65536;
    const u32 ow = (u32)(((u64)PXS_OUT_W * (u32)s_q16 + 32768u) >> 16) & ~1u;
    const u32 oh = (u32)(((u64)PXS_OUT_H * (u32)s_q16 + 32768u) >> 16) & ~1u;
    u32 t0 = *(volatile u32 *)CM_MS_CLOCK;
    p->hr_rc = 0xFFu; p->hr_stage = 0u; p->hr_holes = 0u; p->hr_rows_read = 0u;
    p->hr_tiles0 = 0u; p->hr_tiles1 = 0u;
    for (u32 i = 0u; i < 4u; ++i) p->hr_ms[i] = 0u;
    for (u32 i = 0u; i < PXS_HR_MAXF; ++i) { p->hr_dx[i] = 0; p->hr_dy[i] = 0; }
    for (u32 i = 0u; i < 6u; ++i) p->hr_tk[i] = 0u;
    const u32 want_dng = p->merge_on & 1u, want_jpg = (p->merge_on & 2u) ? 1u : 0u;
    p->jpg_rc = 0xFFu; p->jpg_bytes = 0u; p->jpg_ms = 0u; p->jpg_num = 0u;
    p->merge_pct = 0u;

    /* 1. One allocation before any file is opened: drizzle band of 16 / 8 / 4 rows (registration and JPEG reuse
     *    the same memory). Layout: io | rows | band out | drizzle (acc, wsum, recip) ; registration overlays the
     *    band out + drizzle area. */
    const u32 io_sz = (sizeof(pxs_hr_io_t) + 63u) & ~63u;
    const u32 rows_sz = PXS_HR_RB_ROWS * PXS_ROW_BYTES + 3u * PXS_HR_RAW_W * 2u + 256u;
    const u32 reg_sz = sizeof(pxr_t) + PXR_MEM_WORDS * 4u + 256u
                     + sizeof(pxr_t) + PXR_N * PXR_N * 8u + PXR_REG * PXR_N * 8u + 256u;   /* X35: CPU1 plane scratch */
    u8 *ws = 0;
    u32 br = 16u, ws_sz = 0u;
    for (; br >= 4u; br >>= 1) {
        u32 rmax = pxd_rows_max(br, s_q16);
        u32 drz = nf * rmax * PXS_ROW_BYTES + 64u + 2u * (br * ow * 6u + 64u) + 2u * (pxd_mem_bytes(ow, br) + 512u + PXS_HR_SPAN * 2u)
                + (want_jpg ? PXS_JW_MEM(ow) + 128u : 0u);   /* X32: packed rows of every frame for one band */
        u32 big = drz > reg_sz ? drz : reg_sz;
        ws_sz = io_sz + rows_sz + big + 128u + JOBS_SZ;
        ws = (u8 *)FW(alloc_fn, FW_ALLOC)(ws_sz, 0);
        if (ws) break;
    }
    if (!ws) return 0x71u;
    p->hr_ws = ws_sz; p->hr_br = br;
    u8 *base = (u8 *)(((u32)ws + 63u) & ~63u);
    pxs_hr_io_t *io = (pxs_hr_io_t *)base;
    u8 *q = base + io_sz;
    io->rb = q; q += PXS_HR_RB_ROWS * PXS_ROW_BYTES;
    q = (u8 *)(((u32)q + 63u) & ~63u);
    for (u32 i = 0u; i < 3u; ++i) { io->ur[i] = (u16 *)q; q += PXS_HR_RAW_W * 2u; }
    u8 *big_area = (u8 *)(((u32)q + 63u) & ~63u);
    /* X50: words of the big area inside this allocation (benchmark range), capped at the old 4 MiB */
    const u32 big_avail = (u32)((u8 *)ws + ws_sz - JOBS_SZ - big_area);
    const u32 big_words = (big_avail < (4u << 20) ? big_avail : (4u << 20)) / 4u;
    pxs_hr_jobs_t *jb = (pxs_hr_jobs_t *)(((u32)ws + ws_sz - JOBS_SZ + 63u) & ~63u);   /* X50: CPU1 job data off the stack */
    io->nf = nf; io->ms = p->mstat;

    /* 2. Parse the NEFs, open them (keep open if the FS allows all of them) */
    u8 *scan = big_area;                                        /* 8 KiB scratch before the big area is used */
    for (u32 k = 0u; k < nf; ++k) {
        pxs_nef_path(io->npath[k], folder, first_num + k);
        u32 ok = 0u;
        for (u32 tr = 0u; tr < 4u && !ok; ++tr) {
            if (tr) pxs_sleep(500u);
            ok = pxs_parse_nef(io->npath[k], scan, &io->info[k], k == 0u ? 1u : 0u);
        }
        if (!ok) { FW(free_fn, FW_FREE)(ws); return 0x72u; }
    }
    io->persist = 1u;
    for (u32 k = 0u; k < nf; ++k) {
        zero_words(io->fh[k], 16u);
        FW(bind_fn, FW_BIND)(io->fh[k], io->npath[k]);
        if ((u32)FW(open_fn, FW_OPEN)(io->fh[k], 0u, 0u) != FS_OPEN_OK) {
            for (u32 j = 0u; j < k; ++j) FW(close_fn, FW_CLOSE)(io->fh[j]);
            io->persist = 0u;
            p->hr_open_fail = k + 1u;
            break;
        }
    }
    p->hr_persist = io->persist;
    /* direct-read self-test (as the 4-shot merge) */
    io->direct = 0u;
    if (io->persist) {
        u32 toff = io->info[0].strip_off + 2000u * PXS_ROW_BYTES;
        u32 r1 = pxs_fs_read(io->fh[0], io->rb, toff, 65536u);
        u8 *chk = big_area;
        for (u32 i = 0u; i < 65536u / 4u; ++i) ((u32 *)chk)[i] = 0x5A5A5A5Au;
        u32 r2 = pxs_read_direct(io->fh[0], chk, toff, 65536u);
        if (r1 && r2) {
            io->direct = 1u;
            for (u32 i = 0u; i < 65536u / 4u; ++i)
                if (((const u32 *)io->rb)[i] != ((const u32 *)chk)[i]) { io->direct = 0u; break; }
        }
    }
    p->hr_direct = io->direct;
    u32 rc = 0u;

    /* X33: micro-benchmarks in the merge context (why is the drizzle ~8x slower than its instruction count?).
     * [0] 4 M dependent multiply-adds (ALU, ~4 M cycles = 13 ms at 400 MHz), [1] 1 M read-modify-writes on a 16 KB
     * array (L1), [2] 1 M read-modify-writes striding 64 B over 4 MB (one miss each, DRAM latency), [3] 64 pxd
     * splat spans of 64 samples into a tile (real code path, 4096 samples). */
    {
        volatile u32 *bw = (volatile u32 *)big_area;
        u32 t = pxs_ticks(), x = 1u;
        for (u32 i = 0u; i < 4000000u; ++i) x = x * 1664525u + 1013904223u;
        bw[0] = x;
        p->bench[0] = pxs_ticks() - t;
        u32 *a = (u32 *)big_area;
        for (u32 i = 0u; i < 4096u; ++i) a[i] = i;
        t = pxs_ticks();
        for (u32 pass = 0u; pass < 256u; ++pass)
            for (u32 i = 0u; i < 4096u; ++i) a[i] += pass;
        p->bench[1] = pxs_ticks() - t;
        t = pxs_ticks();
        for (u32 pass = 0u; pass < 16u; ++pass)
            for (u32 i = 0u; i < big_words; i += 16u) a[i] += pass;   /* X50: was a fixed 4 MiB (past the 4-shot area) */
        p->bench[2] = pxs_ticks() - t;
        pxd_t *bd = (pxd_t *)big_area;
        u8 *bm = (u8 *)(((u32)big_area + sizeof(pxd_t) + 63u) & ~63u);
        u16 *bs = (u16 *)(bm + ((pxd_mem_bytes(ow, 16u) + 63u) & ~63u));
        for (u32 i = 0u; i < 128u; ++i) bs[i] = (u16)(1100u + i);
        pxd_setup(bd, ow, oh, s_q16, 16u, bm);
        pxd_band_begin(bd, 64u);
        pxd_tile_begin(bd, 64u);
        u32 blk3[3];
        blk3[0] = 1008u; blk3[1] = 1008u; blk3[2] = 1008u;
        t = pxs_ticks();
        for (u32 i = 0u; i < 64u; ++i) pxd_splat_span(bd, bs, 40u, 64u, 40u + (i & 15u), 0, 0, blk3);
        p->bench[3] = pxs_ticks() - t;
    }

    /* 3. Shift measurement */
    p->hr_stage = 1u;
    pxr_t *r = (pxr_t *)big_area;
    pxr_setup(r, (s32 *)(((u32)(big_area + sizeof(pxr_t)) + 63u) & ~63u));
    /* X35: CPU1 copy for the second green plane, own correlation / DFT scratch */
    pxr_t *r1 = (pxr_t *)(((u32)big_area + sizeof(pxr_t) + 63u + PXR_MEM_WORDS * 4u + 63u) & ~63u);
    for (u32 i = 0u; i < sizeof(pxr_t) / 4u; ++i) ((volatile u32 *)r1)[i] = ((const u32 *)r)[i];   /* no memcpy */
    r1->corr = (s32 *)(((u32)r1 + sizeof(pxr_t) + 63u) & ~63u);
    r1->tmp = r1->corr + PXR_N * PXR_N * 2u;
    pxs_corr_job_t cj;
    cj.magic = PXS_CORR_MAGIC; cj.r = r1; cj.g = 1u;
    const u32 dual = (p->w_active && BTP(c) && BTP(c)->pxs_job_fn) ? 1u : 0u;
    if (dual) p->w_busy = 1u;
    {   /* texture score on frame 0 */
        const u32 ylo = PXR_CAND_Y(0u), yhi = PXR_CAND_Y(2u) + PXR_WIN;
        u32 ring = 0u;
        for (u32 y = ylo; y < yhi && !rc; y += PXS_HR_RB_ROWS) {
            u32 n = yhi - y < PXS_HR_RB_ROWS ? yhi - y : PXS_HR_RB_ROWS;
            if (!pxs_hr_read(io, 0u, y, n)) { rc = 0x73u; break; }
            for (u32 i = 0u; i < n; ++i) {
                u32 yy = y + i;
                u16 *cur = io->ur[ring];
                u32 back2 = ring == 0u ? 1u : ring == 1u ? 2u : 0u;          /* (ring - 2) mod 3 */
                pxs_unpack_row(cur, io->rb + i * PXS_ROW_BYTES);
                pxr_score_row(r, cur, yy >= ylo + 2u ? io->ur[back2] : 0, yy);
                ring = ring == 2u ? 0u : ring + 1u;
            }
            p->merge_pct = 1u;
            pxs_pop_update(c, 1u, 0u);
        }
    }
    /* X32 (X31 camera: a flat, dark window locked onto fixed-pattern noise, every shift ~0): try the 3 most textured
     * candidates; keep the first where frame 1 (a whole-pixel IBIS step) measures 0.35 .. 3 px and both green planes
     * agree within 0.3 px. Else the best-scored window, flagged (hr_win bit 8 clear). */
    u32 order[3] = {0u, 0u, 0u};
    for (u32 t = 0u; t < 3u; ++t) {
        u32 best = 0xFFu;
        for (u32 cnd = 0u; cnd < 12u; ++cnd) {
            if ((t > 0u && cnd == order[0]) || (t > 1u && cnd == order[1])) continue;
            if (best == 0xFFu || pxr_norm_score(r, cnd) > pxr_norm_score(r, best)) best = cnd;   /* X33 */
        }
        order[t] = best;
    }
    u32 win_ok = 0u, tries = 0u;
    for (u32 t = 0u; t < 3u && !rc && !win_ok; ++t) {
        r->x0 = PXR_CAND_X(order[t] & 3u);
        r->y0 = PXR_CAND_Y(order[t] >> 2);
        tries = t + 1u;
        u32 tk = pxs_ticks();
        if (!pxs_hr_load_window(io, r, 0u)) { rc = 0x74u; break; }
        u32 tk2 = pxs_ticks(); p->hr_tk[0] += tk2 - tk;
        pxr_set_ref(r);
        tk = pxs_ticks(); p->hr_tk[1] += tk - tk2;
        if (!pxs_hr_load_window(io, r, 1u)) { rc = 0x74u; break; }
        tk2 = pxs_ticks(); p->hr_tk[0] += tk2 - tk;
        if (!pxs_hr_measure2(p, c, r, r1, &cj, dual)) { rc = 0x7Bu; break; }
        p->hr_tk[1] += pxs_ticks() - tk2;
        s32 ddx = r->dx_q16[0] - r->dx_q16[1], ddy = r->dy_q16[0] - r->dy_q16[1];
        s32 mx = (r->dx_q16[0] + r->dx_q16[1]) >> 1, my = (r->dy_q16[0] + r->dy_q16[1]) >> 1;
        s32 ax = mx < 0 ? -mx : mx, ay = my < 0 ? -my : my, am = ax > ay ? ax : ay;
        if (ddx < 0) ddx = -ddx;
        if (ddy < 0) ddy = -ddy;
        if (am >= 22938 && am <= 196608 && ddx <= 19661 && ddy <= 19661) win_ok = 1u;   /* 0.35 / 3 / 0.3 px Q16 */
        p->hr_dx[1] = mx; p->hr_dy[1] = my;
        if (t == 0u || win_ok) { p->hr_x0 = r->x0; p->hr_y0 = r->y0; }
        p->merge_pct = 1u + t;
        pxs_pop_update(c, p->merge_pct, 0u);
    }
    if (!rc && !win_ok && tries > 1u) {   /* fall back to the best-scored window */
        r->x0 = PXR_CAND_X(order[0] & 3u);
        r->y0 = PXR_CAND_Y(order[0] >> 2);
        if (!pxs_hr_load_window(io, r, 0u)) rc = 0x74u;
        else {
            pxr_set_ref(r);
            if (!pxs_hr_load_window(io, r, 1u)) rc = 0x74u;
            else {
                if (!pxs_hr_measure2(p, c, r, r1, &cj, dual)) rc = 0x7Bu;
                else { p->hr_dx[1] = (r->dx_q16[0] + r->dx_q16[1]) >> 1; p->hr_dy[1] = (r->dy_q16[0] + r->dy_q16[1]) >> 1; }
            }
        }
    }
    p->hr_win = tries | (win_ok << 8) | (order[0] << 16) | (order[1] << 20) | (order[2] << 24);
    for (u32 k = 2u; k < nf && !rc; ++k) {
        u32 tk = pxs_ticks();
        if (!pxs_hr_load_window(io, r, k)) { rc = 0x74u; break; }
        u32 tk2 = pxs_ticks(); p->hr_tk[0] += tk2 - tk;          /* window read + unpack */
        if (!pxs_hr_measure2(p, c, r, r1, &cj, dual)) { rc = 0x7Bu; break; }
        p->hr_dx[k] = (r->dx_q16[0] + r->dx_q16[1]) >> 1;
        p->hr_dy[k] = (r->dy_q16[0] + r->dy_q16[1]) >> 1;
        p->hr_tk[1] += pxs_ticks() - tk2;                        /* FFT / correlation */
        p->merge_pct = 4u + ((k * 6u * (nf >= 24u ? 2731u : nf >= 16u ? 4096u : nf >= 8u ? 8192u : 16384u)) >> 16);   /* 4..10 % (k * 6 / nf) */
        pxs_pop_update(c, p->merge_pct, 0u);
        if (p->cancel) rc = 0x7Eu;
        pxs_sleep(1u);
    }
    p->hr_ms[0] = *(volatile u32 *)CM_MS_CLOCK - t0;
    if (rc) { pxs_hr_close(io); if (rc != 0x7Bu) FW(free_fn, FW_FREE)(ws); p->hr_rc = rc; return rc; }   /* X50: 0x7B keeps ws */

    /* 4. DNG + drizzle by bands */
    p->hr_stage = 2u;
    u32 t1 = *(volatile u32 *)CM_MS_CLOCK;
    u32 dng_num = pxs_find_next_num((p->out_folder | (folder & PXS_CARD_B)), first_num);
    if (!dng_num) { pxs_hr_close(io); FW(free_fn, FW_FREE)(ws); return 0x75u; }
    char dpath[48];
    pxs_dng_path(dpath, dng_num, (p->out_folder | (folder & PXS_CARD_B)));
    u8 *hdr = big_area;                                           /* header built before the drizzle uses it */
    pxs_build_dng_header_ex(hdr, &io->info[0], 1u, ow, oh, 1u);
    u32 fdng[16];
    zero_words(fdng, 16u);
    u32 bigw = 1u;
    if (want_dng) {
        FW(bind_fn, FW_BIND)(fdng, dpath);
        if ((u32)FW(open_fn, FW_OPEN)(fdng, 0x301u, 0u) != FS_OPEN_OK) { pxs_hr_close(io); FW(free_fn, FW_FREE)(ws); return 0x76u; }
        if (!pxs_write_block(fdng[2], hdr, PXS_DNG_HDR_SZ, &bigw, p->mstat)) rc = 0x77u;
    }
    const u32 rmax = pxd_rows_max(br, s_q16);
    u8 *pk = big_area;                                            /* packed rows: frame k at pk + k * rmax rows */
    u16 *band_out = (u16 *)(((u32)pk + nf * rmax * PXS_ROW_BYTES + 63u) & ~63u);
    u16 *band_out2 = (u16 *)(((u32)band_out + br * ow * 6u + 63u) & ~63u);   /* X38: double buffer */
    pxd_t *d = (pxd_t *)(((u32)band_out2 + br * ow * 6u + 63u) & ~63u);
    u8 *dmem = (u8 *)(((u32)d + sizeof(pxd_t) + 63u) & ~63u);
    u16 *span = (u16 *)(((u32)dmem + pxd_mem_bytes(ow, br) + 63u) & ~63u);
    pxd_t *d1 = (pxd_t *)(((u32)span + PXS_HR_SPAN * 2u + 63u) & ~63u);   /* X35: CPU1 tile context */
    u8 *dmem1 = (u8 *)(((u32)d1 + sizeof(pxd_t) + 63u) & ~63u);
    u16 *span1 = (u16 *)(((u32)dmem1 + pxd_mem_bytes(ow, br) + 63u) & ~63u);
    u8 *jwmem = (u8 *)(((u32)span1 + PXS_HR_SPAN * 2u + 63u) & ~63u);
    pxs_jw_t jw;
    jw.open = 0u; jw.rc = 0u; jw.total = 0u; jw.t_ticks = 0u;
    if (!rc) { pxd_setup(d, ow, oh, s_q16, br, dmem); pxd_setup(d1, ow, oh, s_q16, br, dmem1); }
    if (!rc && want_jpg && pxs_jw_open(&jw, jwmem, dng_num, (p->out_folder | (folder & PXS_CARD_B)), ow, oh, &io->info[0], 1u, 1u, p->mstat)) rc = jw.rc;
    const u32 *blk = io->info[0].black;
    u32 *lo = jb->lo, *hi = jb->hi;
    /* X38 pipeline (24 shots X36: the JPEG encoder took 184 s of 794 on CPU0 while CPU1 waited; 4:4:4 doubles the
     * blocks): band k+1's rows are read and its tiles start on CPU1, CPU0 writes band k's DNG rows and JPEG, then
     * joins band k+1's tiles from the same counter. band_out / band_out2 alternate. */
    u16 *bo[2];
    bo[0] = band_out; bo[1] = band_out2;
    jb->next = 0u;
#define j0 (jb->j0)
#define j1 (jb->j1)
    j0.magic = j1.magic = PXS_TILE_MAGIC;
    j0.next = j1.next = &jb->next;
    j0.ntiles = j1.ntiles = (ow + PXD_TW - 1u) / PXD_TW;
    j0.nf = j1.nf = nf; j0.rmax = j1.rmax = rmax; j0.ow = j1.ow = ow;
    j0.pk = j1.pk = pk;
    j0.lo = j1.lo = lo; j0.hi = j1.hi = hi; j0.blk = j1.blk = blk;
    j0.dx = j1.dx = p->hr_dx; j0.dy = j1.dy = p->hr_dy;
    j0.d = d; j0.span = span; j0.clean = 0u;
    j1.d = d1; j1.span = span1; j1.clean = 1u;
    u32 cur = 0u, b0 = 0u, n = 0u;
    if (!rc) {                                                /* band 0: read, both cores */
        pxd_band_begin(d, 0u); pxd_band_begin(d1, 0u);
        rc = pxs_hr_read_band(io, p, d, nf, rmax, pk, lo, hi);
        if (!rc) {
            jb->next = 0u; j0.band_out = j1.band_out = bo[0];
            j0.rows = j1.rows = 0u; j0.tiles = j1.tiles = 0u; j0.tk = j1.tk = 0u;
            __asm__ volatile ("dmb sy" ::: "memory");
            u32 seq = dual ? pxs_smp_post(p, BTP(c)->pxs_job_fn, (u32)&j1) : 0u;
            pxs_hr_tiles_run(&j0);
            if (!pxs_hr_wait(p, seq)) rc = 0x7Au;
            n = j0.rows > j1.rows ? j0.rows : j1.rows;
            p->hr_tk[3] += j0.tk; p->hr_tk[4] += j1.tk; p->hr_tiles0 += j0.tiles; p->hr_tiles1 += j1.tiles;
        }
    }
    while (!rc) {
        const u32 nb0 = b0 + br, has_next = nb0 < oh;
        u32 seq = 0u;
        if (has_next) {                                       /* start band k+1 on CPU1 */
            pxd_band_begin(d, nb0); pxd_band_begin(d1, nb0);
            rc = pxs_hr_read_band(io, p, d, nf, rmax, pk, lo, hi);
            if (rc) break;
            jb->next = 0u; j0.band_out = j1.band_out = bo[cur ^ 1u];
            j0.rows = j1.rows = 0u; j0.tiles = j1.tiles = 0u; j0.tk = j1.tk = 0u;
            __asm__ volatile ("dmb sy" ::: "memory");
            seq = dual ? pxs_smp_post(p, BTP(c)->pxs_job_fn, (u32)&j1) : 0u;
        }
        u32 tk = pxs_ticks();                                 /* band k out (CPU0) */
        if (n && want_dng && !pxs_write_block(fdng[2], (const u8 *)bo[cur], n * ow * 6u, &bigw, p->mstat)) rc = 0x79u;
        if (!rc && n && want_jpg) {
            pxs_jw_rows(&jw, bo[cur], n, ow * 3u, p->mstat);
            if (jw.rc) rc = jw.rc;
        }
        p->hr_tk[5] += pxs_ticks() - tk;                      /* DNG write + JPEG */
        p->merge_pct = 10u + (((b0 + br) * (nf >= 24u ? 726u : nf >= 16u ? 1027u : 1452u)) >> 16);   /* 10..99 %: 89 * 65536 / oh */
        if (p->merge_pct > 99u) p->merge_pct = 99u;
        pxs_pop_update(c, p->merge_pct, 0u);
        if (!has_next) break;
        if (!rc) pxs_hr_tiles_run(&j0);                       /* CPU0 joins band k+1 */
        if (!pxs_hr_wait(p, seq)) { rc = 0x7Au; break; }      /* CPU1 never finished: do not reuse buffers */
        if (rc) break;
        n = j0.rows > j1.rows ? j0.rows : j1.rows;
        p->hr_tk[3] += j0.tk; p->hr_tk[4] += j1.tk; p->hr_tiles0 += j0.tiles; p->hr_tiles1 += j1.tiles;
        if (p->cancel) rc = 0x7Eu;
        b0 = nb0; cur ^= 1u;
    }
    p->hr_holes = d->holes + d1->holes;
    if (want_dng) FW(close_fn, FW_CLOSE)(fdng);
    if (want_jpg && jw.open) {
        u32 jr = pxs_jw_close(&jw, p->mstat);
        p->jpg_rc = jr; p->jpg_bytes = jw.total; p->jpg_ms = jw.t_ticks; p->jpg_num = dng_num;
        if (jr && !rc) rc = jr;
    }
    pxs_hr_close(io);
    p->hr_ms[1] = *(volatile u32 *)CM_MS_CLOCK - t1;
    if (!rc) p->dng_num = dng_num;

    if (rc != 0x7Au && rc != 0x7Bu) FW(free_fn, FW_FREE)(ws);   /* X35/X50: CPU1 may still hold the buffers after a timeout */
#undef j0
#undef j1
    p->hr_ms[3] = *(volatile u32 *)CM_MS_CLOCK - t0;
    pxs_pop_update(c, 100u, 1u);
    p->hr_stage = 4u;
    p->hr_rc = rc;
    if (!rc) p->merge_pct = 100u;
    return rc;
}
