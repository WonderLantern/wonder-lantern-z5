/* O2: a ninth row "1920x1280; 24p" in the stock movie "Frame size / frame rate" page (research/opengate-2k).
 * Heap-image part: the handlers the firmware calls. Included right after dx4k.inc (image code region).
 * Menu layer only: the row picks the stock 1080p 24p preset and sets the module flag ogm_t.sel; every stock row
 * clears it. Recording is still stock 1080p 24p. The flag lives in RAM only (power-off forgets it).
 * camera_verified: false.
 *
 * Z5 C1.50 (research/opengate-2k/MENU-O2.md):
 *   page kind 2 index 0xFD at RAM 0xC1835058 {0x00FD0002, parent, 0, 0, callbacks 0x10762F3C, ..., +0x28 header}
 *   header RAM 0xC1873A58 (ROM init 0x12097A2C): +12 rows 0x1143B63C (8 x 7 words), +16 maps 0x1145C764,
 *     +20 0x00080008 (8 visible, 8 rows)
 *   rows: 4K 30/25/24, 1080 60/50/30/25/24; OK (events 0x24A, 0x24F, 0x270) 0x104C4163 .. 0x104C41FB write
 *     {size 0xC01, rate 0xC02, slow 0xC03} = {2,4..6,0} / {1,2..6,0} through 0x104560AC
 *   callbacks: init 0x104C2D4D (cursor on the current preset, 0x104542B8(rate, size, slow) = row index),
 *     usable 0x104C2DAD (item 0x4C), quality 0x104C2DC1 (0xC04, greys rows by id)
 * Our block is found through the page's callback pointer (page +0x10 -> ogm_t.cb, magic at +0x14), so cm_t is
 * unchanged. Text slot 299 is shared: relabelled here every time the page opens (as the other users of 299 do).
 */
#define OGM_PAGE      0xC1835058u
#define OGM_PAGE_W0   0x00FD0002u
#define OGM_HDR       0xC1873A58u
#define OGM_ROWS      0x1143B63Cu
#define OGM_MAPS      0x1145C764u
#define OGM_COUNT     0x00080008u
#define OGM_CB        0x10762F3Cu
#define OGM_CB_INIT   0x104C2D4Du
#define OGM_N         8u                    /* stock rows */
#define OGM_FHD24     7u                    /* row index = preset index of 1080p 24p */
#define OGM_ID        0x2F80u               /* new row id: unused by the firmware and by the module */
#define OGM_SLOT      299u
#define OGM_MAGIC     0x324D474Fu           /* 'OGM2' */
#define OGM_SET_READ  0x10456098u           /* u32 read(key), as SETTING_READ */
#define OGM_HOLD      0x10451C04u           /* stock init: skip the cursor move when it returns 1 */
#define OGM_CUR_SET   0x1044E626u           /* (page, row id) */
#define OGM_CUR_SHOW  0x104508ACu           /* (page, row id, 1) */
#define OGM_EV_OK     0x24Fu
#define OGM_HZ_N      24u
#define OGM_EN_N      24u

typedef struct {
    u32 cb[5];                              /* +0x00 callback table copy: page +0x10 points here */
    u32 magic, sel, picks;                  /* +0x14 sel: the new row is the current choice */
    u32 stock_picks, inits, own_inits, hans;/* +0x20 counters (PTP read for the record) */
    u32 stock_init, status, rsv0, rsv1;     /* +0x30 */
    u32 stock_ok[OGM_N];                    /* +0x40 stock OK handler per row */
    u32 maps[OGM_N + 1u];                   /* +0x60 */
    u32 rows[(OGM_N + 1u) * 7u];            /* +0x84 */
    u16 hz[OGM_HZ_N];                       /* +0x180 */
    char en[OGM_EN_N];                      /* +0x1B0 */
    u32 *og6;                               /* +0x1C8 O6 size-chain table */
    u32 icon_png, icon_len, icon_idx, icon_glob, icon_set;   /* +0x1CC O8: own row icon */
    u32 mv_stock, mv_calls, mv_hits, mv_miss;                /* +0x1E0 O9: movie menu value pass */
    u32 og1;                                                 /* +0x1F0 O10: og_t (open-gate recording) */
    u32 og12;                                                /* +0x1F4 O12: og12_t (display readout) */
    u32 og15;                                                /* +0x1F8 O15: og15_t (live view) */
    u32 og18;                                                /* +0x1FC O18: og18_t (true 1280) */
    u32 tile_hi_png, tile_hi_len, tile_hi_idx;               /* +0x200 O29: 64x32 Hi */
    u32 tile_nm_png, tile_nm_len, tile_nm_idx, tile_set;     /* +0x20C O29: 64x32 Norm */
    u32 dial_stock, dial_calls, dial_og_hits;                /* +0x21C O29: direct dial wrapper stats */
    u32 dial_desc[8];                                        /* +0x228 O29: copy of 0x113B07E4 descriptor */
    u32 tile_shadow[13u * 5u];                               /* +0x248 O29: shadow copy of 0xC1864820 */
    u16 strip_icons[9];                                      /* +0x34C O29: 9-item dial strip icons */
    u16 strip_pad;
    u32 strip_aux[9];                                        /* +0x360 O29: 9-item dial strip enabled flags */
    u32 strip_labels[9u * 5u];                               /* +0x384 O29: 9 x 20-byte dial strip labels */
    u32 hud_hi_png, hud_hi_len, hud_hi_idx;                  /* +0x438 O29: 68x36 HUD halo Hi */
    u32 hud_nm_png, hud_nm_len, hud_nm_idx;                  /* +0x444 O29: 68x36 HUD halo Norm */
    u32 dial_dirty, dial_ts;                                 /* +0x450 O29: deferred OG2K.DAT flush */
    u32 trip_c02;                                            /* +0x458 O48: rate the 4K round trip returns to */
    u32 bx, bx_prev, bx_stat;                                /* +0x45C D12: black box, last boot's copy, status */
    u32 sub_hdr, lv_on, tries, trip_ms;                      /* +0x468 D13: option page, ticks with live view, trips */
    u32 keep;                                                /* +0x478 D14: 1 e-VR, 2 DX were on before 3:2 */
    u32 own_rows, own_maps, pics;                            /* +0x47C D15: family rows, maps, {png, length} */
    u32 vrot;                                                /* +0x488 D29: write the holding direction into videos */
    u32 rlong;                                               /* +0x48C D30: clips longer than 29:59 */
    u32 rborder, upcnt, vport;                               /* +0x490 D31: red border, elapsed time, portrait layout */
    u32 rb_on, rb_ms, rb_full, rb_map[24];                   /* border cells on the screen */
    u32 up_rec, up_base, mt_ori, vp_on, vp_ori;              /* elapsed time; meters turned; portrait layout in use, grip kept while recording */
    u32 tab, tab_st, txt, dist, anim_off, word, rb_avoid[12], cus[5];
    u32 redraw, redraws, tn_to, tn_ms, w233;              /* D34, D37 */                              /* D32: og32_t, install result; texts; direction of the distance box */
} ogm_t;
/* ---- D12: crash-surviving black box (RAM page, found again after the watchdog reset) ---- */
#define OGBX_MAGIC  0x5842474Fu             /* 'OGBX' */
#define OGBX_N      512u
#define OGBX_LO     0xC1800000u
#define OGBX_HI     0xC3800000u
typedef struct {
    u32 magic, nmagic, boot, build;         /* +0x00 */
    u32 seq, made_ms, prev_boot, prev_seq;  /* +0x10 seq: entries written (ring index = seq & 511) */
    u32 prev_addr, rsv[7];                  /* +0x20 */
    u32 e[OGBX_N][8];                       /* +0x40 tag | seq << 8, ms, six words */
} ogbx_t;

IMG_FN static void ogbx_clean(u32 a, u32 n)
{
    for (u32 p = a & ~31u; p < a + n; p += 32u)
        __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(p) : "memory");
    __asm__ volatile ("dsb sy" ::: "memory");
}

IMG_FN static void ogbx_log(ogm_t *m, u32 tag, u32 w0, u32 w1, u32 w2, u32 w3, u32 w4, u32 w5)
{
    ogbx_t *b = m ? (ogbx_t *)m->bx : 0;
    u32 s, t, f;
    if (!b || b->magic != OGBX_MAGIC) return;
    __asm__ volatile ("1: ldrex %0, [%3]\n\tadd %1, %0, #1\n\tstrex %2, %1, [%3]\n\tcmp %2, #0\n\tbne 1b"
                      : "=&r"(s), "=&r"(t), "=&r"(f) : "r"(&b->seq) : "cc", "memory");
    u32 *e = b->e[s & (OGBX_N - 1u)];
    e[0] = (tag & 0xFFu) | (s << 8);
    e[1] = *(volatile u32 *)CM_MS_CLOCK;
    e[2] = w0; e[3] = w1; e[4] = w2; e[5] = w3; e[6] = w4; e[7] = w5;
    ogbx_clean((u32)e, 32u);
    ogbx_clean((u32)&b->seq, 4u);
}



IMG_FN static ogm_t *ogm_get(void)
{
    u32 p = ((volatile const u32 *)OGM_PAGE)[4];
    if (p < RAM_LO || p >= RAM_HI || (p & 3u) || ((volatile const u32 *)p)[5] != OGM_MAGIC) return 0;
    return (ogm_t *)p;
}

IMG_FN static u32 ogm_fhd24(void)
{
    u32 (*rd)(u32) = FW(u32 (*)(u32), OGM_SET_READ);
    return (u8)rd(0xC01u) == 1u && (u32)(u8)rd(0xC02u) - 2u < 5u && (u8)rd(0xC03u) == 0u;   /* D15: the family */
}

/* ---- D15: the 3:2 family: 50p, 30p, 25p, 24p (setting 0xC02 and context rate 3..6), in the stock 1080p order ---- */
#define OG15_R0      2u
#define OG15_N       5u
#define OGR(v)       ((u32)(v) - OG15_R0 < OG15_N)
#define OGA(a)       ((u32)(a) - 4u < 2u)   /* D17: image area FX 4 or DX 5 */
#define OG15_PICS    5u                     /* per rate: menu row, tile high, tile normal, HUD halo high, halo normal */

IMG_FN static u32 og15_rate(void)           /* the family rate the settings say; 60p becomes 50p, anything else 24p */
{
    u32 v = (u8)FW(u32 (*)(u32), OGM_SET_READ)(0xC02u);
    return OGR(v) ? v : OG15_R0 + OG15_N - 1u;
}

/* stock picture of a 1080p rate (24p 0xCC7 .. 60p 0xCD7; menu 0x273 .. 0x27B), ours once the table copy exists */
IMG_FN static u32 og15_pic(ogm_t *m, u32 rate, u32 k)
{
    if (m->tile_set == 1u) return m->icon_idx + (rate - OG15_R0) * OG15_PICS + k;
    if (!k) return 0x273u + 2u * (6u - rate);
    k -= 1u;                                                         /* 0, 2, 1, 3: no value table in image code */
    return 0xCC7u + 4u * (6u - rate) + (k >> 1) + ((k & 1u) << 1);
}

IMG_FN static u32 og15_text(char *b, u32 rate)          /* "1920x1280; 50p" */
{
    u32 n = 0u;
    en_w(b, &n, 0x30323931u); en_w(b, &n, 0x38323178u); en_w(b, &n, 0x00203B30u);
    if (rate == 2u) en_w(b, &n, 0x00003036u);
    else if (rate == 3u) en_w(b, &n, 0x00003035u);
    else if (rate == 4u) en_w(b, &n, 0x00003033u);
    else if (rate == 5u) en_w(b, &n, 0x00003532u);
    else en_w(b, &n, 0x00003432u);
    b[n++] = 'p'; b[n] = 0;
    return n;
}
IMG_FN static u32 og15_slot(u32 i) { return i == 4u ? SLOT_TITLE_V : i == 3u ? OGM_SLOT : 295u + i; }   /* rewritten each time the page opens */

IMG_FN static void ogm_icon_try(ogm_t *m);
IMG_FN static void og13_set(u16 *b, u32 n, u32 slot);

IMG_FN __attribute__((noinline)) static void ogm_label(ogm_t *m)
{
    char b[24];
    ogm_icon_try(m);
    if (!m->own_rows) return;
    for (u32 i = 0u; i < OG15_N; i++) {
        u32 *r = (u32 *)m->own_rows + i * 7u;
        u16 w[25];                                                   /* these slots also hold UTF-16 text of other pages */
        u32 n = og15_text(b, OG15_R0 + i);
        for (u32 j = 0u; j < n; j++) w[j] = (u16)b[j];
        og13_set(w, n, og15_slot(i));
        r[4] = (r[4] & ~(F_ASCII | F_UTF16)) | F_UTF16;
        r[5] = og15_pic(m, OG15_R0 + i, 0u);
    }
}

/* our pictures in the spare entries of the image-table copy, all or none */
IMG_FN static void ogm_icon_try(ogm_t *m)
{
    custom_disp_state *s = (custom_disp_state *)cm_get()->custom_state;
    u32 i;
    if (!m->pics || m->tile_set || !s || !s->lut_imgtab || *(volatile u32 *)m->icon_glob != s->lut_imgtab) return;
    volatile u32 *e = (volatile u32 *)s->lut_imgtab + m->icon_idx * 5u;
    const u32 *p = (const u32 *)m->pics;
    for (i = 0u; i < OG15_N * OG15_PICS; i++)
        if (e[5u * i] != 0x100u || (e[5u * i + 4u] && e[5u * i + 4u] != p[2u * i])) { m->tile_set = 2u; return; }
    for (i = 0u; i < OG15_N * OG15_PICS; i++) e[5u * i + 1u] = p[2u * i + 1u];
    __asm__ volatile("dsb sy" ::: "memory");
    for (i = 0u; i < OG15_N * OG15_PICS; i++) e[5u * i + 4u] = p[2u * i];
    __asm__ volatile("dsb sy" ::: "memory");
    m->tile_set = 1u;
}

/* movie i-menu size cell: the 13-row picture table with ours for the family's rates */
IMG_FN static void ogm_load(ogm_t *m);
IMG_FN static void ogm_store(ogm_t *m, u32 sel);
IMG_FN static u32 ogm_video_tile_shadow(void)
{
    ogm_t *m = ogm_get();
    if (!m || !m->sel || !ogm_fhd24()) return 0u;
    ogm_icon_try(m);
    if (m->tile_set != 1u) return 0u;
    const volatile u32 *src = (const volatile u32 *)0xC1864820u;
    for (u32 i = 0u; i < 13u * 5u; ++i) m->tile_shadow[i] = src[i];
    for (u32 i = 0u; i < 13u; ++i) {
        u32 d = src[i * 5u + 2u] - 0xCC7u;                              /* 4 per rate from 24p; +0 high, +2 normal */
        if (d < 4u * OG15_N && !(d & 1u)) m->tile_shadow[i * 5u + 2u] = og15_pic(m, 6u - (d >> 2), (d & 2u) ? 2u : 1u);
    }
    return (u32)m->tile_shadow;
}

/* O37: crash-surviving flight recorder (48 x 32B ring -> A:\SHUTTER\OGTRACE.BIN) */
#define OGTR_MAGIC 0x5254474Fu
#define OGTR_N     15u
typedef struct {
    u32 magic, flushed, busy, prev_ok;      /* +0x00 */
    u32 prev_len, flushes, errs, pad;       /* +0x10 */
    u32 f[16];                              /* +0x20 off-stack FS handle */
    char path[28];                          /* +0x60 */
    u32 hdr[2];                             /* +0x7C {OGTR_MAGIC, seq} + 15x32B = 488B <= 512B */
    u32 cur[OGTR_N][8];                     /* +0x84 15 x 32B = 480 B */
    u32 prev_hdr[2];                        /* +0x264 loaded from previous boot */
    u32 prev[OGTR_N][8];                    /* +0x26C */
} og_trace_t;
IMG_FN static void ogtr_log(ogm_t *m, u32 tag, u32 w0, u32 w1, u32 w2, u32 w3, u32 w4, u32 w5);
IMG_FN static void ogtr_flush(ogm_t *m);
IMG_FN static u32 og47_evr(void);
IMG_FN static void og47_evr_off(void);
IMG_FN static u32 og47_busy(ogm_t *m);
IMG_FN static void og47_nopend(ogm_t *m, u32 sel);
IMG_FN static u32 og48_running(ogm_t *m);
IMG_FN static u32 og13_on(ogm_t *m);
IMG_FN static void og13_page(ogm_t *m);
IMG_FN static void og32_apply(void);
IMG_FN static void og14_caption(u32 own);
IMG_FN static void og14_sync(ogm_t *m);
IMG_FN static void og14_enter(ogm_t *m);
IMG_FN static void og14_leave(ogm_t *m);

/* O29: direct Main Dial wrapper for video i-menu tile 1 (kind 0x3F, +0x14 = 0x104144DC).
 * No synchronous SD I/O inside GUI dial task; sel/rsv0 synced BEFORE live-view restart. */
IMG_FN static u32 ogm_dial_cb(u32 a0, u32 action, u32 a2, u32 a3, u32 *out_delta)
{
    ogm_t *m = ogm_get();
    if (!m || !m->dial_stock) return ((u32 (*)(u32, u32, u32, u32, u32 *))(0x104144DCu | 1u))(a0, action, a2, a3, out_delta);
    u32 (*stock)(u32, u32, u32, u32, u32 *) = (u32 (*)(u32, u32, u32, u32, u32 *))m->dial_stock;
    if (action != 0x40u && action != 0x41u) {
        u32 rc = stock(a0, action, a2, a3, out_delta);
        if (m->sel) {                                                /* quality: stock captions, our pictures */
            u32 q = (u8)FW(u32 (*)(u32), OGM_SET_READ)(0xC04u);
            og14_caption(0u);
            for (u32 i = 0u; i < OG15_N; i++)
                FW(void (*)(u32, u32), 0x1038E3B6u)(i, og15_pic(m, OG15_R0 + i, q ? 1u : 2u));
        }
        return rc;
    }
    /* D13: the dial never crosses between 16:9 and 3:2. D19: inside 3:2 it steps through the family and wraps, as stock. */
    if (m->sel) {
        u32 v = (u8)FW(u32 (*)(u32), OGM_SET_READ)(0xC02u), ok;
        u32 to = action == 0x40u ? (v == OG15_R0 ? OG15_R0 + OG15_N - 1u : v - 1u)
                                 : (v == OG15_R0 + OG15_N - 1u ? OG15_R0 : v + 1u);
        ok = ogm_fhd24() && OGR(to) && !(m->dial_dirty & 6u) && !FW(u32 (*)(u32, u32), 0x104B54A8u)(0x4Cu, 0u);
        m->dial_calls++;
        ogtr_log(m, 1u, action, m->sel, m->dial_dirty, og13_on(m), v, ok);
        if (ok) {
            FW(void (*)(u32, u32), 0x104560A4u)(0xC02u, to);
            m->dial_ts = *(volatile u32 *)CM_MS_CLOCK;
            if (out_delta) *out_delta = 1u;
        }
        og14_caption(1u);
        return ok;
    }
    if ((m->dial_dirty & 6u) || og13_on(m)) return 0u;
    return stock(a0, action, a2, a3, out_delta);
}

/* O5: the row choice on the card, A:\SHUTTER\OG2K.DAT = {'OG2K', sel}; built without .rodata literals */
#define OGM_FILE_MAGIC 0x4B32474Fu          /* 'OG2K' */
IMG_FN static void ogm_path(char *p)
{
    u32 n = 0u;
    p[n++] = 'A'; p[n++] = ':'; p[n++] = '\\';
    p[n++] = 'S'; p[n++] = 'H'; p[n++] = 'U'; p[n++] = 'T'; p[n++] = 'T'; p[n++] = 'E'; p[n++] = 'R'; p[n++] = '\\';
    p[n++] = 'O'; p[n++] = 'G'; p[n++] = '2'; p[n++] = 'K'; p[n++] = '.'; p[n++] = 'D'; p[n++] = 'A'; p[n++] = 'T';
    p[n] = 0;
}

/* D33: the movie set of custom DISP and the animation switch, as bits 6..31; 0 = all as delivered */
IMG_FN static u32 *og33_mem(void) { ogm_t *m = ogm_get(); return m ? m->cus : 0; }
IMG_FN static u32 og33_pack(ogm_t *m)
{
    cm_t *c = cm_get();
    u32 *p, f, k;
    if (!c) return m->word & ~63u;
    p = og33_set(c, 1u); f = CUSTOM_NORMALIZE(p[0] | CUSTOM_ENABLE_MASK); k = p[1];
    if (f == CUSTOM_DEFAULT_FLAGS && !(k & 0x771u) && !m->anim_off) return 0u;
    return 0x80000000u | (f & ~1u) << 6 | (m->anim_off ? 0u : 64u) | (k & 1u) << 26 | (CUSTOM_LOGICAL(k, 0u) & 3u) << 27 | (CUSTOM_LOGICAL(k, 1u) & 3u) << 29;
}
IMG_FN static void og33_unpack(ogm_t *m, u32 w)
{
    cm_t *c = cm_get();
    u32 *p;
    m->anim_off = !(w >> 6 & 1u);
    if (!c) return;
    p = og33_set(c, 1u);
    p[0] = CUSTOM_NORMALIZE(((w >> 6) & CUSTOM_PAGES_MASK) | CUSTOM_ENABLE_MASK);
    p[1] = (p[1] & ~0x771u) | (w >> 26 & 1u) | (w >> 27 & 3u) << 4 | (w >> 29 & 3u) << 8;
}
/* a page change while recording waits until the clip is finished: no other file is written meanwhile */
IMG_FN static void og33_store(void)
{
    ogm_t *m = ogm_get();
    if (!m || !m->cus[4] || !(m->rsv0 & 1u) || ((u32 (*)(void))(LP_FN_IS_REC | 1u))()) return;
    m->cus[4] = 0u;
    ogm_store(m, m->sel);
}

IMG_FN static void ogm_load(ogm_t *m)
{
    u32 f[16], d[2], len = 0u;
    char path[24];
    ogm_path(path);
    zero_words(f, 16u);
    FW(bind_fn, FW_BIND)(f, path);
    if ((u32)FW(open_fn, FW_OPEN)(f, 0u, 0u) != FS_OPEN_OK) {
        if (*(volatile u32 *)CM_MS_CLOCK >= 5000u) m->rsv0 |= 3u;
        return;
    }
    m->rsv0 |= 1u;
    d[0] = 0u; d[1] = 0u;
    u32 ok = FW(seek_fn, FW_SEEK)(f[2], 0u, 2u, &len) == 1 && len == 8u &&
             FW(readat_fn, FW_READAT)(f, d, 0u, 8u) == 1;
    FW(close_fn, FW_CLOSE)(f);
    if (!ok || d[0] != OGM_FILE_MAGIC || (!(d[1] >> 31) && d[1] > 63u)) { m->rsv0 |= 8u; return; }
    m->word = d[1];
    m->rsv0 = (m->rsv0 & ~0x7E00u) | 0x100u | ((d[1] & 63u) << 9);
    m->vrot = (d[1] >> 1) & 1u;
    m->rlong = (d[1] >> 2) & 1u;
    m->rborder = (d[1] >> 3) & 1u; m->upcnt = (d[1] >> 4) & 1u; m->vport = (d[1] >> 5) & 1u;
    if (d[1] >> 31) og33_unpack(m, d[1]);
    if (d[1] & 1u) { m->sel = 1u; m->rsv0 |= 4u; }
}

IMG_FN static void ogm_store(ogm_t *m, u32 sel)
{
    sel |= m->vrot << 1 | m->rlong << 2 | m->rborder << 3 | m->upcnt << 4 | m->vport << 5;
    u32 word = sel | og33_pack(m);
    if ((m->rsv0 & 0x100u) && m->word == word) return;                 /* the card already says so */
    if (!(m->rsv0 & 0x100u) && !word) return;                           /* no file and nothing to remember */
    u32 f[16], d[2], pos = ~0u, out = 0u;
    char path[24];
    ogm_path(path);
    zero_words(f, 16u);
    FW(bind_fn, FW_BIND)(f, path);
    if ((u32)FW(open_fn, FW_OPEN)(f, FS_WRITE_EXISTING, 0u) != FS_OPEN_OK) {
        zero_words(f, 16u);
        FW(bind_fn, FW_BIND)(f, path);
        if ((u32)FW(open_fn, FW_OPEN)(f, B51_OPEN_NEW, 0u) != FS_OPEN_OK) { m->rsv1 += 0x10000u; return; }
    }
    d[0] = OGM_FILE_MAGIC; d[1] = word;
    if (FW(seek_fn, FW_SEEK)(f[2], 0u, 0u, &pos) == 1 && pos == 0u)
        FW(write_fn, FW_WRITE)(f[2], d, 8u, &out);
    FW(close_fn, FW_CLOSE)(f);
    if (out != 8u) { m->rsv1 += 0x10000u; return; }
    m->rsv1 += 1u;
    m->word = word; m->cus[4] = 0u;
    m->rsv0 = (m->rsv0 & ~0x7E00u) | 0x100u | (sel << 9);
}

/* Page init (callback 0): label first; cursor on our row when it is the current choice, else stock. */
IMG_FN static u32 ogm_init(u32 page, u32 a1, u32 a2, u32 a3)
{
    ogm_t *m = ogm_get();
    if (!m) return 0u;
    m->inits += 1u;
    if (!(m->rsv0 & 1u)) ogm_load(m);                 /* O5: first open after power-up */
    ogm_label(m);
    if (!m->sel) return ((fn4)m->stock_init)(page, a1, a2, a3);
    m->own_inits += 1u;
    if (FW(u32 (*)(void), OGM_HOLD)() != 1u) FW(u32 (*)(u32, u32), OGM_CUR_SET)(page, OGM_ID + og15_rate() - OG15_R0);
    return FW(u32 (*)(u32, u32, u32), OGM_CUR_SHOW)(page, OGM_ID + og15_rate() - OG15_R0, 1u);
}

/* The new row: the stock 1080p 24p choice, then the flag. */
IMG_FN static u32 ogm_pick(u32 a, u32 b, u32 c, u32 d)
{
    ogm_t *m = ogm_get();
    if (!m) return 0u;
    if (!m->sel) return 0u;                           /* D13: the option page chooses, this row only confirms */
    m->picks += 1u;
    return ((fn4)m->stock_ok[OGM_FHD24])(a, b, c, d);
}

IMG_FN static u32 ogm_stock(u32 k, u32 a, u32 b, u32 c, u32 d)
{
    ogm_t *m = ogm_get();
    if (!m) return 0u;
    u32 was = og48_running(m);
    m->sel = 0u;
    m->stock_picks += 1u;
    ogm_store(m, 0u);                                 /* O5 */
    u32 rc = ((fn4)m->stock_ok[k])(a, b, c, d);
    ogbx_log(m, 17u, k, was, (u8)FW(u32 (*)(u32), OGM_SET_READ)(0xC01u), (u8)FW(u32 (*)(u32), OGM_SET_READ)(0xC02u), 0u, 0u);
    if (was && (u8)FW(u32 (*)(u32), OGM_SET_READ)(0xC01u) == 1u) {   /* O48: stays 1080p: no restart by itself */
        if (m->og1) ((volatile u32 *)m->og1)[26] = 0u;
        m->dial_dirty |= 2u; m->dial_ts = *(volatile u32 *)CM_MS_CLOCK;
    }
    return rc;
}

#define OGM_WRAP(k) \
    IMG_FN static u32 ogm_s##k(u32 a, u32 b, u32 c, u32 d) { return ogm_stock(k##u, a, b, c, d); }
OGM_WRAP(0)
OGM_WRAP(1)
OGM_WRAP(2)
OGM_WRAP(3)
OGM_WRAP(4)
OGM_WRAP(5)
OGM_WRAP(6)
OGM_WRAP(7)
#undef OGM_WRAP

/* O6: readout of the movie size chain (kinds 60-70); the stock answer is kept (research/opengate-2k) */
#define OG6_MAGIC 0x5236474Fu               /* 'OG6R' */
#define OG6_N     512u

IMG_FN static u32 og6_ok(u32 p)
{
    return !(p & 1u) && ((p >= 0x10000000u && p < 0x12200000u) || (p >= RAM_LO && p < RAM_HI - 16u));
}

IMG_FN static u32 og6_rd(u32 p)                 /* two u16 (outputs may be 2-aligned) */
{
    if (!og6_ok(p)) return 0xDEAD0000u;
    volatile const u16 *h = (volatile const u16 *)p;
    return h[0] | ((u32)h[1] << 16);
}

IMG_FN static void og6_log(u32 kind, u32 *r)
{
    u32 p0 = ((volatile const u32 *)OGM_PAGE)[4];
    if (p0 < RAM_LO || p0 >= RAM_HI || (p0 & 3u) || ((volatile const u32 *)p0)[5] != OGM_MAGIC) return;
    u32 *t = ((ogm_t *)p0)->og6;
    if (!t || t[0] != OG6_MAGIC) return;
    u32 d[5], k[8], i;
    d[0] = d[1] = d[2] = d[3] = d[4] = 0u;
    /* if-chain, not switch: heap-image code must not use .rodata jump / value tables */
    if (kind == 60u) { d[0] = og6_rd(r[1]); d[1] = og6_rd(r[1] + 4u); }
    else if (kind == 61u || kind == 62u) { d[0] = r[2]; d[1] = og6_rd(r[2]); d[2] = og6_rd(r[2] + 4u); }
    else if (kind == 67u) { d[0] = og6_rd(r[3]); d[1] = og6_rd(r[3] + 4u); d[2] = og6_rd(r[3] + 8u); }
    else if (kind == 63u || kind == 64u) d[0] = og6_rd(r[2]);
    else if (kind == 65u) { d[0] = og6_rd(r[0]); d[1] = og6_rd(r[1]); d[2] = og6_rd(r[2]); }
    else if (kind == 66u) { for (i = 0u; i < 5u; i++) d[i] = og6_rd(r[0] + 4u * i); }
    else if (kind == 68u) { d[0] = og6_rd(r[0]); d[1] = og6_rd(r[1]); }
    else if (kind == 69u) { d[0] = og6_rd(r[0] + 0x4CCu); d[1] = og6_rd(r[1]); }
    else if (kind == 70u) d[3] = og6_rd(r[1] + 0x4CCu);       /* O7: desc words are heap pointers (noise) */
    k[0] = kind; k[1] = r[17];
    for (i = 0u; i < 4u; i++) k[2u + i] = (r[i] >= RAM_LO && r[i] < RAM_HI) ? 0u : r[i];   /* stack / heap pointers vary */
    if (kind == 61u || kind == 62u) k[5] = 0u;                /* O7: r3 is not a result here */
    k[6] = d[0] ^ (d[1] << 1) ^ (d[2] << 2); k[7] = d[3] ^ (d[4] << 1);
    u32 ms = *(volatile u32 *)CM_MS_CLOCK;
    t[2] += 1u;
    u32 n = t[1];
    for (i = 0u; i < n && i < OG6_N; i++) {
        u32 *e = t + 8u + i * 16u;
        if ((e[0] & 0xFFu) != kind || e[3] != k[1]) continue;
        u32 j, same = 1u;
        for (j = 0u; j < 4u && same; j++)
            same = (((e[4u + j] >= RAM_LO && e[4u + j] < RAM_HI) || (j == 3u && (kind == 61u || kind == 62u))) ? 0u : e[4u + j]) == k[2u + j];
        for (j = 0u; j < 5u && same; j++) same = e[8u + j] == d[j];
        if (!same) continue;
        if ((e[0] >> 8) < 0xFFFFFFu) e[0] += 0x100u;
        e[2] = ms;
        return;
    }
    if (n >= OG6_N) { t[3] += 1u; return; }
    u32 *e = t + 8u + n * 16u;
    e[0] = kind | 0x100u; e[1] = ms; e[2] = ms; e[3] = r[17];
    for (i = 0u; i < 4u; i++) e[4u + i] = r[i];
    for (i = 0u; i < 5u; i++) e[8u + i] = d[i];
    e[13] = n;
    __asm__ volatile("dmb sy" ::: "memory");
    t[1] = n + 1u;
}

/* ---- D13: "video aspect" in the movie shooting menu ---- */
#define OG13_SLOT_ROW   296u                /* 296 "16:9", 297 "3:2" (rewritten each time the page opens) */
#define OG13_SLOT_ENTRY 260u                /* rewritten each time the movie menu opens */
#define OG13_ID_ENTRY   0x2FB0u
#define OG13_ID_ROW     0x2FB1u
#define OG13_LAYOUT1    0x115479F8u         /* the frame-size page's stock five-row layout with a left picture */
#define OG13_LAYOUT8    0x115478B8u

/* the frame-size page lists one family: stock tables, or our row alone */
IMG_FN static void og13_page(ogm_t *m)
{
    volatile u32 *h = (volatile u32 *)OGM_HDR;
    u32 own = m->own_rows;
    if (!own) return;
    if (m->sel ? h[3] == own : h[3] == OGM_ROWS) return;
    h[1] = m->sel ? OG13_LAYOUT1 : OG13_LAYOUT8;
    h[3] = m->sel ? own : OGM_ROWS;
    h[4] = m->sel ? m->own_maps : OGM_MAPS;
    __asm__ volatile("dmb sy" ::: "memory");
    h[5] = m->sel ? (OG15_N << 16) | OG15_N : OGM_COUNT;
}

IMG_FN static void og13_set(u16 *b, u32 n, u32 slot)
{
    b[n] = 0u;
    d7_menu_set(b, slot, HANS_STYLE);
    *(volatile u8 *)RUNTIME_STYLE = CM_RUSSIAN ? 16u : HANS_FONT;
}

/* D32: one text of og32_text.inc in the camera's language */
IMG_FN static void og32_say(ogm_t *m, u16 *b, u32 *n, u32 key)
{
    u32 r = UI_LANG_RESOURCE, k = r == 8u ? 0u : r == 9u ? 1u : r == 0u ? 2u : r == 11u ? 3u : 4u;
    const u16 *p = (const u16 *)(m->txt + (k * 14u + key) * 50u);
    for (k = 0u; m->txt && p[k] && *n < 24u; k++) hz_put(b, n, p[k]);
}
IMG_FN static void og32_colon(u16 *b, u32 *n)
{
    if (CM_HANS) hz_put(b, n, 0xFF1Au); else { hz_put(b, n, ':'); hz_put(b, n, ' '); }
}
IMG_FN static void og32_switch(ogm_t *m, u32 key, u32 on, u32 slot)
{
    u16 b[25];
    u32 n = 0u;
    og32_say(m, b, &n, key); og32_colon(b, &n); og32_say(m, b, &n, on ? 8u : 9u);
    og13_set(b, n, slot);
}
IMG_FN static void og13_name(u16 *b, u32 *n)
{
    og32_say(ogm_get(), b, n, 1u);
}

IMG_FN static void og13_value(u16 *b, u32 *n, u32 on)
{
    if (!on) { hz_put(b, n, '1'); hz_put(b, n, '6'); hz_put(b, n, ':'); hz_put(b, n, '9'); return; }
    hz_put(b, n, '3'); hz_put(b, n, ':'); hz_put(b, n, '2'); hz_put(b, n, ' ');
    og32_say(ogm_get(), b, n, 2u);
}

IMG_FN static void og13_entry_label(ogm_t *m)
{
    u16 b[25];
    u32 n = 0u;
    og13_name(b, &n);
    og32_colon(b, &n);
    og13_value(b, &n, m->sel);
    og13_set(b, n, OG13_SLOT_ENTRY);
}

/* movie menu page init (the stock callback is an empty function that returns its argument) */
IMG_FN static u32 og13_mv_init(u32 page, u32 a1, u32 a2, u32 a3)
{
    ogm_t *m = ogm_get();
    (void)a1; (void)a2; (void)a3;
    if (m) {
        if (!(m->rsv0 & 1u)) ogm_load(m);
        og13_page(m);
        og13_entry_label(m);
    }
    return page;
}

/* D29: third row: 竖拍自动转正：开 / 关 */
#define OG29_SLOT_ROW 295u                  /* rewritten each time the page opens */
#define OG29_ID_ROW   0x2F9Au
IMG_FN static void og29_label(ogm_t *m)
{
    og32_switch(m, 3u, m->vrot, OG29_SLOT_ROW);
}

/* D30: fourth row: 延长录制时长：开 / 关 */
#define OG30_SLOT_ROW 299u                  /* rewritten each time the page opens */
#define OG30_ID_ROW   0x2F9Bu
IMG_FN static void og30_label(ogm_t *m)
{
    og32_switch(m, 4u, m->rlong, OG30_SLOT_ROW);
}

/* D31: the page's title: 视频扩展 */
IMG_FN static void og31_title(u16 *b, u32 *n)
{
    og32_say(ogm_get(), b, n, 0u);
}
IMG_FN static void og31_l_rborder(ogm_t *m)
{
    og32_switch(m, 5u, m->rborder, 272u);
}
IMG_FN static void og31_l_upcnt(ogm_t *m)
{
    og32_switch(m, 6u, m->upcnt, 273u);
}
IMG_FN static void og31_l_vport(ogm_t *m)
{
    og32_switch(m, 7u, m->vport, 274u);
}

IMG_FN static u32 og33_aspect_hdr(void);
IMG_FN static u32 og33_video_ok(u32 a, u32 b, u32 d, u32 e);
IMG_FN static u32 og13_entry_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    ogm_t *m = ogm_get();
    u16 b[25];
    u32 n, k;
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !m || !m->sub_hdr) return 0u;
    if (((u32 (*)(void))(LP_FN_IS_REC | 1u))()) return 0u;
    og13_entry_label(m);
    for (k = 0u; k < 2u; k++) {
        n = 0u;
        if ((m->sel != 0u) == k) { hz_put(b, &n, '*'); hz_put(b, &n, ' '); }
        og13_value(b, &n, k);
        og13_set(b, n, OG13_SLOT_ROW + k);
    }
    og29_label(m);
    og30_label(m);
    og31_l_rborder(m);
    og31_l_upcnt(m);
    og31_l_vport(m);
    n = 0u; og31_title(b, &n); og13_set(b, n, SLOT_TITLE_V);
    if (c->title) ((volatile u32 *)c->title)[1] = 3u;               /* UTF-16 title, as the Live Photo page */
    c->title_slot = SLOT_TITLE_V;
    if (og33_aspect_hdr()) { n = 0u; og13_name(b, &n); og13_set(b, n, SLOT_TITLE_V); }
    ((volatile u32 *)PAGE0)[10] = og33_aspect_hdr() ? og33_aspect_hdr() : m->sub_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
    return 0u;
}

IMG_FN static u32 og13_pick(u32 on)
{
    ogm_t *m = ogm_get();
    if (!m || ((u32 (*)(void))(LP_FN_IS_REC | 1u))()) return 0u;
    if (!(m->rsv0 & 1u)) ogm_load(m);
    ogbx_log(m, 17u, 0x100u | on, m->sel, og13_on(m), 0u, 0u, 0u);
    if ((m->sel != 0u) != on) {
        if (on) {
            void (*wr)(u32, u32) = FW(void (*)(u32, u32), 0x104560A4u);
            og14_enter(m);
            if ((u8)FW(u32 (*)(u32), OGM_SET_READ)(0xC03u)) wr(0xC03u, 0u);
            wr(0xC02u, og15_rate());                                 /* 3:2 runs on the stock 1080p entries */
            wr(0xC01u, 1u);
        }
        m->sel = on;
        m->tries = 0u;
        og47_nopend(m, on);
        ogm_store(m, on);
        og13_page(m);
        og14_sync(m);
        ogm_label(m);
    }
    return og13_entry_ok(0u, 0u, 0u, 0u);                            /* show the page with the new mark */
}
IMG_FN static u32 og13_off_ok(u32 a, u32 b, u32 c, u32 d) { (void)a; (void)b; (void)c; (void)d; return og13_pick(0u); }
IMG_FN static u32 og13_on_ok(u32 a, u32 b, u32 c, u32 d) { (void)a; (void)b; (void)c; (void)d; return og13_pick(1u); }
IMG_FN static u32 og29_row_ok(u32 a, u32 b, u32 c, u32 d)
{
    ogm_t *m = ogm_get();
    (void)a; (void)b; (void)c; (void)d;
    if (!m || ((u32 (*)(void))(LP_FN_IS_REC | 1u))()) return 0u;
    if (!(m->rsv0 & 1u)) ogm_load(m);
    m->vrot = !m->vrot;
    ogm_store(m, m->sel);
    return og33_aspect_hdr() ? og33_video_ok(0u, 0u, 0u, 0u) : og13_entry_ok(0u, 0u, 0u, 0u);
}
IMG_FN static u32 og30_row_ok(u32 a, u32 b, u32 c, u32 d)
{
    ogm_t *m = ogm_get();
    (void)a; (void)b; (void)c; (void)d;
    if (!m || ((u32 (*)(void))(LP_FN_IS_REC | 1u))()) return 0u;
    if (!(m->rsv0 & 1u)) ogm_load(m);
    m->rlong = !m->rlong;
    ogm_store(m, m->sel);
    return og33_aspect_hdr() ? og33_video_ok(0u, 0u, 0u, 0u) : og13_entry_ok(0u, 0u, 0u, 0u);
}
IMG_FN static u32 og31_ok_rborder(u32 a, u32 b, u32 c, u32 d)
{
    ogm_t *m = ogm_get();
    (void)a; (void)b; (void)c; (void)d;
    if (!m || ((u32 (*)(void))(LP_FN_IS_REC | 1u))()) return 0u;
    if (!(m->rsv0 & 1u)) ogm_load(m);
    m->rborder = !m->rborder;
    ogm_store(m, m->sel);
    return og33_aspect_hdr() ? og33_video_ok(0u, 0u, 0u, 0u) : og13_entry_ok(0u, 0u, 0u, 0u);
}
IMG_FN static u32 og31_ok_upcnt(u32 a, u32 b, u32 c, u32 d)
{
    ogm_t *m = ogm_get();
    (void)a; (void)b; (void)c; (void)d;
    if (!m || ((u32 (*)(void))(LP_FN_IS_REC | 1u))()) return 0u;
    if (!(m->rsv0 & 1u)) ogm_load(m);
    m->upcnt = !m->upcnt;
    ogm_store(m, m->sel);
    return og33_aspect_hdr() ? og33_video_ok(0u, 0u, 0u, 0u) : og13_entry_ok(0u, 0u, 0u, 0u);
}
IMG_FN static u32 og31_ok_vport(u32 a, u32 b, u32 c, u32 d)
{
    ogm_t *m = ogm_get();
    (void)a; (void)b; (void)c; (void)d;
    if (!m || ((u32 (*)(void))(LP_FN_IS_REC | 1u))()) return 0u;
    if (!(m->rsv0 & 1u)) ogm_load(m);
    m->vport = !m->vport;
    ogm_store(m, m->sel);
    return og33_aspect_hdr() ? og33_video_ok(0u, 0u, 0u, 0u) : og13_entry_ok(0u, 0u, 0u, 0u);
}

/* ---- D14: the movie i menu follows the video aspect; no electronic VR in 3:2 ---- */
#define OG14_RATE    0xC182D630u            /* i-menu size window: 8 x {index, rate}; +0x40 slow, +0x80 size */
#define OG14_IMG_HI  0xC186A3A0u            /* 8 x {index, 0, picture, 0, 0} */
#define OG14_IMG_NM  0xC186A440u
#define OG14_CAPTION 0xC1871360u            /* dial strip captions: string resources 0x638..0x63F */
#define OG14_SLOT    297u                   /* our caption (the aspect page rewrites its own text when it opens) */

IMG_FN static u32 og14_fw(void) { return *(volatile const u32 *)0x12124648u == 0x35314744u; }    /* D15 stubs */

/* 3:2: the family in the OK window; 16:9: the stock tables */
IMG_FN static void og14_sync(ogm_t *m)
{
    volatile u32 *rate = (volatile u32 *)OG14_RATE, *size = (volatile u32 *)(OG14_RATE + 0x80u);
    volatile u32 *hi = (volatile u32 *)OG14_IMG_HI, *nm = (volatile u32 *)OG14_IMG_NM, i;
    u32 own = m->sel && og14_fw();
    if (rate[0] || size[0] || rate[14] != 7u || size[14] != 7u || rate[15] != 6u || size[15] != 1u ||
        hi[35] != 7u || nm[35] != 7u || (hi[4] && hi[4] != OG15_N)) return;   /* not the C1.50 tables */
    if (own) {
        ogm_icon_try(m);
        for (i = 0u; i < OG15_N; i++) {
            hi[5u * i + 2u] = og15_pic(m, OG15_R0 + i, 1u);
            nm[5u * i + 2u] = og15_pic(m, OG15_R0 + i, 2u);
            rate[2u * i + 1u] = OG15_R0 + i;
            size[2u * i + 1u] = 1u;
        }
        __asm__ volatile("dmb sy" ::: "memory");
        hi[4] = OG15_N;                                              /* the firmware's flag: last */
    } else if (hi[4]) {
        hi[4] = 0u;
        __asm__ volatile("dmb sy" ::: "memory");
        for (i = 0u; i < 3u; i++) {                                  /* 4K 30p, 25p, 24p */
            rate[2u * i + 1u] = 4u + i; size[2u * i + 1u] = 2u;
            hi[5u * i + 2u] = nm[5u * i + 2u] = 0xCF7u - 4u * i;
        }
        for (i = 3u; i < OG15_N; i++) {                              /* 1080p 60p, 50p */
            rate[2u * i + 1u] = i - 1u; size[2u * i + 1u] = 1u;
            hi[5u * i + 2u] = 0xCD7u - 4u * (i - 3u); nm[5u * i + 2u] = 0xCD9u - 4u * (i - 3u);
        }
    }
}

/* the strip's caption widget: type 3 = text slot, 1 = string resource (as stock) */
IMG_FN static void og14_caption(u32 own)
{
    const volatile u32 *st = (const volatile u32 *)0xC18287A4u;
    volatile u32 *cap = (volatile u32 *)OG14_CAPTION;
    u32 mode = ((u32 (*)(void))(0x1045509Eu | 1u))();
    if (own) {
        u16 b[25];
        char a[24];
        u32 n = og15_text(a, og15_rate());
        for (u32 i = 0u; i < n; i++) b[i] = (u16)a[i];
        og13_set(b, n, OG14_SLOT);
        for (u32 i = 0u; i < OG15_N; i++) cap[i] = OG14_SLOT;        /* the stock redraw after the dial takes this */
    }
    for (u32 pass = 0u; pass < 2u; ++pass) {
        ((void (*)(u32))(0x1038E484u | 1u))(pass ? 2u : 0u);
        const u32 cont = ((u32 (*)(void))(0x1038E478u | 1u))();
        if (!cont) continue;
        volatile u32 *w = ((volatile u32 *(*)(u32, u32))(0x10446EB8u | 1u))(st[pass ? 6u : 5u], cont);
        if (!w) continue;
        w[3] = own ? 3u : 1u;
        if (own) ((void (*)(volatile u32 *, u32))(0x1044736Eu | 1u))(w, OG14_SLOT);
    }
    if (mode == 1u) ((void (*)(u32))(0x1038E484u | 1u))(0u);
}

/* movie i menu, main grid (state 0x2F) */
IMG_FN static u32 og14_grid(void)
{
    const volatile u8 *st = (const volatile u8 *)0xC18287A4u;
    return st[1] == 0x2Fu && (u8)FW(u32 (*)(u32), OGM_SET_READ)(0x168Cu) == 1u;
}
/* 3:2 has no electronic VR */
IMG_FN static void og14_enter(ogm_t *m)
{
    void (*wr)(u32, u32) = FW(void (*)(u32, u32), 0x104560A4u);
    if (og47_evr()) { m->keep |= 1u; wr(0xC2Eu, 0u); }
}
/* the stock picture runs again */
IMG_FN static void og14_leave(ogm_t *m)
{
    void (*wr)(u32, u32) = FW(void (*)(u32, u32), 0x104560A4u);
    u32 k = m->keep;
    m->keep = 0u;
    if (k & 1u) wr(0xC2Eu, 1u);
    if (k & 2u) wr(0xB00u, 5u);
}
IMG_FN static u32 og14_locked(ogm_t *m) { return m && (m->sel || (m->dial_dirty & 6u) || og13_on(m)); }

/* OK (49) and dials (50..53) in the movie grid: 1 = ignore */
IMG_FN static u32 og14_block(u32 kind)
{
    ogm_t *m = ogm_get();
    if (!og14_locked(m) || !og14_grid()) return 0u;
    u32 item = FW(u32 (*)(void), 0x10410F06u)();
    if (item != 0x3Fu || kind != 49u) return 0u;
    return !og14_fw() || !m->sel || (m->dial_dirty & 6u);            /* sizes: only our own window */
}

/* O9: movie menu (page 0xF8) value pass: stock first, then our icon on the frame-size row while it is the choice */
#define OGM_MV_ROW      0x18F9u
#define OGM_ROW_INDEX   0x1044E5FAu         /* (page, row id) -> index or -1 */
#define OGM_LIST_CELL   0x10448E54u         /* (page[+0x24], index, column) -> widget */
IMG_FN static u32 ogm_mv_values(u32 a, u32 b, u32 d, u32 e)
{
    ogm_t *m = ogm_get();
    if (!m || !m->mv_stock) return 0u;
    u32 r = ((fn4)m->mv_stock)(a, b, d, e);
    m->mv_calls += 1u;
    if (!(m->rsv0 & 1u)) ogm_load(m);
    if (!a || !m->sel) return r;
    ogm_label(m);
    if (m->tile_set != 1u) { m->mv_miss += 1u; return r; }
    u32 idx = FW(u32 (*)(u32, u32), OGM_ROW_INDEX)(a, OGM_MV_ROW);
    if (idx == 0xFFFFFFFFu) { m->mv_miss += 0x100u; return r; }
    u32 w = FW(u32 (*)(u32, u32, u32), OGM_LIST_CELL)(*(volatile u32 *)(a + 0x24u), idx & 0xFFFFu, 0u);
    if (!w) { m->mv_miss += 0x10000u; return r; }
    FW(void (*)(u32, u32), WIDGET_SLOT)(w, og15_pic(m, og15_rate(), 0u));
    m->mv_hits += 1u;
    return r;
}

/* ---- O10: O1 core (research/opengate-2k/og2k_o1.inc) ---- */
#define DX_K_COPY    60u
#define DX_K_FRONTA  61u
#define DX_K_FRONTB  62u
#define DX_K_CAP     65u
#define DX_K_LAST    68u
#define OG_CTX       0xC18E62E4u
#define OG_MOV       0xC23A8CF8u
#define OG_AREA      0xC25043A8u            /* image area: 4 FX, 5 DX, 7 4K (camera-verified 2026-12-08) */
#define OG_PKT       0xBA13Au               /* mode 5 cmd 1: 81 00 11 <start u16> <rows u16> 0c */
#define OG_SIF       0x10D0u                /* SIF record 12 */
#define OG_CAP       0x449Cu                /* capture record 12 + 0x1C: x, y, w, h */
#define OG_POS       0x160290u              /* position table row 2: x, w, y, h */
#define OG_REC_A9    0x1167DEC0u
#define OG_REC_A5    0x1167DA58u
#define OG_REC_B9    0x1167F37Cu
#define OG17_REC(r, fx, len) ((r) == (fx) || (r) == (fx) + (len))     /* D17: FX record or its DX twin */
#define OG_SETUP_A   0x100BB242u
#define OG_SETUP_B   0x100BB24Cu
#define OG_ST0       344u
#define OG_ROWS0     1134u
#define OG_ST        8u                     /* O20: 344 - 14 x 24, as the photo live view */
#define OG_SROWS     1342u                  /* O20: sensor / SIF / capture rows; 8 + 3 x 1342 = 4034 */
#define OG_RTOP      8u                     /* O20: rows above the recording's 1324 (9 = centred, even for the colours) */
#define OG_ROWS      1324u                  /* 1134 x 7 / 6 = 1323, even */
#define OG_B7C       2645u                  /* D16: stock photo 3023 x 3/4 x 7/6 */
#define OG_MAGIC     0x4B32474Fu            /* 'OG2K' */
#define OG_VERSION   0x0001u                /* O1 */
#define OG_LOGN      16u
#define OG_HOLD      20u

typedef struct {
    u32 magic, version, state, want;        /* +0x00 state: 0 stock, 1 O1, 2 refused (unknown data), 3 bad pointer */
    u32 sets, clears, refusals, ticks;      /* +0x10 */
    u32 size, rate, area, base;             /* +0x20 last movie bytes seen */
    u32 lv_ok, fe_og, fe_code, setups;      /* +0x30 */
    u32 sub_a, sub_b, sub_other, h65_hit;   /* +0x40 */
    u32 h61, h62, h65, raw_want;            /* +0x50 */
    u32 off_ticks, log_n, rsv0, rsv1;       /* +0x60 */
    u32 log[OG_LOGN * 2];                   /* +0x70 ticks, kind | code << 8 | area << 16 | flags << 24 */
    u8 a9[0x178];                           /* +0xF0 */
    u8 b9[0x94];                            /* +0x268 */
} og_t;

IMG_FN static u32 og_u16(volatile const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }

IMG_FN static void og_put(volatile u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    __asm__ volatile ("dsb sy\nmcr p15, 0, %0, c7, c10, 1\nmcr p15, 0, %1, c7, c10, 1\ndsb sy"
                      :: "r"((u32)p & ~31u), "r"((u32)(p + 1) & ~31u) : "memory");   /* DCCMVAC */
}

IMG_FN static void og_set16(u8 *p, u32 off, u32 v) { p[off] = (u8)v; p[off + 1u] = (u8)(v >> 8); }
IMG_FN static void og_set32(u8 *p, u32 off, u32 v) { og_set16(p, off, v & 0xFFFFu); og_set16(p, off + 2u, v >> 16); }

/* D16: the four places where sensor mode 5 and mode 6 differ; k = 0..3 */
#define OG16_NOR     0x13E80000u            /* the drive data the firmware loads into RAM; only read here */
IMG_FN static u32 og16_at(u32 k, u32 six)   /* offset in the drive data */
{
    if (k == 0u) return 0xBA130u + six * 0x100u;                    /* main sensor packet (cmd 1) */
    if (k == 1u) return 0x10D0u + six * 0xA0u;                      /* SIF record 12 / 14 */
    if (k == 2u) return 0x44A2u + six * 0xC0u;                      /* capture record 12 / 14: rows */
    if (k == 3u) return 0xB8330u + six * 0xA0u;                     /* line timing, group 4 / 5 */
    /* D25: the tables stock picks by mode and ISO (movie: other ones from ISO 1600 up; photo live view: one set) */
    if (k == 4u) return 0xB8C70u + six * 0x160u;                    /* analog record 7 / 9 */
    if (k == 5u) return 0xB8D20u + six * 0xB0u;                     /* analog record 8 / 9 */
    if (k == 6u) return 0xB9340u + six * 0x60u;                     /* helper record 7 / 9 */
    if (k == 7u) return 0xB9370u + six * 0x30u;                     /* helper record 8 / 9 */
    if (k == 8u) return 0xB8700u + six * 0x50u;                     /* analog gain curve 2 / 3 */
    if (k == 9u) return 0xB95C0u + six * 0xA0u;                     /* digital gain curve 2 / 3 */
    return 0xB9748u + six * 2u;                                     /* gain limit 4 / 5 */
}
#define OG25_SETS    11u
/* lengths / 2, one byte each; no value table: heap-image code cannot read one */
IMG_FN static u32 og16_len(u32 k)
{
    u32 w = k < 4u ? 0x50012850u : k < 8u ? 0x18185858u : 0x00015028u;
    return ((w >> (8u * (k & 3u))) & 0xFFu) * 2u;
}

/* NOR holds the C1.50 drive data these offsets were read from */
IMG_FN static u32 og16_nor_ok(void)
{
    volatile const u8 *n = (volatile const u8 *)OG16_NOR;
    volatile const u8 *p = n + 0xBA13Au, *t = n + 0xB8330u;
    return p[0] == 0x81u && p[1] == 0u && p[2] == 0x11u && og_u16(p + 3) == OG_ST0 && og_u16(p + 5) == OG_ROWS0 && p[7] == 0x0Cu &&
           p[0x100] == 0x81u && !og_u16(p + 0x103) && !og_u16(p + 0x105) && p[0x107] == 0x0Eu &&
           og_u16(n + 0x10EAu) == OG_ROWS0 && og_u16(n + 0x118Au) == OG_SROWS &&
           og_u16(n + 0x44A2u) == OG_ROWS0 && og_u16(n + 0x4562u) == OG_SROWS &&
           og_u16(t + 2) == 923u && og_u16(t + 6) == 1268u && og_u16(t + 0xA2) == 800u && og_u16(t + 0xA6) == 1494u &&
           og_u16(n + 0xB8658u) == 0x36u && og_u16(n + 0xB8D20u) == 0x4Bu && og_u16(n + 0xB8DD0u) == 0x258u &&
           og_u16(n + 0xB9748u) == 0xE00u && og_u16(n + 0xB974Au) == 0xF08u;      /* D25 */
}

IMG_FN static u32 og16_same(volatile const u8 *d, u32 six)
{
    volatile const u8 *n = (volatile const u8 *)OG16_NOR;
    for (u32 k = 0u; k < OG25_SETS; k++) {
        volatile const u8 *a = d + og16_at(k, 0u), *b = n + og16_at(k, six);
        for (u32 i = 0u, l = og16_len(k); i < l; i++) if (a[i] != b[i]) return 0u;
    }
    return 1u;
}

/* 0 = stock set, 1 = photo sensor set in the mode-5 places, 2 = anything else (never written) */
IMG_FN static u32 og_classify(volatile u8 *d)
{
    volatile u8 *pos = d + OG_POS;
    if (!og16_nor_ok()) return 2u;
    if (og_u16(pos) != 0u || og_u16(pos + 2) != 2012u || og_u16(pos + 4) != 104u || og_u16(pos + 6) != 1134u) return 2u;
    return og16_same(d, 0u) ? 0u : og16_same(d, 1u) ? 1u : 2u;
}

IMG_FN static void og_write(volatile u8 *d, u32 on)
{
    volatile const u8 *n = (volatile const u8 *)OG16_NOR;
    for (u32 j = 0u; j < OG25_SETS; j++) {
        u32 k = OG25_SETS - 1u - j, l = og16_len(k);                            /* the packet last */
        volatile u8 *a = d + og16_at(k, 0u);
        volatile const u8 *b = n + og16_at(k, on);
        for (u32 i = 0u; i < l; i++) a[i] = b[i];
        __asm__ volatile ("dsb sy" ::: "memory");
        for (u32 p = (u32)a & ~31u; p < (u32)a + l; p += 32u)
            __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(p) : "memory");
        __asm__ volatile ("dsb sy" ::: "memory");
    }
}

/* six windows of widths w (packed nibbles, first in the low nibble) */
IMG_FN static void og_hset(u8 *f, u32 w)
{
    u32 i, s0 = 0, k;
    for (i = 0; i < 7u; i++) { og_set32(f, i * 4u, 0u); og_set32(f, 0x1Cu + i * 4u, 0u); }
    for (i = 0; i < 24u; i++) f[0x38u + i] = 0u;
    for (i = 0; i < 6u; i++) {
        k = (w >> (4u * i)) & 0xFu;
        og_set32(f, i * 4u, ((1u << k) - 1u) << s0);
        og_set32(f, 0x1Cu + i * 4u, 1u << (s0 + k - 1u));
        if (k == 2u) { f[0x38u + s0] = 64u; f[0x39u + s0] = 64u; }
        else { f[0x38u + s0] = 32u; f[0x39u + s0] = 64u; f[0x3Au + s0] = 32u; }
        s0 += k;
    }
}

/* one vertical set: three phases of t taps (packed nibbles) */
IMG_FN static void og_vset(u8 *b, u32 set, u32 t)
{
    u32 i, k, c = 0;
    u8 *tp = b + (set ? 0x44u : 0x1Cu), *cp = b + (set ? 0x54u : 0x2Cu);
    for (i = 0; i < 16u; i++) tp[i] = 0u;
    for (i = 0; i < 24u; i++) cp[i] = 0u;
    for (i = 0; i < 3u; i++) {
        k = (t >> (4u * i)) & 0xFu;
        tp[i] = (u8)k; tp[8u + i] = (u8)k;
        if (k == 2u) { cp[c] = 64u; cp[c + 1u] = 64u; }
        else { cp[c] = 32u; cp[c + 1u] = 64u; cp[c + 2u] = 32u; }
        c += k;
    }
}

IMG_FN static void og_init(og_t *x)
{
    u32 i;
    u8 *a = x->a9, *b = x->b9;
    const volatile u8 *s;
    for (i = 0; i < sizeof(og_t) / 4u; i++) ((u32 *)x)[i] = 0u;
    x->magic = OG_MAGIC;
    x->version = OG_VERSION;
    s = (const volatile u8 *)OG_REC_A9;
    for (i = 0; i < 0x178u; i++) a[i] = s[i];
    s = (const volatile u8 *)OG_REC_B9;
    for (i = 0; i < 0x94u; i++) b[i] = s[i];
    s = (const volatile u8 *)OG_REC_A5;
    for (i = 0x18u; i < 0x28u; i++) a[i] = s[i];     /* resample mode words (live-view record) */
    og_set16(a, 0x00u, OG_ROWS); og_set16(a, 0x02u, OG_RTOP);       /* columns 2012 at x 0 stay stock */
    og_hset(a + 0xD0u, 0x222222u);          /* 1:1: six 2-tap windows tiling P 12 */
    og_hset(a + 0x120u, 0x222222u);
    og_set16(a, 0x170u, 2012u); og_set16(a, 0x172u, 2012u); og_set16(a, 0x174u, 0x0809u); og_set16(a, 0x176u, 12u);
    og_set16(b, 0x00u, 1u); og_set16(b, 0x04u, 0x0301u); og_set16(b, 0x06u, 0x0100u);
    og_set16(b, 0x16u, OG_ROWS); og_set16(b, 0x1Au, 2012u);
    og_vset(b, 0u, 0x232u);                 /* set 0: 2+3+2 */
    og_vset(b, 1u, 0x223u);                 /* set 1: 3+2+2 */
    og_set16(b, 0x6Cu, OG_ROWS0); og_set16(b, 0x6Eu, 1u);
    og_set16(b, 0x78u, 24u); og_set16(b, 0x7Au, 7u); og_set16(b, 0x7Cu, OG_B7C); og_set16(b, 0x7Eu, 6u);
    for (i = (u32)x & ~31u; i < (u32)x + sizeof(og_t); i += 32u)
        __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(i) : "memory");
    __asm__ volatile ("dsb sy" ::: "memory");
}

/* Pure part of the watch (unit-tested in Unicorn). */
IMG_FN static void og_step(og_t *x, u32 base, volatile const u8 *mov, volatile const u8 *area, u32 timed)
{
    u32 st, want, raw;
    volatile u8 *d;
    x->size = mov[0x85]; x->rate = mov[0xA9]; x->area = area[0]; x->base = base;
    /* O10: only the open-gate row (x->rsv0 = ogm_t.sel, set by og10_watch), 1080p 24p, FX */
    raw = x->rsv0 != 0u;                    /* O17: the choice itself; og17_live() checks the mode */
    x->raw_want = raw;
    if (raw) { x->want = 1u; x->off_ticks = 0u; }
    else if (timed) {
        if (x->off_ticks < OG_HOLD) x->off_ticks++;
        if (x->off_ticks >= OG_HOLD) x->want = 0u;
    }
    if (timed) x->ticks++;
    want = x->want || x->fe_og;             /* keep 1324 rows while the front end runs the O1 records */
    if (base < 0xC0000000u || base > 0xDFE00000u || (base & 0xFFFu)) { x->state = 3u; return; }
    d = (volatile u8 *)base;
    st = og_classify(d);
    if (st == 2u) { if (x->state != 2u) x->refusals++; x->state = 2u; return; }
    if (st != want && !x->rsv1) {           /* O17: never under a running mode-5 sensor */
        og_write(d, want);
        if (want) x->sets++; else x->clears++;
        st = og_classify(d);
    }
    x->state = st;
}

IMG_FN static u32 og17_rec(og_t *x);
IMG_FN static u32 og_use(og_t *x, u32 code, u32 area)
{
    return code == 9u && OGA(area) && og17_rec(x);
}

IMG_FN static void og_log(og_t *x, u32 kind, u32 code, u32 area, u32 flags)
{
    u32 k = x->log_n % OG_LOGN;
    x->log[k * 2u] = x->ticks;
    x->log[k * 2u + 1u] = kind | (code & 0xFFu) << 8 | (area & 0xFFu) << 16 | flags << 24;
    x->log_n++;
}

/* r = saved r0..r12 of the firmware stub, r[17] = caller's return address */
IMG_FN static void og_hook(og_t *x, u32 kind, u32 *r, u32 base, volatile const u8 *mov, volatile const u8 *area)
{
    if (!x || x->magic != OG_MAGIC) return;
    if (kind == DX_K_CAP) {                 /* r[0] desc {code, area}, r[1] size out, r[2] offset out */
        volatile const u8 *desc = (volatile const u8 *)r[0];
        volatile u16 *sz = (volatile u16 *)r[1], *of = (volatile u16 *)r[2];
        x->h65++;
        if (!desc || !sz || !of || desc[0] != 9u || !OGA(desc[1])) return;
        if (!og_use(x, 9u, desc[1]) || sz[0] != 2012u || sz[1] != OG_ROWS0 || of[0] != 0u || of[1] != 0u) return;
        sz[1] = OG_SROWS;
        x->h65_hit++;
        return;
    }
    if (kind == DX_K_FRONTA || kind == DX_K_FRONTB) {
        u32 code = r[0], ar = r[1], caller = r[17] & ~1u, use, pre;
        if (kind == DX_K_FRONTA) x->h61++; else x->h62++;
        if (kind == DX_K_FRONTA && caller == OG_SETUP_A) {
            x->setups++;
            pre = x->state;
            og_step(x, base, mov, area, 0u);
            /* live view: code 3 (full-height 3:1) means the sensor gets mode 5 again at record start;
               code 5 (sensor already mode 5) only counts when the O1 set was in place before this setup */
            if (code != 9u) x->lv_ok = x->state == 1u && (code == 3u || pre == 1u);
            use = og_use(x, code, ar);
            og_log(x, kind, code, ar, use | x->state << 1 | x->want << 3 | x->lv_ok << 4 | (pre & 3u) << 5);
        } else if (kind == DX_K_FRONTB && caller == OG_SETUP_B) {
            use = og_use(x, code, ar);
            x->fe_og = use;
            x->fe_code = code;
            og_log(x, kind, code, ar, use | x->state << 1 | x->want << 3 | x->lv_ok << 4);
        } else {
            use = og_use(x, code, ar);
            if (use) x->sub_other++;
        }
        if (!use) return;
        if (kind == DX_K_FRONTA) {
            if (!OG17_REC(r[2], OG_REC_A9, 0x178u)) return;
            r[2] = (u32)x->a9; x->sub_a++;
        } else {
            if (!OG17_REC(r[2], OG_REC_B9, 0x94u)) return;
            r[2] = (u32)x->b9; x->sub_b++;
        }
    }
}



/* ---- O15: open-gate live view 4:3 into a 1508 x 988 buffer, FX screen frame ---- */
#define OG16_LVROWS  1342u                  /* O20: = photo */
#define OG16_LVTOP   0u
#define OG17_CROP    112u                   /* (344 - 8) / 3: the stock first row inside the open-gate readout */
#define OG15_REC_B5  0x1167F1C0u
#define OG15_MAGIC   0x3531474Fu            /* 'OG15' */
typedef struct {
    u32 magic, use5, frame, off_ticks;      /* +0x00 use5: code 5 runs our records; frame: last fit was ours */
    u32 tries, injects, fits, lcd;          /* +0x10 */
    u32 evf, other, n61, n62;               /* +0x20 */
    u32 n65, r0, r1, ready;                 /* +0x30 last stock rectangle */
    u8 b5[0x94];                            /* +0x40 */
    u8 a5[0x178];                           /* +0xD4 */
    u32 fam, loaded, code, t_set;           /* +0x24C running family, sensor set it started with, last change */
    u32 away, crops, cancels, rsv;          /* +0x25C */
    u8 a5c[0x178], a9c[0x178];              /* +0x26C stock picture from the open-gate readout */
    u32 lv, plan_ms, fixes, asks;           /* +0x55C O19: 988-row live view 0 undecided 1 yes 2 no */
    u32 n64, n66, n68, n69, n72, tn, pend, psel;/* +0x56C */
    u32 tl[32][5];                          /* +0x58C time line */
    u8 c5lv[0x264];                         /* O21: stable C5 copy with three tall helper geometries */
    u32 prow, t81, evr_off, trips;          /* O47: rows of the last 1080p plan, last replan, VR cancels, forced plans */
    u32 k82, snap_og, snap_st, menu_trips;  /* O48 counters */
    u32 hb, hb_ms;                          /* D12 heartbeat */
    u32 t61;                                /* D13: last live-view / movie setup (kind 61) */
    u32 snap_key;                           /* D16: last logged kind-64 answer */
    u32 af_tab, af_on, af_key;              /* D18: focus-area set for 3:2 */
    u32 sent, resent;                       /* D22: set in the last mode-5 sensor packet: 1 stock, 2 ours; repairs */
    u32 conv, smp_left, smp_base;           /* D20: focus rectangles converted, frames still to sample */
} og15_t;

#define OG47_EVR     0xC2Eu                 /* electronic VR: 0 off, 1 on (video i-menu item 0x0E) */
IMG_FN static u32 og47_evr(void) { return (u8)FW(u32 (*)(u32), 0x10456098u)(OG47_EVR) != 0u; }
IMG_FN static void og47_evr_off(void)
{
    if (og47_evr()) FW(void (*)(u32, u32), 0x104560A4u)(OG47_EVR, 0u);
}
IMG_FN static u32 og13_on(ogm_t *m)         /* the open-gate picture runs */
{
    og15_t *y = (og15_t *)m->og15;
    return y && y->magic == OG15_MAGIC && y->lv == 1u;
}
IMG_FN static u32 og47_busy(ogm_t *m)       /* a live-view restart began less than 400 ms ago */
{
    og15_t *y = (og15_t *)m->og15;
    return y && y->magic == OG15_MAGIC && *(volatile u32 *)CM_MS_CLOCK - y->t81 < 400u;
}
IMG_FN static u32 og48_running(ogm_t *m)    /* the open-gate picture or sensor window is in use */
{
    og15_t *y = (og15_t *)m->og15;
    og_t *x = (og_t *)m->og1;
    return (y && y->magic == OG15_MAGIC && y->lv == 1u) || (x && x->state == 1u);
}
/* settings + 0x2CD0 holds the size query of the settings builders (before kind 81): a 1080p FX movie block? */
IMG_FN static u32 og48_snap(u32 o)
{
    if (o < RAM_LO + 0x2CD0u || o >= RAM_HI || (o & 1u)) return 0u;
    volatile const u8 *s = (volatile const u8 *)(o - 0x2CD0u);
    return s[0] == 1u && OGA(s[0x4CCu]) && s[0x4CDu] == 1u;
}
/* what kind 81 will decide for these settings */
IMG_FN static u32 og48_target(og_t *x, volatile const u8 *s)
{
    u32 base = *(volatile const u32 *)(OG_CTX + 0x18u);
    if (!x || !OGR(s[0x4CEu]) || !x->rsv0 || og47_evr()) return 0u;
    if (base < 0xC0000000u || base > 0xDFE00000u || (base & 0xFFFu)) return 0u;
    return og_classify((volatile u8 *)base) != 2u;
}
IMG_FN static void og47_nopend(ogm_t *m, u32 sel)  /* a dial change: no 3:2 frame before the restart */
{
    og15_t *y = (og15_t *)m->og15;
    if (y && y->magic == OG15_MAGIC) { y->psel = sel; y->pend = 0u; }
}

IMG_FN static void og15_init(og15_t *y)
{
    u32 i;
    const volatile u8 *s = (const volatile u8 *)OG15_REC_B5;
    for (i = 0; i < sizeof(og15_t) / 4u; i++) ((u32 *)y)[i] = 0u;
    for (i = 0; i < 0x94u; i++) y->b5[i] = s[i];
    s = (const volatile u8 *)OG_REC_A5;
    for (i = 0; i < 0x178u; i++) y->a5[i] = s[i];
    og_set16(y->a5, 0x00u, OG16_LVROWS); og_set16(y->a5, 0x02u, OG16_LVTOP);
    for (i = 0; i < 0x178u; i++) { y->a5c[i] = s[i]; y->a9c[i] = ((const volatile u8 *)OG_REC_A9)[i]; }
    og_set16(y->a5c, 0x02u, OG17_CROP); og_set16(y->a9c, 0x02u, OG17_CROP);
    y->code = 0xFFu; y->psel = 0xFFu;
    og_set16(y->b5, 0x16u, OG16_LVROWS); og_set16(y->b5, 0x6Cu, 1006u);
    og_set16(y->b5, 0x7Cu, 3023u);          /* D16: output row period of the stock photo live view */
    s = (const volatile u8 *)0x11682B44u;       /* video: all non-helper controls preserved */
    for (i = 0; i < sizeof(y->c5lv); i++) y->c5lv[i] = s[i];
    s = (const volatile u8 *)0x11681CECu;          /* photo: native scale and extent for 3:2 input */
    for (i = 0x118u; i < 0x16Cu; i++) y->c5lv[i] = s[i];
    for (i = (u32)y & ~31u; i < (u32)y + sizeof(og15_t); i += 32u)
        __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(i) : "memory");
    __asm__ volatile ("dsb sy" ::: "memory");
    y->magic = OG15_MAGIC;
    y->ready = 1u;
}

IMG_FN static u32 og17_fam(u32 code, u32 area) { return (code == 5u || code == 9u) && OGA(area); }

/* the movie context says 1080p 24p FX (bytes read by og_step: every tick and at each setup) */
IMG_FN static u32 og17_live(og_t *x) { return x->size == 1u && OGR(x->rate) && OGA(x->area); }

/* our records for this code? The bytes may vanish during a recording: then the running choice stays */
IMG_FN static u32 og17_use(og_t *x, og15_t *y, u32 code)
{
    return y->loaded && ((x->rsv0 && og17_live(x)) || (code == 9u && x->fe_og && x->fe_code == 9u && y->code == 9u));
}

/* O1's og_hook asks this for code 9 (record a / b, capture size) */
IMG_FN static u32 og17_rec(og_t *x)
{
    ogm_t *m = ogm_get();
    og15_t *y = m ? (og15_t *)m->og15 : 0;
    return y && y->magic == OG15_MAGIC && og17_use(x, y, 9u);
}

#define OG19_OUT     1006u
#define OG20_WTOP    87u                    /* stock picture inside our buffer: (344 + 12 - 8) / 3 x 3 / 4 */
#define OG19_SET     0xC3B34558u            /* the live capture settings (every start, camera log O7) */
#define OG19_LCD     0xC23802F4u            /* the manager's rectangle */

IMG_FN static u32 og15_active(og_t *x);

/* the picture is the open-gate one right now (else our buffer shows its stock 16:9 part) */
IMG_FN static u32 og20_full(og_t *x)
{
    return x->rsv0 && *(volatile const u8 *)(OG_MOV + 0x85u) == 1u && OGR(*(volatile const u8 *)(OG_MOV + 0xA9u)) &&
           OGA(*(volatile const u8 *)OG_AREA);
}

/* the decision for a live-view start, from what is true right now */
IMG_FN static u32 og19_want(og_t *x, og15_t *y)
{
    u32 in = y->fam ? y->loaded : (x->state == 1u && *(volatile u32 *)CM_MS_CLOCK - y->t_set >= 120u);
    return in && x->rsv0 && *(volatile const u8 *)(OG_MOV + 0x85u) == 1u && OGR(*(volatile const u8 *)(OG_MOV + 0xA9u)) &&
           OGA(*(volatile const u8 *)OG_AREA);
}

IMG_FN static u32 og19_lv(og_t *x, og15_t *y)
{
    if (!y->lv) y->lv = og19_want(x, y) ? 1u : 2u;
    return y->lv == 1u;
}

/* D20: stock 0x101BBE0A has cut a focus rectangle to 16:9 (r[6] = height x 256, [sp + 12] = top x 256); 3:2 needs neither */
#define OG20_FULLW   (6016u << 8)
#define OG20_CUTH    (3384u << 8)
#define OG20_FULLH   (4016u << 8)
IMG_FN static u32 og20_conv(og_t *x, og15_t *y, u32 *r)
{
    volatile const u8 *d = (volatile const u8 *)r[0];
    if ((r[17] & ~1u) != 0x101BBEECu || !d || !OGA(d[1]) || !r[8] || (r[8] & 3u)) return 0u;
    if (r[4] != OG20_FULLW || r[6] != OG20_CUTH) return 0u;
    if (!(d[0] == 5u ? og19_lv(x, y) && og20_full(x) : d[0] == 9u && og17_use(x, y, 9u))) return 0u;
    int top = ((volatile const int *)r[8])[1], cut = top - (int)((OG20_FULLH - OG20_CUTH) / 2u);
    if (cut < 0) cut = 0;
    if ((int)r[21] != cut) return 0u;
    y->conv++;
    if (d[0] == 5u && d[1] == 5u) {         /* DX live view: stock adds the 16:9 margins (149 rows); photo DX has 175: */
        r[21] = (u32)top + 40747u; r[6] = 4334u << 8;               /* 26 rows more here, of 708 = 1006 - 2 x 149 */
        return 2u;
    }
    r[21] = (u32)top; r[6] = OG20_FULLH;
    return 1u;
}

/* D20: what the finished live-view frames after photo mode look like: Y U V means and Y spread in 4 rows */
IMG_FN static void og20_sample(og15_t *y, u32 base)
{
    u32 old = y->smp_base, k, i, w[3], sp = 0u;
    if (!y->smp_left || base == old) return;
    y->smp_base = base; y->smp_left--;
    if (old < 0x80000000u || old >= 0xF4000000u) return;
    w[0] = w[1] = w[2] = 0u;
    for (k = 0u; k < 4u; k++) {
        u32 row = k == 0u ? 400u : k == 1u ? 860u : k == 2u ? 930u : 1000u, s = 0u, u = 0u, v = 0u, lo = 255u, hi = 0u;
        for (i = 0u; i < 32u; i++) {
            u32 c = *(volatile const u8 *)(old + row * 1520u + 20u + 46u * i);
            volatile const u8 *q = (volatile const u8 *)(old + 1520u * OG19_OUT + (row / 2u) * 1520u + 20u + 46u * i);
            s += c; u += q[0]; v += q[1];
            if (c < lo) lo = c;
            if (c > hi) hi = c;
        }
        w[0] |= (s >> 5) << (8u * k); w[1] |= (u >> 5) << (8u * k); w[2] |= (v >> 5) << (8u * k); sp |= (hi - lo) << (8u * k);
    }
    ogbx_log(ogm_get(), 22u, old, w[0], w[1], w[2], sp, y->smp_left);
}

/* 1 stock 16:9, 2 ours, 0 anything else */
IMG_FN static u32 og19_shape(volatile const s16 *q)
{
    if (q[0] != 0) return 0u;
    if (q[2] == 720) return q[1] == 38 && q[3] == 442 ? 1u : q[1] == 0 && q[3] == 480 ? 2u : 0u;
    if (q[2] == 1280) return q[1] == 120 && q[3] == 840 ? 1u : q[1] == 54 && q[3] == 906 ? 2u : 0u;
    return 0u;
}

IMG_FN static void og19_put(volatile s16 *q, u32 ours)
{
    if (q[2] == 720) { q[1] = ours ? 0 : 38; q[3] = ours ? 480 : 442; }
    else { q[1] = ours ? 54 : 120; q[3] = ours ? 906 : 840; }
}

/* the settings' copy follows the manager when the manager already fits the running picture */
IMG_FN static void og19_sync(og_t *x, og15_t *y)
{
    volatile const u8 *s = (volatile const u8 *)OG19_SET;
    volatile s16 *c = (volatile s16 *)(OG19_SET + 0xC4u);
    u32 goal = og15_active(x) ? 2u : 1u, k;
    if (s[0] != 1u || s[1] != 0u || !OGA(s[0x4CCu]) || s[0x4CDu] != 1u) return;
    k = og19_shape(c);
    if (k && k != goal && og19_shape((volatile const s16 *)OG19_LCD) == goal &&
        c[2] == ((volatile const s16 *)OG19_LCD)[2]) { og19_put(c, goal == 2u); y->fixes++; }
}

/* sizes asked before and around a live-view start; code 5 / area 4 only */
IMG_FN static void og19_sizes(og_t *x, og15_t *y, u32 kind, u32 *r)
{
    if (kind == 64u) {
        volatile u16 *o = (volatile u16 *)r[2];
        if (r[0] == 5u && OGA(r[1]) && o && o[0] == 1508u && o[1] == 850u) {
            u32 big;
            if (og48_snap((u32)o)) {        /* O48: the copy for the coming start: decide by its settings */
                big = og48_target(x, (volatile const u8 *)((u32)o - 0x2CD0u));
                if (big) y->snap_og++; else y->snap_st++;
                u32 rt = ((volatile const u8 *)((u32)o - 0x2CD0u))[0x4CEu];
                u32 key = 0x100u | big | (rt & 7u) << 1 | x->rsv0 << 4 | y->lv << 5;
                if (key != y->snap_key) { y->snap_key = key; ogbx_log(ogm_get(), 19u, big, rt, x->rsv0, y->lv, (u32)o, 0u); }
            } else big = og19_lv(x, y);
            if (big) { o[1] = OG19_OUT; y->n64++; }
        }
    } else if (kind == 66u) {
        volatile u32 *p = (volatile u32 *)r[0];
        volatile const u8 *s = (volatile const u8 *)r[1];
        u32 ms = *(volatile u32 *)CM_MS_CLOCK;
        if (p && r[1] >= RAM_LO && r[1] < RAM_HI - 0x1500u && s[0] == 1u && (!OGA(s[0x4CCu]) || s[0x4CDu] != 1u))
            y->prow = 0u;                   /* O47: another movie plan (4K, DX) */
        if (!p || r[1] < RAM_LO || r[1] >= RAM_HI - 0x1500u || s[0] != 1u || !OGA(s[0x4CCu]) || s[0x4CDu] != 1u ||
            p[1] != 0x035205E4u || p[2] != 0x035205E4u) return;
        y->plan_ms = ms;
        if (og19_lv(x, y)) { p[1] = p[2] = (OG19_OUT << 16) | 1508u; y->n66++; }
        y->prow = p[1] >> 16;               /* O47: 850 or 1006 */
        ogbx_log(ogm_get(), 12u, y->prow, y->lv, s[0x4CEu] | (u32)s[0x1442u] << 8, x->state, x->rsv0, r[0]);
        og19_sync(x, y);
    } else if (kind == 68u) {
        u32 cv = og20_conv(x, y, r);
        volatile const u8 *d = (volatile const u8 *)r[0];
        volatile u16 *sz = (volatile u16 *)r[1];
        if (d && sz && d[0] == 5u && d[1] == 4u && sz[0] == 1502u && sz[1] == 844u && og19_lv(x, y)) {
            if (og20_full(x)) sz[1] = OG19_OUT - 6u;
            y->n68++;
        }
        if (d && sz && d[0] == 5u && d[1] == 5u && sz[0] == 984u && sz[1] == 552u && og19_lv(x, y)) {
            if (og20_full(x)) { sz[0] = 980u; sz[1] = cv == 2u ? 708u : 656u; }        /* D17: as the photo DX live view */
            y->n68++;
        }
    }
}

/* before og_hook: a setup that enters or leaves the family decides what the sensor was started with */
IMG_FN static void og17_pre(og_t *x, og15_t *y, u32 kind, u32 *r)
{
    if (kind != 61u || (r[17] & ~1u) != OG_SETUP_A) return;
    y->t61 = *(volatile u32 *)CM_MS_CLOCK;
    u32 in = og17_fam(r[0], r[1]);
    if (in && !y->fam) {
        y->loaded = x->state == 1u && *(volatile u32 *)CM_MS_CLOCK - y->t_set >= 120u;
    }
    if (!in) y->loaded = 0u;
    if (r[0] == 3u) { y->smp_left = 3u; y->smp_base = 0u; }        /* D20 */
    if (in && !y->fam) y->pend = 0u;        /* O20: the menu choice has become a live view */
    y->fam = in;
    y->code = r[0];
    x->rsv1 = in;                           /* locked: og_step writes nothing while the family runs */
    if (r[0] != 5u || !in) y->lv = 0u;      /* O19: the next live view decides for itself */
    else { (void)og19_lv(x, y); if (!y->loaded) y->lv = 2u; }
    if (y->lv == 1u && y->prow != OG19_OUT) y->lv = 2u;    /* O47: the buffers were planned for 850 rows */
    {
        ogm_t *mm = ogm_get();
        if (mm)
            ogtr_log(mm, 5u, r[0], r[1], y->fam | (y->loaded << 4) | (y->lv << 8),
                     x->state | (x->rsv0 << 4) | (x->rsv1 << 8), r[2], 0u);
    }
}

/* after og_hook: records and sizes that follow the running sensor; only known stock records are replaced */
IMG_FN static void og15_lv(og_t *x, og15_t *y, u32 kind, u32 *r)
{
    u32 caller = r[17] & ~1u;
    if (kind == 67u) {
        /* O24: return full photo table C3 (0x11681CEC) for 1006-row live view (all 21 halfword diffs are 850->1006 geometry). */
        if (r[0] == 5u && OGA(r[1]) && r[3] == 0x11682B44u + (r[1] - 4u) * 0x264u && og19_lv(x, y))
            r[3] = 0x11681CECu + (r[1] - 4u) * 0x264u;      /* D17: DX has its own table in both sets */
        return;
    }
    if (kind == 64u || kind == 66u || kind == 68u) { og19_sizes(x, y, kind, r); return; }
    if (kind == 65u) {
        volatile const u8 *d = (volatile const u8 *)r[0];
        volatile u16 *sz = (volatile u16 *)r[1];
        if (d && sz && y->loaded && og17_fam(d[0], d[1]) && sz[0] == 2012u && sz[1] == OG_ROWS0) { sz[1] = OG_SROWS; y->n65++; }
        return;
    }
    if ((kind != 61u && kind != 62u && kind != 63u) || !og17_fam(r[0], r[1]) || !y->loaded) {
        if (kind == 62u && caller == OG_SETUP_B && !x->fe_og && !x->rsv0) {   /* other mode, row not chosen */
            x->want = 0u;
            og_step(x, *(volatile u32 *)(OG_CTX + 0x18u), (volatile const u8 *)OG_MOV, (volatile const u8 *)OG_AREA, 0u);
        }
        return;
    }
    u32 five = r[0] == 5u, use = five ? og19_lv(x, y) : og17_use(x, y, r[0]);
    if (kind == 63u) {
        volatile u16 *o = (volatile u16 *)r[2];
        if (o && !o[0] && !o[1]) o[1] = use ? (five ? OG16_LVTOP : OG_RTOP) : OG17_CROP;
    } else if (kind == 61u) {
        if (OG17_REC(r[2], five ? OG_REC_A5 : OG_REC_A9, 0x178u)) {       /* code 9 in use: og_hook already replaced it */
            r[2] = (u32)(use ? y->a5 : five ? y->a5c : y->a9c);
            if (use) y->n61++; else y->crops++;
        }
    } else {
        if (five && use && OG17_REC(r[2], OG15_REC_B5, 0x94u)) { r[2] = (u32)y->b5; y->n62++; }
        if (five && use && caller == OG_SETUP_B) { x->fe_og = 1u; x->fe_code = 5u; }
    }
}

/* the frame the running picture needs: 0 stock, 1 live view, 2 recording */
IMG_FN static u32 og15_active(og_t *x)
{
    ogm_t *m = ogm_get();
    og15_t *y = m ? (og15_t *)m->og15 : 0;
    if (!y || y->magic != OG15_MAGIC) return 0u;
    if (y->pend) return y->pend == 1u && x->rsv0 && og17_live(x);       /* O20: just chosen in the menu */
    if (x->fe_og && x->fe_code == 9u) return 2u;
    if (x->rsv1) return (y->code == 5u || (x->rsv0 && x->state == 1u)) && y->lv == 1u && og20_full(x);
    return x->rsv0 && x->state == 1u && og17_live(x);                   /* about to start */
}

/* ---- D18: focus areas of the photo 3:2 while the 3:2 picture runs ---- */
#define OG18F_ROM    0x115A21C0u            /* stock photo set: 9 ranges (0x48), then 12 modes x 9 areas x 0x1C */
#define OG18F_BYTES  0xC18u
#define OG18F_PTR    0xC18A6128u            /* manager: ranges, records of the photo set */
#define OG18F_WORK   0xC2380B64u            /* its working copy */
#define OG18F_CELLS  0xC1885F14u            /* phase engine: valid cells, 0x20 bytes per area */
#define OG18F_CELLS0 0x120A9EE8u            /* their stock contents in MAIN */

IMG_FN static void og18f_init(og15_t *y)
{
    volatile const u32 *s = (volatile const u32 *)OG18F_ROM;
    u32 *t = (u32 *)z5_alloc(OG18F_BYTES, 0), i, a, k;
    y->af_tab = 0u; y->af_on = 0u; y->af_key = 0u;
    if (!t || s[0] != 0x01460240u || s[8] != 0x02B60240u) return;    /* C1.50 ranges of areas 0 and 4 */
    for (i = 0u; i < OG18F_BYTES / 4u; i++) t[i] = s[i];
    for (k = 0u; k < 2u; k++) {
        for (i = 0u; i < 2u; i++) t[2u * (4u + k) + i] = s[2u * k + i];
        for (a = 0u; a < 12u; a++)
            for (i = 0u; i < 7u; i++) t[18u + 63u * a + 7u * (4u + k) + i] = s[18u + 63u * a + 7u * k + i];
    }
    __asm__ volatile ("dmb sy" ::: "memory");
    y->af_tab = (u32)t;
}

/* 1 = the working copy holds the photo set with the wrong areas 4 / 5 for this picture */
IMG_FN static u32 og18f_stale(og15_t *y)
{
    volatile const u32 *w = (volatile const u32 *)OG18F_WORK, *s = (volatile const u32 *)OG18F_ROM;
    u32 i;
    if (!y->af_tab || w[0] != s[0] || w[1] != s[1]) return 0u;       /* the other (video output) set */
    volatile const u32 *want = y->af_on ? (volatile const u32 *)y->af_tab : s;
    for (i = 8u; i < 12u; i++) if (w[i] != want[i]) return 1u;
    return 0u;
}

#define OG19F_RANGE  0xC23805FCu            /* manager: the auto-area range it worked out last */
/* D19: areas 4 and 5 of the working copy follow the picture; the manager itself copies the set only at its start */
IMG_FN static void og19f_work(og15_t *y)
{
    volatile u32 *w = (volatile u32 *)OG18F_WORK;
    volatile const u32 *t = y->af_on ? (volatile const u32 *)y->af_tab : (volatile const u32 *)OG18F_ROM;
    u32 a, i;
    for (a = 0u; a < 12u; a++)
        for (i = 0u; i < 14u; i++) w[18u + 63u * a + 28u + i] = t[18u + 63u * a + 28u + i];
    for (i = 8u; i < 12u; i++) w[i] = t[i];
}
/* D19: the manager's range is not (yet) the one of the running movie picture */
IMG_FN static u32 og19f_range(og15_t *y)
{
    volatile const u32 *g = (volatile const u32 *)OG19F_RANGE, *w = (volatile const u32 *)OG18F_WORK;
    volatile const u32 *s = (volatile const u32 *)OG18F_ROM;
    u32 k = *(volatile const u8 *)OG_AREA;
    if (!y->af_tab || !OGA(k) || w[0] != s[0] || w[1] != s[1] || (!g[0] && !g[1])) return 0u;
    return g[0] != w[2u * k] || g[1] != w[2u * k + 1u];
}

/* D21: entry e of a table of 8-byte entries is stock, or in 3:2 the photo's entry p; ROM = stock contents in MAIN */
IMG_FN static u32 og21_entry(u32 tab, u32 e, u32 p, u32 on)
{
    volatile u32 *d = (volatile u32 *)(tab + 8u * e);
    volatile const u32 *s = (volatile const u32 *)(tab - 0xAF7DC02Cu + 8u * e), *o = (volatile const u32 *)(tab - 0xAF7DC02Cu + 8u * p);
    volatile const u32 *want = on ? o : s;
    if (d[0] == want[0] && d[1] == want[1]) return 0u;
    if (!((d[0] == s[0] && d[1] == s[1]) || (d[0] == o[0] && d[1] == o[1]))) return 0x100u;      /* unknown: left alone */
    d[0] = want[0]; d[1] = want[1];
    return 1u;
}
IMG_FN static u32 og21_search(u32 on)
{
    return og21_entry(0xC1885CB4u, 8u, 4u, on) + og21_entry(0xC1885CB4u, 9u, 4u, on) + og21_entry(0xC1885D0Cu, 8u, 4u, on) +
           og21_entry(0xC1885D0Cu, 9u, 4u, on) + og21_entry(0xC1886174u, 4u, 0u, on);
}

/* D23: where 0x101E1346 puts a focus box on the sensor: first column | row << 16, width | height << 16 */
#define OG23_PLACE   0xC1883F8Cu
IMG_FN static u32 og23_word(u32 a, u32 stock, u32 full, u32 on)
{
    volatile u32 *p = (volatile u32 *)a;
    u32 want = on ? full : stock;
    if (*p == want) return 0u;
    if (*p != stock && *p != full) return 0x100u;                   /* unknown: left alone */
    *p = want;
    return 1u;
}
IMG_FN static u32 og23_place(u32 on)
{
    u32 f0 = 2u | 315u << 16, f1 = 2u | 3u << 16, s0 = 6036u | 3402u << 16, s1 = 6036u | 4026u << 16;
    return og23_word(OG23_PLACE + 0x68u, f0, f1, on) + og23_word(OG23_PLACE + 0x6Cu, s0, s1, on) +      /* movie, area 4 */
           og23_word(OG23_PLACE + 0xCCu + 20u, f0, f1, on) + og23_word(OG23_PLACE + 0xF0u + 20u, s0, s1, on);     /* area 5 */
}


/* D27: first and last row the phase data may come from, image area 4: stock 1..11, in 3:2 the photo's 0..12 (2-byte aligned) */
IMG_FN static u32 og27_pair(u32 a, u32 on)
{
    volatile u16 *p = (volatile u16 *)a;
    u32 lo = on ? 0u : 1u, hi = on ? 12u : 11u, x = p[0], y = p[1];
    if (x == lo && y == hi) return 1u;
    if (!((x == 1u && y == 11u) || (x == 0u && y == 12u))) return 0u;      /* unknown: left alone */
    p[0] = (u16)lo; p[1] = (u16)hi;
    return 1u;
}
IMG_FN static u32 og27_rows(u32 on) { return og27_pair(0xC188578Cu, on) & og27_pair(0xC188592Au, on); }

IMG_FN static void og18f_sync(og_t *x, og15_t *y)
{
    volatile u32 *p = (volatile u32 *)OG18F_PTR;
    volatile u32 *c = (volatile u32 *)(OG18F_CELLS + 0x80u);
    volatile const u32 *c0 = (volatile const u32 *)OG18F_CELLS0, *c4 = c0 + 32;
    u32 on = og15_active(x) != 0u, i, st = 1u, ours = 1u;
    if (!y->af_tab) return;
    if (p[0] == OG18F_ROM && p[1] == OG18F_ROM + 0x48u) {
        if (on) { p[1] = y->af_tab + 0x48u; p[0] = y->af_tab; }
    } else if (p[0] == y->af_tab && p[1] == y->af_tab + 0x48u) {
        if (!on) { p[1] = OG18F_ROM + 0x48u; p[0] = OG18F_ROM; }
    } else return;                                                    /* not ours to touch */
    y->af_on = on;
    for (i = 0u; i < 8u; i++) { if (c[i] != c4[i]) st = 0u; if (c[i] != c0[i]) ours = 0u; }
    if (on && st) for (i = 0u; i < 8u; i++) c[i] = c0[i];
    if (!on && ours) for (i = 0u; i < 8u; i++) c[i] = c4[i];
    u32 swaps = og21_search(on) + og23_place(on), core = og27_rows(on) << 1;
    u32 fix = og18f_stale(y);
    if (fix) og19f_work(y);
    u32 rng = og19f_range(y);
    u32 key = 0x100u | on | st << 1 | ours << 2 | fix << 3 | rng << 4 | core << 5;
    if (key != y->af_key) {
        y->af_key = key;
        ogbx_log(ogm_get(), 21u, on, st | ours << 1, fix, *(volatile const u8 *)OG_AREA | swaps << 8, y->tries, rng | core << 1);
    }
}

IMG_FN static og15_t *og15_get(ogm_t *m)
{
    og15_t *y = (og15_t *)m->og15;
    return y && y->magic == OG15_MAGIC ? y : 0;
}

/* D37: photo mode with 2.33:1 chosen: the frame belongs to aspect_fw.inc, whatever the movie settings say */
IMG_FN static u32 a43_lv_ratio(void);
IMG_FN static u32 og37_photo233(void)
{
    return *(volatile const u32 *)0xC25043A4u == 0u && a43_lv_ratio() == 2u && FW(u32 (*)(u32), 0x10456098u)(0x168Cu) == 0u;
}

/* the display manager's fit call (kind 28): 1 = handled (stock fit run here, then the FX frame) */
IMG_FN static u32 og15_fit(u32 *r)
{
    ogm_t *m = ogm_get();
    if (!m || !m->og1) return 0u;
    og15_t *y = og15_get(m);
    if (!y) return 0u;
    y->fits++;
    u32 act = og15_active((og_t *)m->og1);
    if (!act || og37_photo233()) { y->frame = 0u; return 0u; }
    FW(void (*)(u32, u32), 0x1018B4A2u)(r[0], r[1]);
    volatile s16 *q = (volatile s16 *)0xC23802F4u;
    y->r0 = (u16)q[0] | (u32)(u16)q[1] << 16; y->r1 = (u16)q[2] | (u32)(u16)q[3] << 16;
    if (q[0] == 0 && q[2] == 720 && q[3] - q[1] < 480) { q[1] = 0; q[3] = 480; y->lcd++; }
    else if (q[0] == 0 && q[2] == 1280 && q[3] - q[1] < 852) { q[1] = 54; q[3] = 906; y->evf++; }
    else y->other++;
    y->frame = 1u;
    og19_sync((og_t *)m->og1, y);
    return 1u;
}

/* manager message (kind 28, before B12's own use): ask for a fit when frame and picture disagree */
IMG_FN static void og15_msg(u32 *r)
{
    ogm_t *m = ogm_get();
    if (!m || !m->og1) return;
    og15_t *y = og15_get(m);
    u32 ctx = r[0], msg = r[1];
    if (y) og18f_sync((og_t *)m->og1, y);        /* D18: before the manager reads its tables */
    if (!y || y->off_ticks < 1u || y->tries >= 8u) return;
    if (msg < RAM_LO || msg >= RAM_HI - 0x1A0u || r[2] != msg + 0x160u) return;
    if (ctx < RAM_LO || ctx >= RAM_HI - 8u || !*(volatile const u8 *)(ctx + 4u)) return;
    if (*(volatile u32 *)(msg + 0x64u)) return;             /* the area is already in this message */
    *(volatile u8 *)(msg + 0x68u) = (u8)FW(u32 (*)(u32), 0x10188C06u)(0x1624u);   /* the manager's own reader */
    *(volatile u32 *)(msg + 0x64u) = 1u;
    y->tries++; y->injects++;
}

IMG_FN static void og15_tick(og_t *x, og15_t *y)
{
    u32 act = og15_active(x) != 0u, off = act != y->frame, i, v[5];
    ogm_t *m37 = ogm_get();
    volatile const s16 *q = (volatile const s16 *)OG19_LCD, *s = (volatile const s16 *)(OG19_SET + 0xC4u);
    if (og17_fam(y->code, *(volatile const u8 *)OG_AREA)) {         /* O19: what is really there, not what we remember */
        u32 k = og19_shape(q);
        if (k && k != (act ? 2u : 1u)) off = 1u;
        og19_sync(x, y);
    }
    if (og37_photo233()) {                  /* the frame of a movie may still be there after the lever: at most 3 requests */
        cm_t *c = cm_get();
        off = 0u;
        if (!og19_shape(q)) m37->w233 = 0u;
        else if (c && BTP(c) && !BTP(c)->a43_lv_poke && m37->w233 < 60u) {
            m37->w233++;
            if (m37->w233 == 20u || m37->w233 == 40u || m37->w233 == 60u) BTP(c)->a43_lv_poke = 1u;
        }
    } else {
        m37->w233 = 0u;
        if (act && OGA(*(volatile const u8 *)OG_AREA) && q[0] == 0 && (q[2] == 720 || q[2] == 1280) && 7 * (q[3] - q[1]) < 3 * q[2] + 16) off = 1u;   /* and the other way round */
    }
    og18f_sync(x, y);
    if (og19f_range(y)) off = 1u;           /* D19: an area message makes the manager work the range out again */
    if (off) { if (y->off_ticks < 0xFFFFu) y->off_ticks++; }
    else { y->off_ticks = 0u; y->tries = 0u; }
    v[0] = *(volatile u32 *)CM_MS_CLOCK;
    v[1] = act | y->frame << 1 | y->lv << 2 | y->loaded << 4 | (y->code & 0xFFu) << 8 | (u32)*(volatile const u8 *)OG_AREA << 16 | (y->pend & 3u) << 5 | (y->injects & 0xFFu) << 24;
    v[2] = (u16)q[1] | (u32)(u16)q[3] << 16;
    v[3] = (u16)s[1] | (u32)(u16)s[3] << 16;
    v[4] = *(volatile const u16 *)0xC18EDF04u & 0xFFFu;
    if (og17_fam(y->code, *(volatile const u8 *)OG_AREA))           /* O20: the plane the panel really scans: rows, first row */
        v[4] |= (*(volatile const u32 *)0x20144204u >> 16 & 0xFFFu) << 12 | (*(volatile const u32 *)0x20144600u >> 16 & 0xFFu) << 24;
    if (y->tn) {
        u32 *e = y->tl[(y->tn - 1u) & 31u];
        for (i = 1u; i < 5u && e[i] == v[i]; i++) { }
        if (i == 5u) return;
    }
    for (i = 0u; i < 5u; i++) y->tl[y->tn & 31u][i] = v[i];
    y->tn++;
}

/* O17, every 50 ms: the choice (and its cancelling), then what the drive data should be */
IMG_FN static void og17_watch(cm_t *c, ogm_t *m, og_t *x, og15_t *y)
{
    u32 p24 = ogm_fhd24(), area = *(volatile const u8 *)OG_AREA, st = x->state, lp = 0u;
#ifdef LIVE_PHOTO
    if (area != 4u && area != 5u && area != 7u && c && BTP(c)) {        /* photo mode: Live Photo uses these codes */
        lp_t *q = lp_ensure(BTP(c));
        lp = q && q->enabled;
    }
#endif
    if (m->sel && OGA(area) && og47_evr()) {      /* O47: electronic VR turned on: stock 1080p 24p */
        m->sel = 0u; y->evr_off++; y->psel = 0u;   /* the card keeps the choice; og13_step leaves the picture */
        m->tries = 0u; og13_page(m);
    }
    x->rsv0 = m->sel && (p24 || (m->dial_dirty & 4u)) && !lp;
    if (m->rsv0 & 1u) {                     /* O20: a change of the choice; the first value after power-up is none */
        if (y->psel != 0xFFu && y->psel != (m->sel != 0u) && y->fam) y->pend = m->sel ? 1u : 2u;
        y->psel = m->sel != 0u;
    }
    if (!x->rsv0) x->want = 0u;
    if (y->code == 0xFFu) {                 /* no setup seen yet: a movie live view may already be running */
        u32 pl = *(volatile const u8 *)0xC18C6C34u;                  /* D22: in photo mode nothing runs in sensor mode 5 */
        x->rsv1 = OGA(area) && *(volatile const u8 *)(OG_MOV + 0x85u) == 1u &&
                  ((u8)FW(u32 (*)(u32), OGM_SET_READ)(0x168Cu) == 1u || pl == 5u || pl == 9u);
        y->fam = x->rsv1;
    }
    og_step(x, *(volatile u32 *)(OG_CTX + 0x18u), (volatile const u8 *)OG_MOV, (volatile const u8 *)OG_AREA, 1u);
    if (x->state != st) y->t_set = *(volatile u32 *)CM_MS_CLOCK;
    og15_tick(x, y);
    {   /* D12: heartbeat on any change, else every 500 ms */
        u32 hb = y->lv | y->loaded << 2 | y->fam << 3 | x->state << 4 | x->rsv0 << 8 | x->rsv1 << 9 | m->sel << 10 |
                 (m->dial_dirty & 0xFu) << 12 | (y->code & 0xFFu) << 16 | area << 24;
        u32 now = *(volatile u32 *)CM_MS_CLOCK;
        if (hb != y->hb || now - y->hb_ms >= 500u) {
            y->hb = hb; y->hb_ms = now;
            ogbx_log(m, 15u, hb, *(volatile const u8 *)(OG_MOV + 0x85u) | (u32)*(volatile const u8 *)(OG_MOV + 0xA9u) << 8 |
                     (u32)*(volatile const u8 *)0xC18C6C34u << 16, y->prow, x->sets | x->clears << 16, y->tn, m->trip_c02);
        }
    }
}



/* ---- O18: true 1920 x 1280 (build_o18_true1280.py, firmware kinds 72..78) ---- */
#define OG18_MAGIC   0x3831474Fu            /* 'OG18' */
#define OG18_ROWS    1280u
#define OG18_POOLS   0xC2665ACCu            /* pool base by ID */
#define OG18_RING0   0x8C700000u            /* ID 0x2C, 0x305E8000 bytes */
#define OG18_RING_SZ 0x305E8000u
#define OG18_KEEP    0x00B00000u            /* free end: 3 x 0x384000 = 0xA8C000 */
#define OG18_SLOT    0x00387000u            /* 1920 x 1284 -> 0x259E00 (align 256) + 1920 x 640 = 0x385E00 */
#define OG18_REF0    0xFCCFDC00u            /* ID 0x34 */
#define OG18_REF     0x00384000u            /* 1920 x 1280 x 1.5 */
#define OG18_LOGS    56u
typedef struct {
    u32 magic, rec, ring, enc;              /* +0x00 rec: 0 undecided, 1 ours, 2 stock */
    u32 recs, refus, n, rsv;                /* +0x10 */
    u32 use[8], all[8];                     /* +0x20 per kind 72.. */
    u32 set[32];                            /* +0x60 settings +0xA0.. at the first 0x1D frame of ours */
    u32 d1b[16];                            /* +0xE0 last 0x1B descriptor +0x18.. while recording, caller */
    u32 log[OG18_LOGS][8];                  /* +0x120 kind | used << 8, ms, caller, five words */
} og18_t;

IMG_FN static og18_t *og18_get(ogm_t *m)
{
    og18_t *z = m ? (og18_t *)m->og18 : 0;
    return z && z->magic == OG18_MAGIC ? z : 0;
}

/* the open-gate choice with the sensor really running the open-gate window (stable from live view to the stop) */
IMG_FN static u32 og18_decide(ogm_t *m, og18_t *z)
{
    if (!z->rec) {
        og_t *x = (og_t *)m->og1;
        og15_t *y = og15_get(m);
        volatile const u32 *p = (volatile const u32 *)OG18_POOLS;
        u32 on = x && y && y->loaded && x->rsv0 && og17_live(x);
        if (on && (p[0x2C] != OG18_RING0 || p[0x34] != OG18_REF0)) { on = 0u; z->refus++; }
        z->rec = on ? 1u : 2u;
        if (on) z->recs++;
    }
    return z->rec == 1u;
}

IMG_FN static void og18_log(og18_t *z, u32 k, u32 used, u32 caller, u32 a, u32 b, u32 c, u32 d, u32 e)
{
    u32 i = k - 72u;
    z->all[i]++;
    if (used) z->use[i]++;
    if ((used ? z->use[i] : z->all[i] - z->use[i]) > 4u || z->n >= OG18_LOGS) return;
    u32 *q = z->log[z->n];
    q[0] = k | used << 8; q[1] = *(volatile u32 *)CM_MS_CLOCK; q[2] = caller;
    q[3] = a; q[4] = b; q[5] = c; q[6] = d; q[7] = e;
    z->n++;
}

IMG_FN static u32 og18_ram(u32 a) { return a >= RAM_LO && a < RAM_HI - 0x1500u && !(a & 3u); }

/* O19: crop lookup at the live-view start (kind 28, 0x101455C6): 1 = stock function run here, rows corrected */
IMG_FN static u32 og19_crop(u32 *r)
{
    ogm_t *m = ogm_get();
    og15_t *y = m && m->og1 ? og15_get(m) : 0;
    u32 s = r[0];
    if (!y || s < RAM_LO || s >= RAM_HI - 0x1500u || !r[1] || !r[2]) return 0u;
    volatile const u8 *b = (volatile const u8 *)s;
    if (b[0] != 1u || b[1] != 0u || !OGA(b[0x4CCu]) || b[0x4CDu] != 1u || !*(volatile const u32 *)(s + 4u)) return 0u;
    volatile u16 *z = (volatile u16 *)r[1], *q = (volatile u16 *)r[2];
    FW(void (*)(u32, u32, u32), 0x10145354u)(s, r[1], r[2]);
    if (z[0] == 1508u && z[1] == 850u && q[1] == 3u && q[3] == 847u && og19_lv((og_t *)m->og1, y)) {
        z[1] = OG19_OUT; q[3] = OG19_OUT - 3u; y->n69++;
    }
    if (b[0x4CCu] == 5u && z[0] == 988u && z[1] == 558u && q[0] == 262u && q[1] == 149u && q[2] == 1246u && q[3] == 701u &&
        og19_lv((og_t *)m->og1, y)) {       /* D17: as the photo DX live view */
        z[0] = 984u; z[1] = 662u; q[0] = 264u; q[1] = 175u; q[2] = 1244u; q[3] = 831u; y->n69++;
    }
    if (1)
        ogtr_log(m, 6u, (u32)z[0] | ((u32)z[1] << 16), y->fam | (y->loaded << 4) | (y->lv << 8),
                 ((og_t *)m->og1)->state | (((og_t *)m->og1)->rsv0 << 4), r[0], 0u, 0u);
    return 1u;
}

/* O20: the manager's source window (kind 28): the whole sensor while the open-gate picture runs; 1 = answered */
IMG_FN static u32 og20_win(u32 *r)
{
    ogm_t *m = ogm_get();
    if (!m || !m->og1 || !OGA(r[0]) || !og15_active((og_t *)m->og1)) return 0u;
    r[0] = FW(u32 (*)(u32, u32), 0x102092A6u)(r[0] - 4u, r[1]);   /* photo FX / DX, 3:2 */
    return 1u;
}

/* O19: descriptor ID 0x1B of the live view, after the stock body (kind 72) */
IMG_FN static void og19_desc(ogm_t *m, u32 *r)
{
    og15_t *y = m->og1 ? og15_get(m) : 0;
    if (!y || r[2] != 0x1Bu || r[0] < RAM_LO || r[0] >= RAM_HI - 0x100u || r[1] < RAM_LO || r[1] >= RAM_HI - 0x1500u) return;
    volatile const u8 *s = (volatile const u8 *)r[1];
    volatile u16 *d = (volatile u16 *)r[0];
    volatile u32 *a = (volatile u32 *)(r[0] + 0x2Cu);
    if (s[0] != 1u || !OGA(s[0x4CCu]) || s[0x4CDu] != 1u || s[0x1442u] != 5u) return;
    if (s[0x4CCu] == 5u) {                  /* D17: DX, cut from the same 1508 x 1006 picture */
        if (d[0x1Au / 2u] != 992u || d[0x1Eu / 2u] != 988u || d[0x20u / 2u] != 558u || d[0x22u / 2u] != 988u || d[0x24u / 2u] != 558u ||
            d[0x26u / 2u] != 260u || d[0x28u / 2u] != 146u || d[0x38u / 2u] != 2u || d[0x3Au / 2u] != 3u || d[0x3Cu / 2u] != 984u ||
            d[0x3Eu / 2u] != 552u || d[0x46u / 2u] != 1080u || a[1] - a[0] != 992u * 558u || !og19_lv((og_t *)m->og1, y)) return;
        if (og20_full((og_t *)m->og1)) {
            d[0x1Eu / 2u] = 984u; d[0x20u / 2u] = 662u; d[0x22u / 2u] = 984u; d[0x24u / 2u] = 662u;
            d[0x26u / 2u] = 262u; d[0x28u / 2u] = 172u;
            d[0x38u / 2u] = 8u; d[0x3Au / 2u] = 8u; d[0x3Cu / 2u] = 968u; d[0x3Eu / 2u] = 646u; d[0x46u / 2u] = 1280u;
            a[1] = a[0] + 992u * 662u;
        } else d[0x28u / 2u] = 146u + OG20_WTOP - 3u;
        y->n72++;
        return;
    }
    if (d[0x1Au / 2u] != 1520u || d[0x1Eu / 2u] != 1508u || d[0x20u / 2u] != 850u || d[0x24u / 2u] != 850u ||
        d[0x3Eu / 2u] != 844u || d[0x3Au / 2u] != 3u || d[0x46u / 2u] != 1080u || a[1] - a[0] != 1520u * 850u || !og19_lv((og_t *)m->og1, y)) return;
    d[0x20u / 2u] = OG19_OUT; d[0x24u / 2u] = OG19_OUT;
    if (og20_full((og_t *)m->og1)) { d[0x38u / 2u] = 14u; d[0x3Au / 2u] = 8u; d[0x3Cu / 2u] = 1480u; d[0x3Eu / 2u] = 986u; d[0x46u / 2u] = 1280u; }
    else d[0x3Au / 2u] = OG20_WTOP;
    a[1] = a[0] + 1520u * OG19_OUT;
    y->n72++;
    og20_sample(y, a[0]);
}

/* ---- D29: the holding direction of a new video file ---- */
#define OG29_ORIENT  0x101EA71Eu            /* 0 level, 1 grip up, 2 grip down, 3 upside down, 4 unknown */
#define OG29_SLOT    0x109u                 /* mux context: matrix in the video track header, 9 big-endian words */
IMG_FN static void og29_word(volatile u8 *p, u32 v)
{
    p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v;
}
/* kind 91: r[0] = mux context of a file that has just been set up */
IMG_FN static void og29_mux(u32 *r)
{
    ogm_t *m = ogm_get();
    u32 way, i;
    if (!m || !m->vrot || !og18_ram(r[0]) || !og18_ram(r[0] + 0x700u)) return;
    way = FW(u32 (*)(void), OG29_ORIENT)();
    volatile u8 *p = (volatile u8 *)(r[0] + OG29_SLOT);
    u32 one = 0x00010000u, neg = 0xFFFF0000u;
    for (i = 0u; i < 32u; i++) p[i] = 0u;
    if (way == 1u) { og29_word(p + 4, neg); og29_word(p + 12, one); }          /* turned a quarter to the left */
    else if (way == 2u) { og29_word(p + 4, one); og29_word(p + 12, neg); }     /* a quarter to the right */
    else if (way == 3u) { og29_word(p, neg); og29_word(p + 16, neg); }         /* upside down */
    else { og29_word(p, one); og29_word(p + 16, one); }
    og29_word(p + 32, 0x40000000u);                                            /* last: the firmware's mark */
    ogbx_log(m, 24u, way, r[0], 0u, 0u, 0u, 0u);
}

/* ---- D30: longer clips where the file's index tables have room ---- */
/* kind 92: r[0] = milliseconds stock allows, r[4] = request {.., +4 settings, +8 cards}, r[5] = settings, r[8] = 0 for a normal clip */
IMG_FN static void og30_limit(u32 *r)
{
    ogm_t *m = ogm_get();
    u32 q = r[4], s = r[5], v, card, way;
    if (!m || !m->rlong || r[8] || r[0] != 1799000u || !og18_ram(q) || !og18_ram(s)) return;
    v = *(volatile const u32 *)(q + 8u);
    if (*(volatile const u32 *)(s + 8u) || *(volatile const u32 *)(s + 0x10u) || !og18_ram(v)) return;    /* slow motion and the like */
    card = *(volatile const u8 *)(v + 0x48u);
    if (card > 1u || *(volatile const u8 *)(v + 0x1Cu + card * 0x20u) != 1u) return;                       /* exFAT only: one big file */
    if (*(volatile const u8 *)(s + 0xDu) == 2u) return;                                                    /* AAC: the table ends at 30 min */
    way = *(volatile const u8 *)(s + 5u);                                                                  /* 60p 50p 30p 25p 24p */
    if (way == 0u) r[0] = 3540000u;
    else if (way == 1u) r[0] = 4200000u;
    else if (way <= 4u) r[0] = 7140000u;
}

IMG_FN static void og18_hook(u32 kind, u32 *r)
{
    ogm_t *m = ogm_get();
    og18_t *z = og18_get(m);
    u32 used = 0u, i;
    if (!z) return;
    if (kind == 72u) {
        og19_desc(m, r);
        if (r[2] == 0x1Bu && og18_ram(r[0])) {
            if (og18_ram(r[1])) {
                volatile const u8 *s = (volatile const u8 *)r[1];
                volatile u16 *d = (volatile u16 *)r[0];
                if (s[0] == 1u && s[0x4CCu] == 4u && s[0x4CDu] == 1u && s[0x1442u] == 9u &&
                    (d[0x18u / 2u] & 0xFFu) == 2u && d[0x1Eu / 2u] == 2008u && d[0x20u / 2u] == 1130u &&
                    d[0x34u / 2u] == 1u && d[0x38u / 2u] == 2u && d[0x3Au / 2u] == 2u &&
                    d[0x3Cu / 2u] == 2004u && d[0x3Eu / 2u] == 1126u && og18_decide(m, z)) {
                    d[0x38u / 2u] = 18u;    /* O23: 1972 / (1126 * 7/6) = 1.5011 (-0.075% vs 3:2) */
                    d[0x3Cu / 2u] = 1972u;
                    z->use[0]++;
                } else if (s[0] == 1u && s[0x4CCu] == 5u && s[0x4CDu] == 1u && s[0x1442u] == 9u &&
                    (d[0x18u / 2u] & 0xFFu) == 2u && d[0x1Eu / 2u] == 1316u && d[0x20u / 2u] == 742u &&
                    d[0x34u / 2u] == 1u && d[0x38u / 2u] == 2u && d[0x3Au / 2u] == 2u &&
                    d[0x3Cu / 2u] == 1312u && d[0x3Eu / 2u] == 738u && og18_decide(m, z)) {
                    d[0x38u / 2u] = 12u;    /* D17: 1292 / (738 * 7/6) = 1.5006 */
                    d[0x3Cu / 2u] = 1292u;
                    z->use[0]++;
                }
            }
            if (z->rec == 1u) {
                for (i = 0; i < 15u; i++) z->d1b[i] = ((volatile const u32 *)r[0])[6u + i];
                z->d1b[15] = r[17];
                z->all[0]++;
            }
        }
    } else if (kind == 73u) {                       /* r[0] descriptor, r[1] settings */
        if (!og18_ram(r[0]) || !og18_ram(r[1])) return;
        volatile u16 *d = (volatile u16 *)(r[0] + 0x18u);
        volatile const u32 *a = (volatile const u32 *)(r[0] + 0x2Cu);
        volatile const u8 *s = (volatile const u8 *)r[1];
        if (s[0] == 1u && OGA(s[0x4CCu]) && s[0x4CDu] == 1u && s[0x1442u] == 9u && (d[0] & 0xFFu) == 2u &&
            d[1] == 1920u && d[5] == 1920u && d[6] == 1080u && a[1] - a[0] == 0x33B900u && og18_decide(m, z)) {
            d[4] = OG18_ROWS; d[6] = OG18_ROWS;
            used = 1u;
            if (!z->set[31]) {
                for (i = 0; i < 31u; i++) z->set[i] = *(volatile const u32 *)(r[1] + 0xA0u + 4u * i);
                z->set[31] = r[1];
            }
        }
        og18_log(z, kind, used, r[17], *(volatile const u32 *)d, *(volatile const u32 *)(d + 4), a[0], a[1],
                 s[0x4CCu] | (u32)s[0x4CDu] << 8 | (u32)s[0x1442u] << 16 | (u32)s[0] << 24);
    } else if (kind == 74u) {
        if (!og18_ram(r[0])) return;
        volatile u16 *d = (volatile u16 *)(r[0] + 0x18u);
        volatile u32 *a = (volatile u32 *)(r[0] + 0x2Cu);
        if (z->ring && (d[0] & 0xFFu) == 2u && d[1] == 1920u && d[4] == 1088u && d[6] == 1080u &&
            a[0] >= OG18_RING0 && a[0] < OG18_RING0 + OG18_RING_SZ - OG18_KEEP) {
            d[4] = OG18_ROWS; d[6] = OG18_ROWS;
            a[1] = (a[0] + 1920u * (OG18_ROWS + 4u) + 255u) & ~255u;
            used = 1u;
        }
        og18_log(z, kind, used, r[17], *(volatile const u32 *)d, *(volatile const u32 *)(d + 4), a[0], a[1], z->ring);
    } else if (kind == 75u) {                       /* stack: base, total, slot, count, r4..r8, lr */
        u32 was = r[17];
        z->ring = 0u;
        if ((r[23] & ~1u) == 0x100A3558u && r[14] == OG18_RING0 && r[16] == 0x339800u && r[6] == r[17] && og18_decide(m, z)) {
            u32 most = (OG18_RING_SZ - OG18_KEEP) / OG18_SLOT;
            r[16] = OG18_SLOT;
            if (r[17] > most) { r[17] = most; r[6] = most; }
            z->ring = used = 1u;
        }
        og18_log(z, kind, used, r[23], r[14], r[16], was, r[17], z->rec);
    } else if (kind == 76u) {                       /* r[1]: {stream, size, frames, size, +size, 2 x size, tail, size} */
        z->enc = 0u;
        if (!og18_ram(r[1])) return;
        volatile u32 *p = (volatile u32 *)r[1];
        if (r[3] == 1u && p[2] == OG18_REF0 && p[3] == 0x2FD000u && og18_decide(m, z)) {
            u32 t = OG18_RING0 + OG18_RING_SZ - OG18_KEEP;
            p[2] = t; p[3] = OG18_REF; p[4] = t + OG18_REF; p[5] = 2u * OG18_REF;
            z->enc = used = 1u;
        }
        og18_log(z, kind, used, r[17], p[2], p[3], p[4], p[5], p[6]);
    } else if (kind == 77u) {                       /* r[3] reference stride, *(r[6] + 0x24) parameters */
        u32 h = og18_ram(r[6]) ? *(volatile const u32 *)(r[6] + 0x24u) : 0u;
        if (!og18_ram(h)) return;
        volatile u16 *q = (volatile u16 *)h;
        if (z->enc && r[3] == 0x2FD000u && q[1] == 1920u && q[2] == 1080u) {
            q[2] = OG18_ROWS;
            *(volatile u8 *)(h + 0x61u) = 50u;                      /* level 5.0 */
            *(volatile u32 *)(h + 0x64u) = 0u; q[0x6Eu / 2u] = 0u;  /* no bottom crop */
            r[3] = OG18_REF;
            used = 1u;
        }
        og18_log(z, kind, used, z->enc, *(volatile const u32 *)h, *(volatile const u32 *)(h + 4u), r[3],
                 *(volatile const u32 *)(h + 0x60u), *(volatile const u32 *)(h + 0x64u));
    } else if (kind == 78u) {
        u32 lr = r[17] & ~1u;
        if ((lr != 0x102AE22Eu && lr != 0x102AD06Au) || !r[1] || (r[1] & 3u)) return;
        volatile u16 *q = (volatile u16 *)r[1];
        if (q[0] == 1920u && q[1] == 1080u && og18_decide(m, z)) {
            if (lr == 0x102AE22Eu) q[1] = OG18_ROWS;
            if (q[8] == 3u) q[8] = 1u;
            used = 1u;
        }
        og18_log(z, kind, used, r[17], *(volatile const u32 *)q, *(volatile const u32 *)(q + 2),
                 *(volatile const u32 *)(q + 8), 0u, z->rec);
    } else if (kind == 79u) {
        og15_t *y = og15_get(m);
        if (y && m->og1 && (r[2] == 0x11648070u || r[2] == 0x11648074u) && og18_ram(r[0])) {
            volatile u16 *q = (volatile u16 *)r[0];
            if (q[1] == 377u && q[2] == 213u && og19_lv((og_t *)m->og1, y)) q[2] = 252u;
        }
    } else if (kind == 80u) {
        og15_t *y = og15_get(m);
        if (y && m->og1 && (r[7] == 0x11648070u || r[7] == 0x11648074u) && r[6] == r[7] + 0xD8u && og19_lv((og_t *)m->og1, y)) {
            r[7] = 0x1164804Cu;
            r[6] = 0x11648124u;
        }
    } else if (kind == 81u) {
        og_t *x = (og_t *)m->og1;
        og15_t *y = og15_get(m);
        if (x && y && og18_ram(r[0])) {
            u32 sp = *(volatile const u32 *)(r[0] + 0x144u);
            if (og18_ram(sp)) {
                volatile const u8 *s = (volatile const u8 *)sp;
                if (s[0] == 1u) {
                    u32 r1_in = r[1];
                    u32 want_og = (OGA(s[0x4CCu]) && s[0x4CDu] == 1u && OGR(s[0x4CEu]) && x->rsv0 && !og47_evr()) ? 1u : 0u;
                    y->t81 = *(volatile u32 *)CM_MS_CLOCK;
                    u32 base = *(volatile const u32 *)(OG_CTX + 0x18u);
                    u32 blob_ok = (base >= 0xC0000000u && base <= 0xDFE00000u && !(base & 0xFFFu));
                    u32 st = blob_ok ? og_classify((volatile u8 *)base) : 2u;
                    if ((y->lv == 1u && !want_og) || (y->lv == 2u && want_og) || (st != 2u && st != want_og)) {
                        if (blob_ok && st != 2u && st != want_og) {
                            og_write((volatile u8 *)base, want_og);
                            if (want_og) { x->sets++; } else { x->clears++; x->fe_og = 0u; }
                            x->state = og_classify((volatile u8 *)base);
                        }
                        if (want_og && x->state == 1u) y->t_set = *(volatile u32 *)CM_MS_CLOCK - 1000u;
                        *(volatile u8 *)0xC18C6C34u = 0x0Eu;
                    }
                    {
                        u32 og_now = (want_og && x->state == 1u) ? 1u : 0u;
                        if (og_now && y->prow != OG19_OUT) {    /* O47: a warm restart (0x1FB) keeps the old plan */
                            if (r[1] != 0x3FFu) { r[1] = 0x3FFu; y->trips++; }   /* O48: as a cold start */
                            *(volatile u8 *)0xC18C6C34u = 0x0Eu;
                        }
                        if (og_now) y->t_set = *(volatile u32 *)CM_MS_CLOCK - 1000u;       /* D22 */
                        y->lv = og_now ? 1u : 2u;
                        y->loaded = og_now;
                        y->fam = 0u;
                        y->pend = 0u;
                        x->rsv1 = 1u;
                    }
                    ogbx_log(m, 10u, r1_in, r[1], y->prow, y->lv | st << 4 | x->state << 8 | want_og << 12,
                             s[0x4CCu] | (u32)s[0x4CDu] << 8 | (u32)s[0x4CEu] << 16 | (u32)s[0x1442u] << 24, y->trips);
                    if (1) {
                        ogtr_log(m, 3u, r[1],
                                 s[0] | ((u32)s[0x4CCu] << 8) | ((u32)s[0x4CDu] << 16) | ((u32)s[0x4CEu] << 24),
                                 want_og | (st << 4) | (x->state << 8),
                                 y->fam | (y->loaded << 4) | (y->lv << 8),
                                 x->rsv0 | (x->rsv1 << 4), *(volatile const u8 *)0xC18C6C34u);
                    }
                }
            }
        }
    } else if (kind == 82u) {
        /* O48: r[1] is the compact sensor request, not the settings. Only the movie context decides, and this
           hook only ever returns a running open-gate window to stock (entering is kind 81's job). */
        og_t *x = (og_t *)m->og1;
        u32 base = *(volatile const u32 *)(OG_CTX + 0x18u);
        if (x && r[0] == 1u && base >= 0xC0000000u && base <= 0xDFE00000u && !(base & 0xFFFu)) {
            volatile u8 *d = (volatile u8 *)base;
            u32 fit = x->rsv0 && *(volatile const u8 *)(OG_MOV + 0x85u) == 1u &&
                      OGR(*(volatile const u8 *)(OG_MOV + 0xA9u)) && OGA(*(volatile const u8 *)OG_AREA);
            if (og_classify(d) == 1u && !fit) {
                og15_t *y = og15_get(m);
                og_write(d, 0u);
                x->clears++; x->fe_og = 0u;
                x->state = og_classify(d);
                if (y) y->k82++;
                ogbx_log(m, 11u, x->state, *(volatile const u8 *)(OG_MOV + 0x85u) | (u32)*(volatile const u8 *)(OG_MOV + 0xA9u) << 8,
                         x->rsv0, y ? y->lv : 0xFFu, 0u, 0u);
            }
            og15_t *q = og15_get(m);
            if (q && FW(u32 (*)(u32, u32), 0x1013A202u)(0u, r[1]) == 5u) {       /* D22: what this packet carries */
                u32 k = og_classify(d) + 1u;
                if (k != q->sent) ogbx_log(m, 23u, q->sent, k, q->lv, x->rsv0, q->resent, 0u);
                q->sent = k;
            }
        }
    } else if (kind == 83u) {
        if (*(volatile const u32 *)0xC1F6C71Cu == 1920u &&
            *(volatile const u32 *)0xC1F6C720u == 1280u &&
            r[0] == 0x1FE000u && r[1] == 0x438u) {
            r[0] = 0x258000u;               /* D24: the height stays 1080: it only picks the scaling matrices by rate */
        }
    } else if (kind == 84u) {
        if (og18_ram(r[8]) && *(volatile const u32 *)(r[8] + 0x14u) == 1920u &&
            *(volatile const u32 *)(r[8] + 0x18u) == 1280u) {
            r[10] = 1920u;
        }
    } else if (kind == 85u) {
        if (*(volatile const u32 *)0xC1F6C71Cu == 1920u &&
            *(volatile const u32 *)0xC1F6C720u == 1280u) {
            r[1] = 0xF00u;
        }
    } else if (kind == 86u) {
        if (og18_ram(r[0]) && *(volatile const u32 *)0xC1F6C71Cu == 1920u &&
            *(volatile const u32 *)0xC1F6C720u == 1280u) {
            volatile u32 *p = (volatile u32 *)r[0];
            u32 base = p[1];
            if (base >= 0x80000000u && base < 0xFD000000u && p[2] == base + 0x2F7600u) {
                for (u32 i = 0u; i < 7u; ++i) p[1u + i] = base + i * 0x400000u;
            }
        }
    } else if (kind == 87u) {
        volatile u32 *cfg = (volatile u32 *)0xC202B090u;
        for (u32 i = 0u; i < OG15_N; i++) ((volatile u32 *)OG14_CAPTION)[i] = (m->sel ? 0x640u - OG15_N : 0x638u) + i;
        /* the quality dial redraws strip entries 3.. from this stock table (from 1080p 60p on) */
        for (u32 i = 3u; i < OG15_N; i++) {
            ((volatile u16 *)0xC1871318u)[2u * i + 1u] = m->sel ? (u16)og15_pic(m, OG15_R0 + i, 1u) : (u16)(0xCD7u - 4u * (i - 3u));
            ((volatile u16 *)0xC1871318u)[2u * i] = m->sel ? (u16)og15_pic(m, OG15_R0 + i, 2u) : (u16)(0xCD9u - 4u * (i - 3u));
        }
        if (m->sel && cfg[0] == 8u && cfg[4] == 0xC1871340u && cfg[5] == 0xC1871308u && cfg[6] == 0xC202B0ACu) {
            ogm_icon_try(m);
            u32 qual = (u8)FW(u32 (*)(u32), OGM_SET_READ)(0xC04u);
            const volatile u32 *sl = (const volatile u32 *)0xC202B0ACu;
            for (u32 i = 0u; i < OG15_N; i++) {
                m->strip_icons[i] = (u16)og15_pic(m, OG15_R0 + i, qual ? 1u : 2u);
                m->strip_aux[i] = 1u;
                for (u32 j = 0u; j < 5u; ++j) m->strip_labels[5u * i + j] = sl[(8u - OG15_N + i) * 5u + j];
            }
            cfg[4] = (u32)m->strip_aux;
            cfg[5] = (u32)m->strip_icons;
            cfg[6] = (u32)m->strip_labels;
            cfg[2] = og15_rate() - OG15_R0;
            cfg[0] = OG15_N;
        }
    } else if (kind == 88u) {
        u32 d = r[3] - 0xCC7u;                                           /* 24p .. 50p, high / normal */
        if (d < 4u * OG15_N && !(d & 1u) && r[0] == r[3] + 1u && m->sel && ogm_fhd24()) {
            ogm_icon_try(m);
            if (m->tile_set == 1u) {
                u32 rate = 6u - (d >> 2), q = (d & 2u) ? 1u : 0u;
                r[3] = og15_pic(m, rate, 1u + q);
                r[0] = og15_pic(m, rate, 3u + q);
            }
        }
    } else if (kind == 89u) {
        if (*(volatile const u32 *)0xC1F6C71Cu == 1920u &&
            *(volatile const u32 *)0xC1F6C720u == 1280u &&
            r[8] == 0x2FD000u) {
            r[8] = 0xBDD800u;
        }
    } else if (kind == 90u) {
        if (og18_ram(r[0]) && *(volatile const u32 *)0xC1F6C71Cu == 1920u &&
            *(volatile const u32 *)0xC1F6C720u == 1280u) {
            volatile u32 *p = (volatile u32 *)r[0];
            u32 base = p[1];
            if (base >= 0x80000000u && base < 0xFD000000u && p[2] == base + 0x151800u) {
                for (u32 i = 0u; i < 7u; ++i) p[1u + i] = base + i * 0x200000u;
            }
        }
    }
}

IMG_FN static og_trace_t *ogtr_get(ogm_t *m)
{
    og18_t *z = og18_get(m);
    og_trace_t *tr = z ? (og_trace_t *)z->rsv : 0;
    return tr && tr->magic == OGTR_MAGIC ? tr : 0;
}

IMG_FN static void ogtr_path(char *p)
{
    u32 n = 0u;
    p[n++] = 'A'; p[n++] = ':'; p[n++] = '\\';
    p[n++] = 'S'; p[n++] = 'H'; p[n++] = 'U'; p[n++] = 'T'; p[n++] = 'T'; p[n++] = 'E'; p[n++] = 'R'; p[n++] = '\\';
    p[n++] = 'O'; p[n++] = 'G'; p[n++] = 'T'; p[n++] = 'R'; p[n++] = 'A'; p[n++] = 'C'; p[n++] = 'E'; p[n++] = '.';
    p[n++] = 'B'; p[n++] = 'I'; p[n++] = 'N'; p[n] = 0;
}

IMG_FN static void ogtr_log(ogm_t *m, u32 tag, u32 w0, u32 w1, u32 w2, u32 w3, u32 w4, u32 w5)
{
    ogbx_log(m, tag, w0, w1, w2, w3, w4, w5);   /* D12 */
    og_trace_t *tr = ogtr_get(m);
    if (!tr) return;
    u32 seq = tr->hdr[1];
    u32 idx = seq;
    while (idx >= OGTR_N) idx -= OGTR_N;
    u32 *e = tr->cur[idx];
    e[0] = (tag & 0xFFFFu) | ((seq & 0xFFFFu) << 16);
    e[1] = *(volatile u32 *)CM_MS_CLOCK;
    e[2] = w0; e[3] = w1; e[4] = w2; e[5] = w3; e[6] = w4; e[7] = w5;
    tr->hdr[1] = seq + 1u;
}

IMG_FN static void ogtr_flush(ogm_t *m)
{
    og_trace_t *tr = ogtr_get(m);
    if (!tr || tr->busy || tr->flushed == tr->hdr[1]) return;
    tr->busy = 1u;
    u32 pos = ~0u, out = 0u, bytes = 8u + sizeof(tr->cur);
    for (u32 a = (u32)tr->hdr & ~31u; a < (u32)tr->hdr + bytes; a += 32u)
        __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
    __asm__ volatile ("dsb sy" ::: "memory");
    zero_words(tr->f, 16u);
    FW(bind_fn, FW_BIND)(tr->f, tr->path);
    u32 opened = ((u32)FW(open_fn, FW_OPEN)(tr->f, FS_WRITE_EXISTING, 0u) == FS_OPEN_OK);
    if (!opened) {
        zero_words(tr->f, 16u);
        FW(bind_fn, FW_BIND)(tr->f, tr->path);
        opened = ((u32)FW(open_fn, FW_OPEN)(tr->f, B51_OPEN_NEW, 0u) == FS_OPEN_OK);
    }
    if (opened) {
        if (FW(seek_fn, FW_SEEK)(tr->f[2], 0u, 0u, &pos) == 1 && pos == 0u) {
            const u8 *src = (const u8 *)tr->hdr;
            u32 done = 0u;
            while (done < bytes) {
                u32 n = bytes - done, got = 0u;
                if (n > 512u) n = 512u;
                FW(write_fn, FW_WRITE)(tr->f[2], src + done, n, &got);
                if (got != n) break;
                done += got;
            }
            out = done;
        }
        FW(close_fn, FW_CLOSE)(tr->f);
        if (out == bytes) { tr->flushed = tr->hdr[1]; tr->flushes++; }
        else tr->errs++;
    } else tr->errs++;
    tr->busy = 0u;
}

IMG_FN static void ogtr_load_prev(og_trace_t *tr)
{
    if (!tr || tr->prev_ok || tr->busy) return;
    tr->busy = 1u;
    u32 len = 0u, bytes = 8u + sizeof(tr->prev);
    zero_words(tr->f, 16u);
    FW(bind_fn, FW_BIND)(tr->f, tr->path);
    if ((u32)FW(open_fn, FW_OPEN)(tr->f, 0u, 0u) == FS_OPEN_OK) {
        for (u32 a = (u32)tr->prev_hdr & ~31u; a < (u32)tr->prev_hdr + bytes; a += 32u)
            __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1" :: "r"(a) : "memory");
        __asm__ volatile ("dsb sy" ::: "memory");
        u32 ok = FW(seek_fn, FW_SEEK)(tr->f[2], 0u, 2u, &len) == 1 && len >= bytes;
        if (ok) {
            u8 *dst = (u8 *)tr->prev_hdr;
            for (u32 off = 0u; off < bytes; off += 512u) {
                u32 n = bytes - off;
                if (n > 512u) n = 512u;
                if (FW(readat_fn, FW_READAT)(tr->f, dst + off, off, n) != 1) { ok = 0u; break; }
            }
        }
        FW(close_fn, FW_CLOSE)(tr->f);
        for (u32 a = (u32)tr->prev_hdr & ~31u; a < (u32)tr->prev_hdr + bytes; a += 32u)
            __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1" :: "r"(a) : "memory");
        __asm__ volatile ("dsb sy" ::: "memory");
        tr->prev_len = len;
        tr->prev_ok = (ok && tr->prev_hdr[0] == OGTR_MAGIC) ? 1u : 2u;
    } else if (*(volatile u32 *)CM_MS_CLOCK >= 5000u) {
        tr->prev_ok = 3u;
    }
    tr->busy = 0u;
}

IMG_FN static void og18_init(ogm_t *m)
{
    og18_t *z = (og18_t *)z5_alloc(sizeof(og18_t), 0);
    u32 i;
    if (!z) return;
    for (i = 0; i < sizeof(og18_t) / 4u; i++) ((volatile u32 *)z)[i] = 0u;
    z->magic = OG18_MAGIC;
    og_trace_t *tr = (og_trace_t *)z5_alloc(sizeof(og_trace_t), 0);
    if (tr) {
        for (i = 0; i < sizeof(og_trace_t) / 4u; i++) ((volatile u32 *)tr)[i] = 0u;
        ogtr_path(tr->path);
        tr->hdr[0] = OGTR_MAGIC;
        tr->magic = OGTR_MAGIC;
        z->rsv = (u32)tr;
    }
    m->og18 = (u32)z;
}

/* O10: glue for the O1 core (og2k_o1.inc) on the C140 module: og_t hangs on ogm_t (+0x1F0), watch from burst_task,
 * hook from vui_entry (kinds 61 / 62 / 65, before the O6 log so the log shows what the firmware gets). */

/* D13: the live view is on the screen, nothing is moving */
IMG_FN static u32 og13_quiet(ogm_t *m, og15_t *y)
{
    u32 now = *(volatile u32 *)CM_MS_CLOCK;
    return m->lv_on >= 6u && now - y->t81 >= 700u && y->code != 9u && !((u32 (*)(void))(LP_FN_IS_REC | 1u))() &&
           (u8)FW(u32 (*)(u32), OGM_SET_READ)(0x168Cu) == 1u && !FW(u32 (*)(u32, u32), 0x104B54A8u)(0x4Cu, 0u);
}

/* D13, every 50 ms: choice against running picture; one 4K round trip at a time (dial_dirty bit 1 asked, bit 2 at 4K) */
IMG_FN static void og13_step(ogm_t *m, og_t *x, og15_t *y)
{
    u32 (*rd)(u32) = FW(u32 (*)(u32), OGM_SET_READ);
    void (*wr)(u32, u32) = FW(void (*)(u32, u32), 0x104560A4u);
    u32 now = *(volatile u32 *)CM_MS_CLOCK, c01 = (u8)rd(0xC01u);
    /* the live-view layer of the display in use: LCD 0xC1D61388, EVF + 0x2D8 (the fit rectangle is 1280 wide there) */
    m->lv_on = *(volatile const u16 *)(*(volatile const u16 *)0xC23802F8u == 1280u ? 0xC1D61660u : 0xC1D61388u) == 1u
             ? (m->lv_on < 0xFFFFu ? m->lv_on + 1u : m->lv_on) : 0u;
    if (m->dial_dirty & 2u) {
        if (now - m->dial_ts < 200u) return;
        m->dial_dirty &= ~2u;
        if (!og13_quiet(m, y)) return;                               /* asked again when quiet */
        if (c01 != 1u && c01 != 2u) return;
        if (m->sel) { og47_evr_off(); m->trip_c02 = og15_rate(); }
        else m->trip_c02 = (u8)rd(0xC02u);
        if (c01 == 1u) {
            if (m->trip_c02 < 4u || m->trip_c02 > 6u) wr(0xC02u, 6u); /* 4K has no 50p / 60p */
            m->dial_ts = now;
            wr(0xC01u, 2u);
        } else m->dial_ts = y->t81;                                  /* 4K runs already (put back to 3:2) */
        m->dial_dirty |= 4u;
        ogtr_log(m, 7u, 1u, c01, m->trip_c02, m->sel, m->tries, y->lv);
        return;
    }
    if (m->dial_dirty & 4u) {
        u32 since = now - m->dial_ts;
        u32 seen = (int)(y->t81 - m->dial_ts) >= 0 && (int)(y->t61 - y->t81) >= 0 && now - y->t61 >= 400u;
        if (!seen && since < 2500u) return;
        if (((u32 (*)(void))(LP_FN_IS_REC | 1u))()) return;
        m->dial_dirty &= ~4u;
        if (m->sel) x->rsv0 = 1u;
        u32 t = (m->trip_c02 >= 2u && m->trip_c02 <= 6u) ? m->trip_c02 : 6u;
        if (m->sel && (u8)rd(0xC03u)) wr(0xC03u, 0u);
        wr(0xC01u, 1u);
        if ((u8)rd(0xC02u) != t) wr(0xC02u, t);
        m->trip_c02 = 0u;
        m->trip_ms = now;
        ogtr_log(m, 7u, 2u, seen, since, m->sel, x->rsv0, y->lv);
        return;
    }
    if (!(m->rsv0 & 1u) || !og13_quiet(m, y) || now - m->trip_ms < 1500u) return;
    u32 p24 = ogm_fhd24(), miss = 0u;
    if (m->sel && !p24) {                                            /* changed behind the option's back */
        if (++y->away < 30u) return;
        miss = 2u;
    } else {
        y->away = 0u;
        if (!OGA(*(volatile const u8 *)OG_AREA)) return;
        if (m->sel) miss = y->lv == 2u || (y->lv == 0u && y->code == 0xFFu);
        else miss = y->lv == 1u;
        if (m->sel && y->lv == 1u && y->sent == 1u && y->resent < 2u) { miss = 3u; y->resent++; }   /* D22 */
    }
    if (!miss) {
        m->tries = 0u;
        if (!m->sel && m->keep && y->lv != 1u) og14_leave(m);
        return;
    }
    if (m->tries >= 3u) {
        if (m->sel) { m->sel = 0u; y->cancels++; og47_nopend(m, 0u); og13_page(m); }   /* the card keeps it */
        return;
    }
    m->tries++;
    y->away = 0u;
    ogbx_log(m, 13u, miss, m->tries, y->lv, y->code, c01, m->sel);
    m->dial_dirty |= 2u;
    m->dial_ts = now;
}

/* D12: the previous boot's box to A:\SHUTTER\OGBX<n>.BIN once, when nothing is moving */
IMG_FN static void ogbx_save(ogm_t *m, og_t *x)
{
    ogbx_t *p = (ogbx_t *)m->bx_prev;
    og15_t *y = og15_get(m);
    u32 now = *(volatile u32 *)CM_MS_CLOCK, f[16], pos = ~0u, done = 0u;
    char path[24];
    if (!p || (m->bx_stat & 2u) || now < 15000u || (m->dial_dirty & 6u) || now - m->dial_ts < 3000u) return;
    if (y && (now - y->t81 < 2000u || y->code == 9u)) return;
    if (x && x->fe_og && x->fe_code == 9u) return;
    if (FW(u32 (*)(u32, u32), 0x104B54A8u)(0x4Cu, 0u)) return;
    m->bx_stat |= 2u;
    u32 n = 0u;
    path[n++] = 'A'; path[n++] = ':'; path[n++] = '\\';
    path[n++] = 'S'; path[n++] = 'H'; path[n++] = 'U'; path[n++] = 'T'; path[n++] = 'T'; path[n++] = 'E'; path[n++] = 'R'; path[n++] = '\\';
    path[n++] = 'O'; path[n++] = 'G'; path[n++] = 'B'; path[n++] = 'X'; path[n++] = (char)('0' + (p->boot & 7u));
    path[n++] = '.'; path[n++] = 'B'; path[n++] = 'I'; path[n++] = 'N'; path[n] = 0;
    ogbx_clean((u32)p, sizeof(ogbx_t));
    zero_words(f, 16u);
    FW(bind_fn, FW_BIND)(f, path);
    u32 opened = (u32)FW(open_fn, FW_OPEN)(f, FS_WRITE_EXISTING, 0u) == FS_OPEN_OK;
    if (!opened) {
        zero_words(f, 16u);
        FW(bind_fn, FW_BIND)(f, path);
        opened = (u32)FW(open_fn, FW_OPEN)(f, B51_OPEN_NEW, 0u) == FS_OPEN_OK;
    }
    if (opened) {
        if (FW(seek_fn, FW_SEEK)(f[2], 0u, 0u, &pos) == 1 && pos == 0u) {
            const u8 *src = (const u8 *)p;
            while (done < sizeof(ogbx_t)) {
                u32 k = sizeof(ogbx_t) - done, got = 0u;
                if (k > 512u) k = 512u;
                FW(write_fn, FW_WRITE)(f[2], src + done, k, &got);
                if (got != k) break;
                done += got;
            }
        }
        FW(close_fn, FW_CLOSE)(f);
    }
    m->bx_stat |= done == sizeof(ogbx_t) ? 4u : 8u;
}

IMG_FN static void og10_watch(cm_t *c)
{
    (void)c;
    ogm_t *m = ogm_get();
    if (!m) return;
    og_t *x = (og_t *)m->og1;
    if (!x) {
        x = (og_t *)z5_alloc(sizeof(og_t), 0);
        if (!x) return;
        og_init(x);
        m->og1 = (u32)x;
    }
    if (!m->og15) {
        og15_t *n = (og15_t *)z5_alloc(sizeof(og15_t), 0);
        if (n) { og15_init(n); og18f_init(n); m->og15 = (u32)n; }
    }
    if (!m->og18) og18_init(m);
    if (*(volatile u32 *)CM_MS_CLOCK >= 1000u) {
        og_trace_t *tr = ogtr_get(m);
        if (tr && !tr->prev_ok) ogtr_load_prev(tr);
    }
    if (!(m->rsv0 & 1u) && *(volatile u32 *)CM_MS_CLOCK >= 1000u) {
        ogm_load(m);
    }
    og13_page(m);
    og32_apply();                           /* D32: the tab, once the camera is on the shooting page */
    og33_store();
    og14_sync(m);
    if (og15_get(m)) og13_step(m, x, og15_get(m));
    ogbx_save(m, x);                        /* D12 */
    if (og15_get(m)) og17_watch(c, m, x, og15_get(m));
}


/* ---- O12: live-view display readout (kinds 69 / 70), stock behaviour kept ---- */
#define OG12_MAGIC  0x3231474Fu             /* 'OG12' */
#define OG12_N      48u
#define OG12_W      48u
#define OG12_LOOK   0x10145354u
#define OG12_DESC   0x101460F2u
typedef struct {
    u32 hdr[8];
    u32 e[OG12_N * OG12_W];
    volatile u32 guard;
    u8 st[0x500];
    u32 tmp[0x40];
} og12_t;

IMG_FN static void og12_cp(u32 *d, const volatile u32 *s, u32 n) { for (u32 i = 0; i < n; i++) d[i] = s[i]; }

/* stock function once with settings st into scratch; out[12] */
IMG_FN static void og12_run(og12_t *y, u32 kind, u32 *r, u32 st, u32 *out)
{
    u32 i;
    for (i = 0; i < 12u; i++) out[i] = 0u;
    if (kind == 69u) {
        u16 sz[2], mg[4];
        sz[0] = sz[1] = 0u; mg[0] = mg[1] = mg[2] = mg[3] = 0u;
        y->guard = 1u;
        FW(void (*)(u32, u32, u32), OG12_LOOK)(st, (u32)sz, (u32)mg);
        y->guard = 0u;
        out[0] = sz[0] | ((u32)sz[1] << 16); out[1] = mg[0] | ((u32)mg[1] << 16); out[2] = mg[2] | ((u32)mg[3] << 16);
    } else {
        if (r[0] < RAM_LO || r[0] >= RAM_HI - 0x100u) return;
        og12_cp(y->tmp, (const volatile u32 *)r[0], 0x40u);         /* inputs (+4 is a pointer the function reads) */
        y->guard = 1u;
        FW(void (*)(u32, u32, u32), OG12_DESC)((u32)y->tmp, st, r[2]);
        y->guard = 0u;
        og12_cp(out, y->tmp + 6u, 12u);                                /* +0x18 .. +0x47 */
    }
}

IMG_FN static void og12_hook(og12_t *y, u32 kind, u32 *r)
{
    if (y->guard) { y->hdr[4]++; return; }
    u32 st = kind == 69u ? r[0] : r[1];
    if (st < RAM_LO || st >= RAM_HI - 0x1500u) return;
    volatile const u8 *s = (volatile const u8 *)st;
    u32 k7 = s[0] | (u32)s[1] << 8 | (u32)s[0x4CCu] << 16 | (u32)s[0x4CDu] << 24;
    u32 k8 = *(volatile const u32 *)(st + 4u), k9 = *(volatile const u32 *)(st + 0x10u);
    u32 k10 = s[0x1441u] | (u32)s[0x1442u] << 8;
    u32 caller = r[17], id = kind == 70u ? r[2] : 0u, ms = *(volatile u32 *)CM_MS_CLOCK, i;
    y->hdr[2]++;
    u32 n = y->hdr[1];
    for (i = 0; i < n && i < OG12_N; i++) {
        u32 *e = y->e + i * OG12_W;
        if ((e[0] & 0xFFu) == kind && e[1] == caller && e[4] == id && e[7] == k7 && e[8] == k8 && e[9] == k9 &&
            e[10] == k10) {
            if ((e[0] >> 8) < 0xFFFFFFu) e[0] += 0x100u;
            e[6] = ms;
            return;
        }
    }
    if (n >= OG12_N) { y->hdr[3]++; return; }
    u32 *e = y->e + n * OG12_W;
    for (i = 0; i < OG12_W; i++) e[i] = 0u;
    e[0] = kind | 0x100u; e[1] = caller; e[2] = r[0]; e[3] = r[1]; e[4] = id; e[5] = ms; e[6] = ms;
    e[7] = k7; e[8] = k8; e[9] = k9; e[10] = k10;
    if (kind == 70u && r[0] >= RAM_LO && r[0] < RAM_HI - 0x100u) og12_cp(e + 36, (const volatile u32 *)r[0], 6u);
    og12_run(y, kind, r, st, e + 12);
    og12_cp((u32 *)y->st, (const volatile u32 *)st, 0x500u / 4u);
    y->st[0] = 0u; y->st[0x4CCu] = 0u;
    if (!((u32 *)y->st)[4]) ((u32 *)y->st)[4] = 1u;
    og12_run(y, kind, r, (u32)y->st, e + 24);
    __asm__ volatile("dmb sy" ::: "memory");
    y->hdr[1] = n + 1u;
}
IMG_FN static void og10_hook(u32 kind, u32 *r)
{
    ogm_t *m = ogm_get();
    if (!m) return;
    if (kind == 69u || kind == 70u) {       /* O12: display readout, stock answer kept (r[3] untouched) */
        og12_t *y = (og12_t *)m->og12;
        if (!y) {
            y = (og12_t *)z5_alloc(sizeof(og12_t), 0);
            if (!y) return;
            for (u32 i = 0; i < sizeof(og12_t) / 4u; i++) ((u32 *)y)[i] = 0u;
            y->hdr[0] = OG12_MAGIC;
            m->og12 = (u32)y;
        }
        og12_hook(y, kind, r);
        return;
    }
    if (!m->og1 || !og15_get(m)) return;
    og_t *x = (og_t *)m->og1;
    og15_t *y = og15_get(m);
    u32 st = x->state;
    if (!m->sel) x->rsv0 = 0u;
    og17_pre(x, y, kind, r);
    if (kind == 61u && (r[17] & ~1u) == OG_SETUP_A && r[0] != 9u && og18_get(m)) og18_get(m)->rec = 0u;
    og_hook(x, kind, r, *(volatile u32 *)(OG_CTX + 0x18u), (volatile const u8 *)OG_MOV, (volatile const u8 *)OG_AREA);
    og15_lv(x, y, kind, r);
    if (x->state != st) y->t_set = *(volatile u32 *)CM_MS_CLOCK;
}
