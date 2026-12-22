/* S10: Z 5 C 1.50 Full 24MP Photo + Complete Native 0x9201/0x920A 1080p MP4 Live Photo (-DLIVE_PHOTO, C55 baseline).
 *
 * Workflow (Photo Mode -> full 24MP 3:2 photo + native 1080p30/60 H.264 + stereo AAC MP4!):
 *   1. User shoots normally in Photo Mode (ensure Movie Menu -> File Type = MP4, 1080p30/60).
 *   2. After 24MP DSC_xxxx.JPG flushes, module saves original PC/D1A6/168C/key4/+2 ownership,
 *      enters pc_mode(1), sets D1A6=1, runs full native 0x9201 (REC_PREP + 040F0025 + LV_PREP +
 *      LV_START + LV_FLAG + REC_POST), checks 0x920A pre-checks (1031B7F2/10338078/1031B9DE/1031B874),
 *      runs StartMovieRec (0x10219D18) for 3s/2s, runs EndMovieRec (gated by 0x1031B834), and
 *      cleanly restores LV_END + original D1A6 + pc_mode(0).
 *   3. Zero-reencode streams DSC_xxxx.JPG + DSC_yyyy.MP4 with verified Samsung S23 SEFT
 *      (Item:Length = mp4_len + 32, Item:Padding = 0) + Google Motion Photo XMP directly into
 *      A:\DCIM\xxxNCZ_5\LVP_xxxx.JPG (right after the captured JPG/NEF!).
 *
 * Safety rules obeyed:
 *   - ONE 64 KB FW_ALLOC before opening any file; FW_FREE after closing all files.
 *   - Never overwrites an existing file (OPEN_CREATE = 0x301u only on verified non-existent path).
 *   - D-cache clean before FW_WRITE; D-cache flush+inv before FREAD.
 *   - Refuses to hijack an active external PC session (orig_pc != 0 -> E10).
 *   - Always restores LV_END (only if started), original D1A6, and pc_mode(0) on any error path.
 *   - Zero .rodata literals, zero CSWTCH, zero memset, zero division inside IMG_FN.
 *
 * camera_verified: false
 */
#define LP_DIAG_OFF           0x3F800u
#define LP_DIAG_MAGIC         0x44504C5Au   /* 'ZLPD' */

#define LP_SLOT_ENTRY         234u   /* C115: 235 = pixel shift */
#define LP_SLOT_ROW0          295u
#define LP_ID_ENTRY           0x2F80u
#define LP_ID_ROW0            0x2F81u

#define LP_DCF_SUFFIX_ADDR    0xC2528260u
#define LP_DCF_FOLDER_ADDR    0xC18D4C36u
#define LP_DCF_LASTNUM_ADDR   0xC18D4C38u

/* Firmware helpers (ALL prologues verified against Z_5_0150.bin main.bin) */
#define LP_FN_DLY_TSK         0x100363A8u   /* ARM   0xE92D0010 (NO | 1u!) */
#define LP_FN_FSEEK           0x1033A9AEu   /* Thumb 0xB570 (X15 camera_verified) */
#define LP_FN_FREAD           0x1033A9A0u   /* Thumb 0xB510 (X15 camera_verified) */
#define LP_FN_PCM_PROP        0x10361812u   /* Thumb 0xA1E5 (A19/X7 camera_verified) */
#define LP_FN_SET_ONE         0x10361954u   /* Thumb 0xB510 (single setting write, 0=OK) */
#define LP_FN_SET_MULTI       0x10361966u   /* Thumb 0xB510 (atomic multi-setting write, 0=OK) */
#define LP_FN_SET_VALID       0x10380842u   /* Thumb 0xB510 (returns 0x2001 if setting value legal) */
#define LP_FN_D1A6_GET        0x1035EA78u   /* Thumb 0x2004 (reads setting 4 -> D1A6) */
#define LP_FN_D1A6_SET        0x1035F168u   /* Thumb 0xB570 (LiveViewSelector 0=Photo, 1=Movie) */
#define LP_FN_EVT_WAIT        0x103387CAu   /* Thumb 0xB57F (sends 040F0025/26/27 & waits 500ms) */
#define LP_FN_LV_MODE_GET     0x1021B7DAu   /* Thumb 0x4806 (reads C18A84DC+2; 2 = Movie LV ready) */
#define LP_FN_LV_BUSY_GET     0x1021B71Cu   /* Thumb 0x4835 (reads C18A84DC+5; 0 = idle) */
#define LP_FN_LV_PREP         0x10219CD0u   /* Thumb 0xB570 (0x9201 StartLiveView step 1) */
#define LP_FN_LV_START        0x10219C32u   /* Thumb 0xB570 (0x9201 StartLiveView step 2) */
#define LP_FN_LV_CLEANUP      0x10219CFAu   /* Thumb 0xB510 (0x9201 error rollback) */
#define LP_FN_LV_FLAG         0x1031B79Eu   /* Thumb 0x4996 (0x9201 StartLiveView step 3) */
#define LP_FN_LV_END          0x10308782u   /* Thumb 0xB510 (0x9202 EndLiveView + 040F0026) */
#define LP_FN_CHK_LV_ON       0x1031B7F2u   /* Thumb 0xB510 (0x920A pre-check 1: LV active) */
#define LP_FN_CHK_REC_NG      0x10338078u   /* Thumb 0xF027 (0x920A pre-check 2: 0 = allowed) */
#define LP_FN_CHK_BUSY1       0x1031B9DEu   /* Thumb 0x2000 (0x920A pre-check 3) */
#define LP_FN_CHK_BUSY2       0x1031B874u   /* Thumb 0xB510 (0x920A pre-check 4) */
#define LP_FN_IS_REC          0x1031B834u   /* Thumb 0xF711 (0x920B check before EndMovieRec) */
#define LP_FN_START_MOVIE     0x10219D18u   /* Thumb 0xE92D (StartMovieRecInCard core) */
#define LP_FN_END_MOVIE       0x10219D84u   /* Thumb 0xB570 (EndMovieRec core) */
#define LP_FN_REC_PREP        0x103565C0u   /* Thumb 0xB57F (returns non-zero on OK) */
#define LP_FN_REC_POST        0x10356602u   /* Thumb 0xF04F */
#define LP_FN_MENU_GET        0x10456098u   /* Thumb 0xF5DE BD1B (Playback menu getter for 0x0308) */
#define LP_FN_MENU_SET        0x104560A4u   /* Thumb 0xF5DE BD87 (Playback menu setter for 0x0308; non-zero = OK) */
#define LP_BT_SESSION         0xC29C46D8u   /* 0x9207 InitiateCaptureRecInMedia session (A14-A19/X4-X25 verified) */
#define LP_BT_PARAM           0xC18CA1CCu
#define LP_FN_BT_START        0x10219DDEu   /* Thumb 0xE92D */
#define LP_LV_ARG_ADDR        0xC18CA47Cu   /* *(0x1033137C) + 4 */
#define LP_MOVIE_ARG_ADDR     0xC18CA48Cu   /* loaded at 0x103321B0 for StartMovieRec */

/* Read-only diagnostic RAM addresses (NEVER written by module) */
#define LP_RAM_168C_ADDR      0xC250435Cu   /* body mode 0x168C backing (0=Photo, 1=Movie) */
#define LP_RAM_KEY4_ADDR      0xC25040A8u   /* D1A6 selector key4 backing */
#define LP_RAM_FGUARD_ADDR    0xC238F2A8u   /* 40000100 guard word F */
#define LP_VUI_APP_ADDR       0xC18119A0u   /* u8: 3 = shooting Live View */

#define LP_IO_CHUNK           (256u * 1024u)
#define LP_FS_CHUNK           512u

/* On-screen status popup modes (drawn on LCD/EVF OSD plane, zero .rodata) */
#define LP_POP_REC            4u   /* S90: "REC" + red recording progress bar */
#define LP_POP_SAVE           1u   /* "LVP" + amber saving progress bar */
#define LP_POP_OK             2u   /* "OK!" + green done bar */
#define LP_POP_ERR            3u   /* "ERR" + red error bar */

#define LP_DISP               0x20144000u
#define LP_DR(off)            (*(volatile const u32 *)(LP_DISP + (off)))
#define LP_BOX_A              0xD9u
#define LP_INK_A              0xFEu

#define LP_ST_OFF             0u
#define LP_ST_IDLE            1u
#define LP_ST_BUSY            2u

typedef struct {
    u32 enabled;              /* 0 = OFF, 1 = ON */
    u32 dur_idx;              /* S103: 0 = 3s 16:9, 1 = 2s 16:9 (video is always 16:9) */
    u32 state;
    u32 err_code;
    u32 seen_rel_seq;
    u32 orig_area;            /* Saved 0x0402 Photo Image Area before auto-16:9 */
    u32 area_overridden;      /* 1 if we switched 0x0402 -> 4 (FX 16:9) */
    u32 orig_drive;           /* S108: saved release mode 0x209 (was S25 orig_review, unused) */
    u32 drive_overridden;     /* S108: 1 if we switched 0x209 -> 0 (single frame) */
    volatile u32 in_rec_ui;   /* S21-S26: 1 during pc_mode(1) to cover screen with solid opaque black */
    u32 reserved_s26;         /* Keep all original lp_t offsets stable. */

    /* S20: Movie-mode True Pre+Post Live Photo rolling state */
    u32 m_state;              /* 0=idle, 1=pre-rec armed, 2=post-shot wait */
    u32 m_rec_start_ms;       /* ms when rolling REC started */
    u32 m_shot_ms;            /* ms when still shutter fired during REC */
    u32 m_post_due_ms;        /* ms when post-shot recording ends */
    u32 m_cool_until;         /* debounce ms before re-arming */
    u32 m_base_num;           /* DCF number right before REC started */
    u32 m_seen_dcf;           /* last seen DCF number while armed */
    u32 m_photo_num;          /* captured still photo DCF number */

    /* Diagnostics (dumped to DIAG + 0x3F800, 32 words) */
    u32 saved_cnt;
    u32 last_photo_num;
    u32 last_mov_num;
    u32 last_mp4_bytes;
    u32 last_pc1_rc;
    u32 last_d1a6_rc;
    u32 last_e25_rc;
    u32 last_lv_prep_rc;
    u32 last_lv_start_rc;
    u32 last_lv_mode;         /* packed: (lv_busy << 8) | lv_mode */
    u32 last_prechk;          /* packed: (b2<<12)|(b1<<8)|(rec_ng<<4)|lv_on */
    u32 last_start_rc;
    u32 last_end_rc;
    u32 last_sw_ms;
    u32 last_merge_ms;
    u32 last_total_ms;
    u32 diag_168c_pack;       /* byte0=orig, byte1=post_d1a6, byte2=post_9201, byte3=post_rest */
    u32 diag_key4_pack;       /* byte0=orig, byte1=post_d1a6, byte2=post_9201, byte3=post_rest */
    u32 diag_lv_pack;         /* byte0=orig_m, byte1=post_d1a6_m, byte2=post_9201_m, byte3=post_rest_m */
    u32 diag_fguard;          /* 40000100 F guard after 9201 */
    u32 big_write;
    u32 write_flags;

    u32 f_jpg[16];
    u32 f_mp4[16];
    u32 f_out[16];
    volatile u32 toast_mode;  /* 0=OFF, 1=LVP saving, 2=OK!, 3=ERR (drawn natively in vui_entry!) */
    volatile u32 toast_prog;  /* 0..16 progress bar */
    volatile u32 toast_until; /* ms clock expiry for OK!/ERR */
    u32 toast_shown;          /* 1 if currently on OSD */
    u32 toast_last_key;       /* packed (mode<<8)|prog */
    u32 toast_last_ms;        /* last redraw timestamp */
    u8  xmp_buf[2048];
    volatile u32 black_started;
    volatile u32 black_clear_count;
    volatile u32 black_rect_count;
    u32 black_clear[7];
    u32 black_rect[7];
    /* S28: A0 100% read-only unplugged P3/H.264 timeline ring (64 entries x 16 u32 = 4 KB) */
    volatile u32 a0_count;
    u32 a0_last_ms;
    u32 a0_last_sig1;
    u32 a0_last_sig2;
    u32 a0_ring[64][16];
    volatile u32 black_trace[51]; /* S32: also record removed bitmap/bright-panel primitives. */
    /* S38-A: Resource ownership, fault lock, same-gen telemetry + S38-B passive shutter ring */
    u32 s38_magic;                /* 0x53383844 ('D88S') */
    volatile u32 s38_fault_locked;
    u32 s38_txn;
    u32 s38_pc_entry;             /* packed: (mode<<16)|(rdy<<8)|res */
    u32 s38_pc_after_enter;
    u32 s38_pc_after_exit;
    u32 s38_still_code;
    u32 s38_t_stop_req;
    u32 s38_t_still_submit;
    u32 s38_t_restored;
    volatile u32 s38_btn_count;
    u32 s38_btn_last_sig;
    u32 s38_btn_ring[64][12];     /* ms, cb1710, phase|rel<<8|dcf<<16, C18C68B1, 0xC1F9962C[6..13] (+0x18..+0x34, incl +0x2C!) */
    volatile u32 s38_elbl_count;
    u32 s38_elbl_last_sig;
    u32 s38_elbl_ring[64][12];    /* ms, wr_AEC, rd_AF0, elblY, dispY, ringWrY, ringRdY, col4_0, col4_1, irq66_0, irq66_1, ph|cnt1C */
    u32 s38_p1_snap[16];          /* static RAM ptrs: C18C6994/98, C1801B90/BD0/C10/C50, C236D7B0[0..7], C23519C4, C1886AEC */
    u32 boot_area_done;           /* S111: power-up 16:9 -> FX check done (appended; lp_t is sized by sizeof) */
    u32 pxs_fix;                  /* S114: bit0 checked, bit1 suffix was PXS, bit2 prefix was PXS, bit3 folder set,
                                   * bit4 lower NCZ_5 folder found, bits 16.. folder written */
} lp_t;

IMG_FN static void lp_sleep(u32 ms)
{
    ((void (*)(u32))LP_FN_DLY_TSK)(ms);   /* ARM mode: NO | 1u */
}

IMG_FN static void lp_dcache_clean(const void *ptr, u32 len)
{
    u32 a = (u32)ptr & ~31u;
    u32 e = (u32)ptr + len;
    for (; a < e; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
    __asm__ volatile ("dsb sy" ::: "memory");
}

IMG_FN static void lp_dcache_flush_inv(const void *ptr, u32 len)
{
    u32 a = (u32)ptr & ~31u;
    u32 e = (u32)ptr + len;
    for (; a < e; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1" :: "r"(a) : "memory");
    __asm__ volatile ("dsb sy" ::: "memory");
}

IMG_FN static void lp_dcache_inv(const void *ptr, u32 len)
{
    u32 a = (u32)ptr & ~31u;
    u32 e = (u32)ptr + len;
    for (; a < e; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c6, 1" :: "r"(a) : "memory");
    __asm__ volatile ("dsb sy" ::: "memory");
}

/* --------------------------------------------------------------------------
 * Native Nikon OSD Toast (LVP progress bar + OK! / ERR), called from vui_entry
 * from VUI_K_CLEAR outside the recording blackout window.
 * -------------------------------------------------------------------------- */
IMG_FN static u32 lp_pop_glyph(u32 ch, u32 col)
{
    u32 lo = 0u, hi = 0u;
    if (ch == 'R') { lo = 0x2919097Fu; hi = 0x46u; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    if (ch == 'E') { lo = 0x4149497Fu; hi = 0x41u; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    if (ch == 'C') { lo = 0x4141413Eu; hi = 0x22u; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }   /* S90 */
    if (ch == 'L') { lo = 0x4040407Fu; hi = 0x40u; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    if (ch == 'V') { lo = 0x18601807u; hi = 0x07u; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    if (ch == 'P') { lo = 0x0909097Fu; hi = 0x06u; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    if (ch == 'O') { lo = 0x4141413Eu; hi = 0x3Eu; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    if (ch == 'K') { lo = 0x1408087Fu; hi = 0x63u; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    if (ch == '!') { lo = 0x005F0000u; hi = 0x00u; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    if (ch == 0x0417u) { lo = 0x49494122u; hi = 0x36u; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    if (ch == 0x0410u) { lo = 0x0909097Eu; hi = 0x7Eu; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    if (ch == 0x041Fu) { lo = 0x0101017Fu; hi = 0x7Fu; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    if (ch == 0x0428u) { lo = 0x407F407Fu; hi = 0x7Fu; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    if (ch == 0x0425u) { lo = 0x14081463u; hi = 0x63u; return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi; }
    return 0u;
}

#define LP_OSD_RECT_FN   0x104A5EDCu
#define LP_OSD_CLEAR_FN  0x104A641Eu

IMG_FN static u32 s61_udiv(u32 a, u32 b);
/* S90: bar length in px. REC: toast_prog = recording ms, toast_until = its end. Others: 0x100 + px, or old 0..16 steps. */
IMG_FN __attribute__((noinline)) static u32 s90_bar_px(u32 mode, u32 prog, u32 until, u32 now, u32 *cue)
{
    if (mode == LP_POP_REC) {
        int left = (int)(until - now);
        if (prog == 0u || prog > 10000u) prog = 3000u;
        if (left < 0) left = 0;
        if ((u32)left > prog) left = (int)prog;
        *cue = (left <= 300) ? 1u : 0u;
        return 132u - s61_udiv((u32)left * 132u, prog);
    }
    if (prog >= 0x100u) { prog -= 0x100u; return prog > 132u ? 132u : prog; }
    if (prog > 16u) prog = 16u;
    return (prog * 132u) >> 4;
}

/* S92: 1 while the recording is younger than 0.3 s (REC: toast_prog = length, toast_until = end) */
IMG_FN __attribute__((noinline)) static u32 s92_bar_hidden(u32 mode, u32 prog, u32 until, u32 now)
{
    return (mode == LP_POP_REC && (int)(until - now) > (int)prog - 300) ? 1u : 0u;
}

/* S94: one rectangle of the bar, upright for the viewer; x, y from the top left of the landscape or portrait screen */
IMG_FN __attribute__((noinline)) static void s94_rect(cm_t *c, u32 ori, u32 fn, int x, int y, int w, int h, u32 col)
{
    int d[7];
    if (ori == 2u)      { d[0] = y;           d[1] = x;           d[2] = h; d[3] = w; }   /* as vui_panel_rect */
    else if (ori == 1u) { d[0] = 720 - y - h; d[1] = 480 - x - w; d[2] = h; d[3] = w; }
    else                { d[0] = x;           d[1] = 480 - y - h; d[2] = w; d[3] = h; }
    d[4] = (int)col; d[5] = 0; d[6] = 0;
    c->vui_drawing = 1u;
    FW(read_fn, fn)((u32)d);
    c->vui_drawing = 0u;
}

#define S94_W 220
#define S94_H 36
IMG_FN __attribute__((noinline)) static void s94_wipe(cm_t *c, u32 ori)
{
    s94_rect(c, ori, LP_OSD_CLEAR_FN, ori ? 130 : 250, ori ? 150 : 326, S94_W, S94_H, 0u);
}

IMG_FN static void lp_vui_toast(cm_t *c)
{
    if (!c || c->vui_drawing || !BTP(c) || !BTP(c)->lp_mem) return;
    lp_t *p = (lp_t *)BTP(c)->lp_mem;
    u32 now  = *(const volatile u32 *)CM_MS_CLOCK;
    u32 mode = p->toast_mode;
    u32 ori  = c->vui_t_ori;
    if (ori > 2u) ori = 0u;

    if ((mode == LP_POP_OK || mode == LP_POP_ERR) && (int)(p->toast_until - now) <= 0) {   /* S90 */
        p->toast_mode = 0u;
        mode = 0u;
    }
    if (s92_bar_hidden(mode, p->toast_prog, p->toast_until, now)) mode = 0u;   /* S92 */

    u32 shown = p->toast_shown;                                /* 0 = nothing, else 1 + px | place << 16 */
    if (shown && (!mode || (shown >> 16) != ori)) {
        s94_wipe(c, shown >> 16);
        p->toast_shown = 0u;
        p->toast_last_key = 0u;
        shown = 0u;
    }
    if (!mode) return;

    const int bx = ori ? 130 : 250, by = ori ? 150 : 326;
    u32 cue = 0u;
    u32 px = s90_bar_px(mode, p->toast_prog, p->toast_until, now, &cue);   /* S90: 0..132 */
    u32 key = (mode << 1) | cue | 0x100u;
    u32 col = 0xFFAA00FFu;                                     /* amber: merging / saving */
    if (mode == LP_POP_REC)      col = cue ? 0x44EEFFFFu : 0xFF3333FFu;   /* red, cyan for the last 0.3 s */
    else if (mode == LP_POP_OK)  col = 0x22DD55FFu;            /* bright green: OK! */
    else if (mode == LP_POP_ERR) col = 0xFF3333FFu;            /* bright red: ERR */
    if (shown && key == p->toast_last_key && (now - p->toast_last_ms) < 120u) {
        u32 old = (shown & 0xFFFFu) - 1u;                      /* S90: only the new part of the bar */
        if (px > old) {
            s94_rect(c, ori, LP_OSD_RECT_FN, bx + 74 + (int)old, by + 12, (int)(px - old), 12, col);
            p->toast_shown = (1u + px) | (ori << 16);
        }
        return;
    }
    p->toast_last_key = key;
    p->toast_last_ms  = now;
    p->toast_shown    = (1u + px) | (ori << 16);

    /* Clear region first to prevent ghosting, then draw dark box + colored 2px border */
    s94_wipe(c, ori);
    s94_rect(c, ori, LP_OSD_RECT_FN, bx, by, S94_W, S94_H, 0x000000D4u);
    s94_rect(c, ori, LP_OSD_RECT_FN, bx, by, S94_W, 2, col);
    s94_rect(c, ori, LP_OSD_RECT_FN, bx, by + S94_H - 2, S94_W, 2, col);
    s94_rect(c, ori, LP_OSD_RECT_FN, bx, by, 2, S94_H, col);
    s94_rect(c, ori, LP_OSD_RECT_FN, bx + S94_W - 2, by, 2, S94_H, col);

    /* 3x scaled crisp white label ("REC" / "LVP" / "OK!" / "ERR") */
    u32 c0 = 'L', c1 = 'V', c2 = 'P';
    if (mode == LP_POP_OK)       { c0 = 'O'; c1 = 'K'; c2 = '!'; }
    else if (mode == LP_POP_ERR) { c0 = 'E'; c1 = 'R'; c2 = 'R'; }
    else if (mode == LP_POP_REC) { c0 = 'R'; c1 = 'E'; c2 = 'C'; }
    if (CM_RUSSIAN) {
        if (mode == LP_POP_REC) { c0 = 0x0417u; c1 = 0x0410u; c2 = 0x041Fu; }
        else if (mode == LP_POP_ERR) { c0 = 'O'; c1 = 0x0428u; c2 = '!'; }
        else if (mode != LP_POP_OK) { c0 = 'C'; c1 = 'O'; c2 = 0x0425u; }
    }
    for (u32 k = 0u; k < 3u; ++k) {
        u32 ch = (k == 0u) ? c0 : (k == 1u ? c1 : c2);
        for (u32 col_i = 0u; col_i < 5u; ++col_i) {
            u32 bits = lp_pop_glyph(ch, col_i);
            for (u32 r = 0u; r < 7u; ++r)
                if ((bits >> r) & 1u)
                    s94_rect(c, ori, LP_OSD_RECT_FN, bx + 12 + (int)(k * 6u + col_i) * 3, by + 7 + (int)r * 3, 3, 3, 0xFFFFFFFFu);
        }
    }

    /* Progress bar (132 x 12) */
    if (px)        s94_rect(c, ori, LP_OSD_RECT_FN, bx + 74, by + 12, (int)px, 12, col);
    if (px < 132u) s94_rect(c, ori, LP_OSD_RECT_FN, bx + 74 + (int)px, by + 12, (int)(132u - px), 12, 0x555555FFu);
}

/* S27: Reuse S26's existing CLEAR/RECT hooks. No new firmware hook.
 * These are execution-side arguments (not the queue message). Stock CLEAR passes
 * the same descriptor to RECT with LR=104A646F, selecting SRC and restoring blend.
 */
#define LP_BLACK_MS           12000u
#define LP_BLACK_TRACE_LEN    51u
#define LP_BLACK_TABLE_SIZE   0x318u  /* stock allocator 10464D96, 33 x 24 bytes */
#define LP_BLACK_TEXT_LR      0x1056A5F3u
#define LP_BLACK_TRACE_OFF    0x3F880u
#define LP_BLACK_TRACE_MAGIC  0x54504C5Au /* 'ZLPT' */
#define LP_BLACK_TARGET       0xC18085D4u
#define LP_BLACK_PC_TARGET    8u /* S29 LCD PC window: observed CLEAR source, not a global OSD alias. */
#define LP_BLACK_OUT          0x20145100u
#define LP_BLACK_ORI_GET      0x101EA71Eu
#define LP_BLACK_CLEAR_QUEUE  0x10464313u
#define LP_BLACK_CLEAR_DIRECT 0x104A64FBu
#define LP_BLACK_NESTED_RECT  0x104A646Fu

IMG_FN static void lp_black_init(lp_t *p)
{
    /* Volatile stores prevent a constant table outside the relocated image. */
    volatile u32 *b = p->black_clear, *r = p->black_rect;
    b[0] = 0u; b[1] = 0u; b[2] = 720u; b[3] = 480u;
    b[4] = 0x000000FFu; b[5] = 1u; b[6] = 0u;
    r[0] = 0u; r[1] = 0u; r[2] = 720u; r[3] = 480u;
    r[4] = 0x000000FFu; r[5] = 0u; r[6] = 0u;
}

IMG_FN static u32 lp_black_visual_kind(u32 kind)
{
    return kind == 0u || kind == 6u || kind == 7u || kind == 1u ||
           kind == 3u || kind == 10u || kind == 11u || kind == 12u;
}

IMG_FN static u32 lp_black_lcd(u32 kind, u32 *obs)
{
    obs[0] = *(const volatile u32 *)LP_BLACK_OUT;
    if (obs[0] != 1u) return 12u;
    obs[1] = *(const volatile u8 *)LP_BLACK_TARGET;
    const u32 target = obs[1];
    /* Keep S31 CLEAR/TEXT routing unchanged. Only the verified
     * bitmap and color primitives may additionally use PC surfaces 3/8/9. */
    if (target != 2u && !(target == LP_BLACK_PC_TARGET && (kind == 2u || kind == 5u)) &&
        !(target == 3u && kind == 5u) &&
        !((target == 3u || target == 8u || target == 9u) && lp_black_visual_kind(kind))) return 13u;
    obs[2] = FW(read_fn, LP_BLACK_ORI_GET)(0u);
    if (obs[2] != 0u) return 14u;

    /* Mirror stock 10465482's first ID match, without its fallback to entry 0. */
    const u32 t = *(const volatile u32 *)(LP_BLACK_TARGET + 4u);
    obs[6] = t;
    /* 10464D96..DA4: allocate from the 64-byte-aligned stock heap via
     * 10231BC8, then translate via 10231BFA. Only allow the stock
     * [C8500000, CC400000) arena and its [14B00000, 18A00000) alias. */
    if ((t & 63u) ||
        !((t >= 0x14B00000u && t <= 0x18A00000u - LP_BLACK_TABLE_SIZE) ||
          (t >= 0xC8500000u && t <= 0xCC400000u - LP_BLACK_TABLE_SIZE))) return 15u;
    for (u32 i = 0u; i < 33u; ++i) {
        const u32 row = t + 24u * i;
        if (*(const volatile u8 *)(row + 8u) == target) {
            const u32 w = *(const volatile u16 *)(row + 10u);
            const u32 h = *(const volatile u16 *)(row + 12u);
            obs[3] = (h << 16) | w;
            if (w != 720u || h != 480u) return 17u;
            if (*(const volatile u32 *)(LP_BLACK_TARGET + 4u) != t ||
                *(const volatile u8 *)LP_BLACK_TARGET != target ||
                *(const volatile u32 *)LP_BLACK_OUT != 1u) return 18u;
            return 0u;
        }
    }
    return 16u;
}

IMG_FN static void lp_black_note(lp_t *p, u32 kind, u32 why, u32 age, u32 lr, const u32 *obs)
{
    if (kind != 2u && kind != 5u) return;
    volatile u32 *q = p->black_trace;
    q[why] += 1u;
    if (why == 8u) return; /* Idle must not overwrite the recording-window evidence. */
    q[23] += 1u;
    q[24] = lr;
    q[25] = obs[0];
    q[26] = obs[1];
    q[27] = obs[2];
    q[28] = obs[3];
    q[29] = obs[4];
    q[30] = obs[5];
    q[31] = kind | (why << 8);
    q[32] = age;
    q[33] = obs[6];
}

IMG_FN static void lp_black_seen(lp_t *p, u32 kind, u32 why, u32 age, u32 lr, const u32 *obs)
{
    volatile u32 *q = p->black_trace;
    if (kind == 2u || kind == 5u) {
        const u32 i = kind == 2u ? 34u : 36u;
        if (obs[1] == 3u) q[i] += 1u;
        if (obs[1] == 8u) q[i + 1u] += 1u;
    }
    if (kind != 2u) return;
    q[38] = age; q[39] = obs[1]; q[40] = obs[6];
    q[41] = obs[3]; q[42] = lr; q[43] = why;
}

IMG_FN static u32 lp_black_light(u32 x)
{
    const u32 r = x >> 24, g = (x >> 16) & 255u, b = (x >> 8) & 255u;
    const u32 hi = r > g ? (r > b ? r : b) : (g > b ? g : b);
    const u32 lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
    return (x & 255u) && lo >= 176u && hi - lo <= 32u;
}

IMG_FN static u32 lp_black_visual(lp_t *p, u32 kind, u32 target, u32 *r)
{
    if (!lp_black_visual_kind(kind)) return 0u;
    volatile u32 *q = p->black_trace;
    q[46] += 1u; /* visual candidates after the LCD / surface checks */
    u32 old = 0xFFFFFFFFu;
    if ((kind == 0u || kind == 6u || kind == 7u) && r[0]) {
        /* Only these firmware entry stubs own the r0 == 0 skip branch. */
        r[0] = 0u;
        q[44] += 1u;
    } else {
        u32 *color = 0;
        u32 legacy = 0u;
        if (r[0] && ((kind == 1u && r[5] == 0x10464287u) ||
                     (kind == 12u && r[5] == 0x10464347u))) {
            u32 *d = (u32 *)r[0]; /* per-command stack copy, not shared descriptor */
            if ((int)d[2] > 0 && (int)d[3] > 0) { color = d + 4; legacy = target == 2u && d[5] == 0u; }
        } else if (((kind == 3u && r[5] == 0x104642E3u) ||
                    (kind == 10u && r[5] == 0x104642C7u)) &&
                   (int)r[2] > 0 && (int)r[3] > 0) {
            color = r + 6; /* dispatcher's stack color argument */
        } else if (kind == 11u && r[5] == 0x104643E9u && r[0] == (u32)(r + 6)) {
            color = r + 18; /* stack descriptor +0x30 */
        }
        if (!color || (!legacy && !lp_black_light(*color))) return 0u;
        old = *color;
        *color = 0x000000FFu;
        q[45] += 1u;
    }
    q[47] = kind; q[48] = target; q[49] = r[5]; q[50] = old;
    return 1u;
}

IMG_FN static u32 lp_vui_suppress(cm_t *c, u32 kind, u32 *r)
{
    if (!c || !r || !BTP(c) || !BTP(c)->lp_mem) return 0u;
    lp_t *p = (lp_t *)BTP(c)->lp_mem;

    /* Finish a CLEAR already in flight even if the lease has since expired. */
    if (kind == 1u && r[0] == (u32)p->black_clear && r[5] == LP_BLACK_NESTED_RECT) {
        r[0] = (u32)p->black_rect;
        p->black_rect_count += 1u;
        return 1u;
    }

    const u32 window = __atomic_load_n(&p->in_rec_ui, __ATOMIC_ACQUIRE);
    if (kind == 2u || kind == 5u) {
        volatile u32 *q = p->black_trace;
        const u32 base = kind == 2u ? 0u : 2u;
        q[base] += 1u;
        if (!window) { q[8] += 1u; return 0u; }
        q[base + 1u] += 1u;
    } else if (!window) return 0u;

    u32 obs[7];
    obs[0] = obs[1] = obs[2] = obs[3] = obs[4] = obs[5] = obs[6] = 0xFFFFFFFFu;
    const u32 age = *(const volatile u32 *)CM_MS_CLOCK - p->black_started;
    u32 why = c->vui_drawing ? 9u : (!p->enabled ? 10u : (age >= LP_BLACK_MS ? 11u : lp_black_lcd(kind, obs)));
    if (why) {
        lp_black_seen(p, kind, why, age, r[5], obs);
        lp_black_note(p, kind, why, age, r[5], obs);
        return 0u;
    }
    if (kind == 2u) {
        if (!r[0]) why = 19u;
        else if (r[5] != LP_BLACK_CLEAR_QUEUE && r[5] != LP_BLACK_CLEAR_DIRECT) why = 20u;
        else {
            const int *d = (const int *)r[0];
            obs[4] = *(const volatile u16 *)((const u8 *)d + 0x18u);
            obs[5] = d[5];
            if (d[2] <= 0 || d[3] <= 0 || obs[5] || obs[4]) why = 21u;
            else if (*(const volatile u16 *)0x104A641Eu != 0xF113u ||
                     *(const volatile u16 *)0x104A6420u != 0xBF59u ||
                     *(const volatile u16 *)0x104A5EDCu != 0xF114u ||
                     *(const volatile u16 *)0x104A5EDEu != 0xB9F6u) why = 22u;
        }
        lp_black_seen(p, kind, why, age, r[5], obs);
        if (why) { lp_black_note(p, kind, why, age, r[5], obs); return 0u; }
        r[0] = (u32)p->black_clear;
        p->black_clear_count += 1u;
        p->black_trace[6] += 1u;
        return 1u;
    }
    /* Keep the camera-verified S31 text branch. */
    if (kind == 5u) {
        why = !r[0] ? 19u : (obs[1] == 3u && r[5] != LP_BLACK_TEXT_LR ? 20u : 0u);
        lp_black_seen(p, kind, why, age, r[5], obs);
        if (why) { lp_black_note(p, kind, why, age, r[5], obs); return 0u; }
        /* For target 3 this is only the proved stack-local VG matrix callsite,
         * not an arbitrary text object or a new path for other primitives. */
        u32 *m = (u32 *)r[0];
        m[0] = 0u; m[4] = 0u;
        p->black_trace[7] += 1u;
        return 1u;
    }
    return lp_black_visual(p, kind, obs[1], r);
}

IMG_FN static void lp_be16(u8 *p, u32 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
IMG_FN static void lp_be32(u8 *p, u32 v)
{
    p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v;
}
IMG_FN static u32 lp_rd_u16(const u8 *p, u32 be)
{
    return be ? (((u32)p[0] << 8) | (u32)p[1]) : ((u32)p[0] | ((u32)p[1] << 8));
}
IMG_FN static u32 lp_rd_u32(const u8 *p, u32 be)
{
    return be ? (((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3])
              : ((u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24));
}

/* Parse EXIF Orientation tag (0x0112) from Exif APP1 segment (1=0°, 3=180°, 6=90°CW, 8=270°CW) */
IMG_FN static u32 lp_parse_exif_ori(const u8 *seg, u32 len)
{
    if (len < 26u) return 1u;
    if (seg[4] != 'E' || seg[5] != 'x' || seg[6] != 'i' || seg[7] != 'f') return 1u;
    const u8 *t = seg + 10u;
    u32 tlen = len - 10u;
    u32 be = 0u;
    if (t[0] == 'M' && t[1] == 'M') be = 1u;
    else if (t[0] == 'I' && t[1] == 'I') be = 0u;
    else return 1u;
    u32 ifd = lp_rd_u32(t + 4u, be);
    if (ifd + 2u > tlen) return 1u;
    u32 cnt = lp_rd_u16(t + ifd, be);
    if (cnt > 64u) cnt = 64u;
    for (u32 i = 0u; i < cnt; ++i) {
        u32 e = ifd + 2u + i * 12u;
        if (e + 12u > tlen) break;
        if (lp_rd_u16(t + e, be) == 0x0112u) {
            u32 v = lp_rd_u16(t + e + 8u, be);
            return (v >= 1u && v <= 8u) ? v : 1u;
        }
    }
    return 1u;
}

/* S20: In-place EXIF UserComment (0x9286) patch -> "ASCII\0\0\0oplus_8388608" (OPPO ColorOS verified!) */
IMG_FN static void lp_patch_exif_oplus(u8 *seg, u32 len)
{
    if (len < 32u || seg[4] != 'E' || seg[5] != 'x' || seg[6] != 'i' || seg[7] != 'f') return;
    u8 *t = seg + 10u;
    u32 tlen = len - 10u;
    u32 be = 0u;
    if (t[0] == 'M' && t[1] == 'M') be = 1u;
    else if (t[0] == 'I' && t[1] == 'I') be = 0u;
    else return;
    u32 ifd0 = lp_rd_u32(t + 4u, be);
    if (ifd0 + 2u > tlen) return;
    u32 cnt0 = lp_rd_u16(t + ifd0, be);
    if (cnt0 > 64u) cnt0 = 64u;
    u32 exif_ifd = 0u;
    for (u32 i = 0u; i < cnt0; ++i) {
        u32 e = ifd0 + 2u + i * 12u;
        if (e + 12u > tlen) break;
        if (lp_rd_u16(t + e, be) == 0x8769u) { exif_ifd = lp_rd_u32(t + e + 8u, be); break; }
    }
    if (!exif_ifd || exif_ifd + 2u > tlen) return;
    u32 cnte = lp_rd_u16(t + exif_ifd, be);
    if (cnte > 96u) cnte = 96u;
    for (u32 i = 0u; i < cnte; ++i) {
        u32 e = exif_ifd + 2u + i * 12u;
        if (e + 12u > tlen) break;
        if (lp_rd_u16(t + e, be) == 0x9286u) {
            u32 old_cnt = lp_rd_u32(t + e + 4u, be);
            u32 val_off = lp_rd_u32(t + e + 8u, be);
            if (old_cnt < 21u || val_off + old_cnt > tlen) return;
            /* Write count = 21 */
            if (be) { t[e+4]=0u; t[e+5]=0u; t[e+6]=0u; t[e+7]=21u; }
            else    { t[e+4]=21u; t[e+5]=0u; t[e+6]=0u; t[e+7]=0u; }
            u8 *dst = t + val_off;
            dst[0]='A'; dst[1]='S'; dst[2]='C'; dst[3]='I'; dst[4]='I'; dst[5]=0u; dst[6]=0u; dst[7]=0u;
            dst[8]='o'; dst[9]='p'; dst[10]='l'; dst[11]='u'; dst[12]='s'; dst[13]='_';
            dst[14]='8'; dst[15]='3'; dst[16]='8'; dst[17]='8'; dst[18]='6'; dst[19]='0'; dst[20]='8';
            for (u32 k = 21u; k < old_cnt; ++k) dst[k] = 0u;
            return;
        }
    }
}

/* S20: Zero-reencode Nikon Z5 MP4 0.5s-GOP chunk trimmer helpers */
IMG_FN static u32 lp_fourcc(u8 a, u8 b, u8 c, u8 d)
{
    return ((u32)a << 24) | ((u32)b << 16) | ((u32)c << 8) | (u32)d;
}

IMG_FN static u32 lp_mp4_find(const u8 *buf, u32 start, u32 end, u32 tag, u32 *out_sz)
{
    u32 p = start;
    while (p + 8u <= end) {
        u32 sz = lp_rd_u32(buf + p, 1u);
        u32 bt = lp_rd_u32(buf + p + 4u, 1u);
        if (sz < 8u || p + sz > end) break;
        if (bt == tag) { *out_sz = sz; return p; }
        p += sz;
    }
    *out_sz = 0u;
    return 0u;
}

IMG_FN static void lp_memcpy(u8 *dst, const u8 *src, u32 n)
{
    for (u32 i = 0u; i < n; ++i) dst[i] = src[i];
}

typedef struct {
    u32 ok;
    u32 ftyp_sz;
    u32 moov_out_sz;
    u32 slice_start;
    u32 slice_end;
    u32 out_mp4_len;
    u32 pts_us;
} lp_trim_t;

/* Build trimmed moov for chunks [c0..c1) from first 32 KB of Nikon Z5 MP4 into out_moov (max 24 KB). */
IMG_FN static u32 lp_build_trimmed_moov(const u8 *hdr, u32 hlen, u32 mp4_len,
                                        u32 c0, u32 c1, u32 co64_shift,
                                        u8 *out, u32 out_cap,
                                        u32 *out_slice_s, u32 *out_slice_e)
{
    u32 ftyp_sz = 0u, moov_sz = 0u;
    u32 ftyp_p = lp_mp4_find(hdr, 0u, hlen, lp_fourcc('f','t','y','p'), &ftyp_sz);
    (void)ftyp_p;
    if (!ftyp_sz) return 0u;
    u32 moov_p = ftyp_sz;
    if (moov_p + 8u > hlen || lp_rd_u32(hdr + moov_p + 4u, 1u) != lp_fourcc('m','o','o','v')) return 0u;
    moov_sz = lp_rd_u32(hdr + moov_p, 1u);
    u32 moov_lim = moov_p + moov_sz;
    if (moov_lim > hlen) moov_lim = hlen; /* Nikon udta/NCDT is huge and sits at end; traks are in first 16 KB */

    u32 mvhd_sz = 0u;
    u32 mvhd_p = lp_mp4_find(hdr, moov_p + 8u, moov_lim, lp_fourcc('m','v','h','d'), &mvhd_sz);
    if (!mvhd_sz || mvhd_sz > 128u) return 0u;
    u32 mvhd_ts = lp_rd_u32(hdr + mvhd_p + 20u, 1u);
    if (!mvhd_ts) return 0u;

    /* Reserve 8B moov header + mvhd */
    if (8u + mvhd_sz > out_cap) return 0u;
    u32 opos = 8u;
    lp_memcpy(out + opos, hdr + mvhd_p, mvhd_sz);
    u32 out_mvhd_off = opos;
    opos += mvhd_sz;

    u32 v_dur_mvhd = 0u;
    u32 n_keep = c1 - c0;
    u32 cur = moov_p + 8u;
    u32 found_vid = 0u;

    while (cur + 8u <= moov_lim) {
        u32 tsz = lp_rd_u32(hdr + cur, 1u);
        u32 tbt = lp_rd_u32(hdr + cur + 4u, 1u);
        if (tsz < 8u || cur + tsz > moov_lim) break;
        if (tbt != lp_fourcc('t','r','a','k')) { cur += tsz; continue; }

        u32 tkhd_sz = 0u, edts_sz = 0u, mdia_sz = 0u;
        u32 tkhd_p = lp_mp4_find(hdr, cur + 8u, cur + tsz, lp_fourcc('t','k','h','d'), &tkhd_sz);
        u32 edts_p = lp_mp4_find(hdr, cur + 8u, cur + tsz, lp_fourcc('e','d','t','s'), &edts_sz);
        u32 mdia_p = lp_mp4_find(hdr, cur + 8u, cur + tsz, lp_fourcc('m','d','i','a'), &mdia_sz);
        if (!tkhd_sz || !mdia_sz) { cur += tsz; continue; }

        u32 mdhd_sz = 0u, hdlr_sz = 0u, minf_sz = 0u;
        u32 mdhd_p = lp_mp4_find(hdr, mdia_p + 8u, mdia_p + mdia_sz, lp_fourcc('m','d','h','d'), &mdhd_sz);
        u32 hdlr_p = lp_mp4_find(hdr, mdia_p + 8u, mdia_p + mdia_sz, lp_fourcc('h','d','l','r'), &hdlr_sz);
        u32 minf_p = lp_mp4_find(hdr, mdia_p + 8u, mdia_p + mdia_sz, lp_fourcc('m','i','n','f'), &minf_sz);
        if (!mdhd_sz || !hdlr_sz || !minf_sz) { cur += tsz; continue; }

        u32 htype = lp_rd_u32(hdr + hdlr_p + 16u, 1u);
        u32 is_vid = (htype == lp_fourcc('v','i','d','e')) ? 1u : 0u;

        u32 stbl_sz = 0u;
        u32 stbl_p = lp_mp4_find(hdr, minf_p + 8u, minf_p + minf_sz, lp_fourcc('s','t','b','l'), &stbl_sz);
        if (!stbl_sz) { cur += tsz; continue; }

        u32 stsd_sz=0u, stts_sz=0u, stsc_sz=0u, stsz_sz=0u, co64_sz=0u, ctts_sz=0u, stss_sz=0u;
        u32 stsd_p = lp_mp4_find(hdr, stbl_p + 8u, stbl_p + stbl_sz, lp_fourcc('s','t','s','d'), &stsd_sz);
        u32 stts_p = lp_mp4_find(hdr, stbl_p + 8u, stbl_p + stbl_sz, lp_fourcc('s','t','t','s'), &stts_sz);
        u32 stsc_p = lp_mp4_find(hdr, stbl_p + 8u, stbl_p + stbl_sz, lp_fourcc('s','t','s','c'), &stsc_sz);
        u32 stsz_p = lp_mp4_find(hdr, stbl_p + 8u, stbl_p + stbl_sz, lp_fourcc('s','t','s','z'), &stsz_sz);
        u32 co64_p = lp_mp4_find(hdr, stbl_p + 8u, stbl_p + stbl_sz, lp_fourcc('c','o','6','4'), &co64_sz);
        u32 ctts_p = lp_mp4_find(hdr, stbl_p + 8u, stbl_p + stbl_sz, lp_fourcc('c','t','t','s'), &ctts_sz);
        u32 stss_p = lp_mp4_find(hdr, stbl_p + 8u, stbl_p + stbl_sz, lp_fourcc('s','t','s','s'), &stss_sz);
        if (!stsd_sz || !stts_sz || !stsc_sz || !stsz_sz || !co64_sz) return 0u;

        u32 n_chunks = lp_rd_u32(hdr + co64_p + 12u, 1u);
        if (c1 > n_chunks || n_chunks == 0u || n_chunks > 128u) return 0u;

        if (is_vid) {
            found_vid = 1u;
            *out_slice_s = lp_rd_u32(hdr + co64_p + 16u + c0 * 8u + 4u, 1u);
            *out_slice_e = (c1 < n_chunks) ? lp_rd_u32(hdr + co64_p + 16u + c1 * 8u + 4u, 1u) : mp4_len;
        }

        /* Expand stsc per-chunk counts (max 128 chunks) */
        u16 spc_arr[128];
        for (u32 i = 0u; i < n_chunks; ++i) spc_arr[i] = 0u;
        u32 sc_cnt = lp_rd_u32(hdr + stsc_p + 12u, 1u);
        for (u32 i = 0u; i < sc_cnt; ++i) {
            u32 fc  = lp_rd_u32(hdr + stsc_p + 16u + i * 12u, 1u);
            u32 spc = lp_rd_u32(hdr + stsc_p + 20u + i * 12u, 1u);
            u32 nxt = (i + 1u < sc_cnt) ? lp_rd_u32(hdr + stsc_p + 16u + (i + 1u) * 12u, 1u) : (n_chunks + 1u);
            if (fc == 0u) fc = 1u;
            for (u32 k = fc - 1u; k < nxt - 1u && k < n_chunks; ++k) spc_arr[k] = (u16)spc;
        }
        u32 s0 = 0u, s1 = 0u;
        for (u32 k = 0u; k < c0; ++k) s0 += spc_arr[k];
        s1 = s0;
        for (u32 k = c0; k < c1; ++k) s1 += spc_arr[k];
        u32 n_samp = s1 - s0;
        if (n_samp == 0u) return 0u;

        u32 samp_delta = lp_rd_u32(hdr + stts_p + 20u, 1u);
        u32 mdhd_ts = lp_rd_u32(hdr + mdhd_p + 20u, 1u);
        u32 new_mdhd_dur = n_samp * samp_delta;
        u32 tk_dur = new_mdhd_dur;
        if (!is_vid) {
            /* Audio 48000 Hz, 1024 samples/frame -> exact integer scaling to mvhd_ts (30000 or 60000) */
            if (mvhd_ts == 30000u && mdhd_ts == 48000u)      tk_dur = n_samp * 640u;
            else if (mvhd_ts == 60000u && mdhd_ts == 48000u) tk_dur = n_samp * 1280u;
        } else {
            if (mdhd_ts == 60000u && mvhd_ts == 30000u) tk_dur = new_mdhd_dur >> 1;
            v_dur_mvhd = tk_dur;
        }

        /* Emit trak header + tkhd + optional edts + mdia header + mdhd + hdlr + minf header + vmhd/smhd/dinf + stbl */
        u32 trak_off = opos; opos += 8u;
        if (opos + tkhd_sz + edts_sz + 8u + mdhd_sz + hdlr_sz + 8u + 128u > out_cap) return 0u;

        lp_memcpy(out + opos, hdr + tkhd_p, tkhd_sz);
        lp_be32(out + opos + 28u, tk_dur);
        opos += tkhd_sz;

        if (edts_sz && edts_sz <= 64u) {
            lp_memcpy(out + opos, hdr + edts_p, edts_sz);
            lp_be32(out + opos + 24u, tk_dur);
            opos += edts_sz;
        }

        u32 mdia_off = opos; opos += 8u;
        lp_memcpy(out + opos, hdr + mdhd_p, mdhd_sz);
        lp_be32(out + opos + 24u, new_mdhd_dur);
        opos += mdhd_sz;

        lp_memcpy(out + opos, hdr + hdlr_p, hdlr_sz);
        opos += hdlr_sz;

        u32 minf_off = opos; opos += 8u;
        /* Copy non-stbl children of minf (vmhd/smhd, dinf) */
        u32 mp = minf_p + 8u;
        while (mp + 8u <= minf_p + minf_sz) {
            u32 msz = lp_rd_u32(hdr + mp, 1u);
            u32 mbt = lp_rd_u32(hdr + mp + 4u, 1u);
            if (msz < 8u || mp + msz > minf_p + minf_sz) break;
            if (mbt != lp_fourcc('s','t','b','l')) {
                if (opos + msz > out_cap) return 0u;
                lp_memcpy(out + opos, hdr + mp, msz);
                opos += msz;
            }
            mp += msz;
        }

        u32 stbl_off = opos; opos += 8u;
        /* stsd */
        if (opos + stsd_sz + 24u > out_cap) return 0u;
        lp_memcpy(out + opos, hdr + stsd_p, stsd_sz);
        opos += stsd_sz;

        /* stts (24 B) */
        lp_be32(out + opos +  0u, 24u);
        lp_be32(out + opos +  4u, lp_fourcc('s','t','t','s'));
        lp_be32(out + opos +  8u, 0u);
        lp_be32(out + opos + 12u, 1u);
        lp_be32(out + opos + 16u, n_samp);
        lp_be32(out + opos + 20u, samp_delta);
        opos += 24u;

        /* stsc (run-length encoded over [c0..c1)) */
        u32 stsc_off = opos; opos += 16u;
        u32 stsc_n = 0u, prev_spc = 0xFFFFFFFFu;
        for (u32 k = 0u; k < n_keep; ++k) {
            u32 spc = spc_arr[c0 + k];
            if (spc != prev_spc) {
                if (opos + 12u > out_cap) return 0u;
                lp_be32(out + opos + 0u, k + 1u);
                lp_be32(out + opos + 4u, spc);
                lp_be32(out + opos + 8u, 1u);
                opos += 12u;
                ++stsc_n;
                prev_spc = spc;
            }
        }
        lp_be32(out + stsc_off +  0u, opos - stsc_off);
        lp_be32(out + stsc_off +  4u, lp_fourcc('s','t','s','c'));
        lp_be32(out + stsc_off +  8u, 0u);
        lp_be32(out + stsc_off + 12u, stsc_n);

        /* stsz (20 + n_samp * 4) */
        u32 stsz_bytes = n_samp * 4u;
        if (opos + 20u + stsz_bytes > out_cap || stsz_p + 20u + s1 * 4u > hlen) return 0u;
        lp_be32(out + opos +  0u, 20u + stsz_bytes);
        lp_be32(out + opos +  4u, lp_fourcc('s','t','s','z'));
        lp_be32(out + opos +  8u, 0u);
        lp_be32(out + opos + 12u, 0u);
        lp_be32(out + opos + 16u, n_samp);
        lp_memcpy(out + opos + 20u, hdr + stsz_p + 20u + s0 * 4u, stsz_bytes);
        opos += 20u + stsz_bytes;

        /* co64 (16 + n_keep * 8) */
        if (opos + 16u + n_keep * 8u > out_cap) return 0u;
        lp_be32(out + opos +  0u, 16u + n_keep * 8u);
        lp_be32(out + opos +  4u, lp_fourcc('c','o','6','4'));
        lp_be32(out + opos +  8u, 0u);
        lp_be32(out + opos + 12u, n_keep);
        opos += 16u;
        for (u32 k = 0u; k < n_keep; ++k) {
            u32 old_lo = lp_rd_u32(hdr + co64_p + 16u + (c0 + k) * 8u + 4u, 1u);
            lp_be32(out + opos + 0u, 0u);
            lp_be32(out + opos + 4u, old_lo + co64_shift);
            opos += 8u;
        }

        /* ctts (if present) */
        if (ctts_sz) {
            u32 ctts_off = opos; opos += 16u;
            u32 c_in = lp_rd_u32(hdr + ctts_p + 12u, 1u);
            u32 c_out = 0u, sc = 0u;
            for (u32 i = 0u; i < c_in; ++i) {
                if (ctts_p + 16u + (i + 1u) * 8u > hlen) break;
                u32 cc = lp_rd_u32(hdr + ctts_p + 16u + i * 8u, 1u);
                u32 co = lp_rd_u32(hdr + ctts_p + 20u + i * 8u, 1u);
                u32 ov0 = (sc > s0) ? sc : s0;
                u32 ov1 = (sc + cc < s1) ? (sc + cc) : s1;
                if (ov1 > ov0) {
                    if (opos + 8u > out_cap) return 0u;
                    lp_be32(out + opos + 0u, ov1 - ov0);
                    lp_be32(out + opos + 4u, co);
                    opos += 8u;
                    ++c_out;
                }
                sc += cc;
            }
            lp_be32(out + ctts_off +  0u, opos - ctts_off);
            lp_be32(out + ctts_off +  4u, lp_fourcc('c','t','t','s'));
            lp_be32(out + ctts_off +  8u, 0u);
            lp_be32(out + ctts_off + 12u, c_out);
        }

        /* stss (if present) */
        if (stss_sz) {
            u32 stss_off = opos; opos += 16u;
            u32 k_in = lp_rd_u32(hdr + stss_p + 12u, 1u);
            u32 k_out = 0u;
            for (u32 i = 0u; i < k_in; ++i) {
                u32 kf = lp_rd_u32(hdr + stss_p + 16u + i * 4u, 1u);
                if (kf > s0 && kf <= s1) {
                    if (opos + 4u > out_cap) return 0u;
                    lp_be32(out + opos, kf - s0);
                    opos += 4u;
                    ++k_out;
                }
            }
            lp_be32(out + stss_off +  0u, opos - stss_off);
            lp_be32(out + stss_off +  4u, lp_fourcc('s','t','s','s'));
            lp_be32(out + stss_off +  8u, 0u);
            lp_be32(out + stss_off + 12u, k_out);
        }

        /* Patch container sizes */
        lp_be32(out + stbl_off, opos - stbl_off); lp_be32(out + stbl_off + 4u, lp_fourcc('s','t','b','l'));
        lp_be32(out + minf_off, opos - minf_off); lp_be32(out + minf_off + 4u, lp_fourcc('m','i','n','f'));
        lp_be32(out + mdia_off, opos - mdia_off); lp_be32(out + mdia_off + 4u, lp_fourcc('m','d','i','a'));
        lp_be32(out + trak_off, opos - trak_off); lp_be32(out + trak_off + 4u, lp_fourcc('t','r','a','k'));
        cur += tsz;
    }

    if (!found_vid || *out_slice_e <= *out_slice_s) return 0u;
    lp_be32(out + out_mvhd_off + 24u, v_dur_mvhd);
    lp_be32(out + 0u, opos);
    lp_be32(out + 4u, lp_fourcc('m','o','o','v'));
    return opos;
}

IMG_FN static void lp_trim_plan(const u8 *hdr, u32 hlen, u32 mp4_len,
                                u32 shot_rel_ms, u32 want_chunks, u32 pre_chunks,
                                u8 *moov_out, u32 moov_cap, lp_trim_t *tr)
{
    tr->ok = 0u;
    u32 ftyp_sz = 0u;
    lp_mp4_find(hdr, 0u, hlen, lp_fourcc('f','t','y','p'), &ftyp_sz);
    if (!ftyp_sz || ftyp_sz > 64u) return;
    u32 moov_p = ftyp_sz;
    if (moov_p + 8u > hlen || lp_rd_u32(hdr + moov_p + 4u, 1u) != lp_fourcc('m','o','o','v')) return;
    u32 moov_sz = lp_rd_u32(hdr + moov_p, 1u);
    u32 moov_lim = (moov_p + moov_sz < hlen) ? (moov_p + moov_sz) : hlen;

    /* Find total chunks from first video trak's co64 */
    u32 n_tot = 0u;
    u32 cur = moov_p + 8u;
    while (cur + 8u <= moov_lim) {
        u32 tsz = lp_rd_u32(hdr + cur, 1u);
        u32 tbt = lp_rd_u32(hdr + cur + 4u, 1u);
        if (tsz < 8u || cur + tsz > moov_lim) break;
        if (tbt == lp_fourcc('t','r','a','k')) {
            u32 mdia_sz = 0u;
            u32 mdia_p = lp_mp4_find(hdr, cur + 8u, cur + tsz, lp_fourcc('m','d','i','a'), &mdia_sz);
            if (mdia_sz) {
                u32 hdlr_sz = 0u, minf_sz = 0u;
                u32 hdlr_p = lp_mp4_find(hdr, mdia_p + 8u, mdia_p + mdia_sz, lp_fourcc('h','d','l','r'), &hdlr_sz);
                u32 minf_p = lp_mp4_find(hdr, mdia_p + 8u, mdia_p + mdia_sz, lp_fourcc('m','i','n','f'), &minf_sz);
                if (hdlr_sz && minf_sz && lp_rd_u32(hdr + hdlr_p + 16u, 1u) == lp_fourcc('v','i','d','e')) {
                    u32 stbl_sz = 0u, co64_sz = 0u;
                    u32 stbl_p = lp_mp4_find(hdr, minf_p + 8u, minf_p + minf_sz, lp_fourcc('s','t','b','l'), &stbl_sz);
                    if (stbl_sz) {
                        u32 co64_p = lp_mp4_find(hdr, stbl_p + 8u, stbl_p + stbl_sz, lp_fourcc('c','o','6','4'), &co64_sz);
                        if (co64_sz) n_tot = lp_rd_u32(hdr + co64_p + 12u, 1u);
                    }
                    break;
                }
            }
        }
        cur += tsz;
    }
    if (n_tot == 0u || n_tot > 128u) return;

    /* Compute chunk window [c0..c1) centered on shot_rel_ms (0.5s per Nikon GOP chunk) */
    u32 shot_chunk = 0u, tmp = shot_rel_ms;
    while (tmp >= 500u) { tmp -= 500u; ++shot_chunk; }
    u32 c0 = (shot_chunk >= pre_chunks) ? (shot_chunk - pre_chunks) : 0u;
    if (c0 + want_chunks > n_tot) c0 = (n_tot > want_chunks) ? (n_tot - want_chunks) : 0u;
    u32 c1 = c0 + want_chunks;
    if (c1 > n_tot) c1 = n_tot;

    u32 sl_s = 0u, sl_e = 0u;
    u32 msz0 = lp_build_trimmed_moov(hdr, hlen, mp4_len, c0, c1, 0u, moov_out, moov_cap, &sl_s, &sl_e);
    if (!msz0) return;
    u32 new_mdat_data_off = ftyp_sz + msz0 + 8u;
    u32 shift = new_mdat_data_off - sl_s;
    u32 msz1 = lp_build_trimmed_moov(hdr, hlen, mp4_len, c0, c1, shift, moov_out, moov_cap, &sl_s, &sl_e);
    if (msz1 != msz0) return;

    u32 c0_ms = c0 * 500u;
    u32 dur_ms = (c1 - c0) * 500u;
    u32 rel_ms = (shot_rel_ms > c0_ms) ? (shot_rel_ms - c0_ms) : 0u;
    if (rel_ms > dur_ms) rel_ms = dur_ms;

    tr->ok = 1u;
    tr->ftyp_sz = ftyp_sz;
    tr->moov_out_sz = msz1;
    tr->slice_start = sl_s;
    tr->slice_end = sl_e;
    tr->out_mp4_len = ftyp_sz + msz1 + 8u + (sl_e - sl_s);
    tr->pts_us = rel_ms * 1000u;
}

/* Zero-reencode MP4 tkhd rotation matrix patch in first 256 KB chunk (matches EXIF Orientation!) */
IMG_FN static void lp_patch_mp4_ori(u8 *io, u32 chunk, u32 exif_ori)
{
    if (exif_ori != 3u && exif_ori != 6u && exif_ori != 8u) return;
    u32 lim = chunk > 8192u ? 8192u : chunk;
    if (lim < 96u) return;
    for (u32 i = 4u; i + 92u <= lim; ++i) {
        if (io[i] != 't' || io[i + 1u] != 'k' || io[i + 2u] != 'h' || io[i + 3u] != 'd') continue;
        u32 ver = io[i + 4u];
        if (ver > 1u) continue;
        u32 m = i + 4u + (ver ? 52u : 40u);
        if (m + 44u > lim) continue;
        u32 w = lp_rd_u32(io + m + 36u, 1u);
        u32 h = lp_rd_u32(io + m + 40u, 1u);
        if (!w || !h) continue; /* Skip audio track (0x0) */
        u32 a = 0x00010000u, b = 0u, c = 0u, d = 0x00010000u;
        if (exif_ori == 6u)      { a = 0u; b = 0x00010000u; c = 0xFFFF0000u; d = 0u; }          /* 90 CW  */
        else if (exif_ori == 8u) { a = 0u; b = 0xFFFF0000u; c = 0x00010000u; d = 0u; }          /* 270 CW */
        else if (exif_ori == 3u) { a = 0xFFFF0000u; b = 0u; c = 0u; d = 0xFFFF0000u; }          /* 180    */
        lp_be32(io + m +  0u, a); lp_be32(io + m +  4u, b); lp_be32(io + m +  8u, 0u);
        lp_be32(io + m + 12u, c); lp_be32(io + m + 16u, d); lp_be32(io + m + 20u, 0u);
        lp_be32(io + m + 24u, 0u); lp_be32(io + m + 28u, 0u); lp_be32(io + m + 32u, 0x40000000u);
        return;
    }
}

IMG_FN static void lp_le16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
IMG_FN static void lp_le32(u8 *p, u32 v)
{
    p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24);
}

/* S38-A: Observe PC-mode state cleanly:
 *   out_res  = 0xC18CA1D4 (0x040F0007 request result byte: 0 = OK, 1 = busy/fail)
 *   out_rdy  = LP_FN_PCM_PROP(0x1B0C) & 0xFF (transition ready flag)
 *   out_mode = LP_FN_PCM_PROP(0x2400) & 0xFF (true PC mode: 0 = Body, 1 = PC) */
IMG_FN static u32 lp_pc_observe(u32 *out_res, u32 *out_rdy, u32 *out_mode)
{
    u32 res  = *(const volatile u8 *)0xC18CA1D4u;
    u32 rdy  = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x1B0Cu) & 0xFFu;
    u32 mode = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x2400u) & 0xFFu;
    if (out_res)  *out_res  = res;
    if (out_rdy)  *out_rdy  = rdy;
    if (out_mode) *out_mode = mode;
    return (mode << 16) | (rdy << 8) | res;
}

/* Native 0x90C2 computer-control switch (camera_verified in Timed Bulb A14-A19 & Pixel Shift X7/X8) */
IMG_FN static u32 lp_pc_mode(u32 mode)
{
    u32 s[3], i;
    if ((((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x2400u) & 0xFFu) == mode) return 0x10000u | mode;
    if (!mode) {
        if (((u32 (*)(void))0x1031B875u)()) ((void (*)(void))0x10331DF3u)();
        if (((u32 (*)(void))0x1031B835u)()) ((void (*)(void))0x10219D85u)();
    }
    s[0] = mode; s[1] = 0u; s[2] = 0x103564C3u;
    ((void (*)(u32))0x103563A5u)(0x20000u);
    *(volatile u8 *)0xC18CA1D4u = 1u;
    ((void (*)(u32, u32 *))0x1032FC27u)(0x040F0007u, s);
    ((void (*)(u32, u32))0x10356413u)(0x20000u, 0u);
    for (i = 0u; i < 300u; ++i) {
        if ((((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x1B0Cu) & 0xFFu) == 1u) break;
        lp_sleep(10u);
    }
    return *(volatile u8 *)0xC18CA1D4u | (i << 8);
}

IMG_FN static void lp_put_dig(char *p, u32 v, u32 width)
{
    u32 d3 = 0u, d2 = 0u, d1 = 0u;
    while (v >= 1000u) { v -= 1000u; ++d3; }
    while (v >= 100u)  { v -= 100u;  ++d2; }
    while (v >= 10u)   { v -= 10u;   ++d1; }
    if (width == 4u) { p[0] = (char)('0' + d3); p[1] = (char)('0' + d2); p[2] = (char)('0' + d1); p[3] = (char)('0' + v); }
    else             { p[0] = (char)('0' + d2); p[1] = (char)('0' + d1); p[2] = (char)('0' + v); }
}

IMG_FN static u32 lp_put_dec(u8 *p, u32 n, u32 v)
{
    u8 d[10];
    u32 k = 0u;
    if (!v) { p[n++] = '0'; return n; }
    while (v && k < 10u) {
        u32 q = 0u;
        while (v >= 100000u) { v -= 100000u; q += 10000u; }
        while (v >= 10000u)  { v -= 10000u;  q += 1000u; }
        while (v >= 1000u)   { v -= 1000u;   q += 100u; }
        while (v >= 100u)    { v -= 100u;    q += 10u; }
        while (v >= 10u)     { v -= 10u;     q += 1u; }
        d[k++] = (u8)('0' + v);
        v = q;
    }
    while (k) p[n++] = d[--k];
    return n;
}

IMG_FN static u32 lp_dcim_prefix(char *p, u32 folder)
{
    u32 n = 0u;
    p[n++] = 'A'; p[n++] = ':'; p[n++] = '\\';
    p[n++] = 'D'; p[n++] = 'C'; p[n++] = 'I'; p[n++] = 'M'; p[n++] = '\\';
    lp_put_dig(p + n, folder, 3u); n += 3u;
    const volatile char *suf = (const volatile char *)LP_DCF_SUFFIX_ADDR;
    for (u32 i = 0u; i < 5u; ++i) {
        char ch = suf[i];
        p[n++] = (ch >= 0x20 && ch <= 0x7E) ? ch : (char)(i < 4u ? (0x5F5A434Eu >> (8u * i)) & 0xFFu : '5');
    }
    p[n++] = '\\';
    return n;
}

IMG_FN static void lp_dsc_path(char *p, u32 folder, u32 num, char e0, char e1, char e2)
{
    u32 n = lp_dcim_prefix(p, folder);
    p[n++] = 'D'; p[n++] = 'S'; p[n++] = 'C'; p[n++] = '_';
    lp_put_dig(p + n, num, 4u); n += 4u;
    p[n++] = '.'; p[n++] = e0; p[n++] = e1; p[n++] = e2;
    p[n] = 0;
}

IMG_FN static void lp_lvp_jpg_path(char *p, u32 folder, u32 num)
{
    u32 n = folder ? lp_dcim_prefix(p, folder) : 0u;
    if (!folder) { p[n++] = 'A'; p[n++] = ':'; p[n++] = '\\'; }
    p[n++] = 'L'; p[n++] = 'V'; p[n++] = 'P'; p[n++] = '_';
    lp_put_dig(p + n, num, 4u); n += 4u;
    p[n++] = '.'; p[n++] = 'J'; p[n++] = 'P'; p[n++] = 'G';
    p[n] = 0;
}

IMG_FN static u32 lp_fs_write_512(u32 handle, const u8 *src, u32 len)
{
    lp_dcache_clean(src, len);
    u32 done = 0u;
    while (done < len) {
        u32 n = len - done;
        if (n > LP_FS_CHUNK) n = LP_FS_CHUNK;
        u32 got = 0u;
        FW(write_fn, FW_WRITE)(handle, src + done, n, &got);
        if (got != n) return 0u;
        done += n;
    }
    return 1u;
}

IMG_FN static u32 lp_write_block(lp_t *p, u32 handle, const u8 *src, u32 len)
{
    if (!len) return 1u;
    if (!p->big_write) return lp_fs_write_512(handle, src, len);
    lp_dcache_clean(src, len);
    u32 got = 0u;
    FW(write_fn, FW_WRITE)(handle, src, len, &got);
    if (got == len) { p->write_flags |= 1u; return 1u; }
    p->big_write = 0u;
    p->write_flags |= 2u;
    if (got > len) return 0u;
    return lp_fs_write_512(handle, src + got, len - got);
}

IMG_FN static u32 lp_fread_at(u32 *f, u8 *dst, u32 off, u32 len, u32 *got_out)
{
    u32 out = 0u, got = 0u;
    lp_dcache_flush_inv(dst, len);
    if (((u32 (*)(u32 *, u32, u32, u32 *))(LP_FN_FSEEK | 1u))(f, off, 0u, &out) != 1u) return 0u;
    u32 r = ((u32 (*)(u32 *, u8 *, u32, u32 *))(LP_FN_FREAD | 1u))(f, dst, len, &got);
    lp_dcache_inv(dst, len);
    *got_out = got;
    return (r == FS_OPEN_OK) ? 1u : 0u;
}

IMG_FN static u32 lp_file_exists(u32 *f, const char *path)
{
    zero_words(f, 16u);
    FW(bind_fn, FW_BIND)(f, path);
    if ((u32)FW(open_fn, FW_OPEN)(f, 0u, 0u) != FS_OPEN_OK) return 0u;
    FW(close_fn, FW_CLOSE)(f);
    return 1u;
}

/* Verified Samsung S23 + Google Motion Photo XMP (Item:Length = mp4_len + 32, Item:Padding = 0) */
IMG_FN static u32 lp_build_xmp_app1(u8 *b, u32 mp4_len, u32 key_us)
{
    u32 n = 4u;
    /* "http://ns.adobe.com/xap/1.0/\0" */
    b[n++] = 'h'; b[n++] = 't'; b[n++] = 't'; b[n++] = 'p'; b[n++] = ':'; b[n++] = '/'; b[n++] = '/';
    b[n++] = 'n'; b[n++] = 's'; b[n++] = '.'; b[n++] = 'a'; b[n++] = 'd'; b[n++] = 'o'; b[n++] = 'b'; b[n++] = 'e';
    b[n++] = '.'; b[n++] = 'c'; b[n++] = 'o'; b[n++] = 'm'; b[n++] = '/'; b[n++] = 'x'; b[n++] = 'a'; b[n++] = 'p';
    b[n++] = '/'; b[n++] = '1'; b[n++] = '.'; b[n++] = '0'; b[n++] = '/'; b[n++] = 0u;

    /* "<x:xmpmeta xmlns:x='adobe:ns:meta/'><rdf:RDF xmlns:rdf='http://www.w3.org/1999/02/22-rdf-syntax-ns#'>" */
    b[n++] = '<'; b[n++] = 'x'; b[n++] = ':'; b[n++] = 'x'; b[n++] = 'm'; b[n++] = 'p'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 't'; b[n++] = 'a'; b[n++] = ' ';
    b[n++] = 'x'; b[n++] = 'm'; b[n++] = 'l'; b[n++] = 'n'; b[n++] = 's'; b[n++] = ':'; b[n++] = 'x'; b[n++] = '='; b[n++] = '\'';
    b[n++] = 'a'; b[n++] = 'd'; b[n++] = 'o'; b[n++] = 'b'; b[n++] = 'e'; b[n++] = ':'; b[n++] = 'n'; b[n++] = 's'; b[n++] = ':'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 't'; b[n++] = 'a'; b[n++] = '/'; b[n++] = '\''; b[n++] = '>';
    b[n++] = '<'; b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'R'; b[n++] = 'D'; b[n++] = 'F'; b[n++] = ' ';
    b[n++] = 'x'; b[n++] = 'm'; b[n++] = 'l'; b[n++] = 'n'; b[n++] = 's'; b[n++] = ':'; b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = '='; b[n++] = '\'';
    b[n++] = 'h'; b[n++] = 't'; b[n++] = 't'; b[n++] = 'p'; b[n++] = ':'; b[n++] = '/'; b[n++] = '/';
    b[n++] = 'w'; b[n++] = 'w'; b[n++] = 'w'; b[n++] = '.'; b[n++] = 'w'; b[n++] = '3'; b[n++] = '.'; b[n++] = 'o'; b[n++] = 'r'; b[n++] = 'g';
    b[n++] = '/'; b[n++] = '1'; b[n++] = '9'; b[n++] = '9'; b[n++] = '9'; b[n++] = '/'; b[n++] = '0'; b[n++] = '2'; b[n++] = '/'; b[n++] = '2'; b[n++] = '2';
    b[n++] = '-'; b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = '-'; b[n++] = 's'; b[n++] = 'y'; b[n++] = 'n'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 'x';
    b[n++] = '-'; b[n++] = 'n'; b[n++] = 's'; b[n++] = '#'; b[n++] = '\''; b[n++] = '>';

    /* "<rdf:Description rdf:about='' " */
    b[n++] = '<'; b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'D'; b[n++] = 'e'; b[n++] = 's'; b[n++] = 'c'; b[n++] = 'r'; b[n++] = 'i'; b[n++] = 'p'; b[n++] = 't'; b[n++] = 'i'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = ' ';
    b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'a'; b[n++] = 'b'; b[n++] = 'o'; b[n++] = 'u'; b[n++] = 't'; b[n++] = '='; b[n++] = '\''; b[n++] = '\''; b[n++] = ' ';

    /* Namespaces */
    b[n++] = 'x'; b[n++] = 'm'; b[n++] = 'l'; b[n++] = 'n'; b[n++] = 's'; b[n++] = ':'; b[n++] = 'G'; b[n++] = 'C'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 'a'; b[n++] = '='; b[n++] = '\'';
    b[n++] = 'h'; b[n++] = 't'; b[n++] = 't'; b[n++] = 'p'; b[n++] = ':'; b[n++] = '/'; b[n++] = '/'; b[n++] = 'n'; b[n++] = 's'; b[n++] = '.'; b[n++] = 'g'; b[n++] = 'o'; b[n++] = 'o'; b[n++] = 'g'; b[n++] = 'l'; b[n++] = 'e'; b[n++] = '.'; b[n++] = 'c'; b[n++] = 'o'; b[n++] = 'm';
    b[n++] = '/'; b[n++] = 'p'; b[n++] = 'h'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'o'; b[n++] = 's'; b[n++] = '/'; b[n++] = '1'; b[n++] = '.'; b[n++] = '0'; b[n++] = '/'; b[n++] = 'c'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 'a'; b[n++] = '/'; b[n++] = '\''; b[n++] = ' ';

    b[n++] = 'x'; b[n++] = 'm'; b[n++] = 'l'; b[n++] = 'n'; b[n++] = 's'; b[n++] = ':'; b[n++] = 'O'; b[n++] = 'p'; b[n++] = 'C'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 'a'; b[n++] = '='; b[n++] = '\'';
    b[n++] = 'h'; b[n++] = 't'; b[n++] = 't'; b[n++] = 'p'; b[n++] = ':'; b[n++] = '/'; b[n++] = '/'; b[n++] = 'n'; b[n++] = 's'; b[n++] = '.'; b[n++] = 'o'; b[n++] = 'p'; b[n++] = 'l'; b[n++] = 'u'; b[n++] = 's'; b[n++] = '.'; b[n++] = 'c'; b[n++] = 'o'; b[n++] = 'm';
    b[n++] = '/'; b[n++] = 'p'; b[n++] = 'h'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'o'; b[n++] = 's'; b[n++] = '/'; b[n++] = '1'; b[n++] = '.'; b[n++] = '0'; b[n++] = '/'; b[n++] = 'c'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 'a'; b[n++] = '/'; b[n++] = '\''; b[n++] = ' ';

    b[n++] = 'x'; b[n++] = 'm'; b[n++] = 'l'; b[n++] = 'n'; b[n++] = 's'; b[n++] = ':'; b[n++] = 'C'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 'i'; b[n++] = 'n'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = '='; b[n++] = '\'';
    b[n++] = 'h'; b[n++] = 't'; b[n++] = 't'; b[n++] = 'p'; b[n++] = ':'; b[n++] = '/'; b[n++] = '/'; b[n++] = 'n'; b[n++] = 's'; b[n++] = '.'; b[n++] = 'g'; b[n++] = 'o'; b[n++] = 'o'; b[n++] = 'g'; b[n++] = 'l'; b[n++] = 'e'; b[n++] = '.'; b[n++] = 'c'; b[n++] = 'o'; b[n++] = 'm';
    b[n++] = '/'; b[n++] = 'p'; b[n++] = 'h'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'o'; b[n++] = 's'; b[n++] = '/'; b[n++] = '1'; b[n++] = '.'; b[n++] = '0'; b[n++] = '/'; b[n++] = 'c'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 'i'; b[n++] = 'n'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = '/'; b[n++] = '\''; b[n++] = ' ';

    b[n++] = 'x'; b[n++] = 'm'; b[n++] = 'l'; b[n++] = 'n'; b[n++] = 's'; b[n++] = ':'; b[n++] = 'I'; b[n++] = 't'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = '='; b[n++] = '\'';
    b[n++] = 'h'; b[n++] = 't'; b[n++] = 't'; b[n++] = 'p'; b[n++] = ':'; b[n++] = '/'; b[n++] = '/'; b[n++] = 'n'; b[n++] = 's'; b[n++] = '.'; b[n++] = 'g'; b[n++] = 'o'; b[n++] = 'o'; b[n++] = 'g'; b[n++] = 'l'; b[n++] = 'e'; b[n++] = '.'; b[n++] = 'c'; b[n++] = 'o'; b[n++] = 'm';
    b[n++] = '/'; b[n++] = 'p'; b[n++] = 'h'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'o'; b[n++] = 's'; b[n++] = '/'; b[n++] = '1'; b[n++] = '.'; b[n++] = '0'; b[n++] = '/'; b[n++] = 'c'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 'i'; b[n++] = 'n'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = '/';
    b[n++] = 'i'; b[n++] = 't'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = '/'; b[n++] = '\''; b[n++] = ' ';

    /* GCamera v2 + OpCamera v2 (verified OPPO ColorOS + Samsung S23 + Xiaohongshu!) */
    b[n++] = 'G'; b[n++] = 'C'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 'a'; b[n++] = ':';
    b[n++] = 'M'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'i'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 'P'; b[n++] = 'h'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'o'; b[n++] = '='; b[n++] = '\''; b[n++] = '1'; b[n++] = '\''; b[n++] = ' ';

    b[n++] = 'G'; b[n++] = 'C'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 'a'; b[n++] = ':';
    b[n++] = 'M'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'i'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 'P'; b[n++] = 'h'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'o'; b[n++] = 'V'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 's'; b[n++] = 'i'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = '='; b[n++] = '\''; b[n++] = '1'; b[n++] = '\''; b[n++] = ' ';

    b[n++] = 'G'; b[n++] = 'C'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 'a'; b[n++] = ':';
    b[n++] = 'M'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'i'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 'P'; b[n++] = 'h'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'o';
    b[n++] = 'P'; b[n++] = 'r'; b[n++] = 'e'; b[n++] = 's'; b[n++] = 'e'; b[n++] = 'n'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 't'; b[n++] = 'i'; b[n++] = 'o'; b[n++] = 'n';
    b[n++] = 'T'; b[n++] = 'i'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 's'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'p'; b[n++] = 'U'; b[n++] = 's'; b[n++] = '='; b[n++] = '\'';
    n = lp_put_dec(b, n, key_us); b[n++] = '\''; b[n++] = ' ';

    b[n++] = 'O'; b[n++] = 'p'; b[n++] = 'C'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 'a'; b[n++] = ':';
    b[n++] = 'M'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'i'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 'P'; b[n++] = 'h'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'o';
    b[n++] = 'P'; b[n++] = 'r'; b[n++] = 'i'; b[n++] = 'm'; b[n++] = 'a'; b[n++] = 'r'; b[n++] = 'y';
    b[n++] = 'P'; b[n++] = 'r'; b[n++] = 'e'; b[n++] = 's'; b[n++] = 'e'; b[n++] = 'n'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 't'; b[n++] = 'i'; b[n++] = 'o'; b[n++] = 'n';
    b[n++] = 'T'; b[n++] = 'i'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 's'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'p'; b[n++] = 'U'; b[n++] = 's'; b[n++] = '='; b[n++] = '\'';
    n = lp_put_dec(b, n, key_us); b[n++] = '\''; b[n++] = ' ';

    b[n++] = 'O'; b[n++] = 'p'; b[n++] = 'C'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 'a'; b[n++] = ':';
    b[n++] = 'M'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'i'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 'P'; b[n++] = 'h'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'o';
    b[n++] = 'O'; b[n++] = 'w'; b[n++] = 'n'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = '='; b[n++] = '\'';
    b[n++] = 'o'; b[n++] = 'p'; b[n++] = 'l'; b[n++] = 'u'; b[n++] = 's'; b[n++] = '\''; b[n++] = ' ';

    b[n++] = 'O'; b[n++] = 'p'; b[n++] = 'C'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 'a'; b[n++] = ':';
    b[n++] = 'O'; b[n++] = 'L'; b[n++] = 'i'; b[n++] = 'v'; b[n++] = 'e'; b[n++] = 'P'; b[n++] = 'h'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'o';
    b[n++] = 'V'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 's'; b[n++] = 'i'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = '='; b[n++] = '\''; b[n++] = '2'; b[n++] = '\''; b[n++] = ' ';

    b[n++] = 'O'; b[n++] = 'p'; b[n++] = 'C'; b[n++] = 'a'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 'a'; b[n++] = ':';
    b[n++] = 'V'; b[n++] = 'i'; b[n++] = 'd'; b[n++] = 'e'; b[n++] = 'o'; b[n++] = 'L'; b[n++] = 'e'; b[n++] = 'n'; b[n++] = 'g'; b[n++] = 't'; b[n++] = 'h'; b[n++] = '='; b[n++] = '\'';
    n = lp_put_dec(b, n, mp4_len); b[n++] = '\''; b[n++] = '>';

    /* Container:Directory (exact S23 convention: Primary Padding=24, MotionPhoto Length=mp4_len+32, Padding=0) */
    b[n++] = '<'; b[n++] = 'C'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 'i'; b[n++] = 'n'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = ':';
    b[n++] = 'D'; b[n++] = 'i'; b[n++] = 'r'; b[n++] = 'e'; b[n++] = 'c'; b[n++] = 't'; b[n++] = 'o'; b[n++] = 'r'; b[n++] = 'y'; b[n++] = '>';
    b[n++] = '<'; b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'S'; b[n++] = 'e'; b[n++] = 'q'; b[n++] = '>';

    b[n++] = '<'; b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'l'; b[n++] = 'i'; b[n++] = ' ';
    b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'p'; b[n++] = 'a'; b[n++] = 'r'; b[n++] = 's'; b[n++] = 'e'; b[n++] = 'T'; b[n++] = 'y'; b[n++] = 'p'; b[n++] = 'e'; b[n++] = '='; b[n++] = '\''; b[n++] = 'R'; b[n++] = 'e'; b[n++] = 's'; b[n++] = 'o'; b[n++] = 'u'; b[n++] = 'r'; b[n++] = 'c'; b[n++] = 'e'; b[n++] = '\''; b[n++] = '>';
    b[n++] = '<'; b[n++] = 'C'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 'i'; b[n++] = 'n'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = ':'; b[n++] = 'I'; b[n++] = 't'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = ' ';
    b[n++] = 'I'; b[n++] = 't'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = ':'; b[n++] = 'S'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = 'a'; b[n++] = 'n'; b[n++] = 't'; b[n++] = 'i'; b[n++] = 'c'; b[n++] = '='; b[n++] = '\''; b[n++] = 'P'; b[n++] = 'r'; b[n++] = 'i'; b[n++] = 'm'; b[n++] = 'a'; b[n++] = 'r'; b[n++] = 'y'; b[n++] = '\''; b[n++] = ' ';
    b[n++] = 'I'; b[n++] = 't'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = ':'; b[n++] = 'M'; b[n++] = 'i'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = '='; b[n++] = '\''; b[n++] = 'i'; b[n++] = 'm'; b[n++] = 'a'; b[n++] = 'g'; b[n++] = 'e'; b[n++] = '/'; b[n++] = 'j'; b[n++] = 'p'; b[n++] = 'e'; b[n++] = 'g'; b[n++] = '\''; b[n++] = ' ';
    b[n++] = 'I'; b[n++] = 't'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = ':'; b[n++] = 'P'; b[n++] = 'a'; b[n++] = 'd'; b[n++] = 'd'; b[n++] = 'i'; b[n++] = 'n'; b[n++] = 'g'; b[n++] = '='; b[n++] = '\''; b[n++] = '2'; b[n++] = '4'; b[n++] = '\''; b[n++] = '/'; b[n++] = '>';
    b[n++] = '<'; b[n++] = '/'; b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'l'; b[n++] = 'i'; b[n++] = '>';

    b[n++] = '<'; b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'l'; b[n++] = 'i'; b[n++] = ' ';
    b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'p'; b[n++] = 'a'; b[n++] = 'r'; b[n++] = 's'; b[n++] = 'e'; b[n++] = 'T'; b[n++] = 'y'; b[n++] = 'p'; b[n++] = 'e'; b[n++] = '='; b[n++] = '\''; b[n++] = 'R'; b[n++] = 'e'; b[n++] = 's'; b[n++] = 'o'; b[n++] = 'u'; b[n++] = 'r'; b[n++] = 'c'; b[n++] = 'e'; b[n++] = '\''; b[n++] = '>';
    b[n++] = '<'; b[n++] = 'C'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 'i'; b[n++] = 'n'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = ':'; b[n++] = 'I'; b[n++] = 't'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = ' ';
    b[n++] = 'I'; b[n++] = 't'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = ':'; b[n++] = 'S'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = 'a'; b[n++] = 'n'; b[n++] = 't'; b[n++] = 'i'; b[n++] = 'c'; b[n++] = '='; b[n++] = '\''; b[n++] = 'M'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'i'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 'P'; b[n++] = 'h'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 'o'; b[n++] = '\''; b[n++] = ' ';
    b[n++] = 'I'; b[n++] = 't'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = ':'; b[n++] = 'M'; b[n++] = 'i'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = '='; b[n++] = '\''; b[n++] = 'v'; b[n++] = 'i'; b[n++] = 'd'; b[n++] = 'e'; b[n++] = 'o'; b[n++] = '/'; b[n++] = 'm'; b[n++] = 'p'; b[n++] = '4'; b[n++] = '\''; b[n++] = ' ';
    b[n++] = 'I'; b[n++] = 't'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = ':'; b[n++] = 'L'; b[n++] = 'e'; b[n++] = 'n'; b[n++] = 'g'; b[n++] = 't'; b[n++] = 'h'; b[n++] = '='; b[n++] = '\'';
    n = lp_put_dec(b, n, mp4_len + 32u); b[n++] = '\''; b[n++] = ' ';
    b[n++] = 'I'; b[n++] = 't'; b[n++] = 'e'; b[n++] = 'm'; b[n++] = ':'; b[n++] = 'P'; b[n++] = 'a'; b[n++] = 'd'; b[n++] = 'd'; b[n++] = 'i'; b[n++] = 'n'; b[n++] = 'g'; b[n++] = '='; b[n++] = '\''; b[n++] = '0'; b[n++] = '\''; b[n++] = '/'; b[n++] = '>';
    b[n++] = '<'; b[n++] = '/'; b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'l'; b[n++] = 'i'; b[n++] = '>';

    b[n++] = '<'; b[n++] = '/'; b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'S'; b[n++] = 'e'; b[n++] = 'q'; b[n++] = '>';
    b[n++] = '<'; b[n++] = '/'; b[n++] = 'C'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 'i'; b[n++] = 'n'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = ':'; b[n++] = 'D'; b[n++] = 'i'; b[n++] = 'r'; b[n++] = 'e'; b[n++] = 'c'; b[n++] = 't'; b[n++] = 'o'; b[n++] = 'r'; b[n++] = 'y'; b[n++] = '>';
    b[n++] = '<'; b[n++] = '/'; b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'D'; b[n++] = 'e'; b[n++] = 's'; b[n++] = 'c'; b[n++] = 'r'; b[n++] = 'i'; b[n++] = 'p'; b[n++] = 't'; b[n++] = 'i'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = '>';
    b[n++] = '<'; b[n++] = '/'; b[n++] = 'r'; b[n++] = 'd'; b[n++] = 'f'; b[n++] = ':'; b[n++] = 'R'; b[n++] = 'D'; b[n++] = 'F'; b[n++] = '>';
    b[n++] = '<'; b[n++] = '/'; b[n++] = 'x'; b[n++] = ':'; b[n++] = 'x'; b[n++] = 'm'; b[n++] = 'p'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 't'; b[n++] = 'a'; b[n++] = '>';

    b[0] = 0xFFu;
    b[1] = 0xE1u;
    lp_be16(b + 2u, n - 2u);
    return n;
}

IMG_FN static void lp_build_sef_pre(u8 pre[24])
{
    lp_le16(pre + 0u, 0u);
    lp_le16(pre + 2u, 0x0A30u);
    lp_le32(pre + 4u, 16u);
    pre[8]  = 'M'; pre[9]  = 'o'; pre[10] = 't'; pre[11] = 'i';
    pre[12] = 'o'; pre[13] = 'n'; pre[14] = 'P'; pre[15] = 'h';
    pre[16] = 'o'; pre[17] = 't'; pre[18] = 'o'; pre[19] = '_';
    pre[20] = 'D'; pre[21] = 'a'; pre[22] = 't'; pre[23] = 'a';
}

IMG_FN static void lp_build_sef_suf(u8 suf[32], u32 mp4_len)
{
    u32 dlen = 24u + mp4_len;
    suf[0] = 'S'; suf[1] = 'E'; suf[2] = 'F'; suf[3] = 'H';
    lp_le32(suf +  4u, 107u);
    lp_le32(suf +  8u, 1u);
    lp_le16(suf + 12u, 0u);
    lp_le16(suf + 14u, 0x0A30u);
    lp_le32(suf + 16u, dlen);
    lp_le32(suf + 20u, dlen);
    lp_le32(suf + 24u, 24u);
    suf[28] = 'S'; suf[29] = 'E'; suf[30] = 'F'; suf[31] = 'T';
}

/* Zero-reencode streaming merge: DSC_<photo_num>.JPG + (optional chunk-trimmed) DSC_<mov_num>.MP4 -> LVP_<photo_num>.JPG
 * S20: Universal OPPO ColorOS + Samsung S23 + Xiaohongshu format (XMP @ 0x0002, EXIF oplus_8388608, clean EOI, SEF) */
IMG_FN static u32 lp_merge_jpg_mp4(cm_t *c, lp_t *p, u32 folder, u32 photo_num, u32 mov_num,
                                   u32 do_trim, u32 shot_rel_ms, u32 want_chunks, u32 pre_chunks)
{
    u32 t0 = *(const volatile u32 *)CM_MS_CLOCK;
    (void)c;
    p->big_write = 1u; /* Reset fast-write on every shot */

    /* Allocate ONE 256 KB buffer (+ 128 B guard for 64-byte cache-line isolation) BEFORE opening any file! */
    u8 *io_raw = (u8 *)FW(alloc_fn, FW_ALLOC)(LP_IO_CHUNK + 128u, 0);
    if (!io_raw) return 0xE1u;
    u8 *io = (u8 *)(((u32)io_raw + 63u) & ~63u);

    char jpg_path[48], mp4_path[48], out_path[48];
    lp_dsc_path(jpg_path, folder, photo_num, 'J', 'P', 'G');
    lp_dsc_path(mp4_path, folder, mov_num,   'M', 'P', '4');

    /* Open JPG */
    zero_words(p->f_jpg, 16u);
    FW(bind_fn, FW_BIND)(p->f_jpg, jpg_path);
    if ((u32)FW(open_fn, FW_OPEN)(p->f_jpg, 0u, 0u) != FS_OPEN_OK) {
        FW(free_fn, FW_FREE)(io_raw);
        return 0xE2u;
    }

    /* Open MP4 (retry up to 4s in case camera movie writer is still finalizing/closing handle!) */
    u32 mp4_opened = 0u;
    for (u32 tr = 0u; tr < 20u; ++tr) {
        lp_dsc_path(mp4_path, folder, mov_num, 'M', 'P', '4');
        zero_words(p->f_mp4, 16u);
        FW(bind_fn, FW_BIND)(p->f_mp4, mp4_path);
        if ((u32)FW(open_fn, FW_OPEN)(p->f_mp4, 0u, 0u) == FS_OPEN_OK) { mp4_opened = 1u; break; }
        lp_dsc_path(mp4_path, folder, mov_num, 'M', 'O', 'V');
        zero_words(p->f_mp4, 16u);
        FW(bind_fn, FW_BIND)(p->f_mp4, mp4_path);
        if ((u32)FW(open_fn, FW_OPEN)(p->f_mp4, 0u, 0u) == FS_OPEN_OK) { mp4_opened = 1u; break; }
        lp_sleep(200u);
    }
    if (!mp4_opened) {
        FW(close_fn, FW_CLOSE)(p->f_jpg);
        FW(free_fn, FW_FREE)(io_raw);
        return 0xE3u;
    }

    /* Instant MP4 file size via FSEEK(SEEK_END); fallback to 256 KB scan only if unsupported */
    u32 mp4_len = 0u;
    if (((u32 (*)(u32 *, u32, u32, u32 *))(LP_FN_FSEEK | 1u))(p->f_mp4, 0u, 2u, &mp4_len) != 1u || mp4_len < 1024u) {
        mp4_len = 0u;
        for (;;) {
            u32 rgot = 0u;
            if (!lp_fread_at(p->f_mp4, io, mp4_len, LP_IO_CHUNK, &rgot)) { mp4_len = 0u; break; }
            mp4_len += rgot;
            if (rgot < LP_IO_CHUNK) break;
        }
    }
    p->last_mp4_bytes = mp4_len;
    if (mp4_len < 1024u) {
        FW(close_fn, FW_CLOSE)(p->f_mp4);
        FW(close_fn, FW_CLOSE)(p->f_jpg);
        FW(free_fn, FW_FREE)(io_raw);
        return 0xE4u;
    }

    /* S20: Optional zero-reencode 0.5s-GOP chunk trim for Movie-mode Pre+Post Live Photo */
    lp_trim_t trim;
    trim.ok = 0u;
    u8 *moov_buf = 0;
    u8 ftyp_save[64];
    u32 out_mp4_len = mp4_len;
    u32 key_us = 0u;
    if (do_trim) {
        moov_buf = (u8 *)FW(alloc_fn, FW_ALLOC)(24576u, 0);
        if (moov_buf) {
            u32 hgot = 0u;
            u32 hreq = mp4_len < 32768u ? mp4_len : 32768u;
            if (lp_fread_at(p->f_mp4, io, 0u, hreq, &hgot) && hgot >= 512u) {
                lp_trim_plan(io, hgot, mp4_len, shot_rel_ms, want_chunks, pre_chunks, moov_buf, 24576u, &trim);
                if (trim.ok && trim.ftyp_sz <= 64u) {
                    lp_memcpy(ftyp_save, io, trim.ftyp_sz);
                    out_mp4_len = trim.out_mp4_len;
                    key_us = trim.pts_us;
                    p->last_mp4_bytes = out_mp4_len;
                }
            }
        }
    }

    /* Find non-existent LVP_<photo_num>.JPG in same DCIM folder */
    u32 fnum = photo_num, found = 0u;
    for (u32 tries = 0u; tries < 200u; ++tries) {
        u32 cand = fnum + tries;
        if (cand > 9999u) cand -= 9999u;
        lp_lvp_jpg_path(out_path, folder, cand);
        out_path[0] = jpg_path[0];   /* S79: LVP on the card that holds the JPG */
        if (!lp_file_exists(p->f_out, out_path)) { fnum = cand; found = 1u; break; }
    }
    if (!found) {
        if (moov_buf) FW(free_fn, FW_FREE)(moov_buf);
        FW(close_fn, FW_CLOSE)(p->f_mp4);
        FW(close_fn, FW_CLOSE)(p->f_jpg);
        FW(free_fn, FW_FREE)(io_raw);
        return 0xE5u;
    }

    zero_words(p->f_out, 16u);
    FW(bind_fn, FW_BIND)(p->f_out, out_path);
    if ((u32)FW(open_fn, FW_OPEN)(p->f_out, 0x301u, 0u) != FS_OPEN_OK) {
        if (moov_buf) FW(free_fn, FW_FREE)(moov_buf);
        FW(close_fn, FW_CLOSE)(p->f_mp4);
        FW(close_fn, FW_CLOSE)(p->f_jpg);
        FW(free_fn, FW_FREE)(io_raw);
        return 0xE6u;
    }
    u32 h_out = p->f_out[2];

    /* S20: Write SOI + Universal OPPO/Samsung/Google XMP FIRST (@ 0x0002, before Nikon's 65KB EXIF!) */
    u32 xmp_len = lp_build_xmp_app1(p->xmp_buf, out_mp4_len, key_us);
    u8 soi[2]; soi[0] = 0xFFu; soi[1] = 0xD8u;
    u32 ok = lp_write_block(p, h_out, soi, 2u);
    if (ok) ok = lp_write_block(p, h_out, p->xmp_buf, xmp_len);

    u32 off = 2u, exif_ori = 1u;
    for (u32 segs = 0u; ok && segs < 32u; ++segs) {
        u32 got = 0u;
        if (!lp_fread_at(p->f_jpg, io, off, 40u, &got) || got < 4u) break;
        if (io[0] != 0xFFu) break;
        u8 m = io[1];
        if (m == 0xDAu) break;
        u32 seg_len = 2u + (((u32)io[2] << 8) | (u32)io[3]);
        u32 is_xmp = (m == 0xE1u && got >= 32u && io[4] == 'h' && io[5] == 't' && io[6] == 't' && io[7] == 'p' &&
                      io[14] == 'a' && io[15] == 'd' && io[16] == 'o' && io[17] == 'b');
        u32 is_mpf = (m == 0xE2u && got >= 8u && io[4] == 'M' && io[5] == 'P' && io[6] == 'F' && io[7] == 0u);
        u32 is_exif = (m == 0xE1u && got >= 10u && io[4] == 'E' && io[5] == 'x' && io[6] == 'i' && io[7] == 'f');
        if (is_xmp || is_mpf) { off += seg_len; continue; }

        u32 rem = seg_len, first_blk = 1u;
        while (ok && rem > 0u) {
            u32 chunk = rem > LP_IO_CHUNK ? LP_IO_CHUNK : rem;
            u32 rgot = 0u;
            if (!lp_fread_at(p->f_jpg, io, off, chunk, &rgot) || rgot != chunk) { ok = 0u; break; }
            if (is_exif && first_blk) {
                exif_ori = lp_parse_exif_ori(io, chunk);
                lp_patch_exif_oplus(io, chunk); /* In-place UserComment = oplus_8388608 */
                first_blk = 0u;
            }
            if (!lp_write_block(p, h_out, io, chunk)) { ok = 0u; break; }
            off += chunk; rem -= chunk;
        }
    }

    /* Stream main JPEG scan and stop cleanly at main EOI (FF D9), stripping Nikon's ~943KB trailing MPF preview! */
    u32 prev_ff = 0u, hit_eoi = 0u;
    while (ok && !hit_eoi) {
        u32 rgot = 0u;
        if (!lp_fread_at(p->f_jpg, io, off, LP_IO_CHUNK, &rgot)) { ok = 0u; break; }
        if (rgot == 0u) break;
        u32 wlen = rgot;
        for (u32 i = 0u; i < rgot; ++i) {
            u8 b = io[i];
            if (prev_ff && b == 0xD9u) { wlen = i + 1u; hit_eoi = 1u; break; }
            prev_ff = (b == 0xFFu) ? 1u : 0u;
        }
        if (!lp_write_block(p, h_out, io, wlen)) { ok = 0u; break; }
        off += rgot;
        p->toast_prog = 2u + ((off >> 20) > 8u ? 8u : (off >> 20));
        if (rgot < LP_IO_CHUNK) break;
    }

    /* Append Samsung SEF prefix (24 B) + (trimmed OR full) hardware MP4 + SEFH..SEFT (32 B) */
    if (ok) {
        u8 sef_pre[24], sef_suf[32];
        lp_build_sef_pre(sef_pre);
        lp_build_sef_suf(sef_suf, out_mp4_len);
        ok = lp_write_block(p, h_out, sef_pre, 24u);

        if (ok && trim.ok && moov_buf) {
            lp_patch_mp4_ori(moov_buf, trim.moov_out_sz, exif_ori);
            u8 mhdr[8];
            lp_be32(mhdr + 0u, 8u + (trim.slice_end - trim.slice_start));
            lp_be32(mhdr + 4u, lp_fourcc('m','d','a','t'));
            if (ok) ok = lp_write_block(p, h_out, ftyp_save, trim.ftyp_sz);
            if (ok) ok = lp_write_block(p, h_out, moov_buf, trim.moov_out_sz);
            if (ok) ok = lp_write_block(p, h_out, mhdr, 8u);
            u32 moff = trim.slice_start;
            while (ok && moff < trim.slice_end) {
                u32 chunk = (trim.slice_end - moff) > LP_IO_CHUNK ? LP_IO_CHUNK : (trim.slice_end - moff);
                u32 rgot = 0u;
                if (!lp_fread_at(p->f_mp4, io, moff, chunk, &rgot) || rgot != chunk) { ok = 0u; break; }
                if (!lp_write_block(p, h_out, io, chunk)) { ok = 0u; break; }
                moff += chunk;
                p->toast_prog = 10u + (((moff - trim.slice_start) >> 20) > 5u ? 5u : ((moff - trim.slice_start) >> 20));
            }
        } else if (ok) {
            u32 moff = 0u;
            while (ok && moff < mp4_len) {
                u32 chunk = (mp4_len - moff) > LP_IO_CHUNK ? LP_IO_CHUNK : (mp4_len - moff);
                u32 rgot = 0u;
                if (!lp_fread_at(p->f_mp4, io, moff, chunk, &rgot) || rgot != chunk) { ok = 0u; break; }
                if (moff == 0u) lp_patch_mp4_ori(io, chunk, exif_ori);
                if (!lp_write_block(p, h_out, io, chunk)) { ok = 0u; break; }
                moff += chunk;
                p->toast_prog = 10u + ((moff >> 20) > 5u ? 5u : (moff >> 20));
            }
        }
        if (ok) ok = lp_write_block(p, h_out, sef_suf, 32u);
    }

    if (moov_buf) FW(free_fn, FW_FREE)(moov_buf);
    FW(close_fn, FW_CLOSE)(p->f_out);
    FW(close_fn, FW_CLOSE)(p->f_mp4);
    FW(close_fn, FW_CLOSE)(p->f_jpg);
    FW(free_fn, FW_FREE)(io_raw);

    p->last_merge_ms = *(const volatile u32 *)CM_MS_CLOCK - t0;
    return ok ? 0u : 0xE7u;
}

/* Main S14 trigger handler (runs on CPU0 burst_task after a normal 24MP shutter release) */
IMG_FN static void lp_run_after_photo(cm_t *c, lp_t *p, bt_t *bt)
{
    u32 t0 = *(const volatile u32 *)CM_MS_CLOCK;
    u32 prev_num = *(const volatile u16 *)LP_DCF_LASTNUM_ADDR;

    /* 1. Wait for 24MP DSC_xxxx.JPG to finish flushing (up to 2.5s) + 300ms settle */
    while (*(const volatile u16 *)LP_DCF_LASTNUM_ADDR == (u16)prev_num &&
           *(const volatile u32 *)CM_MS_CLOCK - t0 < 2500u) {
        lp_sleep(50u);
    }
    lp_sleep(300u);

    u32 folder    = *(const volatile u16 *)LP_DCF_FOLDER_ADDR;
    u32 photo_num = *(const volatile u16 *)LP_DCF_LASTNUM_ADDR;
    p->last_photo_num = photo_num;

    /* Save initial ownership & read-only state (never hijack active external PC session!) */
    u32 orig_pc   = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x2400u) & 0xFFu;
    u8  orig_d1a6 = (u8)(((u32 (*)(void))(LP_FN_D1A6_GET | 1u))() & 0xFFu);
    u32 o168c     = *(const volatile u32 *)LP_RAM_168C_ADDR & 0xFFu;
    u32 okey4     = *(const volatile u32 *)LP_RAM_KEY4_ADDR & 0xFFu;
    u32 olvm      = ((u32 (*)(void))(LP_FN_LV_MODE_GET | 1u))() & 0xFFu;
    p->diag_168c_pack = o168c;
    p->diag_key4_pack = okey4;
    p->diag_lv_pack   = olvm;
    p->last_pc1_rc = 0u; p->last_d1a6_rc = 0u; p->last_e25_rc = 0u;
    p->last_lv_prep_rc = 0xFFu; p->last_lv_start_rc = 0xFFu;
    p->last_prechk = 0u; p->last_start_rc = 0xFFu; p->last_end_rc = 0xFFu;

    if (orig_pc != 0u) {
        p->err_code = 0x10u; /* External PC session already active; do not hijack */
        p->last_total_ms = *(const volatile u32 *)CM_MS_CLOCK - t0;
        p->seen_rel_seq = bt->lp_rel_seq;
        return;
    }

    /* 2. Auto-force 1080p 30p Normal MP4 + sync Photo -> Movie exposure (saving all original Movie settings!) */
    u32 t_sw0 = *(const volatile u32 *)CM_MS_CLOCK;
    u32 lv_started = 0u;
    u32 err = 0u;
    u8  one = 1u;

    u32 orig_c01 = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0C01u) & 0xFFu;
    u32 orig_c02 = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0C02u) & 0xFFu;
    u32 orig_c03 = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0C03u) & 0xFFu;
    u32 orig_c04 = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0C04u) & 0xFFu;
    u32 orig_c05 = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0C05u) & 0xFFu;
    u32 mov_changed = (orig_c01 != 1u || orig_c02 != 4u || orig_c03 != 0u ||
                       orig_c04 != 0u || orig_c05 != 1u);

    /* Read Photo exposure & backup Movie exposure (ExpComp, Shutter, Aperture, AutoISO, ISO) */
    u32 ph_204 = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0204u); /* Photo ExpComp */
    u32 ph_205 = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0205u); /* Photo Shutter */
    u32 ph_206 = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0206u); /* Photo Aperture */
    u32 ph_508 = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0508u); /* Photo Auto ISO */
    u32 ph_208 = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0208u); /* Photo ISO */

    u32 om_20b = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x020Bu); /* Movie ExpComp */
    u32 om_20c = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x020Cu); /* Movie Shutter */
    u32 om_20d = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x020Du); /* Movie Aperture */
    u32 om_c07 = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0C07u); /* Movie Auto ISO */
    u32 om_c08 = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0C08u); /* Movie ISO */
    u32 exp_mask = 0u;

    p->black_started = *(const volatile u32 *)CM_MS_CLOCK;
    p->black_trace[4] += 1u;
    __atomic_store_n(&p->in_rec_ui, 1u, __ATOMIC_RELEASE);
    p->last_pc1_rc = lp_pc_mode(1u);
    lp_sleep(150u);

    if (mov_changed) {
        u32 mk[3], mv[3];
        mk[0] = 0x0C01u; mk[1] = 0x0C02u; mk[2] = 0x0C03u;
        mv[0] = 1u;      mv[1] = 4u;      mv[2] = 0u;      /* 1920x1080 30p */
        ((u32 (*)(const u32 *, const u32 *, u32))(LP_FN_SET_MULTI | 1u))(mk, mv, 3u);
        ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0C04u, 0u); /* 0 = Normal quality (14 Mbps, ~5 MB/3s) */
        ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0C05u, 1u); /* 1 = MP4 file type */
    }
    /* Sync Photo exposure -> Movie exposure (each validated by native 0x10380842) */
    if (ph_204 != om_20b && ((u32 (*)(u32, u32))(LP_FN_SET_VALID | 1u))(0x020Bu, ph_204) == 0x2001u) {
        ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x020Bu, ph_204); exp_mask |= 1u;
    }
    if (ph_205 != om_20c && ((u32 (*)(u32, u32))(LP_FN_SET_VALID | 1u))(0x020Cu, ph_205) == 0x2001u) {
        ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x020Cu, ph_205); exp_mask |= 2u;
    }
    if (ph_206 != om_20d && ((u32 (*)(u32, u32))(LP_FN_SET_VALID | 1u))(0x020Du, ph_206) == 0x2001u) {
        ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x020Du, ph_206); exp_mask |= 4u;
    }
    if (ph_508 != om_c07 && ((u32 (*)(u32, u32))(LP_FN_SET_VALID | 1u))(0x0C07u, ph_508) == 0x2001u) {
        ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0C07u, ph_508); exp_mask |= 8u;
    }
    if (ph_208 != om_c08 && ((u32 (*)(u32, u32))(LP_FN_SET_VALID | 1u))(0x0C08u, ph_208) == 0x2001u) {
        ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0C08u, ph_208); exp_mask |= 16u;
    }
    if (mov_changed || exp_mask) lp_sleep(100u);

    p->last_d1a6_rc = ((u32 (*)(const u8 *))(LP_FN_D1A6_SET | 1u))(&one);
    lp_sleep(150u);

    /* Snapshot state right after D1A6 (before 0x9201) */
    p->diag_168c_pack |= (*(const volatile u32 *)LP_RAM_168C_ADDR & 0xFFu) << 8;
    p->diag_key4_pack |= (*(const volatile u32 *)LP_RAM_KEY4_ADDR & 0xFFu) << 8;
    p->diag_lv_pack   |= (((u32 (*)(void))(LP_FN_LV_MODE_GET | 1u))() & 0xFFu) << 8;

    /* Exact native 0x9201 StartLiveView (0x10330F7C): REC_PREP -> 040F0025 -> LV_PREP -> LV_START -> LV_FLAG -> REC_POST */
    u32 rp = ((u32 (*)(u32))(LP_FN_REC_PREP | 1u))(1u);
    if (!rp) {
        err = 0x14u; /* REC_PREP(1) rejected (busy) */
    } else {
        u32 e25 = ((u32 (*)(u32))(LP_FN_EVT_WAIT | 1u))(0x040F0025u);
        p->last_e25_rc = e25;
        if (e25 != 0u) {
            ((u32 (*)(u32))(LP_FN_EVT_WAIT | 1u))(0x040F0026u);
            err = 0x15u; /* 040F0025 StartLiveView event failed/timed out */
        } else {
            u32 lp_rc = ((u32 (*)(u32))(LP_FN_LV_PREP | 1u))(0u);
            p->last_lv_prep_rc = lp_rc;
            if (lp_rc == 0u) {
                u32 lv_arg = *(const volatile u32 *)LP_LV_ARG_ADDR;
                u32 ls_rc = ((u32 (*)(u32))(LP_FN_LV_START | 1u))(lv_arg);
                p->last_lv_start_rc = ls_rc;
                if (ls_rc == 0u || ls_rc == 29u || ls_rc == 30u) {
                    ((void (*)(u32))(LP_FN_LV_FLAG | 1u))(1u);
                    lv_started = 1u;
                } else {
                    ((u32 (*)(void))(LP_FN_LV_CLEANUP | 1u))();
                    ((u32 (*)(u32))(LP_FN_EVT_WAIT | 1u))(0x040F0026u);
                    err = 0x1Au; /* LV_START rejected */
                }
            } else {
                /* Native 0x9201 returns 0x2001 when LV_PREP != 0 (e.g. already active) */
                lv_started = 1u;
            }
        }
        ((void (*)(void))(LP_FN_REC_POST | 1u))();
    }

    /* Wait up to 3.0s for Movie Live View ready (+2 == 2 && +5 == 0) */
    u32 lv_m = 0u, lv_b = 0xFFu;
    if (!err) {
        for (u32 i = 0u; i < 60u; ++i) {
            lv_m = ((u32 (*)(void))(LP_FN_LV_MODE_GET | 1u))() & 0xFFu;
            lv_b = ((u32 (*)(void))(LP_FN_LV_BUSY_GET | 1u))() & 0xFFu;
            if (lv_m == 2u && lv_b == 0u) break;
            lp_sleep(50u);
        }
        if (lv_m != 2u || lv_b != 0u) err = 0x11u; /* Did not reach Movie LV ready (+2==2, +5==0) */
    }
    p->last_lv_mode   = (lv_b << 8) | lv_m;
    p->last_sw_ms     = *(const volatile u32 *)CM_MS_CLOCK - t_sw0;
    p->diag_168c_pack |= (*(const volatile u32 *)LP_RAM_168C_ADDR & 0xFFu) << 16;
    p->diag_key4_pack |= (*(const volatile u32 *)LP_RAM_KEY4_ADDR & 0xFFu) << 16;
    p->diag_lv_pack   |= (lv_m & 0xFFu) << 16;
    p->diag_fguard     = *(const volatile u32 *)LP_RAM_FGUARD_ADDR;

    /* 3. Exact native 0x920A pre-checks (0x1033214E) + StartMovieRecInCard (0x103321A2) */
    if (!err) {
        lp_sleep(100u);
        u32 c_lv = ((u32 (*)(void))(LP_FN_CHK_LV_ON | 1u))() & 0xFu;
        u32 c_ng = ((u32 (*)(void))(LP_FN_CHK_REC_NG | 1u))() & 0xFu;
        u32 c_b1 = ((u32 (*)(void))(LP_FN_CHK_BUSY1 | 1u))() & 0xFu;
        u32 c_b2 = ((u32 (*)(void))(LP_FN_CHK_BUSY2 | 1u))() & 0xFu;
        p->last_prechk = c_lv | (c_ng << 4) | (c_b1 << 8) | (c_b2 << 12);

        if (!c_lv)             err = 0x16u; /* 0x920A pre-check: LV not active (0xA00B) */
        else if (c_ng)         err = 0x17u; /* 0x920A pre-check: rec disallowed (0xA004) */
        else if (c_b1 || c_b2) err = 0x18u; /* 0x920A pre-check: busy (0x200F) */
    }

    if (!err) {
        u32 rp2 = ((u32 (*)(u32))(LP_FN_REC_PREP | 1u))(1u);
        if (!rp2) {
            err = 0x19u; /* 0x920A REC_PREP(1) rejected */
        } else {
            u32 rec_arg = *(const volatile u32 *)LP_MOVIE_ARG_ADDR;
            u32 s_rc = ((u32 (*)(u32))(LP_FN_START_MOVIE | 1u))(rec_arg);
            ((void (*)(void))(LP_FN_REC_POST | 1u))();
            p->last_start_rc = s_rc;
            if (s_rc != 0u) err = 0x12u; /* StartMovieRec failed */
        }
    }

    /* 4. Record 3.0s (or 2.0s) of hardware 1080p MP4 (no OSD draw during pc_mode black screen -> zero flicker!) */
    if (!err) {
        lp_sleep((p->dur_idx & 1u) == 0u ? 3000u : 2000u);
        if (((u32 (*)(void))(LP_FN_IS_REC | 1u))()) {
            p->last_end_rc = ((u32 (*)(void))(LP_FN_END_MOVIE | 1u))();
        } else {
            p->last_end_rc = 0xFEu; /* Recording already stopped */
        }
        lp_sleep(300u);
    }

    /* 5. Always restore cleanly (LV_END if started, original Movie settings, original D1A6 & pc_mode(0)) */
    if (lv_started) {
        ((void (*)(void))(LP_FN_LV_END | 1u))();
        lp_sleep(150u);
    }
    ((u32 (*)(const u8 *))(LP_FN_D1A6_SET | 1u))(&orig_d1a6);
    lp_sleep(150u);
    if (mov_changed) {
        u32 mk[3], mv[3];
        mk[0] = 0x0C01u; mk[1] = 0x0C02u; mk[2] = 0x0C03u;
        mv[0] = orig_c01; mv[1] = orig_c02; mv[2] = orig_c03;
        ((u32 (*)(const u32 *, const u32 *, u32))(LP_FN_SET_MULTI | 1u))(mk, mv, 3u);
        ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0C04u, orig_c04);
        ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0C05u, orig_c05);
    }
    if (exp_mask & 1u)  ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x020Bu, om_20b);
    if (exp_mask & 2u)  ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x020Cu, om_20c);
    if (exp_mask & 4u)  ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x020Du, om_20d);
    if (exp_mask & 8u)  ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0C07u, om_c07);
    if (exp_mask & 16u) ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0C08u, om_c08);
    if (mov_changed || exp_mask) lp_sleep(80u);
    /* Leave the native PC-exit redraw alone: it may be the last CLEAR
     * before the restored live view is presented. In-flight RECT still finishes. */
    __atomic_store_n(&p->in_rec_ui, 0u, __ATOMIC_RELEASE);
    p->black_trace[5] += 1u;
    lp_pc_mode(0u);
    lp_sleep(100u);

    p->diag_168c_pack |= (*(const volatile u32 *)LP_RAM_168C_ADDR & 0xFFu) << 24;
    p->diag_key4_pack |= (*(const volatile u32 *)LP_RAM_KEY4_ADDR & 0xFFu) << 24;
    p->diag_lv_pack   |= (((u32 (*)(void))(LP_FN_LV_MODE_GET | 1u))() & 0xFFu) << 24;

    if (err) {
        p->err_code = err;
        p->last_total_ms = *(const volatile u32 *)CM_MS_CLOCK - t0;
        p->seen_rel_seq = bt->lp_rel_seq;
        p->toast_prog = 16u;
        p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 1500u;
        p->toast_mode = LP_POP_ERR;
        return;
    }

    /* 6. Wait for DSC_yyyy.MP4 to flush (up to 3.0s); show native flicker-free LVP progress bar! */
    p->toast_prog = 1u;
    p->toast_mode = LP_POP_SAVE;
    u32 tw = *(const volatile u32 *)CM_MS_CLOCK;
    while (*(const volatile u16 *)LP_DCF_LASTNUM_ADDR == (u16)photo_num &&
           *(const volatile u32 *)CM_MS_CLOCK - tw < 3000u) {
        lp_sleep(50u);
    }
    lp_sleep(300u);

    u32 mov_num = *(const volatile u16 *)LP_DCF_LASTNUM_ADDR;
    if (mov_num == photo_num || mov_num == 0u) {
        mov_num = (photo_num < 9999u) ? (photo_num + 1u) : 1u;
    }
    p->last_mov_num = mov_num;

    /* 7. Zero-reencode merge 24MP DSC_xxxx.JPG + hardware 1080p DSC_yyyy.MP4 -> LVP_xxxx.JPG */
    u32 mrc = lp_merge_jpg_mp4(c, p, folder, photo_num, mov_num, 0u, 0u, 0u, 0u);
    p->err_code = mrc;
    p->toast_prog = 16u;
    p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 1500u;
    if (mrc == 0u) {
        p->saved_cnt += 1u;
        p->toast_mode = LP_POP_OK;
    } else {
        p->toast_mode = LP_POP_ERR;
    }
    p->last_total_ms = *(const volatile u32 *)CM_MS_CLOCK - t0;
    p->seen_rel_seq = bt->lp_rel_seq;
}

IMG_FN static lp_t *lp_ensure(bt_t *bt)
{
    if (!bt) return 0;
    if (!bt->lp_mem) {
        lp_t *p = (lp_t *)FW(alloc_fn, FW_ALLOC)(sizeof(lp_t), 0);
        if (!p) return 0;
        zero_words((u32 *)p, sizeof(lp_t) / 4u);
        p->big_write = 1u;
        lp_black_init(p);
        /* S38-D: Allocate non-overwriting 8192x32B (256 KB) trace ring owned by lp_t->reserved_s26 (+0x28) */
        {
            u32 *ring = (u32 *)FW(alloc_fn, FW_ALLOC)(64u + 8192u * 32u, 0);
            if (ring) {
                zero_words(ring, (64u + 8192u * 32u) / 4u);
                ring[0] = 0x44383353u; /* 'S38D' */
                ring[1] = 1u;          /* armed = 1 */
                ring[2] = 8192u;       /* cap */
                ring[3] = 0u;          /* wr_seq */
                ring[4] = 0u;          /* drop_cnt */
                __asm__ volatile ("dsb sy" ::: "memory");
                /* Stage D: Allocate 256-byte status/telemetry block pointed by ring[7] */
                {
                    u32 *st = (u32 *)FW(alloc_fn, FW_ALLOC)(256u, 0);
                    if (st) {
                        zero_words(st, 64u);
                        st[0] = 0x50443833u; /* '38DP' */
                        /* S54: Allocate 1280B H.264 state at st[24], and 5x512KB (2.5 MiB) GOP ring at st[25] */
                        {
                            u32 *h = (u32 *)FW(alloc_fn, FW_ALLOC)(1280u, 0);
                            if (h) {
                                zero_words(h, 320u);
                                h[0] = 0x34355353u; /* 'SS54' */
                                st[24] = (u32)h;
                            }
                            u32 *gr = (u32 *)FW(alloc_fn, FW_ALLOC)(4096u, 0); /* S67: 4 KiB permanent AU log; Annex-B allocated on demand! */
                            if (gr) {
                                zero_words(gr, 16u);
                                st[25] = (u32)gr;
                            }
                        }
                        ring[7] = (u32)st;
                    }
                }
                p->reserved_s26 = (u32)ring;
            }
        }
        __asm__ volatile ("dsb sy" ::: "memory");
        bt->lp_mem = (u32)p;
    }
    return (lp_t *)bt->lp_mem;
}

/* Unused dummy so build_s1_module.py hook compiles cleanly */
#define S38D_ST_NONE      0u
#define S38D_ST_ENTERING  1u
#define S38D_ST_OWNED     2u
#define S38D_ST_EXITING   3u
#define S38D_ST_FAULT     4u
#define S38D_CMD_ENTER_P3 1u
#define S38D_CMD_EXIT_P3  2u
IMG_FN static u32 lp_capsvc_enq_safe(u32 cmd, u32 gen, u32 st_ptr);
IMG_FN static u32 lp_build_xmp_app1(u8 *b, u32 mp4_len, u32 key_us);
IMG_FN static void lp_dsc_path(char *dst, u32 folder, u32 num, char e0, char e1, char e2);
IMG_FN static void lp_lvp_jpg_path(char *dst, u32 folder, u32 num);
IMG_FN static u32 lp_file_exists(u32 *fobj, const char *path);
IMG_FN static u32 lp_write_block(lp_t *p, u32 handle, const u8 *src, u32 len);
IMG_FN static u32 lp_fread_at(u32 *fobj, u8 *buf, u32 off, u32 len, u32 *got_out);
IMG_FN static u32 lp_parse_exif_ori(const u8 *b, u32 len);
IMG_FN static void lp_patch_exif_oplus(u8 *b, u32 len);
IMG_FN static void lp_patch_mp4_ori(u8 *b, u32 len, u32 ori);
IMG_FN static void lp_build_sef_pre(u8 pre[24]);
IMG_FN static void lp_build_sef_suf(u8 suf[32], u32 mp4_len);

/* ==========================================================================
 * S54: Complete Zero-Blackout, Instant-Shutter 1080p30 + 24MP Live Photo
 *   h[0]  = 0x34355353 ('SS54')
 *   h[1]  = phase (0=IDLE, 1=ARMED, 2=PREREC, 3=SAVING, 4=FAULT)
 *   h[2]  = step_reached (1..16)
 *   h[3]  = err_code
 *   h[4]  = feed_ok_cnt
 *   h[5]  = cb_ret_cnt   (0x420C0002)
 *   h[6]  = cb_batch_cnt (0x420C0003)
 *   h[7]  = cb_stop_seen (0x420C0001)
 *   h[8]  = ack_cnt
 *   h[9]  = last_mp4_bytes
 *   h[10] = last_mux_frames
 *   h[11] = gop_wr_total (complete 15-frame GOPs stored)
 *   h[12] = saved_lvp_cnt
 *   h[13] = last_lvp_num
 *   h[14] = pending_ack_val
 *   h[15] = orig_cb0
 *   h[16] = orig_cb1
 *   h[17] = t_start_ms
 *   h[18] = t_shot_ms
 *   h[19] = t_stop_ms
 *   h[20] = t_done_ms
 *   h[21] = final_prof_d64
 *   h[22] = last_mux_rc
 *   h[23] = kick_ok_cnt
 *   h[24] = last_merge_rc
 *   h[25] = sps_pps_valid
 *   h[26] = last_annexb_bytes
 *   h[27] = unique_slot_mask
 *   h[28] = dcf_before | (dcf_after << 16)
 *   h[29] = stop_reason (1=shutter, 2=disabled/mode, 3=hw_stall)
 *   h[30] = st_ptr ('38DP')
 *   h[31] = lp_t ptr
 *   h[32..283] = 0x3F0-byte copy of last 0x420C0003 descriptor (252 words)
 *   h[284..288] = gop_len[0..4]
 *   h[289..298] = sps_pps_buf (37 bytes packed in 10 u32s)
 * ========================================================================== */

#define S54_GOP_SLOTS     5u
#define S54_GOP_SLOT_SZ   524288u    /* 512 KB per 15-frame 0.5s GOP -> 2.5 MiB total */
#define S54_ID1D_LO       0xEAA3B000u
#define S54_ID1D_HI       0xEBA5A800u
#define S54_ID1D_STRIDE   0x00339800u
#define S54_ID1D_UV_OFF   0x00226500u

IMG_FN static void s54_copy_words(u32 *dst, const u32 *src, u32 nwords)
{
    while (nwords >= 8u) {
        u32 a0 = src[0], a1 = src[1], a2 = src[2], a3 = src[3];
        u32 a4 = src[4], a5 = src[5], a6 = src[6], a7 = src[7];
        dst[0] = a0; dst[1] = a1; dst[2] = a2; dst[3] = a3;
        dst[4] = a4; dst[5] = a5; dst[6] = a6; dst[7] = a7;
        src += 8u; dst += 8u; nwords -= 8u;
    }
    while (nwords--) *dst++ = *src++;
}

IMG_FN static void s54_copy_bytes(u8 *dst, const u8 *src, u32 len)
{
    if ((((u32)dst | (u32)src) & 3u) == 0u && len >= 32u) {
        u32 nw = len >> 2;
        s54_copy_words((u32 *)dst, (const u32 *)src, nw);
        dst += nw << 2;
        src += nw << 2;
        len &= 3u;
    }
    for (u32 k = 0u; k < len; ++k) dst[k] = src[k];
}

/* ==========================================================================
 * Task 12-B: Pure-C, Zero-.rodata, Zero-malloc, Zero-div Annex-B -> MP4 Muxer
 * (ctts v0 + elst + avcC for Nikon Z 5 High Profile B-frame 1920x1080 29.97p)
 * ========================================================================== */
typedef struct { u32 off, size, nal, len; int poc, pts, idr; } s54_sample_t;
typedef struct { u8 *buf; u32 cap, pos, max_end; int err; } s54_wr_t;
typedef struct { const u8 *p; u32 n, i, left, v, zeros; int bad; } s54_bits_t;

IMG_FN static void s54_wr_bytes(s54_wr_t *w, const u8 *p, u32 n)
{
    if (w->err || n > w->cap || w->pos > w->cap - n) { w->err = 1; return; }
    s54_copy_bytes(w->buf + w->pos, p, n);
    w->pos += n;
    if (w->pos > w->max_end) w->max_end = w->pos;
}

IMG_FN static void s54_wr_be(s54_wr_t *w, u32 v, u32 n)
{
    u8 b[4];
    for (u32 i = n; i; --i) { b[i - 1u] = (u8)v; v >>= 8; }
    s54_wr_bytes(w, b, n);
}

IMG_FN static void s54_wr_zero(s54_wr_t *w, u32 n)
{
    while (n--) s54_wr_be(w, 0u, 1u);
}

IMG_FN static u32 s54_wr_box(s54_wr_t *w, u32 tag)
{
    u32 s = w->pos;
    s54_wr_be(w, 0u, 4u);
    s54_wr_be(w, tag, 4u);
    return s;
}

IMG_FN static void s54_wr_end(s54_wr_t *w, u32 s)
{
    u32 e = w->pos;
    w->pos = s;
    s54_wr_be(w, e - s, 4u);
    w->pos = e;
}

IMG_FN static void s54_wr_matrix(s54_wr_t *w)
{
    s54_wr_be(w, 65536u, 4u); s54_wr_zero(w, 12u);
    s54_wr_be(w, 65536u, 4u); s54_wr_zero(w, 12u);
    s54_wr_be(w, 0x40000000u, 4u);
}

IMG_FN static u32 s54_nal_start(const u8 *p, u32 n, u32 i, u32 *k)
{
    for (; i + 2u < n; ++i) {
        if (!p[i] && !p[i + 1u]) {
            if (p[i + 2u] == 1u) { *k = 3u; return i; }
            if (i + 3u < n && !p[i + 2u] && p[i + 3u] == 1u) { *k = 4u; return i; }
        }
    }
    return n;
}

IMG_FN static u32 s54_bit(s54_bits_t *b)
{
    if (!b->left) {
        if (b->i == b->n) { b->bad = 1; return 0u; }
        b->v = b->p[b->i++];
        if (b->zeros == 2u && b->v == 3u) {
            b->zeros = 0u;
            if (b->i == b->n) { b->bad = 1; return 0u; }
            b->v = b->p[b->i++];
        }
        b->zeros = b->v ? 0u : (b->zeros + 1u);
        b->left = 8u;
    }
    b->left -= 1u;
    return (b->v >> b->left) & 1u;
}

IMG_FN static u32 s54_bits(s54_bits_t *b, u32 n)
{
    u32 v = 0u;
    while (n--) v = (v << 1) | s54_bit(b);
    return v;
}

IMG_FN static u32 s54_ue(s54_bits_t *b)
{
    u32 z = 0u;
    while (!s54_bit(b) && !b->bad) {
        if (++z > 16u) { b->bad = 1; return 0u; }
    }
    return ((1u << z) - 1u) + s54_bits(b, z);
}

IMG_FN static int s54_sps_pps_ok(const volatile u8 *p, u32 n, int type)
{
    if (type == 7) return n >= 12u && n <= 48u && (p[0] & 31u) == 7u;
    return n >= 3u && n <= 16u && (p[0] & 31u) == 8u;
}

IMG_FN static int s54_rank(s54_sample_t *s, u32 lo, u32 hi)
{
    for (u32 i = lo; i < hi; ++i) {
        int k = (int)lo;
        for (u32 j = lo; j < hi; ++j) {
            if (i != j && s[i].poc == s[j].poc) return 0;
            if (s[j].poc < s[i].poc) k++;
        }
        s[i].pts = k;
    }
    return 1;
}

IMG_FN static u32 s54_nikon_mp4(const u8 *p, u32 n, s54_sample_t *s, u32 cap,
                                u8 *mp4_buf, u32 mp4_cap, u32 tick_delta, u32 *out_len, u32 *out_frames)
{
    u32 k = 0u, u, t, j, h, next, i, m = 0u, lo = 0u, sps = 0u, pps = 0u;
    u32 aud = 0u, seen = 0u, sp = 0u, pp = 0u, q, typ;
    int prev = 0, msb = 0, l, shift = 0, d;
    s54_wr_t wr;
    wr.buf = mp4_buf; wr.cap = mp4_cap; wr.pos = 0u; wr.max_end = 0u; wr.err = 0;
    s54_wr_t *w = &wr;

    if (!p || !s || !mp4_buf || !cap || cap > 512u || n > 0x7FFFFFFFu) return 1u;
    u = s54_nal_start(p, n, 0u, &k);
    if (u) return 2u;
    while (u < n) {
        j = u + k;
        next = s54_nal_start(p, n, j, &k);
        h = next;
        while (h > j && !p[h - 1u]) h--;
        if (h == j || (p[j] & 128u)) return 2u;
        typ = p[j] & 31u;
        if (typ == 9u) {
            if ((aud && !seen) || (h - j) != 2u) return 2u;
            aud = 1u; seen = 0u;
        } else if (typ == 7u || typ == 8u) {
            if (!aud || seen || !s54_sps_pps_ok(p + j, h - j, (int)typ)) return 2u;
            if (typ == 7u) { sp = j; sps = h - j; } else { pp = j; pps = h - j; }
        } else if (typ == 1u || typ == 5u) {
            if (!aud || seen || m == cap || !sps || !pps || (!m && typ != 5u)) return 2u;
            /* S59 M=1 (IPPP, zero B-frames): monotonic display order == decode order (zero jitter!) */
            (void)t; (void)l; (void)d; (void)prev; (void)msb; (void)lo;
            s[m].poc = (int)m; s[m].pts = (int)m; s[m].idr = (typ == 5u) ? 1 : 0;
            s[m].nal = j; s[m].len = h - j;
            m++; seen = 1u;
        } else return 2u;
        u = next;
    }
    if (!m || !seen || !s54_rank(s, lo, m)) return 2u;
    for (i = 0u; i < m; ++i) { d = (int)i - s[i].pts; if (d > shift) shift = d; }
    if (tick_delta < 1001u) tick_delta = 1001u;
    if (tick_delta > 3000u) tick_delta = 3000u;
    q = m * tick_delta;

    u32 a, b, c, d0, e, f, g, h0;
    a = s54_wr_box(w, 0x66747970u); s54_wr_be(w, 0x69736F6Du, 4u); s54_wr_be(w, 512u, 4u);
    s54_wr_be(w, 0x69736F6Du, 4u); s54_wr_be(w, 0x69736F32u, 4u); s54_wr_be(w, 0x61766331u, 4u); s54_wr_be(w, 0x6D703431u, 4u);
    s54_wr_end(w, a);

    a = s54_wr_box(w, 0x6D646174u);
    for (i = 0u; i < m; ++i) {
        s[i].off = w->pos; s[i].size = s[i].len + 4u;
        s54_wr_be(w, s[i].len, 4u);
        s54_wr_bytes(w, p + s[i].nal, s[i].len);
    }
    s54_wr_end(w, a);

    a = s54_wr_box(w, 0x6D6F6F76u);
    b = s54_wr_box(w, 0x6D766864u); s54_wr_zero(w, 12u); s54_wr_be(w, 30000u, 4u); s54_wr_be(w, q, 4u);
    s54_wr_be(w, 65536u, 4u); s54_wr_be(w, 256u, 2u); s54_wr_zero(w, 10u); s54_wr_matrix(w); s54_wr_zero(w, 24u); s54_wr_be(w, 2u, 4u);
    s54_wr_end(w, b);

    b = s54_wr_box(w, 0x7472616Bu);
    c = s54_wr_box(w, 0x746B6864u); s54_wr_be(w, 7u, 4u); s54_wr_zero(w, 8u); s54_wr_be(w, 1u, 4u); s54_wr_zero(w, 4u);
    s54_wr_be(w, q, 4u); s54_wr_zero(w, 16u); s54_wr_matrix(w); s54_wr_be(w, 1920u << 16, 4u); s54_wr_be(w, 1080u << 16, 4u);
    s54_wr_end(w, c);

    c = s54_wr_box(w, 0x65647473u);
    d0 = s54_wr_box(w, 0x656C7374u); s54_wr_zero(w, 4u); s54_wr_be(w, 1u, 4u); s54_wr_be(w, q, 4u);
    s54_wr_be(w, (u32)shift * tick_delta, 4u); s54_wr_be(w, 65536u, 4u); s54_wr_end(w, d0); s54_wr_end(w, c);

    c = s54_wr_box(w, 0x6D646961u);
    d0 = s54_wr_box(w, 0x6D646864u); s54_wr_zero(w, 12u); s54_wr_be(w, 30000u, 4u);
    s54_wr_be(w, q + (u32)shift * tick_delta, 4u); s54_wr_be(w, 0x55C4u, 2u); s54_wr_zero(w, 2u); s54_wr_end(w, d0);
    d0 = s54_wr_box(w, 0x68646C72u); s54_wr_zero(w, 8u); s54_wr_be(w, 0x76696465u, 4u); s54_wr_zero(w, 13u); s54_wr_end(w, d0);
    d0 = s54_wr_box(w, 0x6D696E66u);
    e = s54_wr_box(w, 0x766D6864u); s54_wr_be(w, 1u, 4u); s54_wr_zero(w, 8u); s54_wr_end(w, e);
    e = s54_wr_box(w, 0x64696E66u); f = s54_wr_box(w, 0x64726566u); s54_wr_zero(w, 4u); s54_wr_be(w, 1u, 4u);
    g = s54_wr_box(w, 0x75726C20u); s54_wr_be(w, 1u, 4u); s54_wr_end(w, g); s54_wr_end(w, f); s54_wr_end(w, e);

    e = s54_wr_box(w, 0x7374626Cu);
    f = s54_wr_box(w, 0x73747364u); s54_wr_zero(w, 4u); s54_wr_be(w, 1u, 4u);
    g = s54_wr_box(w, 0x61766331u); s54_wr_zero(w, 6u); s54_wr_be(w, 1u, 2u); s54_wr_zero(w, 16u);
    s54_wr_be(w, 1920u, 2u); s54_wr_be(w, 1080u, 2u); s54_wr_be(w, 0x00480000u, 4u); s54_wr_be(w, 0x00480000u, 4u);
    s54_wr_zero(w, 4u); s54_wr_be(w, 1u, 2u); s54_wr_zero(w, 32u); s54_wr_be(w, 24u, 2u); s54_wr_be(w, 65535u, 2u);
    h0 = s54_wr_box(w, 0x61766343u); s54_wr_be(w, 1u, 1u); s54_wr_bytes(w, p + sp + 1u, 3u); s54_wr_be(w, 0xFFE1u, 2u);
    s54_wr_be(w, sps, 2u); s54_wr_bytes(w, p + sp, sps); s54_wr_be(w, 1u, 1u);
    s54_wr_be(w, pps, 2u); s54_wr_bytes(w, p + pp, pps); s54_wr_be(w, 0xFDF8F800u, 4u);
    s54_wr_end(w, h0); s54_wr_end(w, g); s54_wr_end(w, f);

    f = s54_wr_box(w, 0x73747473u); s54_wr_zero(w, 4u); s54_wr_be(w, 1u, 4u); s54_wr_be(w, m, 4u); s54_wr_be(w, tick_delta, 4u); s54_wr_end(w, f);
    f = s54_wr_box(w, 0x63747473u); s54_wr_zero(w, 4u); s54_wr_be(w, m, 4u);
    for (i = 0u; i < m; ++i) { s54_wr_be(w, 1u, 4u); s54_wr_be(w, (u32)(s[i].pts - (int)i + shift) * tick_delta, 4u); }
    s54_wr_end(w, f);
    f = s54_wr_box(w, 0x73747363u); s54_wr_zero(w, 4u); s54_wr_be(w, 1u, 4u); s54_wr_be(w, 1u, 4u); s54_wr_be(w, 1u, 4u); s54_wr_be(w, 1u, 4u); s54_wr_end(w, f);
    f = s54_wr_box(w, 0x7374737Au); s54_wr_zero(w, 8u); s54_wr_be(w, m, 4u);
    for (i = 0u; i < m; ++i) s54_wr_be(w, s[i].size, 4u);
    s54_wr_end(w, f);
    f = s54_wr_box(w, 0x7374636Fu); s54_wr_zero(w, 4u); s54_wr_be(w, m, 4u);
    for (i = 0u; i < m; ++i) s54_wr_be(w, s[i].off, 4u);
    s54_wr_end(w, f);
    f = s54_wr_box(w, 0x73747373u); s54_wr_zero(w, 4u);
    for (i = 0u, j = 0u; i < m; ++i) j += (u32)s[i].idr;
    s54_wr_be(w, j, 4u);
    for (i = 0u; i < m; ++i) if (s[i].idr) s54_wr_be(w, i + 1u, 4u);
    s54_wr_end(w, f);
    s54_wr_end(w, e); s54_wr_end(w, d0); s54_wr_end(w, c); s54_wr_end(w, b); s54_wr_end(w, a);
    if (w->err) return 3u;
    *out_len = w->max_end;
    *out_frames = m;
    return 0u;
}

/* ==========================================================================
 * S69 (Task 16-C): Two-Pass Streaming MP4 Planner (builds ONLY ~2-4 KiB moov!)
 *   - Eliminates second multi-MB MP4 heap buffer completely!
 *   - ftyp (28 B) + mdat header (8 B) = 36 B fixed prefix before sample 0.
 * ========================================================================== */
IMG_FN static u32 s61_udiv(u32 num, u32 den);   /* S81: defined further down */
IMG_FN static u32 s69_plan_mp4(const u8 *p, u32 n, s54_sample_t *s, u32 cap,
                               u8 *moov_buf, u32 moov_cap, u32 tick_delta,
                               u32 *out_mdat_payload, u32 *out_moov_len,
                               u32 *out_mp4_len, u32 *out_frames,
                               const u32 *src, u32 span_ms, u32 *out_last_t)
{
    u32 k = 0u, u, j, h, next, i, m = 0u, sps = 0u, pps = 0u;
    u32 aud = 0u, seen = 0u, sp = 0u, pp = 0u, q, typ;
    s54_wr_t wr;
    wr.buf = moov_buf; wr.cap = moov_cap; wr.pos = 0u; wr.max_end = 0u; wr.err = 0;
    s54_wr_t *w = &wr;

    if (!p || !s || !moov_buf || !cap || cap > 512u || n > 0x7FFFFFFFu) return 1u;
    u = s54_nal_start(p, n, 0u, &k);
    if (u) return 2u;
    while (u < n) {
        j = u + k;
        next = s54_nal_start(p, n, j, &k);
        h = next;
        while (h > j && !p[h - 1u]) h--;
        if (h == j || (p[j] & 128u)) return 2u;
        typ = p[j] & 31u;
        if (typ == 9u) {
            if ((aud && !seen) || (h - j) != 2u) return 2u;
            aud = 1u; seen = 0u;
        } else if (typ == 7u || typ == 8u) {
            if (!aud || seen || !s54_sps_pps_ok(p + j, h - j, (int)typ)) return 2u;
            if (typ == 7u) { sp = j; sps = h - j; } else { pp = j; pps = h - j; }
        } else if (typ == 1u || typ == 5u) {
            if (!aud || seen || m == cap || !sps || !pps || (!m && typ != 5u)) return 2u;
            s[m].poc = (int)m; s[m].pts = (int)m; s[m].idr = (typ == 5u) ? 1 : 0;
            s[m].nal = j; s[m].len = h - j;
            m++; seen = 1u;
        } else return 2u;
        u = next;
    }
    if (!m || !seen) return 2u;
    if (tick_delta < 1001u) tick_delta = 1001u;
    if (tick_delta > 3000u) tick_delta = 3000u;
    q = m * tick_delta;
    *out_last_t = 0u;

    /* S81: per-sample durations from the source ring index; clone tail AUs left out */
    u32 vt = 0u, base = 1001u;
    if (src && m <= 160u && src[m - 1u] != 0xFFFFFFFFu) {
        u32 mu = 0u;
        while (mu < m && src[mu] < 0xFFFFFFFEu) mu++;
        if (mu >= 2u && src[mu - 1u] > src[0]) {
            u32 ispan = src[mu - 1u] - src[0];
            if (span_ms > 0u && ispan < 1000u) base = s61_udiv(span_ms * 30u, ispan);
            if (base < 950u || base > 1100u) base = 1001u;
            m = mu;
            vt = 1u;
            q = 0u;
            for (i = 0u; i < m; ++i) {
                u32 st = (i + 1u < m) ? (src[i + 1u] - src[i]) : 1u;
                if (st == 0u || st > 15u) st = 1u;
                if (i + 1u == m) *out_last_t = q;
                q += st * base;
            }
        }
    }

    /* Precompute MP4-relative sample offsets: ftyp(28) + mdat_hdr(8) = 36 */
    u32 cur_off = 40u, mdat_payload = 0u; /* S72 FIX: 32B ftyp + 8B mdat header = 40B! */
    for (i = 0u; i < m; ++i) {
        s[i].off  = cur_off;
        s[i].size = s[i].len + 4u;
        cur_off      += s[i].size;
        mdat_payload += s[i].size;
    }

    /* Build ONLY moov box inside small moov_buf (~2-4 KiB) */
    u32 a, b, c, d0, e, f, g, h0;
    a = s54_wr_box(w, 0x6D6F6F76u);
    b = s54_wr_box(w, 0x6D766864u); s54_wr_zero(w, 12u); s54_wr_be(w, 30000u, 4u); s54_wr_be(w, q, 4u);
    s54_wr_be(w, 65536u, 4u); s54_wr_be(w, 256u, 2u); s54_wr_zero(w, 10u); s54_wr_matrix(w); s54_wr_zero(w, 24u); s54_wr_be(w, 2u, 4u);
    s54_wr_end(w, b);

    b = s54_wr_box(w, 0x7472616Bu);
    c = s54_wr_box(w, 0x746B6864u); s54_wr_be(w, 7u, 4u); s54_wr_zero(w, 8u); s54_wr_be(w, 1u, 4u); s54_wr_zero(w, 4u);
    s54_wr_be(w, q, 4u); s54_wr_zero(w, 16u); s54_wr_matrix(w); s54_wr_be(w, 1920u << 16, 4u); s54_wr_be(w, 1080u << 16, 4u);
    s54_wr_end(w, c);

    c = s54_wr_box(w, 0x65647473u);
    d0 = s54_wr_box(w, 0x656C7374u); s54_wr_zero(w, 4u); s54_wr_be(w, 1u, 4u); s54_wr_be(w, q, 4u);
    s54_wr_be(w, 0u, 4u); s54_wr_be(w, 65536u, 4u); s54_wr_end(w, d0); s54_wr_end(w, c);

    c = s54_wr_box(w, 0x6D646961u);
    d0 = s54_wr_box(w, 0x6D646864u); s54_wr_zero(w, 12u); s54_wr_be(w, 30000u, 4u);
    s54_wr_be(w, q, 4u); s54_wr_be(w, 0x55C4u, 2u); s54_wr_zero(w, 2u); s54_wr_end(w, d0);
    d0 = s54_wr_box(w, 0x68646C72u); s54_wr_zero(w, 8u); s54_wr_be(w, 0x76696465u, 4u); s54_wr_zero(w, 13u); s54_wr_end(w, d0);
    d0 = s54_wr_box(w, 0x6D696E66u);
    e = s54_wr_box(w, 0x766D6864u); s54_wr_be(w, 1u, 4u); s54_wr_zero(w, 8u); s54_wr_end(w, e);
    e = s54_wr_box(w, 0x64696E66u); f = s54_wr_box(w, 0x64726566u); s54_wr_zero(w, 4u); s54_wr_be(w, 1u, 4u);
    g = s54_wr_box(w, 0x75726C20u); s54_wr_be(w, 1u, 4u); s54_wr_end(w, g); s54_wr_end(w, f); s54_wr_end(w, e);

    e = s54_wr_box(w, 0x7374626Cu);
    f = s54_wr_box(w, 0x73747364u); s54_wr_zero(w, 4u); s54_wr_be(w, 1u, 4u);
    g = s54_wr_box(w, 0x61766331u); s54_wr_zero(w, 6u); s54_wr_be(w, 1u, 2u); s54_wr_zero(w, 16u);
    s54_wr_be(w, 1920u, 2u); s54_wr_be(w, 1080u, 2u); s54_wr_be(w, 0x00480000u, 4u); s54_wr_be(w, 0x00480000u, 4u);
    s54_wr_zero(w, 4u); s54_wr_be(w, 1u, 2u); s54_wr_zero(w, 32u); s54_wr_be(w, 24u, 2u); s54_wr_be(w, 65535u, 2u);
    h0 = s54_wr_box(w, 0x61766343u); s54_wr_be(w, 1u, 1u); s54_wr_bytes(w, p + sp + 1u, 3u); s54_wr_be(w, 0xFFE1u, 2u);
    s54_wr_be(w, sps, 2u); s54_wr_bytes(w, p + sp, sps); s54_wr_be(w, 1u, 1u);
    s54_wr_be(w, pps, 2u); s54_wr_bytes(w, p + pp, pps); s54_wr_be(w, 0xFDF8F800u, 4u);
    s54_wr_end(w, h0); s54_wr_end(w, g); s54_wr_end(w, f);

    if (vt) {                                   /* S81: one stts entry per sample */
        f = s54_wr_box(w, 0x73747473u); s54_wr_zero(w, 4u); s54_wr_be(w, m, 4u);
        for (i = 0u; i < m; ++i) {
            u32 st = (i + 1u < m) ? (src[i + 1u] - src[i]) : 1u;
            if (st == 0u || st > 15u) st = 1u;
            s54_wr_be(w, 1u, 4u); s54_wr_be(w, st * base, 4u);
        }
        s54_wr_end(w, f);
    } else {
        f = s54_wr_box(w, 0x73747473u); s54_wr_zero(w, 4u); s54_wr_be(w, 1u, 4u); s54_wr_be(w, m, 4u); s54_wr_be(w, tick_delta, 4u); s54_wr_end(w, f);
    }
    f = s54_wr_box(w, 0x73747363u); s54_wr_zero(w, 4u); s54_wr_be(w, 1u, 4u); s54_wr_be(w, 1u, 4u); s54_wr_be(w, 1u, 4u); s54_wr_be(w, 1u, 4u); s54_wr_end(w, f);
    f = s54_wr_box(w, 0x7374737Au); s54_wr_zero(w, 8u); s54_wr_be(w, m, 4u);
    for (i = 0u; i < m; ++i) s54_wr_be(w, s[i].size, 4u);
    s54_wr_end(w, f);
    f = s54_wr_box(w, 0x7374636Fu); s54_wr_zero(w, 4u); s54_wr_be(w, m, 4u);
    for (i = 0u; i < m; ++i) s54_wr_be(w, s[i].off, 4u);
    s54_wr_end(w, f);
    f = s54_wr_box(w, 0x73747373u); s54_wr_zero(w, 4u);
    for (i = 0u, j = 0u; i < m; ++i) j += (u32)s[i].idr;
    s54_wr_be(w, j, 4u);
    for (i = 0u; i < m; ++i) if (s[i].idr) s54_wr_be(w, i + 1u, 4u);
    s54_wr_end(w, f);
    s54_wr_end(w, e); s54_wr_end(w, d0); s54_wr_end(w, c); s54_wr_end(w, b); s54_wr_end(w, a);
    if (w->err) return 3u;
    *out_mdat_payload = mdat_payload;
    *out_moov_len     = w->max_end;
    *out_mp4_len      = 40u + mdat_payload + w->max_end;
    *out_frames       = m;
    return 0u;
}

/* S90: merge output stream, whole LP_IO_CHUNK blocks at aligned file positions */
typedef struct { u8 *b; u32 n; u32 done; u32 total; } s90_ws_t;

/* aligned word loads only, for any source alignment */
IMG_FN __attribute__((noinline)) static void s90_copy(u8 *d, const u8 *s, u32 len)
{
    while (len && ((u32)d & 3u)) { *d++ = *s++; --len; }
    u32 sh = ((u32)s & 3u) * 8u;
    if (sh && len >= 8u) {
        const u32 *w = (const u32 *)((u32)s & ~3u);
        u32 a = *w++;
        u32 k = len >> 2;
        s += k << 2;
        len &= 3u;
        while (k--) { u32 b = *w++; *(u32 *)d = (a >> sh) | (b << (32u - sh)); a = b; d += 4; }
        while (len--) *d++ = *s++;
        return;
    }
    s54_copy_bytes(d, s, len);
}

IMG_FN __attribute__((noinline)) static u32 s90_put(lp_t *p, u32 h, s90_ws_t *w, const u8 *s, u32 len, u32 flush)
{
    for (;;) {
        u32 k = LP_IO_CHUNK - w->n;
        if (k > len) k = len;
        if (k) s90_copy(w->b + w->n, s, k);
        w->n += k; s += k; len -= k;
        if (w->n == LP_IO_CHUNK || (flush && len == 0u && w->n)) {
            if (!lp_write_block(p, h, w->b, w->n)) return 0u;
            w->done += w->n;
            w->n = 0u;
            u32 px = 8u + s61_udiv((w->done >> 10) * 124u, (w->total >> 10) + 1u);
            p->toast_prog = 0x100u + (px > 132u ? 132u : px);
        }
        if (len == 0u) return 1u;
    }
}

/* S112: DCIM\\<folder>\\ file name from the camera's file naming (setting 0x0500, RAM 0xC2528568).
 * form 0: "PPP_nnnn" (sRGB), form 1: "_PPPnnnn" (Adobe RGB). Falls back to "DSC" if the prefix is not A-Z/0-9. */
IMG_FN static void s112_path(char *p, u32 folder, u32 num, u32 form, char e0, char e1, char e2)
{
    volatile const char *src = (volatile const char *)0xC2528568u;
    char px[3];
    u32 ok = 1u;
    for (u32 i = 0u; i < 3u; ++i) {
        char ch = src[i];
        px[i] = ch;
        if (!((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'))) ok = 0u;
    }
    if (!ok) { px[0] = 'D'; px[1] = 'S'; px[2] = 'C'; }
    u32 n = lp_dcim_prefix(p, folder);
    if (form) { p[n++] = '_'; p[n++] = px[0]; p[n++] = px[1]; p[n++] = px[2]; }
    else { p[n++] = px[0]; p[n++] = px[1]; p[n++] = px[2]; p[n++] = '_'; }
    lp_put_dig(p + n, num, 4u); n += 4u;
    p[n++] = '.'; p[n++] = e0; p[n++] = e1; p[n++] = e2;
    p[n] = 0;
}

IMG_FN static u32 s112_exists(char *path)
{
    u32 f[16];
    zero_words(f, 16u);
    FW(bind_fn, FW_BIND)(f, path);
    if ((u32)FW(open_fn, FW_OPEN)(f, 0u, 0u) != FS_OPEN_OK) return 0u;
    FW(close_fn, FW_CLOSE)(f);
    return 1u;
}

IMG_FN static u32 s69_merge_jpg_stream_mp4(lp_t *p, u32 folder, u32 photo_num,
                                           const u8 *ab_buf, const s54_sample_t *samps, u32 m,
                                           u32 mdat_payload, u8 *moov_buf, u32 moov_len,
                                           u32 mp4_len, u32 key_us, u32 *out_num)
{
    p->big_write = 1u;
    u8 *io_raw = (u8 *)FW(alloc_fn, FW_ALLOC)(2u * LP_IO_CHUNK + 128u, 0);
    if (!io_raw) return 0xE1u;
    u8 *io = (u8 *)(((u32)io_raw + 63u) & ~63u);

    s90_ws_t ws;                                         /* S90 */
    ws.b = io + LP_IO_CHUNK; ws.n = 0u; ws.done = 0u; ws.total = 0u;
    char jpg_path[48], out_path[48];

    /* S112: camera prefix, sRGB and Adobe RGB names, A: and B:, about 8 s */
    u32 jpg_ok = 0u;
    for (u32 tr = 0u; tr < 640u; ++tr) {
        s112_path(jpg_path, folder, photo_num, (tr >> 1) & 1u, 'J', 'P', 'G');
        jpg_path[0] = (tr & 1u) ? 'B' : 'A';   /* S79: RAW slot 1 + JPEG slot 2 puts the JPG on B: */
        zero_words(p->f_jpg, 16u);
        FW(bind_fn, FW_BIND)(p->f_jpg, jpg_path);
        if ((u32)FW(open_fn, FW_OPEN)(p->f_jpg, 0u, 0u) == FS_OPEN_OK) { jpg_ok = 1u; break; }
        if ((tr & 3u) == 3u) lp_sleep(50u);
    }
    if (!jpg_ok) {
        u32 raw_only = 0u;
        for (u32 k = 0u; k < 4u && !raw_only; ++k) {
            s112_path(jpg_path, folder, photo_num, k >> 1, 'N', 'E', 'F');
            jpg_path[0] = (k & 1u) ? 'B' : 'A';
            raw_only = s112_exists(jpg_path);
        }
        FW(free_fn, FW_FREE)(io_raw);
        return raw_only ? 0xEAu : 0xE2u;               /* S112: 0xEA = NEF without JPG (RAW only) */
    }

    p->last_sw_ms = *(const volatile u32 *)CM_MS_CLOCK;  /* S90: JPEG open */
    u32 jsz = 0u;
    if (((u32 (*)(u32 *, u32, u32, u32 *))(LP_FN_FSEEK | 1u))(p->f_jpg, 0u, 2u, &jsz) != 1u || jsz < 1024u) jsz = 12u << 20;
    p->last_total_ms = jsz;
    ws.total = jsz + mp4_len;
    u32 fnum = photo_num, found = 0u;
    for (u32 tries = 0u; tries < 200u; ++tries) {
        u32 cand = fnum + tries;
        if (cand > 9999u) cand -= 9999u;
        lp_lvp_jpg_path(out_path, folder, cand);
        out_path[0] = jpg_path[0];   /* S79: LVP on the card that holds the JPG */
        if (!lp_file_exists(p->f_out, out_path)) { fnum = cand; found = 1u; break; }
    }
    if (!found) {
        FW(close_fn, FW_CLOSE)(p->f_jpg);
        FW(free_fn, FW_FREE)(io_raw);
        return 0xE5u;
    }

    zero_words(p->f_out, 16u);
    FW(bind_fn, FW_BIND)(p->f_out, out_path);
    if ((u32)FW(open_fn, FW_OPEN)(p->f_out, 0x301u, 0u) != FS_OPEN_OK) {
        FW(close_fn, FW_CLOSE)(p->f_jpg);
        FW(free_fn, FW_FREE)(io_raw);
        return 0xE6u;
    }
    u32 h_out = p->f_out[2];

    u32 xmp_len = lp_build_xmp_app1(p->xmp_buf, mp4_len, key_us);
    u8 soi[2]; soi[0] = 0xFFu; soi[1] = 0xD8u;
    u32 ok = s90_put(p, h_out, &ws, soi, 2u, 0u);
    if (ok) ok = s90_put(p, h_out, &ws, p->xmp_buf, xmp_len, 0u);

    u32 off = 2u, exif_ori = 1u;
    for (u32 segs = 0u; ok && segs < 32u; ++segs) {
        u32 got = 0u;
        if (!lp_fread_at(p->f_jpg, io, off, 40u, &got) || got < 4u) break;
        if (io[0] != 0xFFu) break;
        u8 mk = io[1];
        if (mk == 0xDAu) break;
        u32 seg_len = 2u + (((u32)io[2] << 8) | (u32)io[3]);
        u32 is_xmp = (mk == 0xE1u && got >= 32u && io[4] == 'h' && io[5] == 't' && io[6] == 't' && io[7] == 'p' &&
                      io[14] == 'a' && io[15] == 'd' && io[16] == 'o' && io[17] == 'b');
        u32 is_mpf = (mk == 0xE2u && got >= 8u && io[4] == 'M' && io[5] == 'P' && io[6] == 'F' && io[7] == 0u);
        u32 is_exif = (mk == 0xE1u && got >= 10u && io[4] == 'E' && io[5] == 'x' && io[6] == 'i' && io[7] == 'f');
        if (is_xmp || is_mpf) { off += seg_len; continue; }

        u32 rem = seg_len, first_blk = 1u;
        while (ok && rem > 0u) {
            u32 chunk = rem > LP_IO_CHUNK ? LP_IO_CHUNK : rem;
            u32 rgot = 0u;
            if (!lp_fread_at(p->f_jpg, io, off, chunk, &rgot) || rgot != chunk) { ok = 0u; break; }
            if (is_exif && first_blk) {
                exif_ori = lp_parse_exif_ori(io, chunk);
                lp_patch_exif_oplus(io, chunk);
                first_blk = 0u;
            }
            if (!s90_put(p, h_out, &ws, io, chunk, 0u)) { ok = 0u; break; }
            off += chunk; rem -= chunk;
        }
    }

    u32 prev_ff = 0u, hit_eoi = 0u;
    while (ok && !hit_eoi) {
        u32 rgot = 0u;
        u32 want = LP_IO_CHUNK - (off & 0x7FFFu);        /* S90: aligned reads after the first one */
        if (!lp_fread_at(p->f_jpg, io, off, want, &rgot)) { ok = 0u; break; }
        if (rgot == 0u) break;
        u32 wlen = rgot;
        for (u32 i = 0u; i < rgot; ++i) {
            u8 b = io[i];
            if (prev_ff && b == 0xD9u) { wlen = i + 1u; hit_eoi = 1u; break; }
            prev_ff = (b == 0xFFu) ? 1u : 0u;
        }
        if (!s90_put(p, h_out, &ws, io, wlen, 0u)) { ok = 0u; break; }
        off += rgot;
        if (rgot < want) break;
    }
    if (!hit_eoi) ok = 0u; /* Task 16-C: explicit EOI gate! */

    p->last_merge_ms = *(const volatile u32 *)CM_MS_CLOCK;   /* S90: JPEG part done */
    if (ok) {
        lp_patch_mp4_ori(moov_buf, moov_len, exif_ori);
        u8 sef_pre[24], sef_suf[32];
        lp_build_sef_pre(sef_pre);
        lp_build_sef_suf(sef_suf, mp4_len);

        /* Build 28B ftyp + 8B mdat header right into io[] */
        s54_wr_t hw;
        hw.buf = io; hw.cap = 64u; hw.pos = 0u; hw.max_end = 0u; hw.err = 0;
        u32 a = s54_wr_box(&hw, 0x66747970u);
        s54_wr_be(&hw, 0x69736F6Du, 4u); s54_wr_be(&hw, 512u, 4u);
        s54_wr_be(&hw, 0x69736F6Du, 4u); s54_wr_be(&hw, 0x69736F32u, 4u);
        s54_wr_be(&hw, 0x61766331u, 4u); s54_wr_be(&hw, 0x6D703431u, 4u);
        s54_wr_end(&hw, a);
        s54_wr_be(&hw, 8u + mdat_payload, 4u);
        s54_wr_be(&hw, 0x6D646174u, 4u);

        ok = s90_put(p, h_out, &ws, sef_pre, 24u, 0u);
        if (ok) ok = s90_put(p, h_out, &ws, io, 40u, 0u);

        /* Stream each sample (4B BE len + VCL payload) buffered through io[] (LP_IO_CHUNK) */
        u32 buf_pos = 0u;
        for (u32 i = 0u; ok && i < m; ++i) {
            u32 slen = samps[i].len;
            if (buf_pos + 4u > LP_IO_CHUNK) {
                if (!s90_put(p, h_out, &ws, io, buf_pos, 0u)) { ok = 0u; break; }
                buf_pos = 0u;
            }
            io[buf_pos + 0u] = (u8)((slen >> 24) & 0xFFu);
            io[buf_pos + 1u] = (u8)((slen >> 16) & 0xFFu);
            io[buf_pos + 2u] = (u8)((slen >>  8) & 0xFFu);
            io[buf_pos + 3u] = (u8)(slen & 0xFFu);
            buf_pos += 4u;

            u32 soff = 0u;
            const u8 *sp = ab_buf + samps[i].nal;
            while (ok && soff < slen) {
                u32 space = LP_IO_CHUNK - buf_pos;
                u32 take = (slen - soff) > space ? space : (slen - soff);
                s54_copy_bytes(io + buf_pos, sp + soff, take);
                buf_pos += take;
                soff    += take;
                if (buf_pos == LP_IO_CHUNK) {
                    if (!s90_put(p, h_out, &ws, io, buf_pos, 0u)) { ok = 0u; break; }
                    buf_pos = 0u;
                }
            }
        }
        if (ok && buf_pos > 0u) ok = s90_put(p, h_out, &ws, io, buf_pos, 0u);
        /* Append small moov (~2-4 KiB) + 32B SEFT */
        if (ok) {
            s54_copy_bytes(io, moov_buf, moov_len);
            ok = s90_put(p, h_out, &ws, io, moov_len, 0u);
        }
        if (ok) ok = s90_put(p, h_out, &ws, sef_suf, 32u, 0u);
    }

    if (ok) ok = s90_put(p, h_out, &ws, io, 0u, 1u);     /* S90: last partial block */
    FW(close_fn, FW_CLOSE)(p->f_out);
    FW(close_fn, FW_CLOSE)(p->f_jpg);
    FW(free_fn, FW_FREE)(io_raw);
    if (ok) { *out_num = fnum; return 0u; }
    return 0xE7u;
}

/* ==========================================================================
 * Stream 24MP DSC_<photo_num>.JPG + RAM MP4 -> A:\DCIM\xxxNCZ_5\LVP_<num>.JPG
 * (Universal OPPO + Samsung S23 + Xiaohongshu + Google Motion Photo format!)
 * ========================================================================== */
IMG_FN static u32 s54_merge_jpg_ram_mp4(lp_t *p, u32 folder, u32 photo_num,
                                        u8 *mp4_buf, u32 mp4_len, u32 key_us, u32 *out_num)
{
    p->big_write = 1u;
    u8 *io_raw = (u8 *)FW(alloc_fn, FW_ALLOC)(LP_IO_CHUNK + 128u, 0);
    if (!io_raw) return 0xE1u;
    u8 *io = (u8 *)(((u32)io_raw + 63u) & ~63u);

    char jpg_path[48], out_path[48];
    lp_dsc_path(jpg_path, folder, photo_num, 'J', 'P', 'G');

    /* Wait up to 4s for camera to finish flushing DSC_<photo_num>.JPG */
    u32 jpg_ok = 0u;
    for (u32 tr = 0u; tr < 40u; ++tr) {
        jpg_path[0] = (tr & 1u) ? 'B' : 'A';   /* S79: RAW slot 1 + JPEG slot 2 puts the JPG on B: */
        zero_words(p->f_jpg, 16u);
        FW(bind_fn, FW_BIND)(p->f_jpg, jpg_path);
        if ((u32)FW(open_fn, FW_OPEN)(p->f_jpg, 0u, 0u) == FS_OPEN_OK) { jpg_ok = 1u; break; }
        if (tr & 1u) lp_sleep(200u);
    }
    if (!jpg_ok) { FW(free_fn, FW_FREE)(io_raw); return 0xE2u; }

    /* Find non-existent LVP_<photo_num>.JPG */
    u32 fnum = photo_num, found = 0u;
    for (u32 tries = 0u; tries < 200u; ++tries) {
        u32 cand = fnum + tries;
        if (cand > 9999u) cand -= 9999u;
        lp_lvp_jpg_path(out_path, folder, cand);
        out_path[0] = jpg_path[0];   /* S79: LVP on the card that holds the JPG */
        if (!lp_file_exists(p->f_out, out_path)) { fnum = cand; found = 1u; break; }
    }
    if (!found) {
        FW(close_fn, FW_CLOSE)(p->f_jpg);
        FW(free_fn, FW_FREE)(io_raw);
        return 0xE5u;
    }

    zero_words(p->f_out, 16u);
    FW(bind_fn, FW_BIND)(p->f_out, out_path);
    if ((u32)FW(open_fn, FW_OPEN)(p->f_out, 0x301u, 0u) != FS_OPEN_OK) {
        FW(close_fn, FW_CLOSE)(p->f_jpg);
        FW(free_fn, FW_FREE)(io_raw);
        return 0xE6u;
    }
    u32 h_out = p->f_out[2];

    u32 xmp_len = lp_build_xmp_app1(p->xmp_buf, mp4_len, key_us);
    u8 soi[2]; soi[0] = 0xFFu; soi[1] = 0xD8u;
    u32 ok = lp_write_block(p, h_out, soi, 2u);
    if (ok) ok = lp_write_block(p, h_out, p->xmp_buf, xmp_len);

    u32 off = 2u, exif_ori = 1u;
    for (u32 segs = 0u; ok && segs < 32u; ++segs) {
        u32 got = 0u;
        if (!lp_fread_at(p->f_jpg, io, off, 40u, &got) || got < 4u) break;
        if (io[0] != 0xFFu) break;
        u8 m = io[1];
        if (m == 0xDAu) break;
        u32 seg_len = 2u + (((u32)io[2] << 8) | (u32)io[3]);
        u32 is_xmp = (m == 0xE1u && got >= 32u && io[4] == 'h' && io[5] == 't' && io[6] == 't' && io[7] == 'p' &&
                      io[14] == 'a' && io[15] == 'd' && io[16] == 'o' && io[17] == 'b');
        u32 is_mpf = (m == 0xE2u && got >= 8u && io[4] == 'M' && io[5] == 'P' && io[6] == 'F' && io[7] == 0u);
        u32 is_exif = (m == 0xE1u && got >= 10u && io[4] == 'E' && io[5] == 'x' && io[6] == 'i' && io[7] == 'f');
        if (is_xmp || is_mpf) { off += seg_len; continue; }

        u32 rem = seg_len, first_blk = 1u;
        while (ok && rem > 0u) {
            u32 chunk = rem > LP_IO_CHUNK ? LP_IO_CHUNK : rem;
            u32 rgot = 0u;
            if (!lp_fread_at(p->f_jpg, io, off, chunk, &rgot) || rgot != chunk) { ok = 0u; break; }
            if (is_exif && first_blk) {
                exif_ori = lp_parse_exif_ori(io, chunk);
                lp_patch_exif_oplus(io, chunk);
                first_blk = 0u;
            }
            if (!lp_write_block(p, h_out, io, chunk)) { ok = 0u; break; }
            off += chunk; rem -= chunk;
        }
    }

    u32 prev_ff = 0u, hit_eoi = 0u;
    while (ok && !hit_eoi) {
        u32 rgot = 0u;
        if (!lp_fread_at(p->f_jpg, io, off, LP_IO_CHUNK, &rgot)) { ok = 0u; break; }
        if (rgot == 0u) break;
        u32 wlen = rgot;
        for (u32 i = 0u; i < rgot; ++i) {
            u8 b = io[i];
            if (prev_ff && b == 0xD9u) { wlen = i + 1u; hit_eoi = 1u; break; }
            prev_ff = (b == 0xFFu) ? 1u : 0u;
        }
        if (!lp_write_block(p, h_out, io, wlen)) { ok = 0u; break; }
        off += rgot;
        p->toast_prog = 4u + ((off >> 20) > 6u ? 6u : (off >> 20));
        if (rgot < LP_IO_CHUNK) break;
    }

    if (ok) {
        lp_patch_mp4_ori(mp4_buf, mp4_len, exif_ori);
        u8 sef_pre[24], sef_suf[32];
        lp_build_sef_pre(sef_pre);
        lp_build_sef_suf(sef_suf, mp4_len);
        ok = lp_write_block(p, h_out, sef_pre, 24u);
        u32 moff = 0u;
        while (ok && moff < mp4_len) {
            u32 chunk = (mp4_len - moff) > LP_IO_CHUNK ? LP_IO_CHUNK : (mp4_len - moff);
            s54_copy_bytes(io, mp4_buf + moff, chunk);
            if (!lp_write_block(p, h_out, io, chunk)) { ok = 0u; break; }
            moff += chunk;
            p->toast_prog = 10u + (((moff >> 19) > 5u) ? 5u : (moff >> 19));
        }
        if (ok) ok = lp_write_block(p, h_out, sef_suf, 32u);
    }

    FW(close_fn, FW_CLOSE)(p->f_out);
    FW(close_fn, FW_CLOSE)(p->f_jpg);
    FW(free_fn, FW_FREE)(io_raw);
    if (ok) { *out_num = fnum; return 0u; }
    return 0xE7u;
}

/* ==========================================================================
 * S54 Codec Callback & 5-Slot GOP Ring Drainer
 * ========================================================================== */
IMG_FN static void s54_codec_cb(u32 ev, u32 arg)
{
    volatile u32 *anc = (volatile u32 *)0xC18F8120u;
    u32 a = anc[0];
    if (a != ~anc[1] || a < 0xC1800000u || a >= 0xC8700000u) return;
    u32 o1 = *(volatile u32 *)(a + 0x0Cu);
    if (o1 < 0xC1800000u || o1 >= 0xC8700000u) return;
    u32 o2 = *(volatile u32 *)(o1 + 0xAACu);
    if (o2 < 0xC1800000u || o2 >= 0xC8700000u) return;
    u32 o3 = *(volatile u32 *)(o2 + 0x15Cu);
    if (o3 < 0xC1800000u || o3 >= 0xC8700000u) return;
    u32 rp = *(volatile u32 *)(o3 + 0x28u);
    if (rp < 0xC1800000u || rp >= 0xC8700000u) return;
    u32 stp = *(volatile u32 *)(rp + 28u);
    if (stp < 0xC1800000u || stp >= 0xC8700000u) return;
    u32 hp = *(volatile u32 *)(stp + 96u);
    if (hp < 0xC1800000u || hp >= 0xC8700000u) return;
    volatile u32 *h = (volatile u32 *)hp;
    if (h[0] != 0x34355353u) return;

    if (ev == 0x420C0002u) {
        h[5] += 1u;
    } else if (ev == 0x420C0003u) {
        if (arg >= 0xC1800000u && arg < 0xC8700000u) {
            const volatile u32 *src = (const volatile u32 *)arg;
            for (u32 i = 0u; i < 252u; ++i) h[32u + i] = src[i];
            h[14] = src[1];
        }
        h[6] += 1u;
        __asm__ volatile ("dsb sy" ::: "memory");
    } else if (ev == 0x420C0001u) {
        h[7]  = 1u;
        h[19] = *(const volatile u32 *)CM_MS_CLOCK;
        __asm__ volatile ("dsb sy" ::: "memory");
    }
}

IMG_FN static u32 s54_get_cb_addr(void)
{
    u32 addr;
    __asm__ volatile ("adr %0, s54_codec_cb" : "=r"(addr));
    return addr | 1u;
}

#define S56_BS_CAP 16777216u   /* S95 */
#define S61_HDMAC_COPY 0x101EC02Au /* S65: FASP_XDMAC (S64 camera_verified 157 MB/s, 21ms/f!) */

IMG_FN static u32 s61_udiv(u32 num, u32 den)
{
    u32 q = 0u, bit = 1u;
    if (!den) return 0u;
    while (den < num && !(den & 0x80000000u)) {
        den <<= 1;
        bit <<= 1;
    }
    while (bit) {
        if (num >= den) { num -= den; q |= bit; }
        den >>= 1;
        bit >>= 1;
    }
    return q;
}
#define S58_MAX_AUS 160u

/* Deferred AU descriptor list stored at the tail of st[25] (st[25] + 4 MiB - 4096 B = 256 AUs x 16 B) */
#define S58_AULOG_OFF 0u /* S67: st[25] holds 4 KiB AU log only */

/* 0.00 ms recording-time drainer: ONLY logs (a0,l0,a1,l1) from 192 MiB ID2E & ACKs immediately! */
IMG_FN static void s54_drain_gop_and_ack(volatile u32 *h, volatile u32 *st)
{
    u32 ack_val = h[14];
    if (!ack_val) return;
    h[14] = 0u;
    __asm__ volatile ("dsb sy" ::: "memory");

    u32 au_cnt = h[32u + (0x3C8u >> 2)];
    if (au_cnt > 60u) au_cnt = 60u;

    u32 *aulog = (u32 *)((u8 *)st[25] + S58_AULOG_OFF);
    if (st[25] && au_cnt > 0u) {
        u32 n = h[11];
        for (u32 i = 0u; i < au_cnt && n < S58_MAX_AUS; ++i) {
            u32 base = 32u + 2u + i * 4u;
            aulog[n * 4u + 0u] = h[base + 0u];
            aulog[n * 4u + 1u] = h[base + 1u];
            aulog[n * 4u + 2u] = h[base + 2u];
            aulog[n * 4u + 3u] = h[base + 3u];
            n += 1u;
        }
        h[11] = n;
    }
    ((void (*)(u32))(0x102BD94Cu | 1u))(ack_val);
    h[8] += 1u;
}

/* S67: Compute exact total AU bytes, allocate exact Annex-B buffer on demand, bulk-copy from ID2E! */
/* S91: move the whole ID2E range of this clip by DMA, then close the gaps between the AUs in cached RAM.
 * Returns an FW_ALLOC block that starts with the packed stream, or 0 (caller copies by CPU). */
IMG_FN __attribute__((noinline)) static u8 *s91_dma_id2e(const u32 *aulog, u32 n, u32 total)
{
    u32 lo = 0u, end = 0u;
    for (u32 i = 0u; i < 2u * n; ++i) {
        u32 a = aulog[2u * i], l = aulog[2u * i + 1u];
        if (!l) continue;
        if (!lo) lo = a & ~63u;
        else if (a < end) return (u8 *)0;                /* not in rising order */
        end = a + l;
    }
    u32 span = (end - lo + 63u) & ~63u;
    if (!lo || span > total + (1u << 20)) return (u8 *)0;
    u8 *raw = (u8 *)FW(alloc_fn, FW_ALLOC)(span + 128u, 0);
    if (!raw) return (u8 *)0;
    u8 *dst = (u8 *)(((u32)raw + 63u) & ~63u);
    lp_dcache_flush_inv(dst, span);
    for (u32 o = 0u; o < span; ) {
        u32 k = span - o;
        if (k > 0x100000u) k = 0x100000u;
        if (((u32 (*)(u32, u32, u32))(0x101EC02Au | 1u))((u32)dst + o, lo + o, k) != 0u) {
            FW(free_fn, FW_FREE)(raw);
            return (u8 *)0;
        }
        o += k;
    }
    lp_dcache_inv(dst, span);
    u32 pos = 0u;
    for (u32 i = 0u; i < 2u * n; ++i) {
        u32 a = aulog[2u * i], l = aulog[2u * i + 1u];
        if (!l) continue;
        if (raw + pos != dst + (a - lo)) s90_copy(raw + pos, dst + (a - lo), l);   /* always downwards */
        pos += l;
    }
    return raw;
}

/* S91: may the next frame be taken? The newest one only 30 ms after its publication. */
typedef struct { u32 wr; u32 pub; u32 poll; } s91_age_t;
IMG_FN __attribute__((noinline)) static u32 s91_ready(s91_age_t *a, u32 wr, u32 rd)
{
    u32 now = *(const volatile u32 *)CM_MS_CLOCK;
    if (wr != a->wr) {
        u32 est = a->pub ? a->pub + (wr - a->wr) * 33u + 4u : now;
        if ((int)(est - a->poll) < 0) est = a->poll;
        if ((int)(est - now) > 0) est = now;
        a->pub = est;
        a->wr = wr;
    }
    a->poll = now;
    u32 avail = wr - rd;
    u32 age = now - a->pub;                              /* S98: after the second write of the slot */
    return (avail >= 3u || (avail == 2u && age >= 9u) || (avail == 1u && age >= 42u)) ? 1u : 0u;
}

IMG_FN static u8 *s67_copy_id2e_to_bs(volatile u32 *h, volatile u32 *st)
{
    u32 id2e    = st[12];
    u32 id2e_hi = id2e + (192u << 20);
    u32 *aulog  = (u32 *)st[25];
    u32 n       = h[11];
    u32 total   = 0u;
    if (!aulog || n == 0u || n > S58_MAX_AUS) { h[26] = 0u; h[3] = 0xD3u; return (u8 *)0; }
    for (u32 i = 0u; i < n; ++i) {
        u32 a0 = aulog[i * 4u + 0u], l0 = aulog[i * 4u + 1u];
        u32 a1 = aulog[i * 4u + 2u], l1 = aulog[i * 4u + 3u];
        if (l0 > 0u) {
            if (a0 < id2e || a0 >= id2e_hi || l0 > (id2e_hi - a0) || l0 > (S56_BS_CAP - total)) {
                h[26] = 0u; h[3] = 0xD3u; return (u8 *)0;
            }
            total += l0;
        }
        if (l1 > 0u) {
            if (a1 < id2e || a1 >= id2e_hi || l1 > (id2e_hi - a1) || l1 > (S56_BS_CAP - total)) {
                h[26] = 0u; h[3] = 0xD3u; return (u8 *)0;
            }
            total += l1;
        }
    }
    if (total < 1024u) { h[26] = 0u; h[3] = 0xD3u; return (u8 *)0; }
    h[319] = 0u;
    u8 *fast = s91_dma_id2e(aulog, n, total);            /* S91 */
    if (fast) { h[319] = 0xD3A00001u; h[26] = total; return fast; }
    u8 *bs = (u8 *)FW(alloc_fn, FW_ALLOC)(total, 0);
    if (!bs) { h[26] = 0u; h[3] = 0xD4u; return (u8 *)0; }
    u32 pos = 0u;
    for (u32 i = 0u; i < n; ++i) {
        u32 a0 = aulog[i * 4u + 0u], l0 = aulog[i * 4u + 1u];
        u32 a1 = aulog[i * 4u + 2u], l1 = aulog[i * 4u + 3u];
        if (l0 > 0u) { lp_dcache_inv((const void *)a0, l0); s90_copy(bs + pos, (const u8 *)a0, l0); pos += l0; }
        if (l1 > 0u) { lp_dcache_inv((const void *)a1, l1); s90_copy(bs + pos, (const u8 *)a1, l1); pos += l1; }
    }
    h[26] = pos;
    return bs;
}

IMG_FN static void lp_worker_entry(void);

IMG_FN static u32 lp_s54_get_worker_addr(void)
{
    u32 addr;
    __asm__ volatile ("movw %0, #:lower16:(lp_worker_entry - (1f + 4))\n\t"
                      "movt %0, #:upper16:(lp_worker_entry - (1f + 4))\n"
                      "1:\tadd %0, pc" : "=r"(addr));       /* S89 */
    return addr | 1u;
}

IMG_FN static void lp_s54_worker_start(bt_t *bt, lp_t *p)
{
    (void)bt;
    volatile u32 *ring = (volatile u32 *)p->reserved_s26;
    if (!ring || ring[0] != 0x44383353u) return;
    volatile u32 *st = (volatile u32 *)ring[7];
    if (!st || st[0] != 0x50443833u || st[26] == 1u) return;
    u8 *obj = (u8 *)FW(alloc_fn, FW_ALLOC)(0x100u, 0);
    u8 *args = (u8 *)FW(alloc_fn, FW_ALLOC)(0x20u, 0);
    if (!obj || !args) { st[26] = 0xE1u; return; }
    for (u32 i = 0u; i < 0x100u; ++i) ((volatile u8 *)obj)[i] = 0u;
    for (u32 i = 0u; i < 0x20u; ++i) ((volatile u8 *)args)[i] = 0u;
    void *desc = Z5_TASK_REG_LOOKUP(0x40u);
    if (desc) for (u32 i = 0u; i < 0x1Cu; ++i) args[i] = ((const volatile u8 *)desc)[i];
    args[0] = 2u; /* CPU1 */
    *(u32 *)(args + 4u) = 0x32u;
    *(u32 *)(args + 8u) = 0x2000u;
    args[0x10] = 'Z'; args[0x11] = '5'; args[0x12] = 'L'; args[0x13] = 'P'; args[0x14] = 'W'; args[0x15] = '1';
    args[0x16] = 0u; args[0x17] = 0u;
    *(u32 *)(obj + Z5_TCB_MSGSIZE) = 0x1FFu;
    u32 wfn = lp_s54_get_worker_addr();
    st[27] = wfn;
    int rc = Z5_TASK_CREATE(obj, wfn, args);
    if (rc == 0) rc = Z5_TASK_START(obj);
    st[26] = (rc == 0) ? 1u : (0xE000u | ((u32)rc & 0xFFu));
}


/* S82 (G1): one half-press session: P3 without encoder while S1 is held, stock shutter untouched. */
IMG_FN static void s82_g1_session(volatile u32 *ring, volatile u32 *st, volatile u32 *h, lp_t *p)
{
    u32 *L = (u32 *)h[316];
    if (!L) {
        L = (u32 *)FW(alloc_fn, FW_ALLOC)(8192u, 0);
        h[316] = (u32)L;
        if (L) zero_words(L, 2048u);
    }
    u32 *e = 0;
    if (L) {
        if (L[0] != 0x47323853u) { zero_words(L, 2048u); L[0] = 0x47323853u; }   /* 'S82G' */
        u32 k = L[1];
        if (k >= 120u) { k = 119u; } else { L[1] = k + 1u; }
        e = L + 16u + k * 16u;
        zero_words(e, 16u);
    }
    u32 tmp[16];
    if (!e) e = tmp;
    u32 now = *(const volatile u32 *)CM_MS_CLOCK;
    e[0]  = now;
    e[9]  = ring[10];
    e[12] = *(const volatile u16 *)LP_DCF_LASTNUM_ADDR;

    ring[16] = 0u; ring[17] = 0u; ring[18] = 0u; ring[19] = 0u; ring[20] = 0u;
    ring[37] = 0u; ring[38] = 0u; ring[39] = 0u; ring[40] = 0u;
    __asm__ volatile ("dsb sy" ::: "memory");
    ring[6] = 1u;
    __asm__ volatile ("dsb sy" ::: "memory");

    u32 g = st[2] + 1u;
    st[2]  = g;
    st[10] = *(const volatile u32 *)CM_MS_CLOCK;
    st[1]  = S38D_ST_ENTERING;
    __asm__ volatile ("dsb sy" ::: "memory");
    e[2] = st[10];
    if (!lp_capsvc_enq_safe(S38D_CMD_ENTER_P3, g, (u32)st)) {
        ring[6] = 0u; st[1] = S38D_ST_NONE; e[1] = 0xA2u; h[1] = 6u; return;
    }
    for (u32 w = 0u; w < 200u && st[1] == S38D_ST_ENTERING; ++w) lp_sleep(10u);
    if (st[1] != S38D_ST_OWNED) {
        ring[6] = 0u; e[1] = 0xA3u; h[1] = 6u; return;
    }
    e[3] = *(const volatile u32 *)CM_MS_CLOCK;
    e[7] = ring[17];

    u32 capped = 1u;
    for (u32 w = 0u; w < 12000u; ++w) {           /* 5 ms polls, 60 s cap */
        u32 t   = *(const volatile u32 *)CM_MS_CLOCK;
        u32 s1  = *(const volatile u32 *)0xC18A8A24u;
        u32 s2  = *(const volatile u32 *)0xC18A8A28u;
        u32 phs = *(const volatile u8 *)0xC18A7D39u;
        u32 cs  = *(const volatile u8 *)0xC23A9338u;
        if (phs != 9u) { e[13] += 1u; if (!e[14]) e[14] = t; }
        else if (e[14] && !e[15]) e[15] = t;
        u32 mode_left = ((*(const volatile u32 *)LP_RAM_168C_ADDR & 0xFFu) != 0u) ? 1u : 0u;
        if ((s1 == 0u && s2 == 0u && phs == 9u && cs == 2u) || !p->enabled || mode_left) {
            e[4] = t; capped = 0u; break;
        }
        lp_sleep(5u);
    }
    e[8] = ring[17];

    for (u32 w = 0u; w < 300u; ++w) {
        if (*(const volatile u8 *)0xC18A7D39u == 9u && *(const volatile u8 *)0xC23A9338u == 2u &&
            *(const volatile u8 *)0xC23A9339u == 0u && *(const volatile u8 *)(0xC23AA78Cu + 0x1Du) == 0u &&
            *(const volatile u8 *)(0xC23AA78Cu + 0x22u) == 0u) break;   /* S84: full idle */
        lp_sleep(10u);
    }
    if (e[14]) lp_sleep(300u);                          /* S84: a shot ran in P3: let the stock pipeline settle */
    ring[6] = 0u;
    __asm__ volatile ("dsb sy" ::: "memory");
    g = st[2] + 1u;
    st[2]  = g;
    st[10] = *(const volatile u32 *)CM_MS_CLOCK;
    st[1]  = S38D_ST_EXITING;
    __asm__ volatile ("dsb sy" ::: "memory");
    e[5] = st[10];
    if (!lp_capsvc_enq_safe(S38D_CMD_EXIT_P3, g, (u32)st)) {
        st[1] = S38D_ST_FAULT; e[1] = 0xEAu | (capped << 8); h[1] = 6u; return;
    }
    for (u32 w = 0u; w < 200u && st[1] == S38D_ST_EXITING; ++w) lp_sleep(10u);
    e[6]  = *(const volatile u32 *)CM_MS_CLOCK;
    e[10] = ring[10];
    e[11] = ring[5];
    e[12] |= (u32)(*(const volatile u16 *)LP_DCF_LASTNUM_ADDR) << 16;
    u32 s84_retry = 0u;
    while (st[1] == S38D_ST_FAULT && st[3] == 0xE4u && *(const volatile u8 *)0xC2665C0Cu == 3u && s84_retry < 10u) {
        s84_retry += 1u;                                /* S84: still in P3 -> settle and ask again */
        for (u32 w = 0u; w < 150u; ++w) {
            if (*(const volatile u8 *)0xC18A7D39u == 9u && *(const volatile u8 *)0xC23A9338u == 2u &&
                *(const volatile u8 *)0xC23A9339u == 0u && *(const volatile u8 *)(0xC23AA78Cu + 0x1Du) == 0u &&
                *(const volatile u8 *)(0xC23AA78Cu + 0x22u) == 0u) break;
            lp_sleep(20u);
        }
        lp_sleep(300u);
        g = st[2] + 1u;
        st[2]  = g;
        st[10] = *(const volatile u32 *)CM_MS_CLOCK;
        st[3]  = 0u;
        st[1]  = S38D_ST_EXITING;
        __asm__ volatile ("dsb sy" ::: "memory");
        if (!lp_capsvc_enq_safe(S38D_CMD_EXIT_P3, g, (u32)st)) { st[1] = S38D_ST_FAULT; st[3] = 0xE5u; break; }
        for (u32 w = 0u; w < 200u && st[1] == S38D_ST_EXITING; ++w) lp_sleep(10u);
        e[6] = *(const volatile u32 *)CM_MS_CLOCK;
    }
    u32 late = 0u;
    if (st[1] == S38D_ST_FAULT && st[3] == 0xE4u) {   /* S83: P3 buffers freed a little after the shot */
        for (u32 w = 0u; w < 100u; ++w) {
            if (*(const volatile u8 *)0xC2665C0Cu == 2u &&
                *(const volatile u32 *)(0xC2665ACCu + 0x2Eu * 4u) == 0u &&
                *(const volatile u32 *)(0xC2665ACCu + 0x34u * 4u) == 0u &&
                *(const volatile u32 *)0xC18C6CE4u == 0u) {
                st[3] = 0u;
                st[5] += 1u;
                st[1] = S38D_ST_NONE;
                late = 1u;
                e[6] = *(const volatile u32 *)CM_MS_CLOCK;
                break;
            }
            lp_sleep(20u);
        }
    }
    if (st[1] != S38D_ST_NONE) {
        st[1] = S38D_ST_FAULT; e[1] = 0xEBu | (capped << 8) | (s84_retry << 12); h[1] = 6u; return;
    }
    e[1] = 1u | (capped << 8) | (late << 9) | (s84_retry << 12);
    __asm__ volatile ("dsb sy" ::: "memory");
    h[1] = 6u;
}

#include "lp_guard140.inc"

/* S89: after an automatic release nobody lifts S2: send the stock S2-up once the shot has started */
IMG_FN __attribute__((noinline)) static void s89_poll(volatile u32 *ring, u32 *t_fire, u32 dcf0, u32 *s80, u32 force)
{
    if (*t_fire == 0u) return;
    if (ring[9] == 3u) ring[9] = 1u;                     /* our 1B went through: swallow a real S2 at the same moment */
    u32 now = *(const volatile u32 *)CM_MS_CLOCK;
    u32 dt = now - *t_fire;
    u32 begun = (*(const volatile u8 *)0xC18A7D39u != 9u || *(const volatile u16 *)LP_DCF_LASTNUM_ADDR != dcf0) ? 1u : 0u;
    if (!force && !(begun && dt >= 60u) && dt < 1500u) return;
    if (*(const volatile u32 *)0xC18A8A28u == 0u) {
        ((void (*)(u32, u32))(0x10061A5Au | 1u))(2u, 0x100636CFu);
        if (s80) s80[6] = now;
    }
    ring[9] = 0u;
    __asm__ volatile ("dsb sy" ::: "memory");
    *t_fire = 0u;
}

/* S95: Mbps for a clip of ms from the largest block heap 0 can give now; *half_mib = that block in 0.5 MiB */
IMG_FN __attribute__((noinline)) static u32 s95_pick_rate(u32 ms, u32 *half_mib)
{
    u32 n = 30u, r = 40u;
    for (; n >= 12u; --n) {
        void *q = FW(alloc_fn, FW_ALLOC)(n << 19, 0);
        if (q) { FW(free_fn, FW_FREE)(q); break; }
    }
    if (n < 12u) n = 0u;
    *half_mib = n;
    while (r > 20u && r * 131u * (ms + 250u) + 0xC0000u > (n << 19)) r -= 4u;
    return r;
}

#define C140_CLOSE
#include "lp_guard140.inc"

IMG_FN static void lp_worker_entry(void)
{
    u32 s96_hi = 0u;                                     /* S96: running at the recording priority */
    for (;;) {
        if (s96_hi) { ((int (*)(u32, u32))0x10035E48u)(0u, 0u); s96_hi = 0u; }   /* every way out of a session */
        lp_sleep(10u);
        volatile u32 *anc = (volatile u32 *)0xC18F8120u;
        u32 a = anc[0];
        if (a != ~anc[1] || a < 0xC1800000u || a >= 0xC8700000u) continue;
        u32 o1 = *(volatile u32 *)(a + 0x0Cu);
        if (o1 < 0xC1800000u || o1 >= 0xC8700000u) continue;
        u32 o2 = *(volatile u32 *)(o1 + 0xAACu);
        if (o2 < 0xC1800000u || o2 >= 0xC8700000u) continue;
        u32 o3 = *(volatile u32 *)(o2 + 0x15Cu);
        if (o3 < 0xC1800000u || o3 >= 0xC8700000u) continue;
        u32 rp = *(volatile u32 *)(o3 + 0x28u);
        if (rp < 0xC1800000u || rp >= 0xC8700000u) continue;
        volatile u32 *ring = (volatile u32 *)rp;
        if (ring[0] != 0x44383353u) continue;
        u32 stp = ring[7];
        if (stp < 0xC1800000u || stp >= 0xC8700000u) continue;
        volatile u32 *st = (volatile u32 *)stp;
        if (st[0] != 0x50443833u) continue;
        u32 hp = st[24];
        if (hp < 0xC1800000u || hp >= 0xC8700000u) continue;
        volatile u32 *h = (volatile u32 *)hp;
        if (h[0] == 0x34355353u && h[1] == 5u && h[31]) {   /* S82: half-press P3 session */
            s82_g1_session(ring, st, h, (lp_t *)h[31]);
            continue;
        }
        if (h[0] != 0x34355353u || h[1] != 1u) continue;

        lp_t *p = (lp_t *)h[31];
        if (!p || !st[25]) { ring[9] = 0u; h[3] = 0xA1u; h[1] = 4u; continue; }

        /* === S56: SHUTTER HELD -> RECORD 2.5s/3.0s 1080p30 -> SHOOT 24MP -> LVP_xxxx.JPG === */
        h[1]  = 2u; /* RECORDING */
        h[2]  = 1u;
        h[3]  = 0u;
        h[4]  = 0u; h[5] = 0u; h[6] = 0u; h[7] = 0u; h[8] = 0u;
        h[11] = 0u; h[14] = 0u; h[23] = 0u; h[26] = 0u; h[27] = 0u; h[29] = 0u;
        h[17] = *(const volatile u32 *)CM_MS_CLOCK;
        u32 s85_dcf0 = *(const volatile u16 *)LP_DCF_LASTNUM_ADDR;   /* S85: number before the shot */
        u32 s85_shot = 0u;
        u32 s87_real = 0u, s87_capped = 0u, s87_t2 = 0u;   /* S87 */
        u32 s89_auto = 0u, s89_t = 0u;                   /* S89: automatic shot, its release time */
        u32 s89_ms = ((p->dur_idx & 1u) == 0u) ? 3000u : 2000u;
        /* S80: per-frame pick log (8 KiB, kept across shots; pointer h[316], shot counter h[317]) */
        u32 *s80 = (u32 *)h[316];
        if (!s80) {
            s80 = (u32 *)FW(alloc_fn, FW_ALLOC)(8192u, 0);
            h[316] = (u32)s80;
            if (s80) zero_words(s80 + 1728u, 128u);      /* S90: save-time history */
        }
        if (s80) {
            zero_words(s80, 16u);
            h[317] += 1u;
            s80[1] = h[317];
            s80[0] = 0x46303853u; /* 'S80F' */
            for (u32 i = 0u; i < 160u; ++i) s80[1880u + i] = 0xFFFFFFFFu;   /* S81: source index per fed frame */
        }

        /* Target: 90 frames (3.00s) when menu is "3s", 75 frames (2.50s) when menu is "2s" */
        u32 want_frames = 120u;                          /* S85: up to 4 s of half-press */
        u32 feed_target = want_frames + 12u; /* feed extra 12 frames so HW flushes >= want_frames AUs */
        p->toast_until = h[17] + 100u + s89_ms;          /* S90: exact end is set when the first frame can come */
        p->toast_prog = s89_ms;
        p->toast_mode = LP_POP_REC;

        u32 s95_blk = 0u;
        u32 s95_rate = s95_pick_rate(s89_ms, &s95_blk);   /* S95 */

        u32 s96_rc = (u32)((int (*)(u32, u32))0x10035E48u)(0u, 22u);   /* S96: above CONTAF 24, AESVC 26, scene 30 */
        s96_hi = 1u;

        /* Step 1 (S69): Reset S68/S69 probe & exit-diff state and ARM ring[6]=1 BEFORE ENTER_P3
         * so Nikon's ID1D queue build (0x100A31E4 / 0x100A334C) hits col=4 -> native (2,4) 29.97p! */
        ring[16] = 0u; ring[17] = 0u; ring[18] = 0u; ring[19] = 0u; ring[20] = 0u;
        ring[37] = 0u; ring[38] = 0u; ring[39] = 0u; ring[40] = 0u;
        ring[65] = 0u; ring[66] = 0u; ring[67] = 0u; ring[68] = 0u; ring[71] = 0u; /* S68/S69 probe hdr */
        __asm__ volatile ("dsb sy" ::: "memory");
        ring[6] = 1u;
        __asm__ volatile ("dsb sy" ::: "memory");

        /* Lock-safe ENTER_P3 */
        u32 g = st[2] + 1u;
        st[2]  = g;
        st[10] = *(const volatile u32 *)CM_MS_CLOCK;
        st[1]  = S38D_ST_ENTERING;
        __asm__ volatile ("dsb sy" ::: "memory");
        if (!lp_capsvc_enq_safe(S38D_CMD_ENTER_P3, g, (u32)st)) {
            st[1] = S38D_ST_NONE;                        /* C140: nothing was queued */
            ring[6] = 0u; ring[9] = 0u; h[3] = 0xA2u; h[1] = 4u;
            p->toast_mode = LP_POP_ERR; p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 2000u;
            continue;
        }
        for (u32 w = 0u; w < 200u && st[1] == S38D_ST_ENTERING; ++w) lp_sleep(10u);
        if (st[1] != S38D_ST_OWNED) {
            ring[6] = 0u; ring[9] = 0u; h[3] = 0xA3u; h[1] = 4u;
            p->toast_mode = LP_POP_ERR; p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 2000u;
            continue;
        }
        u32 id2e = st[12];
        u32 id34 = st[13];
        if ((id2e & 255u) != 0u || (id34 & 255u) != 0u) {
            ring[6] = 0u; ring[9] = 0u; h[3] = 0xA4u; h[1] = 4u;   /* S87: leave P3 */
            g = st[2] + 1u; st[2] = g; st[10] = *(const volatile u32 *)CM_MS_CLOCK; st[1] = S38D_ST_EXITING;
            __asm__ volatile ("dsb sy" ::: "memory");
            if (lp_capsvc_enq_safe(S38D_CMD_EXIT_P3, g, (u32)st)) {
                for (u32 w = 0u; w < 200u && st[1] == S38D_ST_EXITING; ++w) lp_sleep(10u);
            } else st[1] = S38D_ST_OWNED;   /* C140: not queued: the tick sends it again */
            continue;
        }
        h[2] = 3u;

        /* Step 2: Open HW H.264 (8/6 Mbps, 15-frame GOPs, state 1 SW trigger) */
        u32 orig0 = *(const volatile u32 *)0xC18086ECu;
        u32 orig1 = *(const volatile u32 *)0xC18086F0u;
        h[15] = orig0;
        h[16] = orig1;
        ((void (*)(void))(0x105463C4u | 1u))();
        u32 my_cb = s54_get_cb_addr();
        ((void (*)(u32, u32))(0x102BD930u | 1u))(my_cb, my_cb);

        u32 cfg[5];
        cfg[0] = 0x00010201u; /* M=1: PURE IPPP, ZERO B-frames, ZERO bank reorder -> ZERO jitter! */
        cfg[1] = 0x0000000Fu;
        cfg[2] = s95_rate * 1000000u;                    /* S95: 20..40 Mbps max */
        cfg[3] = s95_rate * 800000u;                     /* S95: target */
        cfg[4] = 0x00000000u;

        u32 mem[8];
        mem[0] = id2e;               mem[1] = 192u << 20;
        mem[2] = id34;               mem[3] = 0x002FD000u;
        mem[4] = id34 + 0x002FD000u; mem[5] = 0x005FA000u;
        mem[6] = id34 + 0x008F7000u; mem[7] = 0x00008000u;
        ((void (*)(const u32 *, const u32 *))(0x102BD934u | 1u))(cfg, mem);
        h[2] = 6u;

        /* Step 3 (S69): ring[6] already armed before ENTER_P3; wait 60ms & sync consumer cursor to live wr */
        lp_sleep(60u);

        typedef u32 (*hdmac_fn)(u32 dst, u32 src, u32 len);
        u32 stage_base   = id34 + 0x00900000u; /* S75: 9 isolated NV12 slots x 0x2FE000 (< 36 MiB ID34!) */
        u32 stage_idx    = 0u;                 /* 0..8 without division */
        u32 rd           = ring[17];
        u32 kick_ok      = 0u;
        u32 hdmac_err    = 0u;
        u32 t_rec0       = *(const volatile u32 *)CM_MS_CLOCK;
        u32 t_first_f    = 0u;
        u32 t_last_f     = 0u;
        u32 last_kick_ms = 0u;
        u32 cancelled    = 0u;
        u32 mod3         = 0u;
        u32 last_dst_y   = 0u;
        u32 last_dst_uv  = 0u;
        u32 max_rec_ms   = 4050u;                        /* S85 */
        u32 s80_lw       = rd;                 /* S80: last ring[17] seen */
        s91_age_t s91_age;                     /* S91 */
        s91_age.wr = rd; s91_age.pub = 0u; s91_age.poll = t_rec0;
        if (s80) { s80[2] = t_rec0; s80[5] = rd; s80[6] = 0u; }
        p->toast_until = t_rec0 + s89_ms;                /* S90 */

        /* Step 4 (S69 Col-4 29.97p + Full 4-Row Exit-Diff + FASP_XDMAC 21ms/f + 3-frame aligned stop) */
        while (h[4] < feed_target && h[11] < want_frames) {
            u32 now_ms = *(const volatile u32 *)CM_MS_CLOCK;
            u32 elap_ms = now_ms - t_rec0;
            {   /* S85: full press -> stock shot is running; release, switch off or cap -> cancel */
                u32 s85_s1 = *(const volatile u32 *)0xC18A8A24u;
                u32 s85_s2 = *(const volatile u32 *)0xC18A8A28u;
                (void)s87_t2;
                if (s85_s2 != 0u || *(const volatile u8 *)0xC18A7D39u != 9u) {   /* S88: stop at once, never hold the shot */
                    s85_shot = 1u;
                    break;
                }
                if ((!p->enabled || (s85_s1 == 0u && s85_s2 == 0u) || elap_ms > max_rec_ms)) {
                    if (elap_ms > max_rec_ms && p->enabled && s85_s1 != 0u) s87_capped = 1u;   /* S87 */
                    cancelled = 1u;
                    break;
                }
                if (elap_ms >= s89_ms && s85_s1 != 0u && s87_real >= 10u && ring[9] == 0u &&
                    *(const volatile u8 *)0xC23A9338u == 2u && *(const volatile u8 *)0xC23A9339u == 0u &&
                    *(const volatile u32 *)0xC23AA798u == 0u) {
                    s89_auto = 1u;                       /* S89: shoot without a full press */
                    s85_shot = 1u;
                    break;
                }
            }

            s54_drain_gop_and_ack(h, st);

            /* Keep H.264 kick cadence healthy (>=30ms) even while waiting for next ID1D frame */
            if (h[4] >= 6u && (last_kick_ms == 0u || (now_ms - last_kick_ms) >= 20u)) {
                last_kick_ms = now_ms;
                kick_ok += ((u32 (*)(void))(0x102BD944u | 1u))();
                h[23] = kick_ok;
                s54_drain_gop_and_ack(h, st);
            }

            /* S75: 9-slot backpressure (<8 in-flight -> H.264 bank returns never stall ID1D draining!) */
            u32 in_flight = h[4] - h[5];
            if (in_flight >= 8u) {
                lp_sleep(2u);
                continue;
            }

            /* S78: Strict 2-slot safe window (never reads wr-3 ISP-overwritten slot -> 0 reversals!) */
            u32 wr = ring[17];
            if (s80 && wr != s80_lw) {         /* S80: producer arrival as seen by the consumer */
                s80_lw = wr;
                if (s80[4] < 600u) {             /* S81: L[1880..] holds the index table */
                    u32 *a = s80 + 528u + s80[4] * 2u;
                    a[0] = *(const volatile u32 *)CM_MS_CLOCK;
                    a[1] = wr;
                    s80[4] += 1u;
                }
            }
            u32 avail = wr - rd;
            if (!s91_ready(&s91_age, wr, rd)) {          /* S91: nothing new, or still being written */
                lp_sleep(2u);
                continue;
            }
            u32 s80_rd0 = rd;
            if (avail > 2u) rd = wr - 2u;
            u32 cand = ring[21u + (rd & 15u)];
            rd += 1u;
            ring[18] = rd;
            u32 *s80_e = 0;
            if (s80 && s80[3] < 128u) {        /* S80: one pick */
                s80_e = s80 + 16u + s80[3] * 4u;
                s80_e[0] = *(const volatile u32 *)CM_MS_CLOCK;
                s80_e[1] = (s80_rd0 & 0xFFFu) | ((wr & 0xFFFu) << 12)
                         | ((cand >= S54_ID1D_LO && cand < S54_ID1D_HI) ? (1u << 24) : 0u)
                         | ((avail > 2u) ? (1u << 25) : 0u);
                s80_e[2] = 0u;
                s80_e[3] = 0u;
                s80[3] += 1u;
            }
            if (cand < S54_ID1D_LO || cand >= S54_ID1D_HI) continue;

            {
                u32 off = cand - S54_ID1D_LO;
                for (u32 si = 0u; si < 5u; ++si) {
                    if (off == si * S54_ID1D_STRIDE) { h[27] |= (1u << si); break; }
                }
            }

            /* S75: FASP_XDMAC 0x101EC02A copy into 9-slot isolated ID34 ring (stride 0x002FE000, 64B-aligned) */
            u32 slot   = stage_idx;
            u32 dst_y  = stage_base + slot * 0x002FE000u;
            u32 dst_uv = dst_y + 0x00200000u;
            u32 t_cap  = *(const volatile u32 *)CM_MS_CLOCK;
            u32 rcy    = ((hdmac_fn)(S61_HDMAC_COPY | 1u))(dst_y,  cand,                   0x001FA400u);
            u32 s81_ty = *(const volatile u32 *)CM_MS_CLOCK;   /* S81: copy timing split */
            u32 rcuv   = ((hdmac_fn)(S61_HDMAC_COPY | 1u))(dst_uv, cand + S54_ID1D_UV_OFF, 0x000FD200u);
            u32 s81_tu = *(const volatile u32 *)CM_MS_CLOCK;
            if (rcy != 0u || rcuv != 0u) {
                hdmac_err += 1u;
                continue;
            }

            u32 fdesc[5];
            fdesc[0] = (1080u << 16) | 1920u;
            fdesc[1] = dst_y;
            fdesc[2] = 1920u;
            fdesc[3] = dst_uv;
            fdesc[4] = 1920u;

            u32 ok = ((u32 (*)(const u32 *))(0x102BD948u | 1u))(fdesc);
            if (s80_e) {                       /* S80: copy + submit finished */
                s80_e[2] = *(const volatile u32 *)CM_MS_CLOCK;
                u32 s81_dy = s81_ty - t_cap, s81_du = s81_tu - s81_ty;
                if (s81_dy > 127u) s81_dy = 127u;
                if (s81_du > 255u) s81_du = 255u;
                s80_e[3] = (ok ? 1u : 0u) | (s81_dy << 1) | (s81_du << 8) | ((h[4] & 0xFFu) << 16) | (stage_idx << 24);
            }
            if (ok && s80 && h[4] < 160u) s80[1880u + h[4]] = rd - 1u;   /* S81: index of this fed frame */
            if (ok) s87_real += 1u;                      /* S87 */
            if (ok) {
                /* S75: advance 9-slot ring (0..8 without division) ONLY after 0x102BD948 accepts! */
                stage_idx += 1u;
                if (stage_idx >= 9u) stage_idx = 0u;
                h[4] += 1u;
                mod3 += 1u;
                if (mod3 == 3u) mod3 = 0u;
                last_dst_y  = dst_y;
                last_dst_uv = dst_uv;
                if (h[4] == 1u) t_first_f = t_cap;
                t_last_f = t_cap;
            }

            /* Strictly >=30ms between kick starts -> zero Bank-2 stall! */
            u32 tk = *(const volatile u32 *)CM_MS_CLOCK;
            if (h[4] >= 6u && (last_kick_ms == 0u || (tk - last_kick_ms) >= 20u)) {
                last_kick_ms = tk;
                kick_ok += ((u32 (*)(void))(0x102BD944u | 1u))();
                h[23] = kick_ok;
            }
            s54_drain_gop_and_ack(h, st);

        }

        if (!s85_shot && !cancelled) {                   /* S88: frame budget used up: same as the 4 s cap */
            cancelled = 1u;
            if (p->enabled && *(const volatile u32 *)0xC18A8A24u != 0u) s87_capped = 1u;
        }
        /* Step 5 (S78 ZERO-GAP TAIL-FLUSH!):
         * Fire 24MP shutter FIRST, then feed 3 final frames while shutter mechanism prepares (~80-100ms):
         *   - Pushes the last 3 real pre-shutter frames OUT of HW H.264's 3-frame pipeline into the MP4!
         *   - Captures live ID1D frames right up to shutter opening; once CaptureService starts exposing,
         *     clones the last clean ID34 frame into a fresh slot so mod3==0 & zero black frames! */
        u32 do_shoot = (!cancelled && s85_shot) ? 1u : 0u;   /* S85: the stock shot fired by itself */
        if (!do_shoot) p->toast_mode = 0u;               /* S92: cancelled: bar off now, the stop may take a while */
        u32 dcf_before = s85_dcf0;
        u32 tail_live = 0u;
        {
            if (do_shoot) {
                h[1]  = 3u;
                p->toast_prog = 0x100u + 4u;             /* S90: amber from here */
                p->toast_mode = (s87_real >= 10u) ? LP_POP_SAVE : 0u;   /* S93: no clip, no bar */
                h[28] = dcf_before;
                h[18] = *(const volatile u32 *)CM_MS_CLOCK;
                if (s89_auto && *(const volatile u32 *)0xC18A8A28u == 0u) {
                    ring[9] = 2u;                        /* S89: the gate lets exactly this 1B through */
                    __asm__ volatile ("dsb sy" ::: "memory");
                    s89_t = c140_mark(h[18]);                /* C140 */
                    ((void (*)(u32, u32))(0x10061A5Au | 1u))(1u, 0x10063707u);
                }
            }
            u32 s85_tail = 3u + ((mod3 == 0u) ? 0u : (3u - mod3));   /* S85: end on a 3-frame bank */
            while (h[4] + s85_tail < 9u) s85_tail += 3u;  /* S92: fewer frames leave the stop to the 3 s timer */
            if (last_dst_y == 0u) {                      /* S87: nothing fed: clone stage slot 0 to flush */
                last_dst_y  = S54_ID1D_LO;                    /* S88: ID1D slot 0, never the stage slot itself */
                last_dst_uv = S54_ID1D_LO + S54_ID1D_UV_OFF;
            }
            if (last_dst_y != 0u) {
                for (u32 tf = 0u; tf < s85_tail; ++tf) {
                    s89_poll(ring, &s89_t, dcf_before, s80, 0u);
                    /* Wait for a free ID34 ring slot (<8 in-flight, max 60ms) */
                    for (u32 tw = 0u; tw < 30u && (h[4] - h[5]) >= 8u; ++tw) {
                        s54_drain_gop_and_ack(h, st);
                        lp_sleep(2u);
                    }
                    if ((h[4] - h[5]) >= 8u) break;

                    u32 src_y = 0u, src_uv = 0u, is_live = 0u;
                    /* Try up to 36ms for a fresh live ID1D frame ONLY while CaptureService is still in LV */
                    for (u32 tw = 0u; tw < 18u; ++tw) {
                        s54_drain_gop_and_ack(h, st);
                        if (*(const volatile u8 *)0xC18A7D39u != 9u || *(const volatile u8 *)0xC23A9338u != 2u) break;
                        u32 wr = ring[17];
                        u32 avail = wr - rd;
                        if (s91_ready(&s91_age, wr, rd)) {   /* S91 */
                            if (avail > 2u) rd = wr - 2u;
                            u32 cand = ring[21u + (rd & 15u)];
                            rd += 1u;
                            ring[18] = rd;
                            if (cand >= S54_ID1D_LO && cand < S54_ID1D_HI) {
                                src_y = cand;
                                src_uv = cand + S54_ID1D_UV_OFF;
                                is_live = 1u;
                                break;
                            }
                        }
                        lp_sleep(2u);
                    }
                    if (!is_live) {
                        src_y = last_dst_y;
                        src_uv = last_dst_uv;
                    }

                    u32 slot   = stage_idx;
                    u32 dst_y  = stage_base + slot * 0x002FE000u;
                    u32 dst_uv = dst_y + 0x00200000u;
                    u32 t_cap  = *(const volatile u32 *)CM_MS_CLOCK;
                    u32 rcy    = ((hdmac_fn)(S61_HDMAC_COPY | 1u))(dst_y,  src_y,  0x001FA400u);
                    u32 rcuv   = ((hdmac_fn)(S61_HDMAC_COPY | 1u))(dst_uv, src_uv, 0x000FD200u);
                    if (rcy != 0u || rcuv != 0u) {
                        hdmac_err += 1u;
                        break;
                    }
                    u32 fdesc[5];
                    fdesc[0] = (1080u << 16) | 1920u;
                    fdesc[1] = dst_y;
                    fdesc[2] = 1920u;
                    fdesc[3] = dst_uv;
                    fdesc[4] = 1920u;
                    u32 ok = ((u32 (*)(const u32 *))(0x102BD948u | 1u))(fdesc);
                    if (ok && s80 && h[4] < 160u) s80[1880u + h[4]] = is_live ? (rd - 1u) : 0xFFFFFFFEu;   /* S81 */
                    if (ok) {
                        stage_idx += 1u;
                        if (stage_idx >= 9u) stage_idx = 0u;
                        h[4] += 1u;
                        mod3 += 1u;
                        if (mod3 == 3u) mod3 = 0u;
                        if (is_live) {
                            last_dst_y  = dst_y;
                            last_dst_uv = dst_uv;
                            t_last_f    = t_cap;
                            tail_live  += 1u;
                        }
                    }
                    u32 tk = *(const volatile u32 *)CM_MS_CLOCK;
                    if ((tk - last_kick_ms) >= 20u) {
                        last_kick_ms = tk;
                        kick_ok += ((u32 (*)(void))(0x102BD944u | 1u))();
                        h[23] = kick_ok;
                    }
                    s54_drain_gop_and_ack(h, st);
                }
            }
            h[29] = 1u | (tail_live << 16);
        }

        u32 tick_delta = 1050u;
        if (h[4] > 1u && t_last_f > t_first_f) {
            u32 real_f = h[4] - (3u - tail_live);
            if (real_f < 2u) real_f = h[4];
            tick_delta = s61_udiv((t_last_f - t_first_f) * 30u, real_f - 1u);
            if (tick_delta < 1001u) tick_delta = 1001u;
            if (tick_delta > 3000u) tick_delta = 3000u;
        }
        h[25] = (hdmac_err << 16) | (tick_delta & 0xFFFFu);
        if (s80) {                             /* S80: shot summary */
            s80[7]  = h[29] | (s89_auto << 8);           /* S89 */
            s80[8]  = h[4];
            s80[9]  = tick_delta;
            s80[10] = hdmac_err;
            s80[11] = kick_ok;
            s80[12] = *(const volatile u32 *)CM_MS_CLOCK;
            __asm__ volatile ("dsb sy" ::: "memory");
        }

        ((int (*)(u32, u32))0x10035E48u)(0u, 0u); s96_hi = 0u;   /* S96: the rest is not urgent */
        /* Step 5B: Disarm ID1D gate */
        ring[6] = 0u;
        __asm__ volatile ("dsb sy" ::: "memory");
        h[2] = 7u;

        /* Step 6 (S58 FAST STOP, runs in parallel with 24MP exposure!): */
        ((void (*)(void))(0x102BD938u | 1u))();
        u32 stop_kick_ms = *(const volatile u32 *)CM_MS_CLOCK;
        for (u32 w = 0u; w < 1000u && !h[7]; ++w) {      /* S89: longer than the stock 3000 stop timer */
            s89_poll(ring, &s89_t, dcf_before, s80, 0u);
            s54_drain_gop_and_ack(h, st);
            if (h[7]) break;
            u32 sw = *(const volatile u32 *)CM_MS_CLOCK;
            if ((sw - stop_kick_ms) >= 35u) {
                stop_kick_ms = sw;
                kick_ok += ((u32 (*)(void))(0x102BD944u | 1u))();
                h[23] = kick_ok;
                s54_drain_gop_and_ack(h, st);
                if (h[7]) break;
            }
            lp_sleep(5u);
        }
        s54_drain_gop_and_ack(h, st);
        h[2] = 9u;

        if (!h[7]) {                                     /* S87: close the encoder and leave P3 anyway */
            ring[9] = 0u; h[3] = 0xE9u;
            p->toast_mode = LP_POP_ERR; p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 2000u;
            do_shoot = 0u;
            s87_capped = 0u;
            s89_poll(ring, &s89_t, dcf_before, s80, 1u); /* S89: the close below may not return */
        }

        /* Cleanup HW H.264 & release clocks immediately (~5ms) */
        c140_close(p, ring, st, h, &s89_t, dcf_before, s80);   /* C140: was 0x102BD93C */
        ((void (*)(u32, u32))(0x102BD930u | 1u))(orig0, orig1);
        ((void (*)(void))(0x10546442u | 1u))();
        h[2] = 10u;
        while (s89_t != 0u) {                            /* S89: at most 1.5 s after the release */
            s89_poll(ring, &s89_t, dcf_before, s80, 0u);
            if (s89_t != 0u) lp_sleep(5u);
        }

        /* Step 7: If user cancelled early, exit P3 -> P2 cleanly without shooting! */
        if (!do_shoot) {
            h[29] = 2u;
            g = st[2] + 1u; st[2] = g; st[10] = *(const volatile u32 *)CM_MS_CLOCK; st[1] = S38D_ST_EXITING;
            __asm__ volatile ("dsb sy" ::: "memory");
            if (lp_capsvc_enq_safe(S38D_CMD_EXIT_P3, g, (u32)st)) {
                for (u32 w = 0u; w < 200u && st[1] == S38D_ST_EXITING; ++w) lp_sleep(10u);
            } else st[1] = S38D_ST_OWNED;   /* C140: not queued: the tick sends it again */

        for (u32 s87_r = 0u; s87_r < 10u && st[1] == S38D_ST_FAULT && st[3] == 0xE4u; ++s87_r) {   /* S88: cancel path too */
            if (*(const volatile u8 *)0xC2665C0Cu == 2u) {
                for (u32 w = 0u; w < 100u; ++w) {
                    if (*(const volatile u32 *)(0xC2665ACCu + 0x2Eu * 4u) == 0u &&
                        *(const volatile u32 *)(0xC2665ACCu + 0x34u * 4u) == 0u &&
                        *(const volatile u32 *)0xC18C6CE4u == 0u) {
                        st[3] = 0u; st[5] += 1u; st[1] = S38D_ST_NONE; break;
                    }
                    lp_sleep(20u);
                }
                break;
            }
            lp_sleep(300u);
            g = st[2] + 1u; st[2] = g; st[10] = *(const volatile u32 *)CM_MS_CLOCK; st[3] = 0u;
            st[1] = S38D_ST_EXITING;
            __asm__ volatile ("dsb sy" ::: "memory");
            if (!lp_capsvc_enq_safe(S38D_CMD_EXIT_P3, g, (u32)st)) { st[1] = S38D_ST_FAULT; st[3] = 0xE5u; break; }
            for (u32 w = 0u; w < 200u && st[1] == S38D_ST_EXITING; ++w) lp_sleep(10u);
        }
            if (h[3] != 0xE9u) p->toast_mode = 0u;
            ring[9] = 0u; h[1] = s87_capped ? 0u : 6u;   /* S87: cap -> next segment at once */
            continue;
        }

        /* User already heard CLICK & released finger! Now allocate exact Annex-B & copy from ID2E! */
        u8 *ab_buf = s67_copy_id2e_to_bs(h, st);
        u32 s91_tc = *(const volatile u32 *)CM_MS_CLOCK;

        /* Wait until CaptureService is idle (phs==9 && cscs_st==2) then cleanly EXIT_P3 -> P2 */
        for (u32 w = 0u; w < 300u; ++w) {
            if (*(const volatile u8 *)0xC18A7D39u == 9u && *(const volatile u8 *)0xC23A9338u == 2u) break;
            lp_sleep(10u);
        }
        if (s80) s80[13] = *(const volatile u32 *)CM_MS_CLOCK;   /* S89 timing */
        lp_sleep(300u);                                  /* S85: let the stock shot settle (S83/S84) */
        g = st[2] + 1u;
        st[2]  = g;
        st[10] = *(const volatile u32 *)CM_MS_CLOCK;
        st[1]  = S38D_ST_EXITING;
        __asm__ volatile ("dsb sy" ::: "memory");
        if (!lp_capsvc_enq_safe(S38D_CMD_EXIT_P3, g, (u32)st)) {
            if (ab_buf) FW(free_fn, FW_FREE)(ab_buf);
            st[1] = S38D_ST_OWNED;                       /* C140: not queued: the tick sends it again */
            ring[9] = 0u; h[3] = 0xEAu; h[1] = 4u;
            p->toast_mode = LP_POP_ERR; p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 2000u;
            continue;
        }
        for (u32 w = 0u; w < 200u && st[1] == S38D_ST_EXITING; ++w) lp_sleep(10u);

        for (u32 s87_r = 0u; s87_r < 10u && st[1] == S38D_ST_FAULT && st[3] == 0xE4u; ++s87_r) {   /* S87 */
            if (*(const volatile u8 *)0xC2665C0Cu == 2u) {
                for (u32 w = 0u; w < 100u; ++w) {
                    if (*(const volatile u32 *)(0xC2665ACCu + 0x2Eu * 4u) == 0u &&
                        *(const volatile u32 *)(0xC2665ACCu + 0x34u * 4u) == 0u &&
                        *(const volatile u32 *)0xC18C6CE4u == 0u) {
                        st[3] = 0u; st[5] += 1u; st[1] = S38D_ST_NONE; break;
                    }
                    lp_sleep(20u);
                }
                break;
            }
            lp_sleep(300u);
            g = st[2] + 1u; st[2] = g; st[10] = *(const volatile u32 *)CM_MS_CLOCK; st[3] = 0u;
            st[1] = S38D_ST_EXITING;
            __asm__ volatile ("dsb sy" ::: "memory");
            if (!lp_capsvc_enq_safe(S38D_CMD_EXIT_P3, g, (u32)st)) { st[1] = S38D_ST_FAULT; st[3] = 0xE5u; break; }
            for (u32 w = 0u; w < 200u && st[1] == S38D_ST_EXITING; ++w) lp_sleep(10u);
        }
        h[2]  = 11u;
        if (s80) s80[14] = *(const volatile u32 *)CM_MS_CLOCK;   /* S89 timing */
        h[21] = (*(const volatile u8 *)0xC2665C0Cu) | ((*(const volatile u8 *)0xC18A7D64u) << 8);
        if (st[1] != S38D_ST_NONE) {
            if (ab_buf) FW(free_fn, FW_FREE)(ab_buf);
            ring[9] = 0u; h[3] = 0xEBu; h[1] = 4u;
            p->toast_mode = LP_POP_ERR; p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 2000u;
            continue;
        }
        h[2] = 12u;

        /* Wait up to 4s for 24MP DCF number to advance (usually already advanced during ID2E copy!) */
        u32 photo_num = dcf_before;
        for (u32 w = 0u; w < 80u; ++w) {
            photo_num = *(const volatile u16 *)LP_DCF_LASTNUM_ADDR;
            if (photo_num != dcf_before) break;
            lp_sleep(50u);
        }
        h[28] = dcf_before | (photo_num << 16);
        ring[9] = 0u;

        /* Step 9 (S69 Task 16-C): Two-Pass Streaming MP4/LVP writer (ZERO second multi-MB MP4 alloc!) */
        u32 ab_len = h[26];
        if (s80) s80[15] = *(const volatile u32 *)CM_MS_CLOCK;   /* S89 timing */
        if (photo_num != dcf_before && ab_buf && ab_len > 1024u && s87_real >= 10u) {   /* S87 */
            u32 folder = *(const volatile u16 *)LP_DCF_FOLDER_ADDR;
            u8 *mp4 = (u8 *)FW(alloc_fn, FW_ALLOC)(8192u, 0); /* ONLY 8 KiB for moov! */
            s54_sample_t *samps = (s54_sample_t *)FW(alloc_fn, FW_ALLOC)(192u * sizeof(s54_sample_t), 0);
            if (mp4 && samps) {
                u32 mdat_payload = 0u, moov_len = 0u, mp4_len = 0u, mux_frames = 0u;
                u32 s81_last_t = 0u;
                u32 mrc = s69_plan_mp4((const u8 *)ab_buf, ab_len, samps, 192u,
                                       mp4, 8192u, tick_delta,
                                       &mdat_payload, &moov_len, &mp4_len, &mux_frames,
                                       s80 ? (const u32 *)(s80 + 1880u) : (const u32 *)0,
                                       t_last_f - t_first_f, &s81_last_t);
                h[22] = mrc;
                h[9]  = mp4_len;
                h[10] = mux_frames;
                p->toast_prog = 0x100u + 8u;

                if (mrc == 0u && mp4_len > 1024u && mux_frames > 0u) {
                    u32 frame_us = s61_udiv(tick_delta * 1000u, 30u);
                    u32 key_us = s81_last_t ? s61_udiv(s81_last_t * 100u, 3u)   /* S81: start of last sample */
                                            : ((mux_frames > 1u) ? ((mux_frames - 1u) * frame_us) : 0u);
                    u32 lvp_num = 0u;
                    u32 wrc = s69_merge_jpg_stream_mp4(p, folder, photo_num, ab_buf, samps, mux_frames,
                                                       mdat_payload, mp4, moov_len, mp4_len, key_us, &lvp_num);
                    h[24] = wrc;
                    if (wrc == 0u) {
                        h[12] += 1u;
                        h[13] = lvp_num;
                        p->saved_cnt += 1u;
                        p->last_photo_num = lvp_num;
                        p->last_mp4_bytes = mp4_len;
                        p->toast_mode = LP_POP_OK;
                        p->toast_prog = 16u;
                        p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 2500u;
                    } else {
                        p->err_code = wrc;
                        p->toast_mode = LP_POP_ERR;
                        p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 2500u;
                    }
                } else {
                    h[24] = 0xD2u;
                    p->toast_mode = LP_POP_ERR;
                    p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 2500u;
                }
            } else {
                h[22] = 0xD1u;
                p->toast_mode = LP_POP_ERR;
                p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 2500u;
            }
            if (samps) FW(free_fn, FW_FREE)(samps);
            if (mp4)   FW(free_fn, FW_FREE)(mp4);
        } else if (s87_real >= 10u) {
            p->toast_mode = LP_POP_ERR;
            p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 2000u;
        } else {
            p->toast_mode = 0u;                          /* S93: too short for a clip: just the stock photo */
        }
        if (ab_buf) FW(free_fn, FW_FREE)(ab_buf);

        h[20] = *(const volatile u32 *)CM_MS_CLOCK;
        h[2]  = 16u;
        if (s80 && s87_real >= 10u) {                    /* S90, S93 */
            u32 *t = s80 + 1728u + (h[317] & 7u) * 16u;
            t[0] = h[317] | (s89_auto << 31); t[1] = h[18]; t[2] = s80[6]; t[3] = h[19];
            t[4] = s80[13]; t[5] = s80[14]; t[6] = s80[15];
            t[7] = p->last_sw_ms; t[8] = p->last_merge_ms; t[9] = h[20];
            t[10] = p->last_total_ms | ((p->diag_lv_pack & 15u) << 28);   /* S97 */ t[11] = h[9]; t[12] = h[28]; t[13] = h[24] | (h[10] << 16);
            t[14] = p->write_flags | (h[319] == 0xD3A00001u ? 0x100u : 0u) | (s96_rc == 0u ? 0x200u : 0u) | (s95_rate << 16) | (s95_blk << 24); t[15] = s91_tc;   /* S91 */
        }
        /* Wait until user releases S2 before re-arming next shot */
        for (u32 w = 0u; w < 200u && *(const volatile u32 *)(0xC18A8A0Cu + 0x1Cu) == 1u; ++w) lp_sleep(20u);
        h[1] = 6u;                                       /* S85: re-arm after S1 release */
    }
}

/* S36: Native 0x9207 InitiateCaptureRecInMedia (param1=0xFFFFFFFF no-AF, param2=0 save to SD; A14/X4 verified) */
IMG_FN static u32 lp_release_9207(void)
{
    u32 req[8], r, code;
    for (u32 i = 0u; i < 8u; ++i) req[i] = 0u;
    ((volatile u16 *)req)[3] = 0x9207u;
    req[3] = 0xFFFFFFFFu;
    ((void (*)(u32 *, u32))0x10317623u)(req, LP_BT_SESSION);
    ((void (*)(u32))0x103565C1u)(1u);
    ((void (*)(u32))0x1030872Fu)(req[2]);
    r = ((u32 (*)(u32, u32))(LP_FN_BT_START | 1u))(LP_BT_SESSION, *(volatile u32 *)LP_BT_PARAM);
    code = ((u32 (*)(u32, u32))0x1031752Bu)(r, 2u) & 0xFFFFu;
    if (code == 0x2001u) {
        ((void (*)(u32))0x1031B781u)(1u);
        ((void (*)(u32))0x1031B77Bu)(((volatile u32 *)LP_BT_SESSION)[2] ? 2u : 1u);
    } else {
        ((void (*)(u32))0x1030872Fu)(0u);
    }
    ((void (*)(void))0x10356603u)();
    return (r & 0xFFFFu) | (code << 16);
}

/* S38-A: Single unified cleanup path — only releases resources owned by THIS transaction,
 * verifies 0x2400 readback, and locks fault_locked on any error/timeout so no auto-restart occurs. */
IMG_FN static u32 lp_s38_cleanup(lp_t *p, u32 owned_pc, u32 owned_rec, u32 orig_lever, u8 orig_d1a6, u32 err)
{
    if (owned_rec && ((u32 (*)(void))(LP_FN_IS_REC | 1u))()) {
        p->last_end_rc = ((u32 (*)(void))(LP_FN_END_MOVIE | 1u))();
        for (u32 w = 0u; w < 20u; ++w) {
            if (!((u32 (*)(void))(LP_FN_IS_REC | 1u))()) break;
            lp_sleep(50u);
        }
    }
    if (owned_pc) {
        /* Respect physical lever changes made by user during the transaction */
        u32 cur_lever = *(const volatile u32 *)LP_RAM_168C_ADDR & 0xFFu;
        if (cur_lever == orig_lever) {
            ((u32 (*)(const u8 *))(LP_FN_D1A6_SET | 1u))(&orig_d1a6);
            lp_sleep(120u);
        }
        __atomic_store_n(&p->in_rec_ui, 0u, __ATOMIC_RELEASE);
        p->black_trace[5] += 1u;
        lp_pc_mode(0u);
        u32 mode = 1u;
        for (u32 w = 0u; w < 20u; ++w) {
            p->s38_pc_after_exit = lp_pc_observe(0, 0, &mode);
            if (mode == 0u) break;
            lp_sleep(50u);
        }
        if (mode != 0u && err == 0u) err = 0xE6u;
    } else {
        __atomic_store_n(&p->in_rec_ui, 0u, __ATOMIC_RELEASE);
    }
    p->s38_t_restored = *(const volatile u32 *)CM_MS_CLOCK;
    if (err != 0u) p->s38_fault_locked = 1u;
    return err;
}

/* S38-B / P0+P1: 100% read-only passive shutter mirror (+0x18..+0x34 incl +0x2C!) & ELBL/ID1C ring observer */
IMG_FN static void lp_s38_shutter_probe(lp_t *p, bt_t *bt)
{
    u32 now  = *(const volatile u32 *)CM_MS_CLOCK;
    u32 cb1  = *(const volatile u32 *)0xC1811710u;
    u32 cb2  = *(const volatile u32 *)0xC1811A40u;
    u32 phs  = *(const volatile u8 *)0xC18A7D39u;
    u32 dcf  = *(const volatile u16 *)LP_DCF_LASTNUM_ADDR;
    u32 capf = *(const volatile u8 *)0xC18C68B1u | ((cb2 != 0u) ? 0x100u : 0u);
    /* Read 0xC1F9962C + 0x18..0x34 (w6..w13), specifically including +0x2C read by 0x10089CF6! */
    u32 w6   = *(const volatile u32 *)(0xC1F9962Cu + 0x18u);
    u32 w7   = *(const volatile u32 *)(0xC1F9962Cu + 0x1Cu);
    u32 w8   = *(const volatile u32 *)(0xC1F9962Cu + 0x20u);
    u32 w9   = *(const volatile u32 *)(0xC1F9962Cu + 0x24u);
    u32 w10  = *(const volatile u32 *)(0xC1F9962Cu + 0x28u);
    u32 w11  = *(const volatile u32 *)(0xC1F9962Cu + 0x2Cu);
    u32 w12  = *(const volatile u32 *)(0xC1F9962Cu + 0x30u);
    u32 w13  = *(const volatile u32 *)(0xC1F9962Cu + 0x34u);
    u32 sig  = w8 ^ w9 ^ w10 ^ w11 ^ w12 ^ w13 ^ capf ^ (phs << 24) ^ (bt->lp_rel_seq << 16) ^ dcf;

    p->s38_magic = 0x53383844u;
    if (p->s38_btn_count == 0u || sig != p->s38_btn_last_sig) {
        u32 idx = p->s38_btn_count & 63u;
        u32 *e = p->s38_btn_ring[idx];
        e[0]  = now;
        e[1]  = cb1;
        e[2]  = phs | ((bt->lp_rel_seq & 0xFFu) << 8) | (dcf << 16);
        e[3]  = capf;
        e[4]  = w6;
        e[5]  = w7;
        e[6]  = w8;
        e[7]  = w9;
        e[8]  = w10;
        e[9]  = w11;  /* +0x2C: read by 0x10089CF6! */
        e[10] = w12;
        e[11] = w13;
        p->s38_btn_last_sig = sig;
        p->s38_btn_count += 1u;
    }

    /* P1 parallel: ELBL / ID1C write-index (AEC), consume-cursor (AF0), col4 table (C236D7B0),
     * and IRQ #0x66 RAM dispatch state (C1D3A520) — 100% RAM read-only, NEVER touches MMIO IRQ regs! */
    if ((*(const volatile u32 *)LP_RAM_168C_ADDR & 0xFFu) == 0u) {
        u32 wr   = *(const volatile u32 *)0xC1886AECu;
        u32 rd   = *(const volatile u32 *)0xC1886AF0u;
        u32 wri  = wr; while (wri >= 6u) wri -= 6u;
        u32 rdi  = rd; while (rdi >= 6u) rdi -= 6u;
        u32 dy   = *(const volatile u32 *)0x20144210u;
        u32 ey   = *(const volatile u32 *)(0xC2352EDCu + 0x2Cu);
        u32 rwy  = *(const volatile u32 *)(0xC23519D0u + wri * 8u);
        u32 rry  = *(const volatile u32 *)(0xC23519D0u + rdi * 8u);
        u32 c4_0 = *(const volatile u32 *)(0xC236D7B0u + 0x10u);
        u32 c4_1 = *(const volatile u32 *)(0xC236D7B0u + 0x14u);
        u32 iq0  = *(const volatile u32 *)(0xC1D3A520u + 0x00u);
        u32 iq1  = *(const volatile u32 *)(0xC1D3A520u + 0x04u);
        u32 c1c  = *(const volatile u32 *)0xC1886AF4u & 0xFFu;
        u32 esig = (wr << 20) ^ (rd << 12) ^ dy ^ ey ^ c4_0 ^ iq0 ^ iq1 ^ (phs << 24);

        if (p->s38_elbl_count == 0u) {
            p->s38_p1_snap[0]  = *(const volatile u32 *)0xC18C6994u;
            p->s38_p1_snap[1]  = *(const volatile u32 *)0xC18C6998u;
            p->s38_p1_snap[2]  = *(const volatile u32 *)0xC1801B90u;
            p->s38_p1_snap[3]  = *(const volatile u32 *)0xC1801BD0u;
            p->s38_p1_snap[4]  = *(const volatile u32 *)0xC1801C10u;
            p->s38_p1_snap[5]  = *(const volatile u32 *)0xC1801C50u;
            for (u32 k = 0u; k < 8u; ++k) p->s38_p1_snap[6u + k] = *(const volatile u32 *)(0xC236D7B0u + k * 4u);
            p->s38_p1_snap[14] = *(const volatile u32 *)0xC23519C4u;
            p->s38_p1_snap[15] = 0x50313838u; /* '881P' */
        }

        if (p->s38_elbl_count == 0u || esig != p->s38_elbl_last_sig) {
            u32 idx = p->s38_elbl_count & 63u;
            u32 *e = p->s38_elbl_ring[idx];
            e[0]  = now;
            e[1]  = wr;
            e[2]  = rd;
            e[3]  = ey;
            e[4]  = dy;
            e[5]  = rwy;
            e[6]  = rry;
            e[7]  = c4_0;
            e[8]  = c4_1;
            e[9]  = iq0;
            e[10] = iq1;
            e[11] = phs | (c1c << 8);
            p->s38_elbl_last_sig = esig;
            p->s38_elbl_count += 1u;
        }
    }
}

/* S28: 100% read-only A0 unplugged P3 / ID1D / H.264 state-change snapshot logger (zero writes to Nikon state!) */
IMG_FN static void lp_a0_sample(lp_t *p, bt_t *bt)
{
    u32 now  = *(const volatile u32 *)CM_MS_CLOCK;
    u32 m168 = *(const volatile u32 *)LP_RAM_168C_ADDR & 0xFFu;
    u32 prof = *(const volatile u32 *)0xC2665C0Cu & 0xFFu;
    u32 d64  = *(const volatile u8 *)0xC18A7D64u;
    u32 phs  = *(const volatile u8 *)0xC18A7D39u;
    u32 grd  = *(const volatile u32 *)LP_RAM_FGUARD_ADDR;
    u32 phdl = *(const volatile u32 *)0xC18C6CE4u;
    u32 p00  = *(const volatile u32 *)(0xC2665ACCu + 0x00u * 4u);
    u32 p2e  = *(const volatile u32 *)(0xC2665ACCu + 0x2Eu * 4u);
    u32 p34  = *(const volatile u32 *)(0xC2665ACCu + 0x34u * 4u);
    u32 g1d  = *(const volatile u32 *)0xC18EDC74u;
    u32 y1d  = *(const volatile u32 *)0xC18EDEA0u;
    u32 used = *(const volatile u32 *)0xC1D7ED2Cu;
    u32 clk  = *(const volatile u32 *)0x04280080u;
    u32 dcf  = *(const volatile u16 *)LP_DCF_LASTNUM_ADDR;

    u32 sig1 = m168 ^ (prof << 8) ^ (d64 << 16) ^ (grd << 4) ^ phdl ^ p2e ^ p34;
    u32 sig2 = g1d ^ y1d ^ used ^ (clk & 0x1C0u) ^ dcf ^ (bt->lp_rel_seq << 16);
    u32 active_p3 = (prof == 3u || (clk & 0x1C0u) != 0x1C0u) ? 1u : 0u;
    u32 changed = (p->a0_count == 0u || sig1 != p->a0_last_sig1 || sig2 != p->a0_last_sig2) ? 1u : 0u;
    if (!changed && (!active_p3 || (now - p->a0_last_ms) < 1000u)) return;
    if (changed && p->a0_count != 0u && (now - p->a0_last_ms) < 50u) return;

    u32 idx = p->a0_count & 63u;
    u32 *e = p->a0_ring[idx];
    e[0]  = now;
    e[1]  = m168 | (prof << 8) | (d64 << 16) | (phs << 24);
    e[2]  = grd;
    e[3]  = phdl;
    e[4]  = p00;
    e[5]  = p2e;
    e[6]  = p34;
    e[7]  = (*(const volatile u32 *)0xC1886AF4u & 0xFFu) |
            ((*(const volatile u32 *)0xC1886B00u & 0xFFu) << 8) |
            ((u32)(*(const volatile u8 *)0xC18A7D3Bu) << 16) |
            ((u32)(*(const volatile u8 *)0xC18A7D3Fu) << 24);
    e[8]  = g1d;
    e[9]  = y1d;
    e[10] = *(const volatile u32 *)0xC23802D4u;
    e[11] = used;
    e[12] = (*(const volatile u32 *)0xC1D8A514u & 0xFFu) |
            ((*(const volatile u32 *)0xC1D8A8DCu & 0xFFu) << 8) |
            ((u32)(*(const volatile u8 *)0xC18A84DEu) << 16) |
            ((u32)(*(const volatile u8 *)0xC18A84E1u) << 24);
    e[13] = *(const volatile u32 *)0xC1D8A518u;
    e[14] = clk;
    e[15] = dcf | ((bt->lp_rel_seq & 0xFFu) << 16) | ((*(const volatile u32 *)0xC18C6D04u & 0xFFu) << 24);

    p->a0_last_ms   = now;
    p->a0_last_sig1 = sig1;
    p->a0_last_sig2 = sig2;
    p->a0_count    += 1u;
}

/* S38-F v1: Task-context 2.5s hold timer & single-ticket SUBMIT_ONCE arbiter (no H.264, no P1, no PC mode) */
IMG_FN static void lp_s38f_arbiter(lp_t *p)
{
    volatile u32 *ring = (volatile u32 *)p->reserved_s26;
    if (!ring || ring[0] != 0x44383353u) return;

    u32 pc      = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x2400u) & 0xFFu;
    u32 m168    = *(const volatile u32 *)LP_RAM_168C_ADDR & 0xFFu;
    u32 rec     = ((u32 (*)(void))(LP_FN_IS_REC | 1u))();
    u32 rel1d   = *(const volatile u8 *)(0xC23AA78Cu + 0x1Du);
    u32 rel22   = *(const volatile u8 *)(0xC23AA78Cu + 0x22u);
    u32 cscs_st = *(const volatile u8 *)0xC23A9338u;
    u32 cscs_gd = *(const volatile u8 *)0xC23A9339u;
    u32 blk     = *(const volatile u32 *)(0xC23AA78Cu + 0x0Cu);
    u32 st18    = *(const volatile u32 *)(0xC18A8A0Cu + 0x18u);
    u32 st1c    = *(const volatile u32 *)(0xC18A8A0Cu + 0x1Cu);
    u32 now     = *(const volatile u32 *)CM_MS_CLOCK;

    u32 env_ok = (p->enabled && !p->s38_fault_locked && pc == 0u && m168 == 0u && !rec &&
                  rel1d == 0u && rel22 == 0u && cscs_st == 2u && cscs_gd == 0u && blk == 0u) ? 1u : 0u;
    ring[8]  = p->enabled ? 1u : 0u; /* f_enable */
    ring[15] = env_ok;               /* f_env_ok */
    __asm__ volatile ("dmb ish" ::: "memory");

    u32 do_submit = 0u;
    u32 cpsr;
    __asm__ volatile ("mrs %0, cpsr\n\tcpsid i" : "=r"(cpsr) :: "memory");
    u32 fst = ring[9];
    if (fst == 1u) { /* HELD */
        if (!env_ok || st18 == 0u || st1c == 0u) {
            ring[9]   = 0u;           /* CANCELLED -> IDLE */
            ring[11]  = 0u;           /* clear pending S2 */
            ring[14] += 0x10000u;     /* cancel_cnt++ */
        } else if ((int)(now - ring[12]) >= 0) {
            ring[9]   = 2u;           /* SUBMIT_ONCE (one-shot!) */
            ring[6]   = now;          /* f_drain_ms */
            ring[14] += 0x100u;       /* submit_cnt++ */
            do_submit = 1u;
        }
    } else if (fst == 2u) { /* SUBMIT_ONCE watchdog (never retry!) */
        if ((now - ring[6]) > 250u) {
            ring[9] = 3u;             /* DRAIN */
        }
    } else if (fst == 3u) { /* DRAIN -> IDLE once S2 released & CSCS idle (or 3s) */
        if (st1c == 0u && (cscs_st == 2u || (now - ring[6]) > 3000u)) {
            ring[9]  = 0u;            /* IDLE */
            ring[11] = 0u;
        }
    }
    __asm__ volatile ("msr cpsr_c, %0" :: "r"(cpsr) : "memory");

    if (do_submit) {
        /* Re-enter stock Release worker task in exact native context */
        ((void (*)(u32, u32))(0x10061A5Au | 1u))(1u, 0x10063707u);
    }
}

/* ==========================================================================
 * Stage D: Lock-safe Active P3 Enter/Exit inside Stock CaptureService Task
 *   st[0]  = 0x50443833 ('38DP')
 *   st[1]  = state (0=NONE/P2, 1=ENTERING, 2=OWNED/P3, 3=EXITING, 4=FAULT)
 *   st[2]  = gen (monotonic request generation, max 1 in-flight)
 *   st[3]  = last_rc (0=OK, 0xE1=busy_enter, 0xE2=enter_commit_fail,
 *                     0xE3=exit_reacquire_blocked, 0xE4=exit_verify_fail,
 *                     0xE5=enq_lock_or_full, 0xE6=timeout)
 *   st[4]  = enter_ok_cnt
 *   st[5]  = exit_ok_cnt
 *   st[6]  = busy_enter_cnt
 *   st[7]  = enq_fail_cnt
 *   st[8]  = reacquire_block_cnt
 *   st[9]  = stale_cnt
 *   st[10] = req_ms
 *   st[11] = done_ms
 *   st[12] = owned_id2e
 *   st[13] = owned_id34
 *   st[14] = owned_id33
 *   st[15] = owned_id31
 *   st[16] = owned_phdl
 *   st[17] = exit_lock_8198
 *   st[18] = exit_lock_819c
 *   st[19] = exit_lock_81a0
 *   st[20] = exit_lock_fa4
 *   st[21] = last_prof_d64 (prof | (d64<<8) | (phs<<16) | (m168<<24))
 *   st[22] = idle_since_ms
 *   st[23] = closure_run_cnt
 * ========================================================================== */

#define S38D_ST_NONE      0u
#define S38D_ST_ENTERING  1u
#define S38D_ST_OWNED     2u
#define S38D_ST_EXITING   3u
#define S38D_ST_FAULT     4u

#define S38D_CMD_ENTER_P3 1u
#define S38D_CMD_EXIT_P3  2u

typedef struct {
    u32 buf;
    u8  entry_size;
    u8  pad[3];
    u32 cap;
    u32 count;
    u32 head;
    u32 mtx;
} s38d_capsvc_q_t;

/* Closure executed INSIDE stock CaptureService task (0x10152D20: blx slot[0]) */
IMG_FN __attribute__((noinline)) static void c140_closure_body(u32 *slot)
{
    if (!slot) return;
    u32 cmd = slot[2];
    u32 gen = slot[3];
    volatile u32 *st = (volatile u32 *)slot[4];
    if (!st || st[0] != 0x50443833u) return;
    if (gen != st[2]) {
        st[9] += 1u;
        return;
    }
    st[23] += 1u;

    typedef void (*build_req_fn)(u32 prof, u32 job, u32 *req);
    typedef u32  (*validate_fn)(u32 *req);
    typedef u32  (*commit_fn)(u32 *req);
    typedef void (*exit_p3_helper_fn)(void);

    u32 now = *(const volatile u32 *)CM_MS_CLOCK;

    if (cmd == S38D_CMD_ENTER_P3) {
        u32 prof = *(const volatile u8 *)0xC2665C0Cu;
        u32 m168 = *(const volatile u32 *)LP_RAM_168C_ADDR & 0xFFu;
        u32 phs  = *(const volatile u8 *)0xC18A7D39u;
        u32 d64  = *(const volatile u8 *)0xC18A7D64u;
        if (prof != 2u || m168 != 0u || phs != 9u || d64 != 0u) {
            st[6] += 1u;
            st[3]  = 0xE1u;
            st[1]  = S38D_ST_NONE;
            return;
        }
        u32 req[3];
        req[0] = 0u; req[1] = 0u; req[2] = 0u;
        ((build_req_fn)(0x10152DDCu | 1u))(3u, 0u, req);
        /* Stage D Guard: validate BEFORE touching D64! */
        u32 vok = ((validate_fn)(0x10141D16u | 1u))(req);
        if (!vok) {
            st[6] += 1u;
            st[3]  = 0xE1u;
            st[1]  = S38D_ST_NONE;
            return;
        }
        u32 cok = ((commit_fn)(0x10141D82u | 1u))(req);
        u32 nprof = *(const volatile u8 *)0xC2665C0Cu;
        u32 id2e  = *(const volatile u32 *)(0xC2665ACCu + 0x2Eu * 4u);
        u32 id34  = *(const volatile u32 *)(0xC2665ACCu + 0x34u * 4u);
        u32 id33  = *(const volatile u32 *)(0xC2665ACCu + 0x33u * 4u);
        u32 id31  = *(const volatile u32 *)(0xC2665ACCu + 0x31u * 4u);
        u32 phdl  = *(const volatile u32 *)0xC18C6CE4u;

        st[12] = id2e;
        st[13] = id34;
        st[14] = id33;
        st[15] = id31;
        st[16] = phdl;
        st[11] = *(const volatile u32 *)CM_MS_CLOCK;

        if (cok && nprof == 3u && id2e != 0u && id34 != 0u &&
            id33 == (id34 + (36u << 20)) && id31 == (id34 + (47u << 20)) && phdl != 0u) {
            *(volatile u8 *)0xC18A7D64u = 3u;
            __asm__ volatile ("dsb sy" ::: "memory");
            st[4] += 1u;
            st[3]  = 0u;
            st[1]  = S38D_ST_OWNED;
        } else {
            *(volatile u8 *)0xC18A7D64u = 0u;
            __asm__ volatile ("dsb sy" ::: "memory");
            st[3]  = 0xE2u;
            st[1]  = S38D_ST_FAULT;
        }
        (void)now;
        return;
    }

    if (cmd == S38D_CMD_EXIT_P3) {
        u32 prof = *(const volatile u8 *)0xC2665C0Cu;
        if (prof == 2u) {
            *(volatile u8 *)0xC18A7D64u = 0u;
            st[5] += 1u;
            st[3]  = 0u;
            st[1]  = S38D_ST_NONE;
            return;
        }
        /* Stage C/D ID10 reverse-lock pre-check */
        u32 v8  = *(const volatile u32 *)0xC18A8198u;
        u32 vc  = *(const volatile u32 *)0xC18A819Cu;
        u32 v10 = *(const volatile u32 *)0xC18A81A0u;
        u32 fa4 = *(const volatile u32 *)0xC18C6FA4u;
        st[17] = v8;
        st[18] = vc;
        st[19] = v10;
        st[20] = fa4;
        if (v8 != 0u && ((vc | v10) != 0u) && fa4 != 0u) {
            st[8] += 1u;
            st[3]  = 0xE3u;
            st[1]  = S38D_ST_FAULT;
            return;
        }
        /* Call stock P3->P2 quiesce + commit + resume helper inside CaptureService task */
        ((exit_p3_helper_fn)(0x10164D74u | 1u))();
        *(volatile u8 *)0xC18A7D64u = 0u;
        __asm__ volatile ("dsb sy" ::: "memory");

        u32 nprof = *(const volatile u8 *)0xC2665C0Cu;
        u32 id2e  = *(const volatile u32 *)(0xC2665ACCu + 0x2Eu * 4u);
        u32 id34  = *(const volatile u32 *)(0xC2665ACCu + 0x34u * 4u);
        u32 phdl  = *(const volatile u32 *)0xC18C6CE4u;
        st[11] = *(const volatile u32 *)CM_MS_CLOCK;

        if (nprof == 2u && id2e == 0u && id34 == 0u && phdl == 0u) {
            st[5] += 1u;
            st[3]  = 0u;
            st[1]  = S38D_ST_NONE;
        } else {
            st[3]  = 0xE4u;
            st[1]  = S38D_ST_FAULT;
        }
        return;
    }
}

/* C140: st[28] tells c140_recover() that a message is being carried out right now */
IMG_FN static void lp_s38d_p3_closure(u32 *slot)
{
    if (!slot) return;
    volatile u32 *st = (volatile u32 *)slot[4];
    if (!st || st[0] != 0x50443833u) return;
    st[28] = 1u;
    __asm__ volatile ("dsb sy" ::: "memory");
    c140_closure_body(slot);
    __asm__ volatile ("dsb sy" ::: "memory");
    st[28] = 0u;
}

/* PC-relative Thumb address helper (ZERO ABS32 relocations in .z5img.cm!) */
IMG_FN static u32 lp_s38d_get_closure_addr(void)
{
    u32 addr;
    __asm__ volatile ("adr %0, lp_s38d_p3_closure" : "=r"(addr));
    return addr | 1u;
}

/* Lock-safe CAPSVC enqueue (Unicorn fault-injection verified: ZERO write on lock fail or full!) */
IMG_FN static u32 lp_capsvc_enq_safe(u32 cmd, u32 gen, u32 st_ptr)
{
    typedef u32  (*lock_tmo_fn)(u32 *mtx, u32 tmo);
    typedef void (*unlock_fn)(u32 *mtx);
    typedef void (*setflg_fn)(u32 flg_obj, u32 bits);

    s38d_capsvc_q_t *q = (s38d_capsvc_q_t *)0xC23A073Cu;
    u32 slot[23];
    for (u32 i = 0u; i < 23u; ++i) slot[i] = 0u;
    slot[0] = lp_s38d_get_closure_addr();
    slot[1] = 0u;
    slot[2] = cmd;
    slot[3] = gen;
    slot[4] = st_ptr;

    /* HARD LOCK GATE: bounded 100ms timeout; if != 1, ZERO writes, ZERO unlock, ZERO set_flg */
    if (((lock_tmo_fn)(0x10199FB6u | 1u))(&q->mtx, 100u) != 1u) {
        return 0u;
    }
    u32 ok = 0u;
    if (q->buf != 0u && q->entry_size == 0x5Cu && q->cap != 0u && q->count < q->cap) {
        u32 idx = q->head + q->count;
        while (idx >= q->cap) idx -= q->cap;
        u32 *dst = (u32 *)(q->buf + idx * 0x5Cu);
        for (u32 i = 0u; i < 23u; ++i) dst[i] = slot[i];
        q->count += 1u;
        ok = 1u;
    }
    ((unlock_fn)(0x10199F9Au | 1u))(&q->mtx);
    if (ok) {
        ((setflg_fn)(0x101996E8u | 1u))(0xC23A0708u, 1u);
    }
    return ok;
}

IMG_FN static void lp_s38d_p3_tick(lp_t *p)
{
    volatile u32 *ring = (volatile u32 *)p->reserved_s26;
    if (!ring || ring[0] != 0x44383353u) return;
    volatile u32 *st = (volatile u32 *)ring[7];
    if (!st || st[0] != 0x50443833u) return;

    u32 now     = *(const volatile u32 *)CM_MS_CLOCK;
    u32 m168    = *(const volatile u32 *)LP_RAM_168C_ADDR & 0xFFu;
    u32 pc      = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x2400u) & 0xFFu;
    u32 rec     = ((u32 (*)(void))(LP_FN_IS_REC | 1u))();
    u32 prof    = *(const volatile u8 *)0xC2665C0Cu;
    u32 d64     = *(const volatile u8 *)0xC18A7D64u;
    u32 phs     = *(const volatile u8 *)0xC18A7D39u;
    u32 cscs_st = *(const volatile u8 *)0xC23A9338u;
    u32 cscs_gd = *(const volatile u8 *)0xC23A9339u;
    u32 rel1d   = *(const volatile u8 *)(0xC23AA78Cu + 0x1Du);
    u32 rel22   = *(const volatile u8 *)(0xC23AA78Cu + 0x22u);

    st[21] = prof | (d64 << 8) | (phs << 16) | (m168 << 24);

    u32 idle_photo = (m168 == 0u && pc == 0u && !rec && phs == 9u &&
                      cscs_st == 2u && cscs_gd == 0u && rel1d == 0u && rel22 == 0u) ? 1u : 0u;
    c140_recover(st, now);                               /* C140 */
    u32 cur = st[1];

    if (cur == S38D_ST_FAULT && st[3] == C140_HOLD) return;   /* C140: the worker still owns the encoder */
    if (cur == S38D_ST_FAULT && prof == 2u && d64 == 0u &&
        *(const volatile u32 *)(0xC2665ACCu + 0x2Eu * 4u) == 0u &&
        *(const volatile u32 *)(0xC2665ACCu + 0x34u * 4u) == 0u && *(const volatile u32 *)0xC18C6CE4u == 0u) {
        st[1] = S38D_ST_NONE;                            /* S88: really back in P2 -> clear the latch */
        st[3] = 0u;
        cur = S38D_ST_NONE;
        volatile u32 *h88 = (volatile u32 *)st[24];
        if (h88 && h88[0] == 0x34355353u) h88[312] += 1u;
    }
    if (cur == S38D_ST_FAULT) {
        /* Allow manual recovery only when user turns Live Photo OFF */
        if (!p->enabled && prof == 2u && d64 == 0u) {
            st[1] = S38D_ST_NONE;
            st[3] = 0u;
        }
        return;
    }

    /* S56: Hold-to-Record shutter gate arbiter (stays in stock P2 until shutter pressed!) */
    {
        volatile u32 *h = (volatile u32 *)st[24];
        if (h && h[0] == 0x34355353u) {
            h[30] = (u32)st;
            h[31] = (u32)p;
            u32 cons1 = *(const volatile u8 *)0xC1D9AF48u;
            u32 env_ok = (p->enabled && idle_photo && prof == 2u && d64 == 0u && cons1 == 0u && h[1] == 0u) ? 1u : 0u;
            ring[8]  = p->enabled ? 1u : 0u; /* f_enable */
            ring[15] = 0u;                   /* S82: never hold S2; the stock shot goes straight through */
            {
                u32 s82_s1 = *(const volatile u32 *)0xC18A8A24u;
                if ((h[1] == 6u || h[1] == 4u) && s82_s1 == 0u) h[1] = 0u;   /* S85: session over, S1 released */
                u32 s87_s2 = *(const volatile u32 *)0xC18A8A28u;
                if (s82_s1 == 0u) h[314] = 0u;                /* S87: S1 hold timer */
                else if (h[314] == 0u) h[314] = c140_mark(now);   /* C140 */
                if (h[1] == 0u && st[1] == S38D_ST_OWNED && phs == 9u && cscs_st == 2u && cscs_gd == 0u) {
                    u32 g87 = st[2] + 1u;                     /* S87: P3 left over without a session -> exit */
                    st[2] = g87; st[10] = now; st[1] = S38D_ST_EXITING;
                    __asm__ volatile ("dsb sy" ::: "memory");
                    if (!lp_capsvc_enq_safe(S38D_CMD_EXIT_P3, g87, (u32)st)) st[1] = S38D_ST_OWNED;
                    h[313] += 1u;
                }
                if (p->enabled && s82_s1 != 0u && h[1] == 0u && s87_s2 == 0u && h[314] != 0u &&
                    (now - h[314]) >= 300u) {
                    if (env_ok) {
                        h[1] = 1u;                    /* S85: half-press starts the recorder */
                        __asm__ volatile ("dsb sy" ::: "memory");
                    } else {
                        h[318] += 1u;
                        h[319] = idle_photo | (prof << 4) | (d64 << 8) | (cons1 << 12) | ((m168 & 0xFu) << 16)
                               | ((pc & 0xFu) << 20) | (phs << 24);
                    }
                }
            }
            if (!p->enabled) {
                ring[9] = 0u;
                if (h[1] == 3u || h[1] == 4u || h[1] == 6u) h[1] = 0u;
            } else if (ring[9] == 1u && h[1] == 0u) {
                h[1] = 1u; /* Shutter HELD -> wake worker to record 2.5/3.0s then shoot 24MP! */
                __asm__ volatile ("dsb sy" ::: "memory");
            } else if (ring[9] == 3u && h[1] == 0u && idle_photo) {
                ring[9] = 0u; /* DRAIN finished -> IDLE */
            }
        }
    }
}

#ifdef PXS_CAPTURE
/* S114: does A:\DCIM\nnn<suf>\NC_FLLST.DAT (or B:) exist? The camera puts NC_FLLST.DAT in every folder it makes. */
IMG_FN static u32 lp_pxs_dir_has(u32 folder, const u32 *suf)
{
    char dp[64];
    u32 n = pxs_dir_prefix_s(dp, folder, (const volatile char *)suf);
    dp[n++] = 'N'; dp[n++] = 'C'; dp[n++] = '_'; dp[n++] = 'F'; dp[n++] = 'L'; dp[n++] = 'L'; dp[n++] = 'S';
    dp[n++] = 'T'; dp[n++] = '.'; dp[n++] = 'D'; dp[n++] = 'A'; dp[n++] = 'T'; dp[n] = 0;
    if (pxs_file_exists(dp)) return 1u;
    dp[0] = 'B';
    return pxs_file_exists(dp);
}

/* S114: a power-off during a pixel-shift set leaves folder suffix "PXSnn", file prefix "PXS" and the set's folder
 * number in the camera settings (the set restores them only at its end), so later photos and movies go into the
 * PXS folder. Once per power-up, before any set can start: put the names back and choose the user's folder. */
IMG_FN static void lp_pxs_names_fix(lp_t *p)
{
    u32 (*rbuf)(u32, void *, u32) = (u32 (*)(u32, void *, u32))(PXS_FN_SET_READ_BUF | 1u);
    u32 (*wbuf)(u32, const void *, u32) = (u32 (*)(u32, const void *, u32))(PXS_FN_SET_WRITE_BUF | 1u);
    u32 suf[2], pfx = 0u;
    suf[0] = 0u; suf[1] = 0u;
    if (rbuf(PXS_KEY_SUFFIX, suf, 6u) != 1u || rbuf(PXS_KEY_PREFIX, &pfx, 4u) != 1u) return;
    u32 bad_suf = (suf[0] & 0x00FFFFFFu) == 0x00535850u;          /* "PXS" */
    u32 bad_pfx = (pfx & 0x00FFFFFFu) == 0x00535850u;
    p->pxs_fix = 1u | (bad_suf << 1) | (bad_pfx << 2);
    if (bad_pfx) {
        u32 dsc = 0x00435344u;                                     /* "DSC\0" */
        wbuf(PXS_KEY_PREFIX, &dsc, 4u);
    }
    if (!bad_suf) return;
    u32 cur = ((u32 (*)(u32))(PXS_FN_SET_READ | 1u))(PXS_KEY_FOLDER) & 0xFFFFu;
    u32 ncz[2];
    ncz[0] = 0x5F5A434Eu; ncz[1] = 0x35u;                          /* "NCZ_5\0" */
    wbuf(PXS_KEY_SUFFIX, ncz, 6u);
    if (cur < 100u || cur > 999u) return;
    u32 to = 0u;
    for (u32 cand = cur; cand > 100u && cur - cand < 60u && !to; ) {   /* the folder the set started from */
        --cand;
        if (lp_pxs_dir_has(cand, ncz)) { to = cand; p->pxs_fix |= 0x10u; }
    }
    for (u32 nf = cur + 1u; !to && nf <= 999u; ++nf) {             /* else a free number above */
        u32 used = 0u;
        for (u32 s = 0u; s < 5u && !used; ++s) {
            u32 sw[2];
            if (s == 0u) { sw[0] = ncz[0]; sw[1] = ncz[1]; }
            else {
                sw[0] = 0x00535850u | ((s <= 2u ? '0' : s == 3u ? '1' : '2') << 24);
                sw[1] = (u32)(s == 1u ? '4' : s == 2u ? '8' : s == 3u ? '6' : '4');
            }
            used = lp_pxs_dir_has(nf, sw);
        }
        if (!used) to = nf;
    }
    if (to) {
        ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_FOLDER, to);
        p->pxs_fix |= 0x8u | (to << 16);
    }
}
#endif

IMG_FN static void lp_watch(cm_t *c)
{
    bt_t *bt = BTP(c);
    if (!bt) return;
    lp_t *p = lp_ensure(bt);
    if (!p) return;
    lp_s54_worker_start(bt, p);
    lp_s38d_p3_tick(p);
    /* S111: a power-off with Live Photo on leaves 16:9; Live Photo always starts off, so restore FX once */
    if (!p->boot_area_done && *(volatile u32 *)CM_MS_CLOCK >= 5000u) {
        p->boot_area_done = 1u;
#ifdef PXS_CAPTURE
        lp_pxs_names_fix(p);                                       /* S114 */
#endif
        if (!p->enabled && (((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0402u) & 0xFFu) == 4u &&
            ((u32 (*)(u32, u32))(LP_FN_SET_VALID | 1u))(0x0402u, 0u) == 0x2001u)
            ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0402u, 0u);
    }
    /* S113: Live Photo only triggers in single frame: keep 0x209 at 0 while it is on */
    if (p->enabled) {
        u32 drv = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0209u) & 0xFFu;
        if (drv != 0u && ((u32 (*)(u32, u32))(LP_FN_SET_VALID | 1u))(0x0209u, 0u) == 0x2001u) {
            if (!p->drive_overridden) { p->orig_drive = drv; p->drive_overridden = 1u; }
            ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0209u, 0u);
        }
    }
    p->state = p->enabled ? LP_ST_IDLE : LP_ST_OFF;
}

/* --------------------------------------------------------------------------
 * Bilingual Photo Shooting Menu UI (Simplified Chinese / English)
 * -------------------------------------------------------------------------- */
IMG_FN static void lp_set_slot(const u16 *s, u32 n, u32 slot)
{
    u16 buf[32];
    if (n > 31u) n = 31u;
    for (u32 i = 0u; i < n; ++i) buf[i] = s[i];
    buf[n] = 0u;
    d7_menu_set(buf, slot, HANS_STYLE);
    *(volatile u8 *)RUNTIME_STYLE = CM_RUSSIAN ? 16u : HANS_FONT;
}

IMG_FN static void lp_put_u(u16 *b, u32 *n, u32 v)
{
    u16 d[6];
    u32 k = 0u;
    if (!v) { b[(*n)++] = '0'; return; }
    while (v && k < 6u) {
        u32 q = 0u;
        while (v >= 10u) { v -= 10u; ++q; }
        d[k++] = (u16)('0' + v);
        v = q;
    }
    while (k) b[(*n)++] = d[--k];
}

IMG_FN static void lp_put_hex2(u16 *b, u32 *n, u32 v)
{
    u32 hi = (v >> 4) & 0xFu, lo = v & 0xFu;
    b[(*n)++] = (u16)(hi < 10u ? '0' + hi : 'A' + hi - 10u);
    b[(*n)++] = (u16)(lo < 10u ? '0' + lo : 'A' + lo - 10u);
}

IMG_FN static void lp_put_title(u16 *b, u32 *n, u32 hans)
{
    if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[(*n)++] = 0x30E9u; ((volatile u16 *)b)[(*n)++] = 0x30A4u; ((volatile u16 *)b)[(*n)++] = 0x30D6u; ((volatile u16 *)b)[(*n)++] = 0x30D5u; ((volatile u16 *)b)[(*n)++] = 0x30A9u; ((volatile u16 *)b)[(*n)++] = 0x30C8u; } else { ((volatile u16 *)b)[(*n)++] = 0x0416u; ((volatile u16 *)b)[(*n)++] = 0x0438u; ((volatile u16 *)b)[(*n)++] = 0x0432u; ((volatile u16 *)b)[(*n)++] = 0x043Eu; ((volatile u16 *)b)[(*n)++] = 0x0435u; ((volatile u16 *)b)[(*n)++] = 0x0020u; ((volatile u16 *)b)[(*n)++] = 0x0444u; ((volatile u16 *)b)[(*n)++] = 0x043Eu; ((volatile u16 *)b)[(*n)++] = 0x0442u; ((volatile u16 *)b)[(*n)++] = 0x043Eu; } } else if (hans) {
        b[(*n)++] = 0x5B9Eu; b[(*n)++] = 0x51B5u; b[(*n)++] = 0x7167u; b[(*n)++] = 0x7247u; /* 实况照片 */
    } else {
        b[(*n)++] = 'L'; b[(*n)++] = 'i'; b[(*n)++] = 'v'; b[(*n)++] = 'e'; b[(*n)++] = ' ';
        b[(*n)++] = 'P'; b[(*n)++] = 'h'; b[(*n)++] = 'o'; b[(*n)++] = 't'; b[(*n)++] = 'o';
    }
}

IMG_FN static void lp_entry_label(cm_t *c)
{
    u16 b[24];
    u32 n = 0u;
    lp_put_title(b, &n, CM_HANS);
    lp_set_slot(b, n, LP_SLOT_ENTRY);
}

IMG_FN static void lp_sub_labels(cm_t *c)
{
    u16 b[28];
    u32 n;
    u32 hans = CM_HANS;
    bt_t *bt = c ? BTP(c) : 0;
    lp_t *p = (bt && bt->lp_mem) ? (lp_t *)bt->lp_mem : 0;
    u32 on = p ? p->enabled : 0u;
    u32 dur = p ? p->dur_idx : 0u;

    n = 0u;
    if (CM_RUSSIAN || CM_JAPANESE) { if (on) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30E2u; ((volatile u16 *)b)[n++] = 0x30FCu; ((volatile u16 *)b)[n++] = 0x30C9u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x30AAu; ((volatile u16 *)b)[n++] = 0x30F3u; } else { ((volatile u16 *)b)[n++] = 0x0420u; ((volatile u16 *)b)[n++] = 0x0435u; ((volatile u16 *)b)[n++] = 0x0436u; ((volatile u16 *)b)[n++] = 0x0438u; ((volatile u16 *)b)[n++] = 0x043Cu; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x0412u; ((volatile u16 *)b)[n++] = 0x043Au; ((volatile u16 *)b)[n++] = 0x043Bu; ((volatile u16 *)b)[n++] = 0x002Eu; } } else { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30E2u; ((volatile u16 *)b)[n++] = 0x30FCu; ((volatile u16 *)b)[n++] = 0x30C9u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x30AAu; ((volatile u16 *)b)[n++] = 0x30D5u; } else { ((volatile u16 *)b)[n++] = 0x0420u; ((volatile u16 *)b)[n++] = 0x0435u; ((volatile u16 *)b)[n++] = 0x0436u; ((volatile u16 *)b)[n++] = 0x0438u; ((volatile u16 *)b)[n++] = 0x043Cu; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x0412u; ((volatile u16 *)b)[n++] = 0x044Bu; ((volatile u16 *)b)[n++] = 0x043Au; ((volatile u16 *)b)[n++] = 0x043Bu; ((volatile u16 *)b)[n++] = 0x002Eu; } } } else if (hans) { b[n++] = 0x5F00u; b[n++] = 0x5173u; b[n++] = 0xFF1Au; b[n++] = on ? 0x5F00u : 0x5173u; }
    else { b[n++] = 'L'; b[n++] = 'i'; b[n++] = 'v'; b[n++] = 'e'; b[n++] = ':'; b[n++] = ' '; if (on) { b[n++] = 'O'; b[n++] = 'N'; } else { b[n++] = 'O'; b[n++] = 'F'; b[n++] = 'F'; } }
    lp_set_slot(b, n, LP_SLOT_ROW0 + 0u);

    n = 0u;
    if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30B8u; ((volatile u16 *)b)[n++] = 0x30ABu; ((volatile u16 *)b)[n++] = 0x30F3u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } else { ((volatile u16 *)b)[n++] = 0x0414u; ((volatile u16 *)b)[n++] = 0x043Bu; ((volatile u16 *)b)[n++] = 0x0438u; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x002Eu; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } b[n++] = ((dur & 1u) == 0u) ? '3' : '2'; if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x30D3u; ((volatile u16 *)b)[n++] = 0x30E7u; ((volatile u16 *)b)[n++] = 0x30A6u; ((volatile u16 *)b)[n++] = 0x0020u; } else { ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x0441u; ((volatile u16 *)b)[n++] = 0x0020u; } } else if (hans) {
        b[n++] = 0x65F6u; b[n++] = 0x957Fu; b[n++] = 0xFF1Au;
        b[n++] = ((dur & 1u) == 0u) ? '3' : '2'; b[n++] = 0x79D2u; b[n++] = ' ';
    } else {
        b[n++] = 'L'; b[n++] = 'e'; b[n++] = 'n'; b[n++] = ':'; b[n++] = ' ';
        b[n++] = ((dur & 1u) == 0u) ? '3' : '2'; b[n++] = 's'; b[n++] = ' ';
    }
    b[n++] = '1'; b[n++] = '6'; b[n++] = ':'; b[n++] = '9';   /* S103: 3:2 choices removed */
    lp_set_slot(b, n, LP_SLOT_ROW0 + 1u);

    n = 0u;
    if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30B8u; ((volatile u16 *)b)[n++] = 0x30E7u; ((volatile u16 *)b)[n++] = 0x30A6u; ((volatile u16 *)b)[n++] = 0x30BFu; ((volatile u16 *)b)[n++] = 0x30A4u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } else { ((volatile u16 *)b)[n++] = 0x0421u; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x0443u; ((volatile u16 *)b)[n++] = 0x0441u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } } else if (hans) { b[n++] = 0x72B6u; b[n++] = 0x6001u; b[n++] = 0xFF1Au; }
    else      { b[n++] = 'S'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 't'; b[n++] = ':'; b[n++] = ' '; }
    if (p && p->err_code == 0x3Au) {                /* S106: pixel shift still writing / restoring */
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30ECu; ((volatile u16 *)b)[n++] = 0x30F3u; ((volatile u16 *)b)[n++] = 0x30B7u; ((volatile u16 *)b)[n++] = 0x30E3u; ((volatile u16 *)b)[n++] = 0x30ADu; ((volatile u16 *)b)[n++] = 0x30EDu; ((volatile u16 *)b)[n++] = 0x30AFu; } else { ((volatile u16 *)b)[n++] = 0x0437u; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x043Fu; ((volatile u16 *)b)[n++] = 0x0438u; ((volatile u16 *)b)[n++] = 0x0441u; ((volatile u16 *)b)[n++] = 0x044Cu; ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x0441u; ((volatile u16 *)b)[n++] = 0x0435u; ((volatile u16 *)b)[n++] = 0x0440u; ((volatile u16 *)b)[n++] = 0x0438u; ((volatile u16 *)b)[n++] = 0x0438u; } } else if (hans) { b[n++] = 0x50CFu; b[n++] = 0x7D20u; b[n++] = 0x4F4Du; b[n++] = 0x79FBu; b[n++] = 0x5199u;
                    b[n++] = 0x5361u; b[n++] = 0x4E2Du; b[n++] = 0xFF0Cu; b[n++] = 0x7A0Du; b[n++] = 0x5019u; }
        else { b[n++] = 'p'; b[n++] = 'i'; b[n++] = 'x'; b[n++] = 'e'; b[n++] = 'l'; b[n++] = ' '; b[n++] = 's';
               b[n++] = 'h'; b[n++] = 'i'; b[n++] = 'f'; b[n++] = 't'; b[n++] = ' '; b[n++] = 'b'; b[n++] = 'u';
               b[n++] = 's'; b[n++] = 'y'; }
    } else if (p && p->err_code == 0xEAu) {         /* S112: RAW only - Live Photo needs a JPG */
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x004Au; ((volatile u16 *)b)[n++] = 0x0050u; ((volatile u16 *)b)[n++] = 0x0045u; ((volatile u16 *)b)[n++] = 0x0047u; ((volatile u16 *)b)[n++] = 0x30CEu; ((volatile u16 *)b)[n++] = 0x30DFu; } else { ((volatile u16 *)b)[n++] = 0x043Du; ((volatile u16 *)b)[n++] = 0x0443u; ((volatile u16 *)b)[n++] = 0x0436u; ((volatile u16 *)b)[n++] = 0x0435u; ((volatile u16 *)b)[n++] = 0x043Du; ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x004Au; ((volatile u16 *)b)[n++] = 0x0050u; ((volatile u16 *)b)[n++] = 0x0045u; ((volatile u16 *)b)[n++] = 0x0047u; } } else if (hans) { b[n++] = 0x9700u; b[n++] = 0x8981u; b[n++] = 'J'; b[n++] = 'P'; b[n++] = 'E'; b[n++] = 'G'; }
        else { b[n++] = 'n'; b[n++] = 'e'; b[n++] = 'e'; b[n++] = 'd'; b[n++] = 's'; b[n++] = ' ';
               b[n++] = 'J'; b[n++] = 'P'; b[n++] = 'E'; b[n++] = 'G'; }
    } else if (p && p->err_code) {
        b[n++] = 'E'; lp_put_hex2(b, &n, p->err_code);
    } else if (!on) {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30AAu; ((volatile u16 *)b)[n++] = 0x30D5u; } else { ((volatile u16 *)b)[n++] = 0x0432u; ((volatile u16 *)b)[n++] = 0x044Bu; ((volatile u16 *)b)[n++] = 0x043Au; ((volatile u16 *)b)[n++] = 0x043Bu; ((volatile u16 *)b)[n++] = 0x002Eu; } } else if (hans) { b[n++] = 0x5173u; b[n++] = 0x95EDu; } else { b[n++] = 'O'; b[n++] = 'F'; b[n++] = 'F'; }
    } else if (p && p->saved_cnt) {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30DBu; ((volatile u16 *)b)[n++] = 0x30BEu; ((volatile u16 *)b)[n++] = 0x30F3u; ((volatile u16 *)b)[n++] = 0x0020u; } else { ((volatile u16 *)b)[n++] = 0x0441u; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0445u; ((volatile u16 *)b)[n++] = 0x0440u; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x043Du; ((volatile u16 *)b)[n++] = 0x0435u; ((volatile u16 *)b)[n++] = 0x043Du; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0020u; } } else if (hans) { b[n++] = 0x5DF2u; b[n++] = 0x5B58u; b[n++] = ' '; } else { b[n++] = 'O'; b[n++] = 'K'; b[n++] = ' '; }
        lp_put_u(b, &n, p->saved_cnt);
    } else {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30B8u; ((volatile u16 *)b)[n++] = 0x30E5u; ((volatile u16 *)b)[n++] = 0x30F3u; ((volatile u16 *)b)[n++] = 0x30D3u; ((volatile u16 *)b)[n++] = 0x004Fu; ((volatile u16 *)b)[n++] = 0x004Bu; } else { ((volatile u16 *)b)[n++] = 0x0433u; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0432u; ((volatile u16 *)b)[n++] = 0x043Eu; } } else if (hans) { b[n++] = 0x5C31u; b[n++] = 0x7EEAu; } else { b[n++] = 'R'; b[n++] = 'e'; b[n++] = 'a'; b[n++] = 'd'; b[n++] = 'y'; }
    }
    lp_set_slot(b, n, LP_SLOT_ROW0 + 2u);
}

IMG_FN static void lp_show(cm_t *c)
{
    u16 b[24];
    u32 n = 0u;
    lp_entry_label(c);
    lp_sub_labels(c);
    lp_put_title(b, &n, CM_HANS);
    lp_set_slot(b, n, SLOT_TITLE_V);
    if (c->title) ((volatile u32 *)c->title)[1] = 3u; /* LP/PXS title slots always UTF-16. */
    c->title_slot = SLOT_TITLE_V;
    ((volatile u32 *)PAGE0)[10] = BTP(c)->lp_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
}

IMG_FN static u32 lp_entry_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !BTP(c) || !BTP(c)->lp_hdr) return 0u;
    lp_show(c);
    return 0u;
}

/* Apply or restore native FX 16:9 Photo Image Area (0x0402 = 4) and auto-OFF Image Review (0x1B41 = 0) */
IMG_FN static void lp_sync_aspect(lp_t *p)
{
    u32 want_169 = p->enabled ? 1u : 0u;              /* S103: always 16:9 while Live Photo is on */
    if (want_169) {
        if (!p->area_overridden) {
            u32 cur = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0402u) & 0xFFu;
            p->orig_area = cur;
            if (cur != 4u && ((u32 (*)(u32, u32))(LP_FN_SET_VALID | 1u))(0x0402u, 4u) == 0x2001u) {
                ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0402u, 4u);
                p->area_overridden = 1u;
            }
        }
    } else if (p->area_overridden) {
        if (((u32 (*)(u32, u32))(LP_FN_SET_VALID | 1u))(0x0402u, p->orig_area) == 0x2001u) {
            ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0402u, p->orig_area);
        }
        p->area_overridden = 0u;
    }

    /* S108: Live Photo only triggers in single frame (CL / CH never start it): switch while on, restore after */
    if (p->enabled) {
        if (!p->drive_overridden) {
            u32 cur = ((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0209u) & 0xFFu;
            p->orig_drive = cur;
            if (cur != 0u && ((u32 (*)(u32, u32))(LP_FN_SET_VALID | 1u))(0x0209u, 0u) == 0x2001u) {
                ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0209u, 0u);
                p->drive_overridden = 1u;
            }
        }
    } else if (p->drive_overridden) {
        if ((((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x0209u) & 0xFFu) == 0u &&
            ((u32 (*)(u32, u32))(LP_FN_SET_VALID | 1u))(0x0209u, p->orig_drive) == 0x2001u)
            ((u32 (*)(u32, u32))(LP_FN_SET_ONE | 1u))(0x0209u, p->orig_drive);
        p->drive_overridden = 0u;
    }

    /* S26: One-time safe restore of S24's accidental 0x102E=4 write back to factory default 15 */
    if (((u32 (*)(u32))(LP_FN_MENU_GET | 1u))(0x102Eu) == 4u) {
        ((u32 (*)(u32, u32))(LP_FN_MENU_SET | 1u))(0x102Eu, 15u);
    }
    /* S38-F v1: Do not modify Image Review or any camera menu setting */
}

IMG_FN static u32 lp_toggle_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !BTP(c)) return 0u;
    lp_t *p = lp_ensure(BTP(c));
    if (!p) return 0u;
    if (!p->enabled && pxs_blocks_lp(c)) {   /* C115: pixel shift run in progress */
        p->err_code = 0x3Au;
        lp_show(c);
        return 0u;
    }
    p->enabled = p->enabled ? 0u : 1u;
    p->err_code = 0u;
    if ((((u32 (*)(u32))(LP_FN_PCM_PROP | 1u))(0x2400u) & 0xFFu) == 0u &&
        !((u32 (*)(void))(LP_FN_IS_REC | 1u))()) {
        p->s38_fault_locked = 0u;
    }
    if (p->enabled) p->seen_rel_seq = BTP(c)->lp_rel_seq;
    lp_sync_aspect(p);
    lp_show(c);
    return 0u;
}

IMG_FN static u32 lp_dur_step(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !BTP(c)) return 0u;
    lp_t *p = lp_ensure(BTP(c));
    if (!p) return 0u;
    p->dur_idx = (p->dur_idx + 1u) & 1u;              /* S103: 3 s <-> 2 s only */
    lp_sync_aspect(p);
    lp_show(c);
    return 0u;
}

IMG_FN static u32 lp_stat_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !BTP(c)) return 0u;
    lp_show(c);
    return 0u;
}

IMG_FN static void lp_diag(cm_t *c, u32 *b)
{
    bt_t *bt = BTP(c);
    u32 *out = b + (LP_DIAG_OFF >> 2);
    for (u32 i = 0u; i < 32u; ++i) out[i] = 0u;
    out[0] = LP_DIAG_MAGIC;
    out[1] = 32u;
    u32 *trace = b + LP_BLACK_TRACE_OFF / 4u;
    trace[0] = LP_BLACK_TRACE_MAGIC;
    trace[1] = LP_BLACK_TRACE_LEN;
    for (u32 j = 0u; j < LP_BLACK_TRACE_LEN; ++j) trace[2u + j] = 0u;
    if (!bt || !bt->lp_mem) return;
    lp_t *p = (lp_t *)bt->lp_mem;
    out[2]  = p->enabled;
    out[3]  = p->dur_idx;
    out[4]  = p->state;
    out[5]  = p->err_code;
    out[6]  = p->saved_cnt;
    out[7]  = p->last_photo_num;
    out[8]  = p->last_mov_num;
    out[9]  = p->last_mp4_bytes;
    out[10] = p->last_pc1_rc;
    out[11] = p->last_d1a6_rc;
    out[12] = p->last_e25_rc;
    out[13] = p->last_lv_prep_rc;
    out[14] = p->last_lv_start_rc;
    out[15] = p->last_lv_mode;
    out[16] = p->last_prechk;
    out[17] = p->last_start_rc;
    out[18] = p->last_end_rc;
    out[19] = p->last_sw_ms;
    out[20] = p->last_merge_ms;
    out[21] = p->last_total_ms;
    out[22] = p->diag_168c_pack;
    out[23] = p->diag_key4_pack;
    out[24] = p->diag_lv_pack;
    out[25] = p->diag_fguard;
    out[26] = bt->lp_rel_seq;
    out[27] = p->write_flags;
    out[28] = p->black_clear_count;
    out[29] = p->black_rect_count;
    out[30] = (u32)p->a0_ring;
    out[31] = p->a0_count;
    for (u32 j = 0u; j < LP_BLACK_TRACE_LEN; ++j) trace[2u + j] = p->black_trace[j];
}

/* C115: Live Photo (16:9 area, release counting) and pixel shift (FX, own releases) never run together. */
IMG_FN static u32 lp_blocks_pxs(cm_t *c)
{
    bt_t *bt = c ? BTP(c) : 0;
    lp_t *p = (bt && bt->lp_mem) ? (lp_t *)bt->lp_mem : 0;
    return p && p->enabled;
}

IMG_FN static u32 pxs_blocks_lp(cm_t *c)
{
    bt_t *bt = c ? BTP(c) : 0;
    pxs_t *x = (bt && bt->pxs_mem) ? (pxs_t *)bt->pxs_mem : 0;
    return x && (x->state == PXS_ST_ARMED || x->state == PXS_ST_RUNNING || x->state == PXS_ST_MERGING);
}
