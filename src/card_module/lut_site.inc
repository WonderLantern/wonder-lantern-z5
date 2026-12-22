/* In-camera 3D LUT for JPEG-only and RAW+JPEG shots (user 2026-12-05 "机内 3D LUT"; port of the NextZ5 feature,
 * own implementation: lut_core.h). Runs after skin softening and before grain / date stamp.
 *
 * Card files: X:\LUT\1.WL3 .. 10.WL3 (8.3 names from B99; .WL3L is tried second) (B89, user 2026-12-05: at most ten on the card; the installer ships a library
 * of 30 in one folder, research/lut/lut_looks.py). WL3L v1, 17^3 (NextZ5 format), optionally followed by a 52-byte
 * name block 'Z5NM' + 16 x UTF-16LE Chinese + 16 ASCII English; without it the menu shows "n 自定义" / "n Custom".
 * Names are read with the table (boot, pick) and for all ten slots when the LUT page opens.
 * Setting X:\SHUTTER\Z5LUT.CFG = two characters "MS" + "\r\n" (M '0' = off, '1'-'9', 'A' = 10; S 0-3 =
 * 100/75/50/25 %). The table is built once per change (boot, menu) in a
 * heap block (file + C + P + D + two row buffers). Sites: S1 (all rows), S3/S4/S5 previews of the same shot once each
 * (RAW+JPEG encodes them twice from shared planes). RAW+JPEG: S1 is shared with the NEF embedded JPEG, so that is
 * graded too; the RAW data is not.
 * Log at DIAG 0x1A000 ('LUT3', 64 x 32 B): [0] seq [1] site [2] key [3] status [4] W | H << 16 [5] ms
 * [6] mode | strength << 8 | quality << 16. Header [4..7]: last key done for S1/S3/S4/S5.
 * Status: 1 off/not ready, 2 quality, 3 context, 4 plane, 5 preview size, 6 MMU, 7 repeat, 0xD0 done.
 * camera_verified: false.
 */
#ifdef LUT_LV
IMG_FN static void lut_lv_off(custom_disp_state *s);
IMG_FN static void lut_lv_fit(custom_disp_state *s, const u16 *t, u32 str);
#endif
#define LUT_LOG 0x1A000u
#define LUT_LN 64u
#define LUT_FILE_BYTES (22u + 17u * 17u * 17u * 3u * 2u)            /* 29,500: the table */
#define LUT_NAME_BYTES 52u                                         /* 'Z5NM' + 32 B UTF-16LE + 16 B ASCII */
#define LUT_FILE_MAX (LUT_FILE_BYTES + LUT_NAME_BYTES)              /* 29,552 */
#define LUT_SLOTS 16u
#define LUT_NAME_SLOT 72u                                          /* per slot: 24 u16 Chinese + 24 B English */
#define LUT_MEM (LUT_FILE_MAX + 4u + 256u + 4u * 4913u + 2u * 4913u + 2u * 6016u + 64u)

#define s32 s32_v
#define LUT_FN __attribute__((section(".z5img.cm"), noinline, used, \
                              optimize("O2", "no-tree-loop-distribute-patterns"))) static
#include "lut_core.h"
#undef LUT_FN
#undef s32

typedef struct { u8 *file, *C, *row_y, *row_c; u32 *P; s16 *D; } lut_mem_t;

IMG_FN static void lut_layout(u8 *m, lut_mem_t *o)
{
    o->file = m;
    o->C = m + ((LUT_FILE_MAX + 3u) & ~3u);
    o->P = (u32 *)(o->C + 256u);
    o->D = (s16 *)(o->P + 4913u);
    o->row_y = (u8 *)(((u32)(o->D + 4913u) + 31u) & ~31u);
    o->row_c = o->row_y + 6016u;
}

/* Open the 8.3 name X:\LUT\<mode>.WL3, else X:\LUT\<mode>.WL3L (path built in place: copy_str is install-time
 * code). B99 (user 2026-12-06: ".WL3L files from the library cannot be read"): the camera's file open evidently
 * takes 8.3 names only; every card file the camera read so far was the .WL3 copy. .WL3 is the format's card name
 * from B99 on, .WL3L stays as a second try. file[] must be closed by the caller when this returns 1;
 * *length = file size. */
IMG_FN static u32 lut_open_file(cm_t *c, u32 *file, u32 mode, u32 *length)
{
    char path[16];
    u32 k = 7u;
    path[0] = (char)(c->date_stamp_drive & F5_DRIVE_MASK); path[1] = ':'; path[2] = '\\';
    path[3] = 'L'; path[4] = 'U'; path[5] = 'T'; path[6] = '\\';
    if (mode >= 10u) { path[k++] = '1'; path[k++] = (char)('0'+mode-10u); }
    else path[k++] = (char)('0' + mode);
    path[k] = '.'; path[k + 1u] = 'L'; path[k + 2u] = '8'; path[k + 3u] = '4'; path[k + 4u] = 0; path[k + 5u] = 0;
    for (u32 attempt = 0; attempt < 3u; ++attempt) {
        if (attempt==1u) path[k+2u]='6';
        if (attempt==2u) { path[k+1u]='W'; path[k+2u]='L'; path[k+3u]='3'; }
        zero_words(file, 16u);
        FW(bind_fn, FW_BIND)(file, path);
        if ((u32)FW(open_fn, FW_OPEN)(file, 0u, 0u) != FS_OPEN_OK) continue;
        *length = 0u;
        if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, length) != 1) *length = 0u;
        return 1u;
    }
    return 0u;
}

/* Name of slot `mode` from a 52-byte block (0 = none: the file has no block, the menu shows 自定义 / Custom). */
IMG_FN static void lut_set_name(custom_disp_state *s, u32 mode, const u8 *blk, const u32 *tail)
{
    u32 bit = 1u << mode;
    s->lut_missing &= ~bit;
    s->lut_named &= ~bit;
    if (!s->lut_names || !blk || blk[0] != 'Z' || blk[1] != '5' || blk[2] != 'N' || blk[3] != 'M') return;
    u8 *d = (u8 *)s->lut_names + (mode - 1u) * LUT_NAME_SLOT;
    for (u32 i=0; i<72u; ++i) d[i]=0;
    for (u32 i=0; i<32u; ++i) d[i]=blk[4u+i];
    for (u32 i=0; i<16u; ++i) d[48u+i]=blk[36u+i];
    if (tail && tail[0]==0x34324e5au) {
        const u8 *x=(const u8 *)tail;
        u32 hash=2166136261u;
        for (u32 i=0;i<52u;++i) hash=(hash^blk[i])*16777619u;
        for (u32 i=4;i<28u;++i) hash=(hash^x[i])*16777619u;
        if (hash==tail[7]) {
            for (u32 i=0;i<16u;++i) d[32u+i]=x[4u+i];
            for (u32 i=0;i<8u;++i) d[64u+i]=x[20u+i];
        }
    }
    s->lut_named |= bit;
}

#ifdef LUT_THUMBS
/* Menu thumbnails (B98, user 2026-12-06; research/lut/thumbnails-research-20261206.md). At install the stock image
 * table (0x10E205F0, 5,483 entries of {0x100, length, 0, 0, PNG}) was copied to the heap with ten more entries and
 * the RAM pointer 0xC180FFE4 + 0x28 (read on every image lookup) moved to the copy. Slot n's thumbnail is image
 * LUT_IMG_COUNT + n - 1, a PNG from the file's 'Z5TH' block (research/lut/lut_thumbs.py) in the slot's 4 KiB
 * buffer. Rows with a thumbnail take the Picture Control row style: type 1, flag 0x20000000, +0x14 = image. */
#define LUT_IMG_GLOBAL 0xC180FFE4u
#define LUT_IMG_STOCK  0x10E205F0u
#define LUT_IMG_COUNT  5483u
#define LUT_THUMB_MAX  4096u

IMG_FN static void lut_thumb_read(custom_disp_state *s, u32 *file, u32 mode, u32 length)
{
    u32 bit = 1u << mode;
    s->lut_thumbs &= ~bit;
    if (!s->lut_imgtab || !s->lut_thumb_mem || length < LUT_FILE_MAX + 8u) return;
    u8 hdr[8];
    if (FW(readat_fn, FW_READAT)(file, hdr, LUT_FILE_MAX, 8u) != 1 ||
        hdr[0] != 'Z' || hdr[1] != '5' || hdr[2] != 'T' || hdr[3] != 'H') return;
    u32 n = hdr[4] | (u32)hdr[5] << 8 | (u32)hdr[6] << 16 | (u32)hdr[7] << 24;
    if (!n || n > LUT_THUMB_MAX || (LUT_FILE_MAX + 8u + n != length && length != 0x4010000u && length != 0x410000u)) return;
    u8 *dst = (u8 *)s->lut_thumb_mem + (mode - 1u) * LUT_THUMB_MAX;
    for (u32 off = 0; off < n; off += 512u) {
        u32 k = n - off;
        if (k > 512u) k = 512u;
        if (FW(readat_fn, FW_READAT)(file, dst + off, LUT_FILE_MAX + 8u + off, k) != 1) return;
    }
    if (dst[0] != 0x89u || dst[1] != 'P' || dst[2] != 'N' || dst[3] != 'G') return;
    volatile u32 *e = (volatile u32 *)s->lut_imgtab + (LUT_IMG_COUNT + mode - 1u) * 5u;
    e[1] = n; e[4] = (u32)dst;
    s->lut_thumbs |= bit;
}

/* Rows 1-10 of the LUT page: image rows where a thumbnail was read, plain rows otherwise (row 0 is the template). */
IMG_FN static void lut_row_styles(custom_disp_state *s)
{
    if (!s->lut_hdr) return;
    u32 *rows = (u32 *)((const u32 *)s->lut_hdr)[3];
    for (u32 i = 1u; i <= LUT_SLOTS; ++i) {
        u32 *r = rows + i * ROW_WORDS;
        if (s->lut_thumbs & (1u << i)) { r[3] = 1u; r[4] |= 0x20000000u; r[5] = LUT_IMG_COUNT + i - 1u; }
        else { r[3] = rows[3]; r[4] &= ~0x20000000u; r[5] = rows[5]; }
    }
}
#endif

IMG_FN static void l84_cache_fits(custom_disp_state *s, u32 *file, u32 mode, u32 length);

/* Names of all ten slots (LUT page): one small read per file, from the name block at the end. */
IMG_FN static void lut_scan_names(cm_t *c, custom_disp_state *s)
{
    u32 file[16], length;
    u8 blk[LUT_NAME_BYTES + 4u]; u32 tail[8];
    for (u32 mode = 1u; mode <= LUT_SLOTS; ++mode) {
        if (!lut_open_file(c, file, mode, &length)) {
            lut_set_name(s, mode, 0, 0);
            s->lut_missing |= 1u << mode;
            continue;
        }
        u32 ok = length >= LUT_FILE_MAX &&
                 FW(readat_fn, FW_READAT)(file, blk, LUT_FILE_BYTES, LUT_NAME_BYTES) == 1;
#ifdef LUT_THUMBS
        lut_thumb_read(s, file, mode, length);
#endif
        u32 extra=ok && length==0x410000u && FW(readat_fn,FW_READAT)(file,tail,65024u,32u)==1;
        l84_cache_fits(s, file, mode, length);
        FW(close_fn, FW_CLOSE)(file);
        lut_set_name(s, mode, ok ? blk : 0, extra ? tail : 0);
    }
}

/* Read X:\LUT\<mode>.WL3L and build the tables. Returns 1 when ready. */
#include "l84.inc"
IMG_FN static u32 lut_load_for(cm_t *c, custom_disp_state *s, u32 want_mode, u32 want_str, u32 silent_lv)
{
    if (!silent_lv) {
        s->lut_ready = 0u;
#ifdef LUT_LV
        lut_lv_off(s);
#endif
    }
    if (!want_mode || want_mode > LUT_SLOTS) return 0u;
    if (!s->lut_mem) {
        s->lut_mem = (u32)FW(alloc_fn, FW_ALLOC)(LUT_MEM, 0);
        if (!s->lut_mem) { s->lut_error = 1u; return 0u; }
    }
    lut_mem_t m;
    lut_layout((u8 *)s->lut_mem, &m);
    u32 tail[8],extra=0u;
    u32 file[16], length = 0u, err = 2u;   /* error codes shown after "!": 1 memory 2 open 3 size 4 read 5 header */
    if (lut_open_file(c, file, want_mode, &length)) {
        err = 3u;
        if (length == LUT_FILE_BYTES || length >= LUT_FILE_MAX) {
            /* 512 bytes per read, as the WAV loader: one large read fails on the camera (F/B86 camera "!").
             * B98: a thumbnail may follow the name block; only the table and the name are read here. */
            l84_prepare_for(s, file, length, want_mode);
            extra=length==0x410000u && FW(readat_fn,FW_READAT)(file,tail,65024u,32u)==1;
            if (length > LUT_FILE_MAX) length = LUT_FILE_MAX;
            err = 0u;
            for (u32 off = 0; off < length; off += 512u) {
                u32 n = length - off;
                if (n > 512u) n = 512u;
                if (FW(readat_fn, FW_READAT)(file, m.file + off, off, n) != 1) { err = 4u; break; }
            }
        }
        FW(close_fn, FW_CLOSE)(file);
    } else {
        s->lut_missing |= 1u << want_mode;
    }
    const u8 *h = m.file;
    if (!err && (h[0] != 'W' || h[1] != 'L' || h[2] != '3' || h[3] != 'L' || h[4] != 1u || h[5] || h[6] != 17u || h[7]))
        err = 5u;
    for (u32 i = 8u; !err && i < 14u; ++i) if (h[i]) err = 5u;            /* domain min 0 */
    for (u32 i = 14u; !err && i < 20u; ++i) if (h[i] != 0xFFu) err = 5u;  /* domain max 65535 */
    if (err) { s->lut_error = err; return 0u; }
    lut_set_name(s, want_mode, length == LUT_FILE_MAX ? h + LUT_FILE_BYTES : 0, extra ? tail : 0);
    u32 str_q8 = want_str == 1u ? 192u : want_str == 2u ? 128u : want_str == 3u ? 64u : 256u;
    lut_build((const u16 *)(m.file + 22u), str_q8, m.C, m.P, m.D);
    if (!silent_lv) {
#ifdef LUT_LV
        lut_lv_fit(s, (const u16 *)(m.file + 22u), str_q8);
#endif
        s->lut_error = 0u;
        s->lut_ready = 1u;
    }
    return 1u;
}

IMG_FN static u32 lut_load(cm_t *c, custom_disp_state *s)
{
    return lut_load_for(c, s, s->lut_mode, s->lut_str, 0u);
}

IMG_FN static u32 lut_cfg_read(const char *path)   /* 0 none/bad, else 0x100 | mode | strength << 4 */
{
    u32 file[16], length = 0u, v = 0u;
    u8 d[4];
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, path);
    if ((u32)FW(open_fn, FW_OPEN)(file, 0u, 0u) != FS_OPEN_OK) return 0u;
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 && length >= 2u && length <= sizeof(d) &&
        FW(readat_fn, FW_READAT)(file, d, 0u, length) == 1 && ((d[0] >= '0' && d[0] <= '9') || (d[0] >= 'A' && d[0] <= 'G')) &&
        d[1] >= '0' && d[1] <= '3')
        v = 0x100u | (d[0] >= 'A' ? d[0]-55u : (u32)(d[0] - '0')) | (u32)(d[1] - '0') << 5;
    FW(close_fn, FW_CLOSE)(file);
    return v;
}

IMG_FN static u32 lut_cfg_save_for(custom_disp_state *s, u32 mode, u32 str)
{
    u32 file[16], length = 0u, position = ~0u, written = 0u;
    u8 d[4];
    d[0] = (u8)(mode >= 10u ? 55u + mode : 0x30u + mode); d[1] = (u8)('0' + str); d[2] = '\r'; d[3] = '\n';
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, s->lut_cfg_path);
    if ((u32)FW(open_fn, FW_OPEN)(file, FS_WRITE_EXISTING, 0u) != FS_OPEN_OK) {
        zero_words(file, 16u);
        FW(bind_fn, FW_BIND)(file, s->lut_cfg_path);
        if ((u32)FW(open_fn, FW_OPEN)(file, B51_OPEN_NEW, 0u) != FS_OPEN_OK) return 0u;
    }
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 && length <= sizeof(d) &&
        FW(seek_fn, FW_SEEK)(file[2], 0u, 0u, &position) == 1 && !position)
        FW(write_fn, FW_WRITE)(file[2], d, sizeof(d), &written);
    FW(close_fn, FW_CLOSE)(file);
    return written == sizeof(d) && lut_cfg_read(s->lut_cfg_path) == (0x100u | mode | str << 5);
}

IMG_FN static u32 lut_cfg_save(custom_disp_state *s)
{
    return lut_cfg_save_for(s, s->lut_mode, s->lut_str);
}

/* One preset (or 关闭 / Off for 0) as "n 名称" / "n NAME" from the file's name block; without a block 自定义 / Custom,
 * without a file 无文件 / No file; "!e" when it is the selected one and failed. */
IMG_FN static void lut_item(cm_t *c, custom_disp_state *s, u32 mode, u32 slot, u32 prefix)
{
    u16 hz[40];
    char e[48];
    u32 n = 0, m = 0;
    if (prefix) {
        hz_put(hz, &n, 'L'); hz_put(hz, &n, 'U'); hz_put(hz, &n, 'T'); hz_put(hz, &n, 0xFF1Au);
        en_w(e, &m, 0x3A54554Cu); en_put(e, &m, ' ');
    }
    if (!mode) {
        hz_put(hz, &n, 0x5173u); if (!prefix) hz_put(hz, &n, 0x95EDu);
        en_w(e, &m, 0x0066664Fu);
    } else {
        if (mode >= 10u) { hz_put(hz, &n, '1'); hz_put(hz, &n, '0'+mode-10u); en_put(e, &m, '1'); en_put(e, &m, '0'+mode-10u); }
        else { hz_put(hz, &n, '0' + mode); en_put(e, &m, '0' + mode); }
        hz_put(hz, &n, ' '); en_put(e, &m, ' ');
        u32 bit = 1u << mode;
        if (s->lut_names && (s->lut_named & bit)) {
            const u8 *d = (const u8 *)s->lut_names + (mode - 1u) * LUT_NAME_SLOT;
u32 zh_len=0u,en_len=0u;
            while (zh_len<24u && (d[2u*zh_len] || d[2u*zh_len+1u])) ++zh_len;
            while (en_len<24u && d[48u+en_len]) ++en_len;
            if (n+zh_len>24u) n=0u;
            if (m+en_len>24u) m=0u;
                        for (u32 i = 0; i < 24u; ++i) {
                u32 ch = d[2u * i] | (u32)d[2u * i + 1u] << 8;
                if (!ch) break;
                hz_put(hz, &n, ch);
            }
            for (u32 i = 0; i < 24u; ++i) {
                u32 ch = d[48u + i];
                if (!ch) break;
                en_put(e, &m, ch >= 0x20u && ch < 0x7Fu ? ch : '?');
            }
        } else if (s->lut_missing & bit) {
            hz_put(hz, &n, 0x65E0u); hz_put(hz, &n, 0x6587u); hz_put(hz, &n, 0x4EF6u);        /* 无文件 */
            en_w(e, &m, 0x66206F4Eu); en_w(e, &m, 0x00656C69u);                               /* No file */
        } else {
            hz_put(hz, &n, 0x81EAu); hz_put(hz, &n, 0x5B9Au); hz_put(hz, &n, 0x4E49u);        /* 自定义 */
            en_w(e, &m, 0x74737543u); en_w(e, &m, 0x00006D6Fu);                               /* Custom */
        }
        if (mode == s->lut_mode && s->lut_error) {   /* "!n": 1 memory 2 open 3 size 4 read 5 header 6 save */
            if (n>22u) n=22u;
            if (m>22u) m=22u;
            hz_put(hz, &n, '!'); hz_put(hz, &n, '0' + (s->lut_error & 7u));
            en_put(e, &m, '!'); en_put(e, &m, '0' + (s->lut_error & 7u));
        }
    }
    if ((CM_RUSSIAN || CM_JAPANESE) && mode && s->lut_names && (s->lut_named & (1u << mode))) {
        e[m] = 0; d2_lut_name(e, slot);
    } else if (CM_HANT && c->hans && mode && s->lut_names && (s->lut_named & (1u << mode))) {
        hz[n]=0; /* Raw custom name stays exactly as in the card preset. */
        FW(set_fn,UTF16_SET)(hz,slot,HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE=HANS_FONT;
    } else a44_set(c, hz, n, e, m, slot);
}

/* The LUT page (关闭 + ten slots) borrows text slots 272-282: the grain pages rewrite 272-281 and the NEF-write row
 * 282 (a44_label) whenever they open. */
#define LUT_PAGE_SLOT 272u

IMG_FN static void lut_page_labels(cm_t *c, custom_disp_state *s)
{
    for (u32 i = 0; i <= LUT_SLOTS; ++i) lut_item(c, s, i, LUT_PAGE_SLOT + i, 0u);
    a44_kind(c, s->lut_hdr);
    if (c->hans) *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
}

/* Rows on the 图像效果 page: slot 296 "LUT：关 / n 名称", slot 297 "LUT强度：100%". */
IMG_FN static void lut_labels(cm_t *c, custom_disp_state *s)
{
    u16 hz[24];
    char e[32];
    u32 n = 0, m = 0;
    lut_item(c, s, s->lut_mode, B51_CHOICE_SLOT + 1u, 1u);
    n = 0; m = 0;
    /* "100%" / "75%" / "50%" / "25%" as packed immediates (a division here became __aeabi_uidivmod) */
    u32 pct = 0x25303031u;   /* separate ifs: an if/else chain of constants became a .rodata CSWTCH table */
    if (s->lut_str == 1u) pct = 0x00253537u;
    if (s->lut_str == 2u) pct = 0x00253035u;
    if (s->lut_str == 3u) pct = 0x00253532u;
    hz_put(hz, &n, 'L'); hz_put(hz, &n, 'U'); hz_put(hz, &n, 'T'); hz_put(hz, &n, 0x5F3Au); hz_put(hz, &n, 0x5EA6u);
    hz_put(hz, &n, 0xFF1Au);
    en_w(e, &m, 0x2054554Cu); en_w(e, &m, 0x65727473u); en_w(e, &m, 0x6874676Eu); en_w(e, &m, 0x0000203Au);
    for (u32 v = pct; v & 255u; v >>= 8) { hz_put(hz, &n, v & 255u); en_put(e, &m, v & 255u); }
    a44_set(c, hz, n, e, m, B51_CHOICE_SLOT + 2u);
}

IMG_FN static void lut_set91(cm_t *c,custom_disp_state *s,u32 mode,u32 strength)
{
    u32 old=s->lut_mode, prev=s->lut_str;
    s->lut_mode=mode; s->lut_str=strength;
    if (!lut_load(c,s) && mode) {
        u32 err=s->lut_error;
        s->lut_mode=old; s->lut_str=prev;
        if (!lut_load(c,s)) s->lut_mode=0u;
        s->lut_error=err;
        return;
    }
    if (!lut_cfg_save(s)) s->lut_error=6u;
}

IMG_FN static void lut_select91(cm_t *c,custom_disp_state *s,u32 mode,u32 strength)
{
    if (!c->dg_buf) return;
    u32 *busy=(u32 *)(c->dg_buf+DG_SIZE+0x11200u);
    if (__atomic_exchange_n(busy,1u,__ATOMIC_ACQUIRE)) { s->lut_error=7u; return; }
    if (s->lut_names) {
        l64_job *j = L64_JOB(s);
        __atomic_add_fetch(&j->defer_seq, 1u, __ATOMIC_RELEASE);
        __atomic_store_n(&j->defer_pending, 0u, __ATOMIC_RELEASE);
    }
    lut_set91(c,s,mode,strength);
    __atomic_store_n(busy,0u,__ATOMIC_RELEASE);
}

/* D9: i-menu dial preview — zero SD card I/O; full 4 MiB table load & cfg save deferred to burst_task. */
IMG_FN static void lut_preview_d9(cm_t *c, custom_disp_state *s, u32 mode, u32 strength)
{
    if (!s || !s->lut_names) { lut_select91(c, s, mode, strength); return; }
    l64_job *j = L64_JOB(s);
    s->lut_mode = mode;
    s->lut_str = strength;
    s->lut_error = 0u;
    if (!mode) {
        s->lut_ready = 0u;
#ifdef LUT_LV
        lut_lv_off(s);
#endif
    } else {
        if (j->mode != mode) s->lut_ready = 0u;
#ifdef LUT_LV
        if (mode <= LUT_SLOTS && (j->fit_cached_mask & (1u << mode))) {
            u32 str_q8 = strength == 1u ? 192u : strength == 2u ? 128u : strength == 3u ? 64u : 256u;
            lut_lv_fit(s, 0, str_q8);
        }
#endif
    }
    j->defer_mode = mode;
    j->defer_str = strength;
    j->defer_ms = *(const volatile u32 *)CM_MS_CLOCK;
    __atomic_add_fetch(&j->defer_seq, 1u, __ATOMIC_RELEASE);
    __atomic_store_n(&j->defer_pending, 1u, __ATOMIC_RELEASE);
}

/* D9: commit the latest deferred LUT selection (caller holds the busy lock). */
IMG_FN static void lut_commit_one_d9(cm_t *c, custom_disp_state *s)
{
    l64_job *j = L64_JOB(s);
    u32 seq0 = __atomic_load_n(&j->defer_seq, __ATOMIC_ACQUIRE);
    u32 want_mode = j->defer_mode;
    u32 want_str = j->defer_str;
    if (!want_mode) {
        if (__atomic_load_n(&j->defer_seq, __ATOMIC_ACQUIRE) == seq0) {
            if (!lut_cfg_save_for(s, 0u, want_str)) s->lut_error = 6u;
            if (__atomic_load_n(&j->defer_seq, __ATOMIC_ACQUIRE) == seq0)
                __atomic_store_n(&j->defer_pending, 0u, __ATOMIC_RELEASE);
        }
        return;
    }
    /* Fast path: same LUT already loaded (only strength changed) -> rebuild 17^3 in RAM, 0 SD reads. */
    if (j->mode == want_mode && s->lut_ready && s->lut_mem) {
        lut_mem_t m;
        lut_layout((u8 *)s->lut_mem, &m);
        u32 str_q8 = want_str == 1u ? 192u : want_str == 2u ? 128u : want_str == 3u ? 64u : 256u;
        lut_build((const u16 *)(m.file + 22u), str_q8, m.C, m.P, m.D);
        if (__atomic_load_n(&j->defer_seq, __ATOMIC_ACQUIRE) == seq0) {
            if (!lut_cfg_save_for(s, want_mode, want_str)) s->lut_error = 6u;
            if (__atomic_load_n(&j->defer_seq, __ATOMIC_ACQUIRE) == seq0)
                __atomic_store_n(&j->defer_pending, 0u, __ATOMIC_RELEASE);
        }
        return;
    }
    u32 ok = lut_load_for(c, s, want_mode, want_str, 1u);
    if (__atomic_load_n(&j->defer_seq, __ATOMIC_ACQUIRE) == seq0) {
        if (ok) {
            s->lut_error = 0u;
            s->lut_ready = 1u;
#ifdef LUT_LV
            if (!(j->fit_cached_mask & (1u << want_mode)) && s->lut_mem) {
                lut_mem_t m;
                lut_layout((u8 *)s->lut_mem, &m);
                u32 str_q8 = want_str == 1u ? 192u : want_str == 2u ? 128u : want_str == 3u ? 64u : 256u;
                lut_lv_fit(s, (const u16 *)(m.file + 22u), str_q8);
            }
#endif
            if (!lut_cfg_save_for(s, want_mode, want_str)) s->lut_error = 6u;
        } else {
            s->lut_ready = 0u;
        }
        if (__atomic_load_n(&j->defer_seq, __ATOMIC_ACQUIRE) == seq0)
            __atomic_store_n(&j->defer_pending, 0u, __ATOMIC_RELEASE);
    }
}

/* D9: background poll from burst_task (every 50 ms). Commits immediately once dial strip closes,
 * or after 500 ms idle inside the dial strip. */
IMG_FN static void lut_defer_tick_d9(cm_t *c)
{
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    if (!s || !s->lut_names || !c->dg_buf) return;
    l64_job *j = L64_JOB(s);
    if (!__atomic_load_n(&j->defer_pending, __ATOMIC_ACQUIRE)) return;
    u32 in_strip = (*(const volatile u8 *)0xC18287A4u == 2u);
    u32 now = *(const volatile u32 *)CM_MS_CLOCK;
    if (in_strip && (now - j->defer_ms) < 500u) return;
    u32 *busy = (u32 *)(c->dg_buf + DG_SIZE + 0x11200u);
    if (__atomic_exchange_n(busy, 1u, __ATOMIC_ACQUIRE)) return;
    lut_commit_one_d9(c, s);
    __atomic_store_n(busy, 0u, __ATOMIC_RELEASE);
}

/* D9: synchronous safety net called before JPEG grading if shutter fires before burst_task finishes. */
IMG_FN static void lut_commit_now_d9(cm_t *c, custom_disp_state *s)
{
    if (!s || !s->lut_names || !c->dg_buf) return;
    l64_job *j = L64_JOB(s);
    u32 *busy = (u32 *)(c->dg_buf + DG_SIZE + 0x11200u);
    for (u32 tries = 0u; tries < 200u; ++tries) {
        if (!__atomic_exchange_n(busy, 1u, __ATOMIC_ACQUIRE)) {
            if (__atomic_load_n(&j->defer_pending, __ATOMIC_ACQUIRE) ||
                (s->lut_mode && (!s->lut_ready || (j->table && j->mode != s->lut_mode)))) {
                j->defer_mode = s->lut_mode;
                j->defer_str = s->lut_str;
                __atomic_store_n(&j->defer_pending, 1u, __ATOMIC_RELEASE);
                lut_commit_one_d9(c, s);
            }
            __atomic_store_n(busy, 0u, __ATOMIC_RELEASE);
            return;
        }
        L64_SLEEP(5u);
    }
}

IMG_FN static u32 lut_change(u32 next_mode)
{
    cm_t *c = cm_get();
    if (!c || !c->custom_state) return 0u;
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    (void)next_mode;
    lut_select91(c,s,s->lut_mode,(s->lut_str + 1u) & 3u);
    return b51_film(0u, 0u, 0u, 0u);
}

IMG_FN static u32 lut_open(u32 a, u32 b, u32 d, u32 e)
{
    (void)a; (void)b; (void)d; (void)e;
    cm_t *c = cm_get();
    if (!c || !c->custom_state) return 0u;
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!s->lut_hdr) return 0u;
    lut_scan_names(c, s);   /* ten small reads: names, and which slots have no file */
#ifdef LUT_THUMBS
    lut_row_styles(s);
#endif
    lut_labels(c, s);
    lut_page_labels(c, s);
    c->title_slot = B51_CHOICE_SLOT + 1u;
    ((volatile u32 *)PAGE0)[10] = s->lut_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
    return 0u;
}

IMG_FN static u32 lut_pick(u32 mode)
{
    cm_t *c = cm_get();
    if (!c || !c->custom_state) return 0u;
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    lut_select91(c,s,mode,s->lut_str);
    return b51_film(0u, 0u, 0u, 0u);
}

#define LUT_PICK(k) IMG_FN static u32 lut_pick##k(u32 a, u32 b, u32 d, u32 e)     { (void)a; (void)b; (void)d; (void)e; return lut_pick(k##u); }
LUT_PICK(0) LUT_PICK(1) LUT_PICK(2) LUT_PICK(3) LUT_PICK(4)
LUT_PICK(5) LUT_PICK(6) LUT_PICK(7) LUT_PICK(8) LUT_PICK(9) LUT_PICK(10)
LUT_PICK(11) LUT_PICK(12) LUT_PICK(13) LUT_PICK(14) LUT_PICK(15) LUT_PICK(16)
#undef LUT_PICK
IMG_FN static u32 lut_str_cycle(u32 a, u32 b, u32 d, u32 e) { (void)a; (void)b; (void)d; (void)e; return lut_change(0u); }

#ifdef LUT_POP_PROBE
#include "pop_probe.inc"
#endif
#ifdef LUT_POPUP
#include "lut_popup.inc"
#endif

/* Preview sizes by range, not by list (B96, user 2026-12-06: with the custom aspect ratios playback showed no LUT;
 * the 2.33:1 shot had S5 1920 x 824 and S4 640 x 272, refused as status 5). Plane addresses and bounds are checked
 * by the caller as before. */
IMG_FN static u32 lut_preview_ok(u32 site, u32 w, u32 h, u32 pitch)
{
    if (pitch < w || pitch > w + 256u) return 0u;
    if (site == A42_S3) return w == 160u && h <= 120u && h >= 60u;
    if (site == A42_S4) return w >= 160u && w <= 640u && h >= 96u && h <= 480u;
    return w >= 256u && w <= 1920u && h >= 128u && h <= 1080u;
}


/* S105: Live Photo main plane (P3 buffer 0xB0CB0000) is Normal inner write-back. */
IMG_FN static u32 s105_pages_ok(u32 lo, u32 hi)
{
    for (u32 i = lo & ~0xFFFu; i < hi; i += 0x1000u) {
        u32 par = jpeg_translate(i, 1u);
        if ((par & 0x7Du) != 0x50u || ((par & 2u) ? ((par ^ i) & 0xFF000000u) : ((par ^ i) & 0xFFFFF000u))) return 0u;
    }
    return 1u;
}

IMG_FN static void s105_cache(u32 lo, u32 hi, u32 clean_only)
{
    __asm__ volatile ("dsb sy" ::: "memory");
    for (u32 a = lo & ~63u; a < hi; a += 64u) {
        if (clean_only) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
        else __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1" :: "r"(a) : "memory");
    }
    __asm__ volatile ("dsb sy" ::: "memory");
}

IMG_FN static void lut_site91(cm_t *c, const u32 *r, grain89_t *g89)
{
    u32 site = r[7], ctx = r[4];
    if (!c || !c->dg_buf || !c->custom_state ||
        (site != A42_S1 && site != A42_S3 && site != A42_S4 && site != A42_S5)) return;
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
#ifdef LUT_POPUP
    /* The box goes at the last preview of the shot (S3), or after 20 s if a shot never reached S3. */
    if (pb_shown(c) && (site == A42_S3 ||
                        *(volatile u32 *)CM_MS_CLOCK - ((volatile u32 *)(c->dg_buf + PB_OFF))[7] > 20000u))
        pb_clear(c);
#endif
#ifdef SOFT_FOCUS
    if (!s->lut_mode && !s->soft_mode) return;
#else
    if (!s->lut_mode) return;
#endif
    volatile u32 *h = (volatile u32 *)(c->dg_buf + LUT_LOG);
    u32 seq = h[1];
    volatile u32 *e = (volatile u32 *)(c->dg_buf + LUT_LOG + 0x40u + (seq & (LUT_LN - 1u)) * 32u);
    for (u32 i = 0; i < 8u; ++i) e[i] = 0u;
    u32 t0 = *(volatile u32 *)CM_MS_CLOCK, quality = *(const volatile u32 *)A42_JPEG_KIND;
    h[0] = 0x3354554Cu; h[1] = e[0] = seq + 1u; e[1] = site;
    e[6] = s->lut_mode | s->lut_str << 8 | quality << 16;
    e[3] = 1u;
    if (s->lut_mode && s->lut_names) {
        l64_job *j = L64_JOB(s);
        if (!s->lut_ready || __atomic_load_n(&j->defer_pending, __ATOMIC_ACQUIRE) ||
            (j->table && j->mode != s->lut_mode))
            lut_commit_now_d9(c, s);
    }
#ifdef SOFT_FOCUS
    /* B109: the pass runs for the LUT, the soft focus or both; [6] bits 24-31 = soft state. */
    u32 use_lut = s->lut_mode && s->lut_ready && s->lut_mem;
    e[6] |= s->soft_mode << 24;
    if (!use_lut && !(s->soft_mode && s->soft_mem)) return;
#else
    if (!s->lut_ready || !s->lut_mem) return;
#endif
    e[3] = 2u;
    if (quality != 3u && quality != 0u) return;
    e[3] = 3u;
    if ((ctx & 3u) || !JL_IN(ctx) || !JL_IN(ctx + 0x4C7u)) return;
    u32 info = *(const volatile u32 *)(ctx + 0x4C4u);
    if ((info & 3u) || !JL_IN(info) || !JL_IN(info + 0x2614u)) return;
    u32 key = *(const volatile u32 *)(info + 0x2610u), slot = site == A42_S1 ? 4u : site == A42_S3 ? 5u : site == A42_S4 ? 6u : 7u;
    e[2] = key;
    e[3] = 7u;
    if (h[slot] == key) return;                     /* this plane of this shot was graded already */
    e[3] = 4u;
    if ((r[0] & 3u) || !JL_IN(r[0])) return;
    u32 d = *(const volatile u32 *)r[0];
    if ((d & 3u) || !JL_IN(d) || !JL_IN(d + 0x1Fu)) return;
    const volatile u8 *desc = (const volatile u8 *)d;
    u32 pitch = desc[2] | (u32)desc[3] << 8, cpitch = desc[4] | (u32)desc[5] << 8;
    u32 W = desc[10] | (u32)desc[11] << 8, H = desc[12] | (u32)desc[13] << 8;
    u32 yb = ((const volatile u32 *)desc)[5], cb = ((const volatile u32 *)desc)[6];
    e[4] = W | H << 16;
    e[5] = yb; e[7] = cb;                           /* S99: plane addresses (time / marker overwrite them on success) */
    /* B97: a width of 4n + 2 (the 5:4 preview is 1350 wide, pitch 1408) is graded as (W + 3) / 4 words: the last two
     * pixels land in the row padding, which the pitch check below keeps inside the row. */
    u32 W4 = (W + 3u) & ~3u;
    if (desc[0] != 1u || ((yb | cb | pitch) & 3u) || (W & 1u) || cpitch != pitch || pitch < W4 || !W || !H ||
        H > 4096u) return;
    if (site == A42_S1) {
        e[3] = 0x41u | pitch << 16;                 /* S99: 0x41 size/pitch, 0x42 Y address, 0x43 C address */
        if (!size91(W,H) || !jpeg_main_pitch_ok(W, pitch)) return;
        e[3] = 0x42u | pitch << 16;
        if (yb != 0xF4C7D000u && yb != 0xF7AD8800u && yb != 0xFA934000u && yb != 0xB0CB0000u /* S101: Live Photo still in P3 */) return;
        e[3] = 0x43u | pitch << 16;
        if (cb >= 0xFE000000u) return;
    } else {
        e[3] = 5u;
        if (yb < 0xCE000000u || cb >= 0xD0000000u || !lut_preview_ok(site, W, H, pitch)) return;
    }
    e[3] = 4u;
    if (yb + (H - 1u) * pitch + W4 > cb || cb + (H - 1u) * pitch + W4 > (site == A42_S1 ? 0xFE000000u : 0xD0000000u))
        return;
    e[3] = 6u;
    u32 s105 = site == A42_S1 && yb == 0xB0CB0000u && a42_short_mmu() &&
               s105_pages_ok(yb, yb + (H - 1u) * pitch + W4) && s105_pages_ok(cb, cb + (H - 1u) * pitch + W4);
    if (s105) {
        s105_cache(yb, yb + (H - 1u) * pitch + W4, 0u);
        s105_cache(cb, cb + (H - 1u) * pitch + W4, 0u);
    } else
    if (!a42_short_mmu() || !f7_pages_ok(yb, yb + (H - 1u) * pitch + W4) || !f7_pages_ok(cb, cb + (H - 1u) * pitch + W4)) {
        /* S104: which check, first refused page, its PAR */
        if (!a42_short_mmu()) { e[3] = 0x106u; return; }
        u32 which = 2u, lo = yb, hi = yb + (H - 1u) * pitch + W4;
        if (f7_pages_ok(lo, hi)) { which = 3u; lo = cb; hi = cb + (H - 1u) * pitch + W4; }
        for (u32 i = lo & ~0xFFFu, k = 0u; i < hi; i += 0x1000u, ++k) {
            u32 par = jpeg_translate(i, 1u);
            if ((par & 0x7Du) || ((par & 2u) ? ((par ^ i) & 0xFF000000u) : ((par ^ i) & 0xFFFFF000u))) {
                e[5] = par; e[7] = i; e[3] = 6u | which << 8 | (k & 0xFFFFFu) << 12;
                break;
            }
        }
        return;
    }
    lut_mem_t m;
#ifdef SOFT_FOCUS
    u32 words = W4 >> 2;
    soft_ctx sx;
    e[3] = 8u;   /* soft grid refused (size) and no LUT */
    u32 use_soft = soft_prepare(s, &sx, yb, pitch, W, H, site == A42_S1);
    if (!use_lut && !use_soft) return;
    if (use_lut) lut_layout((u8 *)s->lut_mem, &m);
    else { m.row_y = sx.row; m.row_c = 0; m.C = 0; m.P = 0; m.D = 0; m.file = 0; }
#ifdef LUT_POPUP
    if (site == A42_S1 && use_lut) pb_paint(c, 0u);
#endif
#else
    lut_layout((u8 *)s->lut_mem, &m);
    u32 words = W4 >> 2;
#ifdef LUT_POPUP
    if (site == A42_S1) pb_paint(c, 0u);
#endif
#endif
#ifdef LUT_POP_PROBE
    /* B92 readout: snapshots 0 before, 1-9 every ~H/10 rows (5 with the pixel maps), 10 after S1, 11 after S3. */
    u32 pop = site == A42_S1, pstep = (H * 6554u) >> 16, pnext = pstep, pidx = 1u;
    if (pop) pop_begin(c, key);
#endif
    if (use_lut && site==A42_S1 && !(W&3u)) {
        u32 *jh=(u32 *)(c->dg_buf+JL_OFF);
        u32 mode=A44_LOG(c)[A44_MODE];
        if (mode==1u || mode==2u) {
            g89->mode=mode;
            g89->data=(const u8 *)jh[5u+mode];
            g89->seed=(t0^d^(jh[1]*0x9E3779B1u))|1u;
            g89->level=a44_strength(A44_LOG(c)[A44_LEVEL]);
        }
    }
    if (use_lut && (site == A42_S1 ?
        l64_main(c,s,use_soft ? &sx : 0,yb,cb,pitch,W,H,g89) :
        small86(s,use_soft ? &sx : 0,yb,cb,pitch,W,H))) {
        g89->done=g89->data!=0;
        e[7]=g89->done ? 0x4739385au : 0x4139385au;
    } else for (u32 y = 0; y < H; ++y) {
        volatile u32 *py = (volatile u32 *)(yb + y * pitch), *pc = (volatile u32 *)(cb + y * pitch);
#ifdef SOFT_FOCUS
        f7_copyin((u32 *)m.row_y, py, words);
        if (use_soft) soft_line(&sx, m.row_y, W, y);   /* mist first: optically in front of the lens */
        if (use_lut) {
            f7_copyin((u32 *)m.row_c, pc, words);
            lut_row((u32 *)m.row_y, (u32 *)m.row_c, words, m.C, m.P, m.D);
            f7_copyout(pc, (const u32 *)m.row_c, words);
        }
        f7_copyout(py, (const u32 *)m.row_y, words);
#ifdef LUT_POPUP
        if (use_lut && site == A42_S1 && (y & 255u) == 255u) pb_paint(c, ((y >> 8) * 3u) >> 2);
#endif
#else
        f7_copyin((u32 *)m.row_y, py, words);
        f7_copyin((u32 *)m.row_c, pc, words);
        lut_row((u32 *)m.row_y, (u32 *)m.row_c, words, m.C, m.P, m.D);
        f7_copyout(py, (const u32 *)m.row_y, words);
        f7_copyout(pc, (const u32 *)m.row_c, words);
#ifdef LUT_POPUP
        if (site == A42_S1 && (y & 255u) == 255u) pb_paint(c, ((y >> 8) * 3u) >> 2);
#endif
#endif
#ifdef LUT_YIELD
        /* B93: the S1 pass takes ~5 s in the encode task; in the EVF the screen went black during it and garbled
         * afterwards (B92 camera, live view froze after ~4 s). Let the display and live-view tasks run. */
        if (site == A42_S1 && (y & 31u) == 31u) ((s32 (*)(u32))0x100363A8u)(1u);
#endif
#ifdef LUT_POP_PROBE
        if (pop && y + 1u == pnext && pidx <= 9u) { pop_snap(c, pidx, y + 1u, pidx == 5u); ++pidx; pnext += pstep; }
#endif
    }
#ifdef LUT_POPUP
#ifdef SOFT_FOCUS
    if (site == A42_S1) { if (use_lut) pb_paint(c, 12u); }
#else
    if (site == A42_S1) pb_paint(c, 12u);
#endif
    else if (site == A42_S5 && pb_shown(c)) pb_paint(c, 14u);
    else if (site == A42_S4 && pb_shown(c)) pb_paint(c, 15u);
#endif
#ifdef LUT_POP_PROBE
    if (pop) pop_snap(c, 10u, H, 0u);
    if (site == A42_S3 && ((volatile u32 *)(c->dg_buf + POP_OFF))[0] == 0x31504F50u) pop_snap(c, 11u, H, 0u);
#endif
    if (s105) {
        s105_cache(yb, yb + (H - 1u) * pitch + W4, 1u);
        s105_cache(cb, cb + (H - 1u) * pitch + W4, 1u);
    }
    __asm__ volatile ("dsb sy" ::: "memory");
    h[slot] = key;
    e[5] = *(volatile u32 *)CM_MS_CLOCK - t0;
    e[3] = s105 ? 0xD5u : 0xD0u;                    /* S105: 0xD5 = graded on cached P3 plane */
}

IMG_FN static void lut_site(cm_t *c,const u32 *r,grain89_t *g)
{
    if (!c || !c->dg_buf) return;
    u32 *busy=(u32 *)(c->dg_buf+DG_SIZE+0x11200u);
    if (__atomic_exchange_n(busy,1u,__ATOMIC_ACQUIRE)) return;
    lut_site91(c,r,g);
    __atomic_store_n(busy,0u,__ATOMIC_RELEASE);
}
