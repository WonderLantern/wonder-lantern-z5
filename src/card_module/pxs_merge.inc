/* X9: Z 5 C 1.50 In-Camera 4-Shot 24MP True-Color 16-bit Linear DNG Streaming Merger.
 *
 * Streams 4 uncompressed 14-bit Z 5 NEFs (6040x4032, 10576 B/row) in 32-row strips (~1.45 MB RAM)
 * and writes a spec-compliant 6016x4016 16-bit LinearRaw DNG (A:\PXS_xxxx.DNG) directly on-camera!
 *
 * Verified on real Z 5 C 1.50 RAW (DSC_3271..3274):
 *   F00(y, x) matches F01(y, x-1), F02(y+1, x-1), F03(y+1, x).
 *   Crop (12, 8) is even-aligned -> RGGB Bayer phase: (even,even)=R, (even,odd)=G1, (odd,even)=G2, (odd,odd)=B.
 *   Every output pixel gets true measured R, (G1+G2)/2, B with zero Bayer demosaicing.
 *
 * Safety rules obeyed:
 *   - ONE FW_ALLOC before opening any file; FW_FREE after closing all files (never alloc while file open).
 *   - All FW_READAT / FW_WRITE transfers strictly <= 512 bytes (Z 5 FS max chunk).
 *   - D-cache clean before FW_WRITE.
 *   - Never overwrites an existing DNG file (scans A:\PXS_0001.DNG..9999.DNG for first unused name).
 *   - Zero .rodata string literals inside IMG_FN (imgcheck clean).
 */
#define PXS_RAW_W        6040u
#define PXS_RAW_H        4032u
#define PXS_ROW_BYTES    10576u    /* (6040 * 14 / 8 + 15) & ~15 */
#define PXS_RAW_BYTES    42642432u /* 10576 * 4032 */
#define PXS_CROP_X       12u
#define PXS_CROP_Y       8u
#define PXS_OUT_W        6016u
#define PXS_OUT_H        4016u
#define PXS_STRIP_H      32u
#define PXS_DNG_HDR_SZ   4096u
#define PXS_FS_CHUNK     512u

/* X14 merge profile words (pxs_t.mstat[48], DIAG words 276..323). Times marked _T are CNTPCT ticks >> 4
 * (CNTFRQ stored in PXM_CNTFRQ; 48 MHz -> 1 unit = 1/3 us, wraps after ~1400 s). */
#define PXM_MAGIC        0     /* 'PXM1' */
#define PXM_RC           1
#define PXM_MS           2     /* whole pxs_merge_4shot, ms */
#define PXM_PRESCAN_MS   3     /* pxs_find_last_nef before capture, ms */
#define PXM_WAIT_MS      4     /* 2 s + NEF poll + 1 s before merge, ms */
#define PXM_PREP_T       5     /* alloc + parse 4 NEFs + find DNG name + header write */
#define PXM_OPEN_T       6     /* NEF open/close inside the strip loop */
#define PXM_READ_T       7     /* NEF strip reads (FW_READAT, 512 B each) */
#define PXM_CALC_T       8     /* unpack + combine */
#define PXM_WRITE_T      9     /* DNG writes (FW_WRITE, 512 B each) incl. D-cache clean */
#define PXM_CLOSE_T      10    /* final DNG close + free */
#define PXM_READ_N       11    /* FW_READAT calls in strip loop */
#define PXM_WRITE_N      12    /* FW_WRITE calls */
#define PXM_MODE         13    /* bit0 persistent NEF handles, bit1 bird paused, bits 8..15 open-fail index+1 */
#define PXM_READ_HEAD_T  14    /* strip reads of first 16 strips */
#define PXM_READ_TAIL_T  15    /* strip reads of last 16 strips */
#define PXM_STRIPS       16
#define PXM_CNTFRQ       17
#define PXM_BIG_RC       18    /* X14 only (unused from X15): big-read test: bit0 4K ok, bit1 4K match, bit2 32K ok, bit3 32K match, bit31 ran */
#define PXM_BIG_512_T    19    /* 64 KiB as 128 x 512 B */
#define PXM_BIG_4K_T     20    /* 64 KiB as 16 x 4 KiB */
#define PXM_BIG_32K_T    21    /* 64 KiB as 2 x 32 KiB */
#define PXM_BIG_DIFF     22    /* first mismatch index (4K) << 16 | first mismatch index (32K) & 0xFFFF; 0xFFFF = none */
#define PXM_FIND_N       23    /* NEF number found after capture */
#define PXM_POP_T        24    /* live-view progress box painting */
/* X15 */
#define PXM_RD_MODE      28    /* bit0 direct fobj reads used, bit8 self-test ran, bits16..23 self-test: 1 match 2 differ 3 fail */
#define PXM_WR_MODE      29    /* bit0 big writes active at the end, bit1 fell back to 512 B, bits8..15 first big rc */
#define PXM_WR_FIRST     30    /* bytes the first big write reported */
#define PXM_VERIFY       31    /* bit31 ran, bits0..7 checksum mismatch, bits8..15 read-back failed */
#define PXM_SUM_W        32    /* 32..39 checksums of 8 written blocks */
#define PXM_SUM_R        40    /* 40..47 checksums read back after close */
#define PXM_WORDS        48
/* X16 (reuse of the X14 big-read words 18..22, unused since X15) */
#define PXM_SMP          18    /* bit0 CPU1 used, bit1 gave up (timeout), bit2 worker not found, bits8..15 late jobs */
#define PXM_SMP_JOBS     19    /* jobs done on CPU1 */
#define PXM_SMP_WAIT_T   20    /* CPU0 time waiting for CPU1 */
#define PXM_SMP_MAXW_T   21    /* longest single wait */
#define PXM_STRIP_H      22    /* X19: input strip height used (32, or 16 when the 8-shot workspace did not fit) */
#define PXM_HINT         27    /* X19: bit31 = pre-scan used the hint, low bits = hint (word 27 was free) */

#define PXS_DCF_SUFFIX   0xC2528260u /* "NCZ_5" */
#define PXS_DCF_FOLDER   0xC2528268u /* u16 active folder number, e.g. 112 */
#define PXS_DCF_PREFIX   0xC2528568u /* X47: file naming setting 0x0500 (4 B, default "DSC") */

typedef struct {
    u32 strip_off;
    u32 orient;
    u32 black[3];
    u32 wb_num[4];
    u32 wb_den[4];
    u32 wb_ok;
} pxs_nef_info_t;

IMG_FN static u32 pxs_ticks(void)
{
    u32 lo, hi;
    __asm__ volatile ("isb\nmrrc p15, 0, %0, %1, c14" : "=r"(lo), "=r"(hi));
    return (lo >> 4) | (hi << 28);
}

IMG_FN static u16 pxs_rd16(const u8 *p) { return (u16)((u32)p[0] | ((u32)p[1] << 8)); }
IMG_FN static u32 pxs_rd32(const u8 *p) { return (u32)pxs_rd16(p) | ((u32)pxs_rd16(p + 2) << 16); }

IMG_FN static void pxs_wr16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
IMG_FN static void pxs_wr32(u8 *p, u32 v)
{
    p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24);
}

IMG_FN static void pxs_dcache_clean(const void *ptr, u32 len)
{
    u32 a = (u32)ptr & ~31u;
    u32 e = (u32)ptr + len;
    for (; a < e; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
    __asm__ volatile ("dsb sy" ::: "memory");
}

IMG_FN static u32 pxs_fs_read(u32 *f, u8 *dst, u32 off, u32 len)
{
    u32 done = 0u;
    while (done < len) {
        u32 n = len - done;
        if (n > PXS_FS_CHUNK) n = PXS_FS_CHUNK;
        if (FW(readat_fn, FW_READAT)(f, dst + done, off + done, n) != 1) return 0u;
        done += n;
    }
    return 1u;
}

IMG_FN static u32 pxs_fs_write(u32 handle, const u8 *src, u32 len)
{
    pxs_dcache_clean(src, len);
    u32 done = 0u;
    while (done < len) {
        u32 n = len - done;
        if (n > PXS_FS_CHUNK) n = PXS_FS_CHUNK;
        u32 got = 0u;
        FW(write_fn, FW_WRITE)(handle, src + done, n, &got);
        if (got != n) return 0u;
        done += n;
    }
    return 1u;
}

/* X14: one FW_READAT call of any size (big-read test only; normal path stays at 512 B). */
IMG_FN static u32 pxs_fs_read_chunked(u32 *f, u8 *dst, u32 off, u32 len, u32 chunk)
{
    u32 done = 0u;
    while (done < len) {
        u32 n = len - done;
        if (n > chunk) n = chunk;
        if (FW(readat_fn, FW_READAT)(f, dst + done, off + done, n) != 1) return 0u;
        done += n;
    }
    return 1u;
}

IMG_FN static void pxs_dcache_flush_inv(const void *ptr, u32 len)
{
    u32 a = (u32)ptr & ~31u;
    u32 e = (u32)ptr + len;
    for (; a < e; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1" :: "r"(a) : "memory");
    __asm__ volatile ("dsb sy" ::: "memory");
}

IMG_FN static void pxs_dcache_inv(const void *ptr, u32 len)
{
    u32 a = (u32)ptr & ~31u;
    u32 e = (u32)ptr + len;
    for (; a < e; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" :: "r"(a) : "memory");
    __asm__ volatile ("dsb sy" ::: "memory");
}

IMG_FN static void pxs_put_dig(char *p, u32 v, u32 width)
{
    u32 d3 = 0u, d2 = 0u, d1 = 0u;
    while (v >= 1000u) { v -= 1000u; ++d3; }
    while (v >= 100u)  { v -= 100u;  ++d2; }
    while (v >= 10u)   { v -= 10u;   ++d1; }
    if (width == 4u) { p[0] = (char)('0' + d3); p[1] = (char)('0' + d2); p[2] = (char)('0' + d1); p[3] = (char)('0' + v); }
    else             { p[0] = (char)('0' + d2); p[1] = (char)('0' + d1); p[2] = (char)('0' + v); }
}

/* Build "A:\DCIM\112NCZ_5\DSC_3293.NEF" without .rodata literals */
IMG_FN static u32 pxs_dir_prefix(char *p, u32 folder);
IMG_FN static void pxs_nef_path(char *p, u32 folder, u32 num)
{
    u32 n = pxs_dir_prefix(p, folder);
    const volatile char *pf = (const volatile char *)PXS_DCF_PREFIX;   /* X47: file naming setting ("DSC" / "PXS") */
    for (u32 i = 0u; i < 3u; ++i) {
        char ch = pf[i];
        p[n++] = ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_') ? ch : (char)((0x435344u >> (8u * i)) & 0xFFu);
    }
    if (folder & PXS_ALT_NAME) {
        p[n]=p[n-1]; p[n-1]=p[n-2]; p[n-2]=p[n-3]; p[n-3]='_'; ++n;
    } else p[n++] = '_';
    pxs_put_dig(p + n, num, 4u); n += 4u;
    p[n++] = '.'; p[n++] = 'N'; p[n++] = 'E'; p[n++] = 'F';
    p[n] = 0;
}

/* Build "A:\PXS_0001.DNG" without .rodata literals */
/* X44: "A:\\DCIM\\NNNsssss\\" (folder number + DCF suffix) into p; returns the length. */
/* X47: suffix given explicitly (5 chars), e.g. to probe folders of other runs */
IMG_FN static u32 pxs_dir_prefix_s(char *p, u32 folder, const volatile char *suf)
{
    u32 n = 0u;
    p[n++] = (folder & PXS_CARD_B) ? 'B' : 'A'; p[n++] = ':'; p[n++] = '\\';
    p[n++] = 'D'; p[n++] = 'C'; p[n++] = 'I'; p[n++] = 'M'; p[n++] = '\\';
    pxs_put_dig(p + n, folder & 0xFFFFu, 3u); n += 3u;
    for (u32 i = 0u; i < 5u; ++i) {
        char ch = suf[i];
        p[n++] = (ch >= 0x20 && ch <= 0x7E) ? ch : (char)(i < 4u ? (0x5F5A434Eu >> (8u * i)) & 0xFFu : '5');
    }
    p[n++] = '\\';
    return n;
}
IMG_FN static u32 pxs_dir_prefix(char *p, u32 folder)
{
    return pxs_dir_prefix_s(p, folder, (const volatile char *)PXS_DCF_SUFFIX);   /* the camera's current suffix */
}

/* X47 merged output <folder>\\NNNN_MRG.DNG (NNNN = first NEF of the set; root A:\\ if folder 0). code = NNNN | k << 16,
 * k > 0 (name taken): NNNN_MR2 .. NNNN_MR9. Not a DCF name (no 4 digits at the end): the camera's playback skips it. */
IMG_FN static void pxs_dng_path(char *p, u32 code, u32 folder)
{
    u32 n = 0u, k = code >> 16;
    if (folder & 0xffffu) n = pxs_dir_prefix(p, folder);
    else { p[n++] = (folder & PXS_CARD_B) ? 'B' : 'A'; p[n++] = ':'; p[n++] = '\\'; }
    pxs_put_dig(p + n, code & 0xFFFFu, 4u); n += 4u;
    p[n++] = '_'; p[n++] = 'M'; p[n++] = 'R'; p[n++] = k ? (char)('1' + k) : 'G';
    p[n++] = '.'; p[n++] = 'D'; p[n++] = 'N'; p[n++] = 'G';
    p[n] = 0;
}

IMG_FN static void pxs_jpg_path(char *p, u32 num, u32 folder)   /* X27: PXS_xxxx.JPG next to the DNG */
{
    pxs_dng_path(p, num, folder);
    u32 n = 0u;
    while (p[n]) ++n;
    p[n - 3u] = 'J'; p[n - 2u] = 'P'; p[n - 1u] = 'G';
}

IMG_FN static u32 pxs_file_exists(const char *path)
{
    u32 f[16];
    zero_words(f, 16u);
    FW(bind_fn, FW_BIND)(f, path);
    if ((u32)FW(open_fn, FW_OPEN)(f, 0u, 0u) != FS_OPEN_OK) return 0u;
    FW(close_fn, FW_CLOSE)(f);
    return 1u;
}

/* Find highest existing DSC_xxxx.NEF in active folder.
 * Pigeonhole guarantee: any 4 consecutive shots contain an exact multiple of 4,
 * so scanning downward by 4 from 9996 can NEVER step over a 4-shot group! */
IMG_FN static u32 pxs_find_last_nef(u32 folder)
{
    char path[48];
    u32 hi = 0u;
    for (s32 probe = 9996; probe >= 4; probe -= 4) {
        pxs_nef_path(path, folder, (u32)probe);
        if (pxs_file_exists(path)) { hi = (u32)probe; break; }
    }
    /* Walk forward up to +4 to reach the exact last file of the group */
    u32 best = hi;
    for (u32 n = hi + 1u; n <= 9999u && n <= hi + 8u; ++n) {
        pxs_nef_path(path, folder, n);
        if (pxs_file_exists(path)) best = n;
        else break;
    }
    return best;
}

/* X15: fobj-level read without FW_READAT's 0x350-byte bounce buffer. FW_READAT (0x1020B0DE) itself is
 * seek 0x1033A9AE (fobj, off, 0, &out) == 1, then read 0x1033A9A0 (fobj, buf, len, &got) == 0x043A0080 into a
 * static 848-byte buffer. Stock 0x1045689E calls 0x1033A9A0 straight after a D-cache flush; we clean + invalidate
 * the destination lines first (nothing after, as stock). */
#define PXS_FN_FSEEK   0x1033A9AEu
#define PXS_FN_FREAD   0x1033A9A0u
IMG_FN static u32 pxs_read_direct(u32 *f, u8 *dst, u32 off, u32 len)
{
    u32 out = 0u, got = 0u;
    pxs_dcache_flush_inv(dst, len);
    if (((u32 (*)(u32 *, u32, u32, u32 *))(PXS_FN_FSEEK | 1u))(f, off, 0u, &out) != 1u) return 0u;
    if (((u32 (*)(u32 *, u8 *, u32, u32 *))(PXS_FN_FREAD | 1u))(f, dst, len, &got) != FS_OPEN_OK) return 0u;
    return got == len;
}

/* X15: one FW_WRITE call for the whole block (stock 0x1020D066 writes whole files in one call after a D-cache
 * clean). If the FS reports a short write, the rest goes out in 512-byte pieces and *big is cleared for good. */
IMG_FN static u32 pxs_write_block(u32 handle, const u8 *src, u32 len, u32 *big, u32 *ms)
{
    if (!*big) return pxs_fs_write(handle, src, len);
    pxs_dcache_clean(src, len);
    u32 got = 0u;
    u32 r = (u32)FW(write_fn, FW_WRITE)(handle, src, len, &got);
    if (!ms[PXM_WR_FIRST]) { ms[PXM_WR_FIRST] = got | 0x80000000u; ms[PXM_WR_MODE] |= (r & 0xFFu) << 8; }
    if (got == len) return 1u;
    *big = 0u;
    ms[PXM_WR_MODE] |= 2u;
    if (got > len) return 0u;
    return pxs_fs_write(handle, src + got, len - got);
}

/* Order-sensitive 32-bit checksum of a block (written vs. read back). */
IMG_FN static u32 pxs_sum(const u8 *b, u32 len)
{
    const u32 *w = (const u32 *)b;
    u32 s = 0x5A17u;
    for (u32 i = 0u; i < len / 4u; ++i) s = ((s << 1) | (s >> 31)) ^ w[i];
    return s;
}

/* X14: after capture, look upward from the pre-capture last NEF (tolerates number gaps up to 16).
 * Returns the highest existing number found, or 0. ~20 opens instead of X13's ~1700. */
IMG_FN static u32 pxs_find_nef_after(u32 folder, u32 before)
{
    char path[48];
    u32 best = 0u, miss = 0u;
    for (u32 n = before + 1u; n <= 9999u && n <= before + 64u; ++n) {
        pxs_nef_path(path, folder, n);
        if (pxs_file_exists(path)) { best = n; miss = 0u; }
        else if (++miss >= 16u) break;
    }
    return best;
}

/* X19: pre-capture "last NEF" from the number found in the previous run of this power-on: if that file still
 * exists, walk up while files keep coming (gaps up to 16). A gap of 16+ above it can stop the walk short; then
 * the post-capture search (pxs_find_nef_after) finds nothing right above and falls back to the full X13 scan,
 * which is exact - so a wrong starting point costs time, never the wrong files. No hint: full scan. */
IMG_FN static u32 pxs_find_last_hinted(pxs_t *p, u32 folder)
{
    char path[48];
    u32 hint = p->nef_hint;
    if (!hint || p->hint_folder != folder) return pxs_find_last_nef(folder);
    pxs_nef_path(path, folder, hint);
    if (!pxs_file_exists(path)) {
        /* X41 (X40 camera: DCF number 3916 but last NEF 3908 after JPG-only shots -> full scan, 8.3 s): look down
         * from the hint first (<= 200 numbers), the full scan only if nothing is found. */
        u32 n = hint, found = 0u;
        for (u32 k = 0u; k < 200u && n > 1u; ++k) {
            --n;
            pxs_nef_path(path, folder, n);
            if (pxs_file_exists(path)) { found = n; break; }
        }
        if (!found) return pxs_find_last_nef(folder);
        hint = found;
    }
    u32 best = hint, miss = 0u;
    for (u32 n = hint + 1u; n <= 9999u && miss < 16u; ++n) {
        pxs_nef_path(path, folder, n);
        if (pxs_file_exists(path)) { best = n; miss = 0u; } else ++miss;
    }
    p->mstat[PXM_HINT] = hint | 0x80000000u;
    return best;
}

/* Parse TIFF IFD0 -> SubIFD[1] (uncompressed 14-bit RAW strip) + optional MakerNote Black/WB */
IMG_FN static u32 pxs_parse_nef(const char *path, u8 *scan, pxs_nef_info_t *info, u32 read_meta)
{
    u32 f[16];
    zero_words(f, 16u);
    FW(bind_fn, FW_BIND)(f, path);
    if ((u32)FW(open_fn, FW_OPEN)(f, 0u, 0u) != FS_OPEN_OK) return 0u;

    u32 ok = 0u;
    info->strip_off = 0u;
    info->orient = 1u;
    info->black[0] = 1008u; info->black[1] = 1008u; info->black[2] = 1008u;
    info->wb_ok = 0u;

    if (pxs_fs_read(f, scan, 0u, 1024u) && scan[0] == 'I' && scan[1] == 'I' && pxs_rd16(scan + 2) == 42u) {
        u32 ifd0 = pxs_rd32(scan + 4);
        if (ifd0 < 512u && pxs_fs_read(f, scan, ifd0, 1024u)) {
            u32 n0 = pxs_rd16(scan);
            if (n0 > 80u) n0 = 80u;
            u32 sub_off = 0u, sub_cnt = 0u, exif_off = 0u;
            for (u32 i = 0u; i < n0; ++i) {
                const u8 *e = scan + 2u + i * 12u;
                u32 tag = pxs_rd16(e), cnt = pxs_rd32(e + 4), val = pxs_rd32(e + 8);
                if (tag == 0x0112u) info->orient = val & 0xFFFFu;
                else if (tag == 0x014Au) { sub_cnt = cnt; sub_off = val; }
                else if (tag == 0x8769u) exif_off = val;
            }
            /* Read SubIFD pointers (up to 4) and find the 6040x4032 14-bit uncompressed RAW SubIFD */
            u32 subs[4];
            zero_words(subs, 4u);
            if (sub_cnt == 1u) subs[0] = sub_off;
            else if (sub_cnt >= 2u && sub_cnt <= 4u && pxs_fs_read(f, scan, sub_off, 16u)) {
                for (u32 s = 0u; s < sub_cnt; ++s) subs[s] = pxs_rd32(scan + s * 4u);
            }
            for (u32 s = 0u; s < sub_cnt && s < 4u && !ok; ++s) {
                if (!subs[s] || !pxs_fs_read(f, scan, subs[s], 1024u)) continue;
                u32 ns = pxs_rd16(scan);
                if (ns > 80u) ns = 80u;
                u32 w = 0u, h = 0u, bps = 0u, strip = 0u, bytes = 0u;
                for (u32 i = 0u; i < ns; ++i) {
                    const u8 *e = scan + 2u + i * 12u;
                    u32 tag = pxs_rd16(e), val = pxs_rd32(e + 8);
                    if (tag == 0x0100u) w = val;
                    else if (tag == 0x0101u) h = val;
                    else if (tag == 0x0102u) bps = val & 0xFFFFu;
                    else if (tag == 0x0111u) strip = val;
                    else if (tag == 0x0117u) bytes = val;
                }
                if (w == PXS_RAW_W && h == PXS_RAW_H && bps == 14u && bytes == PXS_RAW_BYTES && strip >= 1024u) {
                    info->strip_off = strip;
                    ok = 1u;
                }
            }
            /* Read MakerNote BlackLevel (0x3D) and WB_RBLevels (0x0C) from F00 */
            if (ok && read_meta && exif_off && pxs_fs_read(f, scan, exif_off, 1024u)) {
                u32 ne = pxs_rd16(scan);
                if (ne > 80u) ne = 80u;
                u32 mn_off = 0u;
                for (u32 i = 0u; i < ne; ++i) {
                    const u8 *e = scan + 2u + i * 12u;
                    if (pxs_rd16(e) == 0x927Cu) { mn_off = pxs_rd32(e + 8); break; }
                }
                if (mn_off && pxs_fs_read(f, scan, mn_off, 2048u) && scan[0] == 'N' && scan[1] == 'i') {
                    u32 nm = pxs_rd16(scan + 18u);
                    if (nm > 160u) nm = 160u;
                    u32 blk_off = 0u, wb_off = 0u;
                    for (u32 i = 0u; i < nm; ++i) {
                        const u8 *e = scan + 20u + i * 12u;
                        u32 tag = pxs_rd16(e), val = pxs_rd32(e + 8);
                        if (tag == 0x003Du) blk_off = val;
                        else if (tag == 0x000Cu) wb_off = val;
                    }
                    if (blk_off && pxs_fs_read(f, scan, mn_off + 10u + blk_off, 8u)) {
                        u32 b0 = pxs_rd16(scan), b1 = pxs_rd16(scan + 2), b2 = pxs_rd16(scan + 4), b3 = pxs_rd16(scan + 6);
                        if (b0 <= 2048u && b3 <= 2048u) {
                            info->black[0] = b0;
                            info->black[1] = (b1 + b2) >> 1;
                            info->black[2] = b3;
                        }
                    }
                    if (wb_off && pxs_fs_read(f, scan, mn_off + 10u + wb_off, 32u)) {
                        u32 valid = 1u;
                        for (u32 c = 0u; c < 4u; ++c) {
                            info->wb_num[c] = pxs_rd32(scan + c * 8u);
                            info->wb_den[c] = pxs_rd32(scan + c * 8u + 4u);
                            if (!info->wb_num[c] || !info->wb_den[c]) valid = 0u;
                        }
                        info->wb_ok = valid;
                    }
                }
            }
        }
    }

    FW(close_fn, FW_CLOSE)(f);
    return ok;
}

/* Unpack 1 row of Nikon 14-bit uncompressed RAW (6040 pixels from 10570 bytes).
 * X16: 16 pixels from 7 aligned words (rows start on 16-byte multiples; 28-byte groups stay word aligned),
 * the last 8 pixels (6032..6039) bytewise. Checked against the byte version offline (random rows).
 * X18: PXS_UNPACK_BODY(OP) with OP "=" (store) or "+=" (accumulate a second frame of the same position). */
#define PXS_UNPACK_BODY(OP)                                                                     \
    const u32 *w = (const u32 *)src;                                                            \
    for (u32 g = 0u; g < PXS_RAW_W / 16u; ++g, w += 7, dst += 16) {                             \
        u32 w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3], w4 = w[4], w5 = w[5], w6 = w[6];        \
        dst[0]  OP (u16)(w0 & 0x3FFFu);                                                         \
        dst[1]  OP (u16)((w0 >> 14) & 0x3FFFu);                                                 \
        dst[2]  OP (u16)(((w0 >> 28) | (w1 << 4)) & 0x3FFFu);                                   \
        dst[3]  OP (u16)((w1 >> 10) & 0x3FFFu);                                                 \
        dst[4]  OP (u16)(((w1 >> 24) | (w2 << 8)) & 0x3FFFu);                                   \
        dst[5]  OP (u16)((w2 >> 6) & 0x3FFFu);                                                  \
        dst[6]  OP (u16)(((w2 >> 20) | (w3 << 12)) & 0x3FFFu);                                  \
        dst[7]  OP (u16)((w3 >> 2) & 0x3FFFu);                                                  \
        dst[8]  OP (u16)((w3 >> 16) & 0x3FFFu);                                                 \
        dst[9]  OP (u16)(((w3 >> 30) | (w4 << 2)) & 0x3FFFu);                                   \
        dst[10] OP (u16)((w4 >> 12) & 0x3FFFu);                                                 \
        dst[11] OP (u16)(((w4 >> 26) | (w5 << 6)) & 0x3FFFu);                                   \
        dst[12] OP (u16)((w5 >> 8) & 0x3FFFu);                                                  \
        dst[13] OP (u16)(((w5 >> 22) | (w6 << 10)) & 0x3FFFu);                                  \
        dst[14] OP (u16)((w6 >> 4) & 0x3FFFu);                                                  \
        dst[15] OP (u16)((w6 >> 18) & 0x3FFFu);                                                 \
    }                                                                                           \
    src += (PXS_RAW_W / 16u) * 28u;                                                             \
    for (u32 x = (PXS_RAW_W / 16u) * 16u; x < PXS_RAW_W; x += 4u, src += 7u, dst += 4u) {       \
        dst[0] OP (u16)(((u32)src[0] | ((u32)src[1] << 8)) & 0x3FFFu);                          \
        dst[1] OP (u16)((((u32)src[1] >> 6) | ((u32)src[2] << 2) | ((u32)src[3] << 10)) & 0x3FFFu); \
        dst[2] OP (u16)((((u32)src[3] >> 4) | ((u32)src[4] << 4) | ((u32)src[5] << 12)) & 0x3FFFu); \
        dst[3] OP (u16)(((u32)src[5] >> 2) | ((u32)src[6] << 6));                               \
    }

IMG_FN static void pxs_unpack_row(u16 *dst, const u8 *src) { PXS_UNPACK_BODY(=) }
IMG_FN static void pxs_unpack_row_add(u16 *dst, const u8 *src) { PXS_UNPACK_BODY(+=) }

/* Build spec-compliant 4096-byte 16-bit LinearRaw DNG header (22 IFD0 tags in ascending order) */
/* X28: any size; zero_black = data already black-subtracted (high-res drizzle): BlackLevel 0, WhiteLevel
 * 16383 - black. */
IMG_FN static void pxs_build_dng_header_ex(u8 *hdr, const pxs_nef_info_t *info, u32 mul, u32 ow, u32 oh, u32 zero_black)
{
    zero_words((u32 *)hdr, PXS_DNG_HDR_SZ / 4u);
    hdr[0] = 'I'; hdr[1] = 'I';
    pxs_wr16(hdr + 2, 42u);
    pxs_wr32(hdr + 4, 8u);   /* IFD0 at offset 8 */

    u32 n_tags = 22u;
    pxs_wr16(hdr + 8, n_tags);
    u32 epos = 10u;
    u32 dpos = 10u + n_tags * 12u + 4u; /* data pool after next-IFD pointer (0) */

    /* Helper macro-like inline writes */
#define PXS_TAG(t, ty, cnt, val) do { \
    pxs_wr16(hdr + epos, (t)); pxs_wr16(hdr + epos + 2, (ty)); \
    pxs_wr32(hdr + epos + 4, (cnt)); pxs_wr32(hdr + epos + 8, (val)); \
    epos += 12u; } while (0)

    PXS_TAG(0x00FEu, 4u, 1u, 0u);                                    /* NewSubfileType = 0 */
    PXS_TAG(0x0100u, 4u, 1u, ow);                                    /* ImageWidth (6016 for 4/8 shots) */
    PXS_TAG(0x0101u, 4u, 1u, oh);                                    /* ImageLength */

    /* BitsPerSample = {16, 16, 16} */
    u32 bps_off = dpos;
    pxs_wr16(hdr + dpos, 16u); pxs_wr16(hdr + dpos + 2, 16u); pxs_wr16(hdr + dpos + 4, 16u);
    dpos += 8u;
    PXS_TAG(0x0102u, 3u, 3u, bps_off);

    PXS_TAG(0x0103u, 3u, 1u, 1u);                                    /* Compression = Uncompressed */
    PXS_TAG(0x0106u, 3u, 1u, 34892u);                                /* Photometric = LinearRaw */

    /* Make = "NIKON CORPORATION\0" (18 bytes) */
    u32 make_off = dpos;
    hdr[dpos++]='N'; hdr[dpos++]='I'; hdr[dpos++]='K'; hdr[dpos++]='O'; hdr[dpos++]='N'; hdr[dpos++]=' ';
    hdr[dpos++]='C'; hdr[dpos++]='O'; hdr[dpos++]='R'; hdr[dpos++]='P'; hdr[dpos++]='O'; hdr[dpos++]='R';
    hdr[dpos++]='A'; hdr[dpos++]='T'; hdr[dpos++]='I'; hdr[dpos++]='O'; hdr[dpos++]='N'; hdr[dpos++]=0;
    dpos = (dpos + 3u) & ~3u;
    PXS_TAG(0x010Fu, 2u, 18u, make_off);

    /* Model = "NIKON Z 5\0" (10 bytes) */
    u32 mod_off = dpos;
    hdr[dpos++]='N'; hdr[dpos++]='I'; hdr[dpos++]='K'; hdr[dpos++]='O'; hdr[dpos++]='N'; hdr[dpos++]=' ';
    hdr[dpos++]='Z'; hdr[dpos++]=' '; hdr[dpos++]='5'; hdr[dpos++]=0;
    dpos = (dpos + 3u) & ~3u;
    PXS_TAG(0x0110u, 2u, 10u, mod_off);

    PXS_TAG(0x0111u, 4u, 1u, PXS_DNG_HDR_SZ);                        /* StripOffsets = 4096 */
    PXS_TAG(0x0112u, 3u, 1u, (info->orient >= 1u && info->orient <= 8u) ? info->orient : 1u);
    PXS_TAG(0x0115u, 3u, 1u, 3u);                                    /* SamplesPerPixel = 3 */
    PXS_TAG(0x0116u, 4u, 1u, oh);                                    /* RowsPerStrip */
    PXS_TAG(0x0117u, 4u, 1u, ow * oh * 6u);                          /* StripByteCounts */
    PXS_TAG(0x011Cu, 3u, 1u, 1u);                                    /* PlanarConfiguration = Chunky */

    PXS_TAG(0xC612u, 1u, 4u, 0x00000401u);                           /* DNGVersion = 1.4.0.0 */
    PXS_TAG(0xC613u, 1u, 4u, 0x00000401u);                           /* DNGBackwardVersion = 1.4.0.0 */
    PXS_TAG(0xC614u, 2u, 10u, mod_off);                              /* UniqueCameraModel */

    /* BlackLevel (3 LONGs) */
    u32 blk_off = dpos;
    pxs_wr32(hdr + dpos, zero_black ? 0u : info->black[0] * mul);
    pxs_wr32(hdr + dpos + 4, zero_black ? 0u : info->black[1] * mul);
    pxs_wr32(hdr + dpos + 8, zero_black ? 0u : info->black[2] * mul);
    dpos += 12u;
    PXS_TAG(0xC61Au, 4u, 3u, blk_off);

    /* WhiteLevel (3 LONGs = 16383) */
    u32 wl_off = dpos;
    {
        u32 wl = zero_black ? 16383u - info->black[1] : 16383u * mul;
        pxs_wr32(hdr + dpos, wl); pxs_wr32(hdr + dpos + 4, wl); pxs_wr32(hdr + dpos + 8, wl);
    }
    dpos += 12u;
    PXS_TAG(0xC61Du, 4u, 3u, wl_off);

    /* ColorMatrix1 (Nikon Z 5 D65, 9 SRATIONALs / 10000) */
    u32 cm_off = dpos;
    s32 cm[9];
    cm[0] =  8092; cm[1] = -2673; cm[2] =  -647;
    cm[3] = -4789; cm[4] = 12770; cm[5] =  2236;
    cm[6] =  -637; cm[7] =  1326; cm[8] =  6164;
    for (u32 i = 0u; i < 9u; ++i) {
        pxs_wr32(hdr + dpos, (u32)cm[i]);
        pxs_wr32(hdr + dpos + 4, 10000u);
        dpos += 8u;
    }
    PXS_TAG(0xC621u, 10u, 9u, cm_off);

    /* AsShotNeutral (3 RATIONALs: inverse of WB_RBLevels {R, B, G1, G2}) */
    u32 asn_off = dpos;
    if (info->wb_ok) {
        /* Neutral = {1/R, 1/G, 1/B} = {den[0]/num[0], den[2]/num[2], den[1]/num[1]} */
        pxs_wr32(hdr + dpos +  0, info->wb_den[0]); pxs_wr32(hdr + dpos +  4, info->wb_num[0]);
        pxs_wr32(hdr + dpos +  8, info->wb_den[2]); pxs_wr32(hdr + dpos + 12, info->wb_num[2]);
        pxs_wr32(hdr + dpos + 16, info->wb_den[1]); pxs_wr32(hdr + dpos + 20, info->wb_num[1]);
    } else {
        pxs_wr32(hdr + dpos +  0, 500u);  pxs_wr32(hdr + dpos +  4, 1000u);
        pxs_wr32(hdr + dpos +  8, 1000u); pxs_wr32(hdr + dpos + 12, 1000u);
        pxs_wr32(hdr + dpos + 16, 650u);  pxs_wr32(hdr + dpos + 20, 1000u);
    }
    dpos += 24u;
    PXS_TAG(0xC628u, 5u, 3u, asn_off);

    PXS_TAG(0xC65Au, 3u, 1u, 21u);                                   /* CalibrationIlluminant1 = D65 */
#undef PXS_TAG
}

IMG_FN static void pxs_build_dng_header(u8 *hdr, const pxs_nef_info_t *info, u32 mul)   /* X18: mul = frames summed */
{
    pxs_build_dng_header_ex(hdr, info, mul, PXS_OUT_W, PXS_OUT_H, 0u);
}

/* X16: one job = npairs output row pairs of the current strip, computed into out (pair q at out + q * 72,192 B).
 * Runs on CPU0, or on CPU1 through the bird engine's SMP worker (job op 9 = call a0(a1)); CPU1 cleans its own
 * output lines before it reports done, so the card DMA sees them. No globals (callable from either core). */
typedef struct {
    const u8 *in[4];
    const u8 *in2[4];         /* X18: second frame of the same position (8 shots) or 0 */
    u16 *rb[4];
    u8 *out;
    u32 row0, npairs, ybase, clean;
} pxs_job_t;

IMG_FN static void pxs_do_pairs(const pxs_job_t *j)
{
    for (u32 q = 0u; q < j->npairs; ++q) {
        u16 *dst = (u16 *)(j->out + q * (PXS_OUT_W * 12u));
        for (u32 r = 0u; r < 2u; ++r) {
            u32 row_i = j->row0 + 2u * q + r;
            for (u32 k = 0u; k < 4u; ++k) {
                pxs_unpack_row(j->rb[k], j->in[k] + row_i * PXS_ROW_BYTES);
                if (j->in2[k]) pxs_unpack_row_add(j->rb[k], j->in2[k] + row_i * PXS_ROW_BYTES);   /* X18: sum */
            }
            const u16 *r0 = j->rb[0];
            const u16 *r1 = j->rb[1];
            const u16 *r2 = j->rb[2];
            const u16 *r3 = j->rb[3];
            if (((j->ybase + row_i) & 1u) == 0u) {
                for (u32 x = PXS_CROP_X; x < PXS_CROP_X + PXS_OUT_W; x += 2u) {
                    dst[0] = r0[x];
                    dst[1] = (u16)(((u32)r1[x - 1u] + (u32)r3[x] + 1u) >> 1);
                    dst[2] = r2[x - 1u];
                    dst[3] = r1[x];
                    dst[4] = (u16)(((u32)r0[x + 1u] + (u32)r2[x] + 1u) >> 1);
                    dst[5] = r3[x + 1u];
                    dst += 6;
                }
            } else {
                for (u32 x = PXS_CROP_X; x < PXS_CROP_X + PXS_OUT_W; x += 2u) {
                    dst[0] = r3[x];
                    dst[1] = (u16)(((u32)r2[x - 1u] + (u32)r0[x] + 1u) >> 1);
                    dst[2] = r1[x - 1u];
                    dst[3] = r2[x];
                    dst[4] = (u16)(((u32)r3[x + 1u] + (u32)r1[x] + 1u) >> 1);
                    dst[5] = r0[x + 1u];
                    dst += 6;
                }
            }
        }
    }
    if (j->clean) pxs_dcache_clean(j->out, j->npairs * (PXS_OUT_W * 12u));
}

/* CPU1 entry (bird worker op 9 calls a0(a1, a2, a3, a4)). */
IMG_FN static void pxs_bench_cpu1(u32 job);
IMG_FN static void pxs_hr_tiles_job(u32 job);   /* X35: pxs_hires.inc */
IMG_FN static void pxs_hr_corr_job(u32 job);
IMG_FN static void pxs_job_entry(u32 job, u32 a2, u32 a3, u32 a4)
{
    (void)a2; (void)a3; (void)a4;
    u32 magic = *(volatile u32 *)job;
    if (magic == 0xBE4C0001u) { pxs_bench_cpu1(job); return; }   /* X34 benchmark job */
    if (magic == 0x5054494Cu) { pxs_hr_tiles_job(job); return; } /* X35 'PTIL' drizzle tiles */
    if (magic == 0x50434F52u) { pxs_hr_corr_job(job); return; }  /* X35 'PCOR' green plane correlation */
    pxs_do_pairs((const pxs_job_t *)job);
}

/* bird_ctrl SMP words (offsets checked by _Static_assert in bird_engine.c, build_c60_module.py X16 patch) */
#define PXS_SMP_ACTIVE  0x94u
#define PXS_SMP_BUSY    0x98u
#define PXS_JOB_SEQ     0xA0u
#define PXS_DONE_SEQ    0xA4u
#define PXS_JOB_OP      0xA8u
#define PXS_JOB_A0      0xACu
#define PXS_JOB_A1      0xB0u
#define PXS_JOB_CALL    9u

/* Stream-merge 4 (or X18: 8 = each position twice, summed) uncompressed 14-bit NEFs (first_num..) -> A:\PXS_xxxx.DNG.
 * X14: profiled (pxs_t.mstat), NEF handles kept open for the whole merge when the FS allows it
 * (falls back to X13's open/read/close per strip if any of the 4 opens fails).
 * Returns 0 on success, or error code 0x41..0x4A on failure. */
/* X27: in-camera JPEG (pxs_jpeg.inc) into A:\PXS_xxxx.JPG; X29: streamed from the merge rows. */
#define PXJ_FN __attribute__((section(".z5img.cm"), noinline, used,                               optimize("no-tree-loop-distribute-patterns", "no-jump-tables", "no-tree-switch-conversion")))
#include "pxs_jpeg.inc"
#define PXS_JPG_OUT_CAP  (256u * 1024u)
/* X29: streaming JPEG writer: rows come straight from the merge (no DNG read-back). */
#define PXS_JW_MEM(w) (((sizeof(pxj_t) + 63u) & ~63u) + 3u * 21u * (((w) + 15u) & ~15u) + PXS_JPG_OUT_CAP + 192u)   /* X43: + ring rows */
typedef struct {
    pxj_t *j;
    u32 f[16];
    u32 big, total, rc, open, t_ticks;
} pxs_jw_t;

IMG_FN static u32 pxs_jw_open(pxs_jw_t *jw, u8 *mem, u32 num, u32 folder, u32 w, u32 h, const pxs_nef_info_t *info,
                              u32 mul, u32 zero_black, u32 *ms)
{
    u32 t0 = pxs_ticks();
    const u32 wp = (w + 15u) & ~15u;
    pxj_t *j = (pxj_t *)mem;
    u8 *q = mem + ((sizeof(pxj_t) + 63u) & ~63u);
    u8 *yb = q; q += 21u * wp;                  /* X43: 16 band rows + 5 ring rows */
    u8 *cb = q; q += 21u * wp;
    u8 *cr = q; q += 21u * wp;
    u8 *out = (u8 *)(((u32)q + 63u) & ~63u);
    u32 black[3], nn[3], nd[3];
    for (u32 k = 0u; k < 3u; ++k) black[k] = zero_black ? 0u : info->black[k] * mul;
    const u32 white = zero_black ? 16383u - info->black[1] : 16383u * mul;
    if (info->wb_ok) {   /* AsShotNeutral as in the DNG header: R = den0/num0, G = den2/num2, B = den1/num1 */
        nn[0] = info->wb_den[0]; nd[0] = info->wb_num[0];
        nn[1] = info->wb_den[2]; nd[1] = info->wb_num[2];
        nn[2] = info->wb_den[1]; nd[2] = info->wb_num[1];
    } else {
        nn[0] = 500u; nd[0] = 1000u; nn[1] = 1000u; nd[1] = 1000u; nn[2] = 650u; nd[2] = 1000u;
    }
    pxj_setup(j, w, h, black, white, nn, nd, yb, cb, cr, out, PXS_JPG_OUT_CAP);
    jw->j = j; jw->big = 1u; jw->total = 0u; jw->rc = 0u; jw->open = 0u;
    char jpath[48];
    pxs_jpg_path(jpath, num, folder);
    zero_words(jw->f, 16u);
    FW(bind_fn, FW_BIND)(jw->f, jpath);
    if ((u32)FW(open_fn, FW_OPEN)(jw->f, 0x301u, 0u) != FS_OPEN_OK) { jw->rc = 0x62u; return jw->rc; }
    jw->open = 1u;
    pxj_header(j, (info->orient >= 1u && info->orient <= 8u) ? info->orient : 1u);
    jw->t_ticks = pxs_ticks() - t0;
    (void)ms;
    return 0u;
}

IMG_FN static void pxs_jw_flush(pxs_jw_t *jw, u32 *ms)
{
    pxj_t *j = jw->j;
    if (!j->n || jw->rc) { j->n = 0u; return; }
    if (!pxs_write_block(jw->f[2], j->out, j->n, &jw->big, ms)) jw->rc = 0x64u;
    jw->total += j->n;
    j->n = 0u;
}

/* n rows of camera RGB (u16 x 3), stride in u16. */
IMG_FN static void pxs_jw_rows(pxs_jw_t *jw, const u16 *rows, u32 n, u32 stride, u32 *ms)
{
    if (!jw->open || jw->rc) return;
    u32 t0 = pxs_ticks();
    pxj_t *j = jw->j;
    for (u32 y = 0u; y < n; ++y) {
        pxj_row(j, rows + y * stride);
        if (j->rows_in == 16u) {
            while (!pxj_encode(j)) pxs_jw_flush(jw, ms);
            if (j->n >= PXS_JPG_OUT_CAP / 2u) pxs_jw_flush(jw, ms);
        }
    }
    jw->t_ticks += pxs_ticks() - t0;
}

IMG_FN static u32 pxs_jw_close(pxs_jw_t *jw, u32 *ms)
{
    if (!jw->open) return jw->rc ? jw->rc : 0x62u;
    u32 t0 = pxs_ticks();
    pxj_t *j = jw->j;
    if (!jw->rc) {                               /* X43: the last row is still in the sharpening ring */
        while (pxj_flush_step(j))
            if (j->rows_in == 16u) while (!pxj_encode(j)) pxs_jw_flush(jw, ms);
    }
    if (!jw->rc && j->rows_in) {
        pxj_pad(j);
        while (!pxj_encode(j)) pxs_jw_flush(jw, ms);
    }
    if (!jw->rc) { pxj_finish(j); pxs_jw_flush(jw, ms); }
    FW(close_fn, FW_CLOSE)(jw->f);
    jw->open = 0u;
    jw->t_ticks += pxs_ticks() - t0;
    return jw->rc;
}

/* X29: next free number: neither PXS_n.DNG nor PXS_n.JPG exists. */
IMG_FN static u32 pxs_find_next_num(u32 folder, u32 first)
{
    char path[48];
    for (u32 k = 0u; k <= 8u; ++k) {
        u32 code = (first & 0xFFFFu) | (k << 16);
        pxs_dng_path(path, code, folder);
        if (pxs_file_exists(path)) continue;
        pxs_jpg_path(path, code, folder);
        if (!pxs_file_exists(path)) return code;
    }
    return 0u;
}

#include "pxs_hires.inc"   /* X28: 16 / 24-shot high-res merge */

IMG_FN static u32 pxs_merge_4shot(cm_t *c, pxs_t *p, u32 folder, u32 first_num, u32 nshots)
{
    const u32 rep = nshots == 8u ? 2u : 1u;                 /* X18: frames per position */
    const u32 nf = 4u * rep;
    u32 strip_h = PXS_STRIP_H;                              /* X19: 32 rows for 8 shots too if 8 x 338 KB fits */
    u32 *ms = p->mstat;
    u32 t0 = pxs_ticks(), t;
    u32 cntfrq;
    __asm__ volatile ("mrc p15, 0, %0, c14, c0, 0" : "=r"(cntfrq));
    ms[PXM_MAGIC] = 0x314D5850u;   /* 'PXM1' */
    ms[PXM_CNTFRQ] = cntfrq;

    /* 1. Allocate single workspace BEFORE opening any file (~1.45 MB) */
    u32 sz_in         = strip_h * PXS_ROW_BYTES;         /* 338,432 B per frame; 169,216 B in the 8-shot fallback */
    const u32 sz_row  = PXS_RAW_W * 2u;                  /* 12,080 B per unpacked row */
    const u32 sz_out2 = PXS_OUT_W * 6u * 2u;             /* 72,192 B (2 output rows) */
    const u32 sz_blk  = 4u * sz_out2;                    /* X15: 288,768 B = 8 output rows per write call */
    const u32 want_dng = p->merge_on & 1u, want_jpg = (p->merge_on & 2u) ? 1u : 0u;   /* X29: output choice */
    const u32 jw_sz = want_jpg ? PXS_JW_MEM(PXS_OUT_W) + 128u : 0u;
    const u32 ws_fix  = 8u * sz_row + sz_blk + PXS_DNG_HDR_SZ + 8192u + 128u + jw_sz;   /* X16: 8 row buffers; X18 8 KiB scratch */
    u8 *ws = (u8 *)FW(alloc_fn, FW_ALLOC)(nf * sz_in + ws_fix, 0);
    if (!ws && rep == 2u) {                                  /* X19: fall back to X18's 16-row strips */
        strip_h = PXS_STRIP_H >> 1;
        sz_in = strip_h * PXS_ROW_BYTES;
        ws = (u8 *)FW(alloc_fn, FW_ALLOC)(nf * sz_in + ws_fix, 0);
    }
    if (!ws) return 0x41u;
    ms[PXM_STRIP_H] = strip_h;

    u8 *in_buf[8];
    u16 *row_u16[4];
    u8 *base = (u8 *)(((u32)ws + 63u) & ~63u);          /* X15: card buffers on 64-byte cache lines */
    u32 off = 0u;
    for (u32 k = 0u; k < nf; ++k) { in_buf[k] = base + off; off += sz_in; }   /* 338,432 = 64 * 5288; 169,216 = 64 * 2644 */
    u8 *outb = base + off; off += sz_blk;                                      /* 288,768 = 64 * 4512 */
    u8 *hdr  = base + off; off += PXS_DNG_HDR_SZ;
    for (u32 k = 0u; k < 4u; ++k) { row_u16[k] = (u16 *)(base + off); off += sz_row; }
    u16 *row1_u16[4];                                                          /* X16: CPU1's row buffers */
    for (u32 k = 0u; k < 4u; ++k) { row1_u16[k] = (u16 *)(base + off); off += sz_row; }
    u8 *scan = base + off;
    u8 *jwmem = (u8 *)(((u32)scan + 8192u + 63u) & ~63u);   /* X29: JPEG writer (jw_sz) after the 8 KiB scratch */
    pxs_jw_t jw;
    jw.open = 0u; jw.rc = 0u; jw.total = 0u; jw.t_ticks = 0u;

    /* 2. Parse all NEFs (retry up to 4x in case card flush is finishing). X18: paths and infos live in the
     * workspace scratch (scan + 4096 ..), not on the task stack. */
    char (*npath)[48] = (char (*)[48])(scan + 4096u);
    pxs_nef_info_t *info = (pxs_nef_info_t *)(scan + 4096u + 512u);
    for (u32 k = 0u; k < nf; ++k) {
        pxs_nef_path(npath[k], folder, first_num + k);
        u32 ok = 0u;
        for (u32 tr = 0u; tr < 4u && !ok; ++tr) {
            if (tr) pxs_sleep(500u);
            ok = pxs_parse_nef(npath[k], scan, &info[k], k == 0u ? 1u : 0u);
        }
        if (!ok) { FW(free_fn, FW_FREE)(ws); return k < 4u ? 0x42u + k : 0x4Cu + (k - 4u); }
    }

    /* 3. Pick an unused number (X29: neither .DNG nor .JPG), write the 4096-byte Linear DNG header (DNG chosen)
     *    and open the JPEG (JPG chosen). */
    u32 dng_num = pxs_find_next_num(p->out_folder, first_num);
    if (!dng_num) { FW(free_fn, FW_FREE)(ws); return 0x46u; }
    char dpath[48];
    pxs_dng_path(dpath, dng_num, p->out_folder);
    pxs_build_dng_header(hdr, &info[0], rep);

    u32 fdng[16];
    zero_words(fdng, 16u);
    u32 big = 1u;
    if (want_dng) {
        FW(bind_fn, FW_BIND)(fdng, dpath);
        if ((u32)FW(open_fn, FW_OPEN)(fdng, 0x301u, 0u) != FS_OPEN_OK) { /* 0x301 = create/truncate (m2_files.c) */
            FW(free_fn, FW_FREE)(ws);
            return 0x47u;
        }
        if (!pxs_write_block(fdng[2], hdr, PXS_DNG_HDR_SZ, &big, ms)) {
            FW(close_fn, FW_CLOSE)(fdng);
            FW(free_fn, FW_FREE)(ws);
            return 0x48u;
        }
    }
    p->jpg_rc = 0xFFu; p->jpg_bytes = 0u; p->jpg_ms = 0u; p->jpg_num = 0u;
    if (want_jpg && pxs_jw_open(&jw, jwmem, dng_num, p->out_folder, PXS_OUT_W, PXS_OUT_H, &info[0], rep, 0u, ms)) {
        if (want_dng) FW(close_fn, FW_CLOSE)(fdng);
        FW(free_fn, FW_FREE)(ws);
        p->jpg_rc = jw.rc;
        return jw.rc;
    }

    /* 3b. X14: try to keep all NEFs open (5 or 9 files open with the DNG). */
    u32 (*fnef)[16] = (u32 (*)[16])(((u32)scan + 2048u) & ~31u);   /* 8 x 64 B in the workspace, not the task stack */
    u32 persist = 1u;
    for (u32 k = 0u; k < nf; ++k) {
        zero_words(fnef[k], 16u);
        FW(bind_fn, FW_BIND)(fnef[k], npath[k]);
        if ((u32)FW(open_fn, FW_OPEN)(fnef[k], 0u, 0u) != FS_OPEN_OK) {
            for (u32 j = 0u; j < k; ++j) FW(close_fn, FW_CLOSE)(fnef[j]);
            ms[PXM_MODE] |= (k + 1u) << 8;
            persist = 0u;
            break;
        }
    }
    if (persist) ms[PXM_MODE] |= 1u;

    /* 3c. X15: direct-read self-test: the same 64 KiB of NEF #1 through FW_READAT (512 B) and in one direct
     * read; direct reads are used only when both agree byte for byte. */
    u32 direct = 0u;
    if (persist) {
        u32 toff = info[0].strip_off + 2000u * PXS_ROW_BYTES;
        u32 r1 = pxs_fs_read(fnef[0], in_buf[0], toff, 65536u);
        for (u32 i = 0u; i < 65536u / 4u; ++i) ((u32 *)in_buf[1])[i] = 0x5A5A5A5Au;
        u32 r2 = pxs_read_direct(fnef[0], in_buf[1], toff, 65536u);
        u32 res = 3u;
        if (r1 && r2) {
            res = 1u;
            for (u32 i = 0u; i < 65536u / 4u; ++i)
                if (((const u32 *)in_buf[0])[i] != ((const u32 *)in_buf[1])[i]) { res = 2u; break; }
        }
        ms[PXM_RD_MODE] = 0x100u | (res << 16);
        if (res == 1u) { direct = 1u; ms[PXM_RD_MODE] |= 1u; }
    }
    /* 3d. X16: second core through the bird engine's SMP worker (paused CNN leaves it idle). */
    u32 smp = (p->w_active && BTP(c) && BTP(c)->pxs_job_fn) ? 1u : 0u;   /* X34: own CPU1 worker (bird removed) */
    if (smp) p->w_busy = 1u;
    if (!smp) ms[PXM_SMP] |= 4u;
    u32 smp_pending = 0u, smp_seq = 0u;
    pxs_job_t *job1 = (pxs_job_t *)(((u32)scan + 2560u) & ~63u);   /* in the workspace, 64-byte line of its own */
    pxs_job_t job0;
    t = pxs_ticks(); ms[PXM_PREP_T] = t - t0; t0 = t;
    pxs_pop_update(c, 0u, 0u);
    u32 pop_ms = *(volatile u32 *)CM_MS_CLOCK;

    /* 4. Stream-merge 32 rows at a time */
    u32 rc = 0u;
    u32 strips = 0u;
    const u32 n_strips = strip_h == 16u ? 251u : 126u;      /* ceil(4016 / strip_h), no divide */
    for (u32 sy = 0u; sy < PXS_OUT_H; sy += strip_h) {
        if (p->cancel) { rc = 0x4Au; break; }
        u32 h = PXS_OUT_H - sy;
        if (h > strip_h) h = strip_h;
        u32 strip_bytes = h * PXS_ROW_BYTES;
        u32 rd_strip = 0u;

        for (u32 k = 0u; k < nf; ++k) {
            u32 raw_y0 = PXS_CROP_Y + sy + ((k & 3u) >= 2u ? 1u : 0u);
            u32 raw_off = info[k].strip_off + raw_y0 * PXS_ROW_BYTES;
            if (!persist) {
                t0 = pxs_ticks();
                zero_words(fnef[0], 16u);
                FW(bind_fn, FW_BIND)(fnef[0], npath[k]);
                u32 orc = (u32)FW(open_fn, FW_OPEN)(fnef[0], 0u, 0u);
                ms[PXM_OPEN_T] += pxs_ticks() - t0;
                if (orc != FS_OPEN_OK) { rc = 0x49u; break; }
            }
            t0 = pxs_ticks();
            u32 rok;
            if (direct) {
                rok = pxs_read_direct(fnef[k], in_buf[k], raw_off, strip_bytes);
                ms[PXM_READ_N] += 1u;
                if (!rok) {                                     /* X15: give up on direct reads, redo this one */
                    direct = 0u;
                    ms[PXM_RD_MODE] &= ~1u;
                    ms[PXM_RD_MODE] |= 0x200u;
                    rok = pxs_fs_read(fnef[k], in_buf[k], raw_off, strip_bytes);
                    ms[PXM_READ_N] += (strip_bytes + PXS_FS_CHUNK - 1u) / PXS_FS_CHUNK;
                }
            } else {
                rok = pxs_fs_read(persist ? fnef[k] : fnef[0], in_buf[k], raw_off, strip_bytes);
                ms[PXM_READ_N] += (strip_bytes + PXS_FS_CHUNK - 1u) / PXS_FS_CHUNK;
            }
            t = pxs_ticks(); rd_strip += t - t0;
            if (!persist) {
                t0 = pxs_ticks();
                FW(close_fn, FW_CLOSE)(fnef[0]);
                ms[PXM_OPEN_T] += pxs_ticks() - t0;
            }
            if (!rok) { rc = 0x49u; break; }
        }
        ms[PXM_READ_T] += rd_strip;
        if (strips < 16u) ms[PXM_READ_HEAD_T] += rd_strip;
        if (strips + 16u >= n_strips) ms[PXM_READ_TAIL_T] += rd_strip;
        if (rc) break;

        for (u32 dy0 = 0u; dy0 < h; dy0 += 8u) {
            t0 = pxs_ticks();
            u32 npairs = (h - dy0) >= 8u ? 4u : ((h - dy0) >> 1);
            u32 dy = dy0 + 2u * (npairs - 1u);                      /* last pair of this block (as X15) */
            for (u32 k = 0u; k < 4u; ++k) {
                job0.in[k] = in_buf[k]; job0.rb[k] = row_u16[k]; job0.in2[k] = rep == 2u ? in_buf[k + 4u] : 0;
            }
            job0.out = outb; job0.row0 = dy0; job0.ybase = PXS_CROP_Y + sy; job0.clean = 0u;
            u32 cpu1 = 0u;
            if (smp && npairs == 4u) {
                for (u32 k = 0u; k < 4u; ++k) {
                    job1->in[k] = in_buf[k]; job1->rb[k] = row1_u16[k]; job1->in2[k] = rep == 2u ? in_buf[k + 4u] : 0;
                }
                job1->out = outb + 2u * sz_out2; job1->row0 = dy0 + 4u; job1->npairs = 2u;
                job1->ybase = PXS_CROP_Y + sy; job1->clean = 1u;
                smp_seq = pxs_smp_post(p, BTP(c)->pxs_job_fn, (u32)job1);
                smp_pending = 1u;
                cpu1 = 1u;
                job0.npairs = 2u;
            } else {
                job0.npairs = npairs;
            }
            pxs_do_pairs(&job0);
            if (cpu1) {
                u32 w0 = pxs_ticks(), m0 = *(volatile u32 *)CM_MS_CLOCK;
                /* Spin (CPU1 jobs take ~10 ms); after 500 ms count it late and stop giving CPU1 work, but keep
                 * waiting: its half must land before this block is written or the buffer reused. */
                while (p->w_done != smp_seq) {
                    u32 el = *(volatile u32 *)CM_MS_CLOCK - m0;
                    if (el > 500u && smp) { smp = 0u; ms[PXM_SMP] |= 2u; ms[PXM_SMP] += 0x100u; }
                    if (el > 5000u) break;
                    if (el > 500u) pxs_sleep(1u);
                }
                __asm__ volatile ("dmb sy" ::: "memory");
                u32 wt = pxs_ticks() - w0;
                ms[PXM_SMP_WAIT_T] += wt;
                if (wt > ms[PXM_SMP_MAXW_T]) ms[PXM_SMP_MAXW_T] = wt;
                if (p->w_done != smp_seq) { rc = 0x4Bu; break; }   /* CPU1 never finished */
                smp_pending = 0u;
                ms[PXM_SMP_JOBS] += 1u;
                ms[PXM_SMP] |= 1u;
            }
            t = pxs_ticks(); ms[PXM_CALC_T] += t - t0; t0 = t;
            u32 blen = npairs * sz_out2;
            u32 bidx = (sy + dy) >> 3;                          /* 0..501 */
            if (!(bidx & 63u) && (bidx >> 6) < 8u) ms[PXM_SUM_W + (bidx >> 6)] = pxs_sum(outb, blen);
            u32 was_big = big;
            u32 wok = want_dng ? pxs_write_block(fdng[2], outb, blen, &big, ms) : 1u;
            if (want_jpg) {                                     /* X29: same rows straight into the JPEG */
                pxs_jw_rows(&jw, (const u16 *)outb, 2u * npairs, PXS_OUT_W * 3u, ms);
                if (jw.rc) { rc = jw.rc; break; }
            }
            ms[PXM_WRITE_T] += pxs_ticks() - t0;
            ms[PXM_WRITE_N] += was_big ? 1u : blen / PXS_FS_CHUNK;
            if (!wok) { rc = 0x48u; break; }
            if (*(volatile u32 *)CM_MS_CLOCK - pop_ms >= 100u) {    /* X19: sentinel check about every 100 ms */
                t0 = pxs_ticks();
                pxs_pop_update(c, ((sy + dy + 2u) * 1632u) >> 16, 0u);
                ms[PXM_POP_T] += pxs_ticks() - t0;
                pop_ms = *(volatile u32 *)CM_MS_CLOCK;
            }
        }
        if (rc) break;

        strips += 1u;
        ms[PXM_STRIPS] = strips;
        p->merge_pct = ((sy + h) * 100u) >> 12; /* approx 0..98% (4016 ~= 4096, zero division!) */
        if (*(volatile u32 *)CM_MS_CLOCK - pop_ms >= 100u) {
            t0 = pxs_ticks();
            pxs_pop_update(c, ((sy + h) * 1632u) >> 16, 0u);   /* x100/4016 without a divide */
            ms[PXM_POP_T] += pxs_ticks() - t0;
            pop_ms = *(volatile u32 *)CM_MS_CLOCK;
        }
        pxs_sleep(2u);
    }

    t0 = pxs_ticks();
    if (persist) for (u32 k = 0u; k < nf; ++k) FW(close_fn, FW_CLOSE)(fnef[k]);
    if (want_dng) FW(close_fn, FW_CLOSE)(fdng);
    if (want_jpg) {
        u32 jr = pxs_jw_close(&jw, ms);
        p->jpg_rc = jr; p->jpg_bytes = jw.total; p->jpg_ms = jw.t_ticks; p->jpg_num = dng_num;
        if (jr && !rc) rc = jr;
    }
    if (big) ms[PXM_WR_MODE] |= 1u;
    ms[PXM_CLOSE_T] = pxs_ticks() - t0;

    /* 5. X15: read 8 written blocks back through FW_READAT (independent of the fast paths) and compare. */
    if (!rc && want_dng) {
        u32 v = 0x80000000u;
        u32 fv[16];
        zero_words(fv, 16u);
        FW(bind_fn, FW_BIND)(fv, dpath);
        if ((u32)FW(open_fn, FW_OPEN)(fv, 0u, 0u) == FS_OPEN_OK) {
            for (u32 s = 0u; s < 8u; ++s) {
                u32 bidx = s << 6;
                u32 boff = PXS_DNG_HDR_SZ + bidx * sz_blk;
                if (!pxs_fs_read(fv, outb, boff, sz_blk)) { v |= 0x100u << s; continue; }
                ms[PXM_SUM_R + s] = pxs_sum(outb, sz_blk);
                if (ms[PXM_SUM_R + s] != ms[PXM_SUM_W + s]) {
                    /* X24 (X23 camera: block 6 readback wrong, file bit-exact on the PC): read once more. Bit 16+s =
                     * the second read matched (bad first read); bit s = still different. SUM_R keeps the first read. */
                    if (pxs_fs_read(fv, outb, boff, sz_blk) && pxs_sum(outb, sz_blk) == ms[PXM_SUM_W + s])
                        v |= 0x10000u << s;
                    else
                        v |= 1u << s;
                }
            }
            FW(close_fn, FW_CLOSE)(fv);
        } else {
            v |= 0xFF00u;
        }
        ms[PXM_VERIFY] = v;
    }
    if (smp_pending) {                                          /* X16: a late CPU1 job may still use ws */
        u32 m0 = *(volatile u32 *)CM_MS_CLOCK;
        while (p->w_done != smp_seq && *(volatile u32 *)CM_MS_CLOCK - m0 < 3000u) pxs_sleep(10u);
        if (p->w_done == smp_seq) smp_pending = 0u;
    }
    p->w_busy = 0u;
    if (!smp_pending) FW(free_fn, FW_FREE)(ws);                 /* else leak ~2.9 MB rather than corrupt the heap */
    pxs_pop_update(c, 100u, 1u);
    if (!rc) {
        p->merge_pct = 100u;
        p->dng_num = dng_num;
    }
    return rc;
}
