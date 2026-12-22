/* X6 Phase 3: Z 5 C 1.50 Real Pixel Shift Capture (-DPXS_CAPTURE, C55 baseline, module-only).
 *
 * Fixes X5 card-error bug: X5 called 0x101ED678 (SW_SUBMIT with b[4..7]=0), which on real Z 5 hardware
 * caused "无法访问此存储卡". X6 completely removes 0x101ED678 and uses ONLY camera-verified native paths:
 *   - User arms in Photo Shooting Menu -> 像素位移拍摄 -> 开始拍摄; X14: the menu closes by itself (simulated half
 *     press, as 定时B门 A19); before X14 the user left the menu manually.
 *   - Capture uses camera-verified Timed Bulb pc_mode(1) + 0x9207(0xFFFFFFFF, 0) (NO AF, save to SD) + pc_mode(0).
 *   - IBIS shift/recenter/restore uses camera-verified X4 0xF040 + 0xF1F1 + clear_dup_filter + restore_d2.
 *   - Diagnostics written as 'PXSV' v3 at DIAG + 0x3F800 (2 KB clean region).
 */
#define PXS_DIAG_OFF           0x3F800u
#define PXS_MAGIC              0x56535850u   /* 'PXSV' */
#define PXS_TELEMETRY_ADDR     0x0FE0u
#define PXS_TELEMETRY_SIZE     0x2Au
#define PXS_VR_NORMAL          0x01u
#define PXS_VR_HOLD            0x40u

/* Menu slots & IDs (slot 235 unused in C55; 295..299 shared sub-page slots relabelled on open) */
#define PXS_SLOT_ENTRY         235u
#define PXS_SLOT_ROW0          295u
#define PXS_ID_ENTRY           0x2F90u
#define PXS_ID_ROW0            0x2F91u

/* Z 5 C 1.50 BodyVR RAM addresses (camera-verified in X3/X4) */
#define PXS_VR_STATE           0xC18A6044u
#define PXS_VR_QUEUE           0xC18A5F98u
#define PXS_VR_PENDING         0xC18A5FA4u
#define PXS_VR_CALLBACK        0xC18A5E50u
#define PXS_VR_D4_CACHE        0xC18A5E8Cu
#define PXS_VR_WRITE_CTX       0xC18A5EB4u
#define PXS_VR_COMMAND         0xC23721A0u
#define PXS_VR_WRITE_DATA      0xC23722E4u
#define PXS_VR_D2_SETTINGS     0xC237238Cu
#define PXS_VR_REQUEST_META    0xC23724A0u
#define PXS_VR_D2_CACHE        0xC2378870u
#define PXS_VR_REQUEST         0xC2378AE0u
#define PXS_VR_READ            0xC2378B08u
#define PXS_VR_QUEUE_SLOTS     0xC2378DB4u
#define PXS_VR_QUEUE_SLOT_SZ   0x4Cu
#define PXS_VR_QUEUE_LOCK      0xC2379734u
#define PXS_VR_RESPONSE_EVT    0x04300021u

/* Z 5 C 1.50 BodyVR + 0x9207/pc_mode functions (all verified in stock Z_5_0150.bin & camera-verified in X4/A19) */
#define PXS_FN_UNLOCK          0x1021C928u   /* Thumb 0xB510 */
#define PXS_FN_BUILD_SLOT      0x101365FAu   /* Thumb 0xF000 */
#define PXS_FN_BUILD_F040      0x101B5FBCu   /* Thumb 0xB530 */
#define PXS_FN_GET_META        0x101B58A0u   /* Thumb 0x4918 */
#define PXS_FN_CAN_START       0x1013623Au   /* Thumb 0xE92D */
#define PXS_FN_START_SLOT      0x101361B2u   /* Thumb 0xB570 */
#define PXS_FN_F040_CB         0x101D5318u   /* Thumb 0xB570 */
#define PXS_FN_F1F1_CB         0x101D50ECu   /* Thumb 0xB570 */
#define PXS_FN_CLEAR_DUP       0x101B59BEu   /* Thumb 0xE92D */
#define PXS_FN_RESTORE_D2      0x101E5E28u   /* Thumb 0xB5F8 */
#define PXS_FN_DLY_TSK         0x100363A8u   /* ARM   0xE92D0010 (NO | 1u!) */

/* Native 0x9207 InitiateCaptureRecInMedia + pc_mode (camera-verified in Timed Bulb A14-A19) */
#define PXS_BT_SESSION         0xC29C46D8u
#define PXS_BT_PARAM           0xC18CA1CCu
#define PXS_FN_PCM_PROP        0x10361812u   /* Thumb 0xA1E5 */
#define PXS_FN_BT_START        0x10219DDEu   /* Thumb 0xE92D */
#define PXS_FN_SET_READ        0x10456098u   /* Thumb 0xF5DE */
#define PXS_FN_SET_WRITE       0x104560A4u   /* Thumb 0xF5DE */
#define PXS_KEY_RAW_COMP       0x0506u       /* RAW compression: 0=Uncompressed, 1=Lossless */
#define PXS_KEY_RAW_DEPTH      0x0507u       /* RAW bit depth: 1=14-bit, 0=12-bit */
#define PXS_KEY_SILENT         0x057Au       /* Silent photography: 1=ON (electronic), 0=OFF */
#define PXS_KEY_SUFFIX         0x0400u       /* X47: storage folder name suffix, 6 B ("NCZ_5"), RAM 0xC2528260 */
#define PXS_KEY_PREFIX         0x0500u       /* X47: file naming, 4 B ("DSC"), RAM 0xC2528568 (descriptor 0xD7) */
#define PXS_FN_SET_READ_BUF    0x1045609Cu   /* X47: (key, buf, len) -> 1 ok   (0x10234B30) */
#define PXS_FN_SET_WRITE_BUF   0x104560A8u   /* X47: (key, buf, len) -> 1 ok   (0x10235046) */
#define PXS_KEY_FOLDER         0x0401u       /* X44: storage folder number (descriptor 0x115C2F40: 2 B at 0xC2528268,
                                              * default 100; group 4 = descriptors 0x6C.., key = group << 8 | index) */

#define PXS_ST_IDLE            0u
#define PXS_ST_ARMED           1u
#define PXS_ST_RUNNING         2u
#define PXS_ST_DONE            3u
#define PXS_ST_ERR             4u
#define PXS_ST_CANCELLED       5u
#define PXS_ST_MERGING         6u
#define PXS_DCF_LASTNUM        0xC18D4C38u   /* X31: u16 last DCF file number (folder u16 at -2) */

#define PXS_MAX_SHOTS          32u

#define PXS_W(a) (*(volatile u32 *)(a))
#define PXS_H(a) (*(volatile u16 *)(a))
#define PXS_B(a) (*(volatile u8  *)(a))

typedef struct {
    u16 opcode, reserved;
    u32 address, length;
    u32 reserved_words[4];
    u32 payload;
    u32 reserved_word;
    u32 output;
} pxs_vr_req_t;

typedef struct {
    u32 status;
    u32 d2_cache;
    u8  telemetry[48];
} pxs_snap_t;

#define PXS_TR_FRAMES 24u
#define PXS_TR_N      24u
typedef struct {
    s16 x, y;
    s16 tx, ty1;
    s16 mx, my1;
    u8  mode, polls, d7_rc, shot_ok;
    u32 shift_ms;
    u32 shot_ms;
    u32 wait_ms;
    u32 rel_seq;
} pxs_frame_t;

typedef struct {
    volatile u32 reply;
    u32 cb_addr;
    /* Menu settings */
    u32 shots_idx;            /* X18: 0:4, 1:8, 2:16, 3:24 */
    u32 delay_idx;            /* 0:2s, 1:5s, 2:10s, 3:0s */
    u32 step_idx;             /* 0:(30,26), 1:(30,25), 2:(29,26), 3:(31,26) */
    u32 merge_on;             /* X29: bit 0 = DNG, bit 1 = JPG (0 off, 1 DNG, 2 JPG, 3 DNG+JPG) */
    /* Runtime state */
    volatile u32 state;
    volatile u32 cancel;
    volatile u32 merge_pct;
    u32 dng_num;
    u32 merge_rc;
    u32 merge_ms;
    u32 lv_ticks;
    u32 arm_t0;
    u32 shots;
    u32 shots_done;
    u32 err_stage;
    u32 err_code;
    u32 d7_center_rc;
    u32 restore_rc;
    u32 d2_after_pcm;
    u32 last_9207_code;
    u32 total_ms;
    s16 base_tx, base_ty1;
    s16 rest_mode, rest_tx;
    s16 rest_mx, rest_my1;
    u8  saved_sel[2];
    u8  saved_flags;
    u8  pad0;
    u8  payload[12];
    pxs_vr_req_t req;
    u8  resp[48];
    pxs_snap_t tmp;
    pxs_frame_t frames[PXS_MAX_SHOTS];
    /* X14: merge profile, copied to DIAG words 276..323 ('PXM1'); see pxs_merge.inc PXM_* */
    u32 mstat[48];
    u32 pop[32];              /* X14: live-view progress box log ('POPP'), DIAG words 360..391 (X15) */
    u32 nef_hint, hint_folder; /* X19: last NEF number found this power-on (pre-capture scan shortcut) */
    /* X20: written by the custom DISP tail pass (custom_disp/pxs_overlay.h), which draws the merge box */
    volatile u32 ov_owned[8], ov_paints, ov_erases, ov_pixels, ov_passes;
    u32 busy_retries;          /* X22: 0x9207 busy retries in the last run (pxs_t + 0x680) */
    u32 d7_resends;            /* X23: D7 re-sent after the camera dropped HOLD / reset the target (pxs_t + 0x684) */
    u16 drop_ms[32];           /* X24: per frame, ms from wait start to the post-shot HOLD->NORMAL drop; 0xFFFF =
                                * not seen (waited PXS_DROP_WAIT_MS); pxs_t + 0x688 */
    /* X25 diagnostic: per-frame event trace (pxs_t + 0x6C8). Time base = start of the between-frame wait (F00: the
     * D7). kind 1 wait poll, 2 D7 sent, 3 settle poll, 4 D7 resent, 5 9207 accepted, 6 9207 busy, 7 release seen. */
    struct { u16 ms; u8 kind, mode; s16 tx, ty, mx, my; } tr[PXS_TR_FRAMES][PXS_TR_N];
    u8 tr_n[PXS_TR_FRAMES];
    u32 tr_t0;
    u32 jpg_rc, jpg_ms, jpg_bytes, jpg_num;   /* X27: in-camera JPEG of the merge (pxs_t + 0x21E4) */
    /* X28: high-res merge (16 / 24 shots), pxs_t + 0x21F4 */
    u32 hr_rc, hr_stage, hr_ws, hr_br, hr_persist, hr_open_fail, hr_direct, hr_x0, hr_y0, hr_holes, hr_rows_read;
    u32 hr_ms[4];                             /* measure, drizzle + DNG, JPEG, total */
    s32 hr_dx[24], hr_dy[24];                 /* measured content shift per frame, sensor px Q16 */
    u32 hr_tk[6];                             /* X29 ticks (CNTFRQ): window read, correlation, band clear, card reads,
                                               * unpack + splat, normalise + DNG write (pxs_t + 0x22F0) */
    u32 lv_t0;                                /* X30: ms when steady Live View began (delay by the clock) */
    u32 pre_done, pre_folder, pre_nef;        /* X30: NEF pre-scan done during the delay */
    u32 pre_dcf;                              /* X31: camera DCF last number (low) / folder (high) seen */
    u32 hr_win;                               /* X32: window tries | ok << 8 | candidates (3 x 4 bits) << 16 */
    u32 bench[4];                             /* X33: ticks (3 MHz) of ALU / L1 / DRAM / splat benchmarks (+0x2320) */
    u32 bench2[16];                           /* X34: memory / CPU benchmarks at arm time (+0x2330), see pxs_bench */
    u32 bench_done;
    /* X34: own CPU1 worker task (bird recognition removed): job words at pxs_t + 0x2374 */
    volatile u32 w_seq, w_done, w_fn, w_arg, w_active, w_busy, w_rc, w_jobs;
    u32 hr_tiles0, hr_tiles1;                 /* X35: drizzle tiles done by CPU0 / CPU1 (+0x2394) */
    u32 lv_seen, wake_at, wakes;              /* X37: delay keeps running when VR sleeps; half press to wake it */
    u32 st_lv, st_scan, st_total;             /* X37: ms arm -> steady LV, pre-scan ms, arm -> series start */
    /* X44 (user 2026-12-12: one folder per pixel-shift run): storage-folder setting 0x0401 (u16 at 0xC2528268,
     * default 100) switched to a new number for the run; merged files go into that DCF folder (pxs_t + 0x23B4) */
    u32 out_folder, pf_orig, pf_new, pf_rb, pf_ram, pf_dcf, pf_probe, pf_last, pf_restored;
    /* X47 (user 2026-12-12: names that show a set is pixel shift): folder suffix 0x0400 "PXSnn" (nn = shots), file
     * prefix 0x0500 "PXS" during the run; read-backs, the original values and the folders probed (pxs_t + 0x23D8) */
    u32 nm_suf_rb[2], nm_pfx_rb, nm_suf_orig[2], nm_pfx_orig, nm_wrc, nm_probes, nm_restored;
    volatile u32 card_status;  /* A102 +0x23FC */
    u32 reuse_nf[4];           /* S109 +0x2400: reused folder per PXS04/08/16/24 (this power-up) */
} pxs_t;
_Static_assert(__builtin_offsetof(pxs_t, state) == 0x18u && __builtin_offsetof(pxs_t, merge_pct) == 0x20u &&
               __builtin_offsetof(pxs_t, ov_owned) == 0x650u && __builtin_offsetof(pxs_t, ov_paints) == 0x670u &&
               __builtin_offsetof(pxs_t, ov_passes) == 0x67Cu, "X20 pxs_overlay.h offsets");
_Static_assert(__builtin_offsetof(pxs_t, drop_ms) == 0x688u && __builtin_offsetof(pxs_t, tr) == 0x6C8u &&
               __builtin_offsetof(pxs_t, tr_n) == 0x21C8u && __builtin_offsetof(pxs_t, jpg_rc) == 0x21E4u &&
               __builtin_offsetof(pxs_t, hr_rc) == 0x21F4u && __builtin_offsetof(pxs_t, hr_dx) == 0x2230u &&
               __builtin_offsetof(pxs_t, hr_tk) == 0x22F0u && __builtin_offsetof(pxs_t, hr_win) == 0x231Cu &&
               __builtin_offsetof(pxs_t, bench) == 0x2320u &&
               __builtin_offsetof(pxs_t, bench2) == 0x2330u &&
               __builtin_offsetof(pxs_t, w_seq) == 0x2374u && __builtin_offsetof(pxs_t, hr_tiles0) == 0x2394u &&
               __builtin_offsetof(pxs_t, out_folder) == 0x23B4u &&
               __builtin_offsetof(pxs_t, nm_suf_rb) == 0x23D8u && __builtin_offsetof(pxs_t, card_status) == 0x23FCu && __builtin_offsetof(pxs_t, reuse_nf) == 0x2400u && sizeof(pxs_t) == 0x2410u,
               "X25/X27 ptp_read_pxs.py offsets");
_Static_assert(__builtin_offsetof(cm_t, burst_viewall_off) == 0xAACu && __builtin_offsetof(bt_t, pxs_mem) == 0x16Cu,
               "X20 pxs_overlay.h anchor chain (C118: +0x16C)");

IMG_FN static void pxs_sleep(u32 ms)
{
    ((void (*)(u32))PXS_FN_DLY_TSK)(ms);   /* 0x100363A8 is ARM mode! */
}

IMG_FN static s32 pxs_s16(const u8 *b)
{
    return (s32)(short)((u32)b[0] | ((u32)b[1] << 8));
}

IMG_FN static s32 pxs_abs(s32 v) { return v < 0 ? -v : v; }

IMG_FN static u32 pxs_shots_val(u32 idx)
{
    return (0x18100804u >> ((idx & 3u) * 8u)) & 0xFFu;   /* X18: 4, 8, 16, 24 (32 dropped) */
}

IMG_FN static u32 pxs_delay_sec(u32 idx)
{
    return (0x000A0502u >> ((idx & 3u) * 8u)) & 0xFFu;   /* 2, 5, 10, 0 */
}

IMG_FN static u32 pxs_step_x(u32 idx)
{
    return (0x1F1D1E1Eu >> ((idx & 3u) * 8u)) & 0xFFu;   /* 30, 30, 29, 31 */
}

IMG_FN static u32 pxs_step_y(u32 idx)
{
    return (0x1A1A191Au >> ((idx & 3u) * 8u)) & 0xFFu;   /* 26, 25, 26, 26 */
}

IMG_FN static void pxs_read_complete(u32 event, const u8 *result)
{
    cm_t *c = cm_get();
    bt_t *bt = BTP(c);
    if (!bt || !bt->pxs_mem) return;
    pxs_t *p = (pxs_t *)bt->pxs_mem;
    u32 st = (event == PXS_VR_RESPONSE_EVT && result) ? (u32)result[0] : 0x103u;
    __atomic_store_n(&p->reply, st, __ATOMIC_RELEASE);
}

IMG_FN static u32 pxs_prologue_mask(void)
{
    u32 m = 0u;
    if (PXS_H(PXS_FN_UNLOCK)     == 0xB510u) m |= 1u << 0;
    if (PXS_H(PXS_FN_BUILD_SLOT) == 0xF000u) m |= 1u << 1;
    if (PXS_H(PXS_FN_BUILD_F040) == 0xB530u) m |= 1u << 2;
    if (PXS_H(PXS_FN_GET_META)   == 0x4918u) m |= 1u << 3;
    if (PXS_H(PXS_FN_CAN_START)  == 0xE92Du) m |= 1u << 4;
    if (PXS_H(PXS_FN_START_SLOT) == 0xB570u) m |= 1u << 5;
    if (PXS_H(PXS_FN_F040_CB)    == 0xB570u) m |= 1u << 6;
    if (PXS_H(PXS_FN_F1F1_CB)    == 0xB570u) m |= 1u << 7;
    if (PXS_H(PXS_FN_CLEAR_DUP)  == 0xE92Du) m |= 1u << 8;
    if (PXS_H(PXS_FN_RESTORE_D2) == 0xB5F8u) m |= 1u << 9;
    if (PXS_H(PXS_FN_PCM_PROP)   == 0xA1E5u) m |= 1u << 10;
    if (PXS_H(PXS_FN_BT_START)   == 0xE92Du) m |= 1u << 11;
    if (PXS_W(PXS_FN_DLY_TSK)    == 0xE92D0010u) m |= 1u << 12;
    if (PXS_H(PXS_FN_SET_READ)   == 0xF5DEu) m |= 1u << 13;
    if (PXS_H(PXS_FN_SET_WRITE)  == 0xF5DEu) m |= 1u << 14;
    return m;
}

/* Native 0x90C2 computer-control switch (camera-verified in Timed Bulb A14-A19) */
IMG_FN static u32 pxs_pc_mode(u32 mode)
{
    u32 s[3], i;
    if ((((u32 (*)(u32))(PXS_FN_PCM_PROP | 1u))(0x2400u) & 0xFFu) == mode) return 0x10000u | mode;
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
        if ((((u32 (*)(u32))(PXS_FN_PCM_PROP | 1u))(0x1B0Cu) & 0xFFu) == 1u) break;
        pxs_sleep(10u);
    }
    return *(volatile u8 *)0xC18CA1D4u | (i << 8);
}

/* Native 0x9207 InitiateCaptureRecInMedia (param1=0xFFFFFFFF no-AF, param2=0 save to SD) */
IMG_FN static u32 pxs_release_9207(void)
{
    u32 req[8], r, code;
    for (u32 i = 0u; i < 8u; ++i) req[i] = 0u;
    ((volatile u16 *)req)[3] = 0x9207u;
    req[3] = 0xFFFFFFFFu;
    ((void (*)(u32 *, u32))0x10317623u)(req, PXS_BT_SESSION);
    if (!PXS_W(PXS_BT_SESSION + 0x10u)) PXS_W(PXS_BT_SESSION + 0x10u) = 1u;   /* A109: E31 (host count 0) */
    ((void (*)(u32))0x103565C1u)(1u);
    ((void (*)(u32))0x1030872Fu)(req[2]);
    r = ((u32 (*)(u32, u32))(PXS_FN_BT_START | 1u))(PXS_BT_SESSION, *(volatile u32 *)PXS_BT_PARAM);
    code = ((u32 (*)(u32, u32))0x1031752Bu)(r, 2u) & 0xFFFFu;
    if (code == 0x2001u) {
        ((void (*)(u32))0x1031B781u)(1u);
        ((void (*)(u32))0x1031B77Bu)(((volatile u32 *)PXS_BT_SESSION)[2] ? 2u : 1u);
    } else {
        ((void (*)(u32))0x1030872Fu)(0u);
    }
    ((void (*)(void))0x10356603u)();
    return (r & 0xFFFFu) | (code << 16);
}

IMG_FN static u32 pxs_bus_idle(void)
{
    u32 head = PXS_W(PXS_VR_QUEUE);
    u32 tail = PXS_W(PXS_VR_QUEUE + 4u);
    return PXS_B(PXS_VR_STATE) == 1u &&
           (tail - head) == 0u &&
           !PXS_W(PXS_VR_PENDING) &&
           !PXS_W(PXS_VR_CALLBACK) &&
           !PXS_W(PXS_VR_STATE + 0x2Cu) &&
           !PXS_W(PXS_VR_STATE + 0x30u);
}

IMG_FN static u32 pxs_admission_ready(void)
{
    return pxs_bus_idle() &&
           !PXS_W(PXS_VR_STATE + 0x20u) &&
           !PXS_W(PXS_VR_STATE + 0x08u) &&
           !PXS_W(PXS_VR_STATE + 0x0Cu) &&
           !PXS_W(PXS_VR_STATE + 0x10u) &&
           !PXS_W(PXS_VR_STATE + 0x18u);
}

IMG_FN static u32 pxs_wait_bus(u32 timeout_ms)
{
    u32 t0 = *(volatile u32 *)CM_MS_CLOCK;
    for (;;) {
        if (pxs_bus_idle()) return 1u;
        if (*(volatile u32 *)CM_MS_CLOCK - t0 >= timeout_ms) return 0u;
        pxs_sleep(10u);
    }
}

/* Verbatim camera-verified BodyVR queue submit/exchange from X4 (DIAG20.BIN ALL PASS) */
IMG_FN static u32 pxs_submit(pxs_t *p, u32 opcode)
{
    if (opcode != 0xF040u && opcode != 0xF1F1u) return 0x105u;
    if (!pxs_admission_ready()) return 0x100u;
    u32 free_val = ~0u;
    if (!__atomic_compare_exchange_n((u32 *)(PXS_VR_QUEUE_LOCK + 4u), &free_val, 0u, 0,
                                     __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
        return 0x101u;
    u32 ready = pxs_admission_ready();
    if (ready) {
        u32 ch, kind, packet, cb;
        if (opcode == 0xF040u) {
            ch = 0x40u;
            kind = 0x13u;
            packet = ((u32 (*)(u32, u32, u32, void *))(PXS_FN_BUILD_F040 | 1u))(
                PXS_TELEMETRY_SIZE, 1u, PXS_TELEMETRY_ADDR, p->resp);
            cb = PXS_W(PXS_VR_COMMAND + 0x4Cu);
        } else {
            ch = 0x80u;
            kind = 0x0Au;
            packet = PXS_VR_WRITE_DATA;
            cb = (PXS_FN_F1F1_CB | 1u);
            volatile u8 *wd = (volatile u8 *)PXS_VR_WRITE_DATA;
            for (u32 i = 0u; i < 10u; ++i) wd[i] = p->payload[i];
        }
        u32 tail = PXS_W(PXS_VR_QUEUE + 4u);
        ((void (*)(u32, u32, u32, u32, u32))(PXS_FN_BUILD_SLOT | 1u))(tail, ch, kind, packet, cb);
        u32 empty = 0u;
        ready = pxs_admission_ready() &&
                __atomic_compare_exchange_n((u32 *)PXS_VR_CALLBACK, &empty, p->cb_addr, 0,
                                            __ATOMIC_ACQ_REL, __ATOMIC_RELAXED);
        if (ready) {
            const u32 *src = (const u32 *)&p->req;
            volatile u32 *dst = (volatile u32 *)PXS_VR_REQUEST;
            for (u32 i = 0u; i < 10u; ++i) dst[i] = src[i];
            PXS_H(PXS_VR_REQUEST_META + 0x2Au) = (u16)opcode;
            PXS_H(PXS_VR_REQUEST_META + 0x2Cu) = 0u;
            PXS_W(PXS_VR_REQUEST_META + 0x30u) = p->req.output;
            if (opcode == 0xF040u) {
                PXS_H(PXS_VR_READ + 2u) = PXS_TELEMETRY_ADDR;
                PXS_H(PXS_VR_READ + 4u) = PXS_TELEMETRY_SIZE;
                PXS_H(PXS_VR_READ + 8u) = 0u;
                PXS_W(PXS_VR_READ + 0xCu) = (u32)p->resp;
                PXS_W(PXS_VR_STATE + 0x28u) = 0u;
                PXS_W(PXS_VR_COMMAND + 0x78u) = (PXS_FN_F040_CB | 1u);
                PXS_W(PXS_VR_WRITE_CTX + 8u)  = (PXS_FN_F040_CB | 1u);
            } else {
                PXS_W(PXS_VR_WRITE_CTX + 8u) = 0u;
                PXS_W(PXS_VR_COMMAND + 0x28u) = cb;
                if (!PXS_W(PXS_VR_REQUEST_META + 0x30u))
                    PXS_W(PXS_VR_REQUEST_META + 0x30u) = ((u32 (*)(u32))(PXS_FN_GET_META | 1u))(kind);
            }
            __atomic_store_n(&p->reply, 0x102u, __ATOMIC_RELAXED);
            PXS_W(PXS_VR_PENDING) = 1u;
            __atomic_thread_fence(__ATOMIC_RELEASE);
            PXS_W(PXS_VR_QUEUE + 4u) = tail + 1u;
            if (PXS_B(PXS_VR_STATE) == 1u &&
                ((u32 (*)(u32, u32))(PXS_FN_CAN_START | 1u))(ch, kind)) {
                PXS_W(PXS_VR_STATE + 0x2Cu) = 1u;
                u32 slot = PXS_VR_QUEUE_SLOTS + (tail & 31u) * PXS_VR_QUEUE_SLOT_SZ;
                ((u32 (*)(u32))(PXS_FN_START_SLOT | 1u))(slot);
            }
        }
    }
    ((void (*)(u32))(PXS_FN_UNLOCK | 1u))(PXS_VR_QUEUE_LOCK);
    return ready ? 0u : 0x104u;
}

IMG_FN static u32 pxs_exchange(pxs_t *p, u32 opcode)
{
    u32 sub = pxs_submit(p, opcode);
    if (sub) return sub;
    u32 status = 0x102u;
    for (u32 tries = 0u; tries < 200u; ++tries) {
        status = __atomic_load_n(&p->reply, __ATOMIC_ACQUIRE);
        if (status != 0x102u) break;
        pxs_sleep(10u);
    }
    return status;
}

IMG_FN static u32 pxs_read_f040(pxs_t *p, pxs_snap_t *out)
{
    for (u32 i = 0u; i < 48u; ++i) p->resp[i] = 0u;
    u32 *rw = (u32 *)&p->req;
    for (u32 i = 0u; i < 10u; ++i) rw[i] = 0u;
    p->req.opcode = 0xF040u;
    p->req.address = PXS_TELEMETRY_ADDR;
    p->req.length = PXS_TELEMETRY_SIZE;
    p->req.output = (u32)p->resp;
    out->d2_cache = PXS_W(PXS_VR_D2_CACHE);
    u32 st = pxs_exchange(p, 0xF040u);
    out->status = st;
    if (!st) for (u32 i = 0u; i < 48u; ++i) out->telemetry[i] = p->resp[i];
    return st;
}

IMG_FN static u32 pxs_send_d7(pxs_t *p, s32 x, s32 y)
{
    if (!pxs_wait_bus(250u)) return 0x104u;
    if (!PXS_W(PXS_VR_D2_CACHE) || PXS_W(PXS_VR_D4_CACHE)) return 0x106u;
    p->payload[0] = 0u;
    p->payload[1] = (u8)(x & 0xFF);
    p->payload[2] = (u8)((x >> 8) & 0xFF);
    p->payload[3] = (u8)(y & 0xFF);
    p->payload[4] = (u8)((y >> 8) & 0xFF);
    p->payload[5] = 16u;
    p->payload[6] = 16u;
    p->payload[7] = 0u;
    p->payload[8] = 0u;
    p->payload[9] = 2u;
    u32 *rw = (u32 *)&p->req;
    for (u32 i = 0u; i < 10u; ++i) rw[i] = 0u;
    p->req.opcode = 0xF1F1u;
    p->req.payload = (u32)p->payload;
    return pxs_exchange(p, 0xF1F1u);
}

IMG_FN static u32 pxs_settled(const pxs_snap_t *s)
{
    for (u32 a = 0u; a < 3u; ++a) {
        s32 tgt = pxs_s16(s->telemetry + 2u * a);
        s32 mea = pxs_s16(s->telemetry + 0x24u + 2u * a);
        if (pxs_abs(tgt - mea) > 48) return 0u;
    }
    return 1u;
}

IMG_FN static u32 pxs_pos_ok(const pxs_snap_t *s, s32 xt, s32 yt)
{
    if (s->status || s->telemetry[0x22] != PXS_VR_HOLD || !pxs_settled(s)) return 0u;
    for (u32 a = 0u; a < 3u; ++a) {
        s32 want = a == 0u ? xt : yt;
        s32 tgt = pxs_s16(s->telemetry + 2u * a);
        s32 mea = pxs_s16(s->telemetry + 0x24u + 2u * a);
        if (tgt != want || pxs_abs(mea - want) > 24) return 0u;
    }
    return 1u;
}

/* X25: append one trace entry for frame i from the last F040 snapshot. */
IMG_FN static void pxs_tr(pxs_t *p, u32 i, u32 kind)
{
    if (i >= PXS_TR_FRAMES || p->tr_n[i] >= PXS_TR_N) return;
    u32 n = p->tr_n[i]++;
    u32 el = *(volatile u32 *)CM_MS_CLOCK - p->tr_t0;
    p->tr[i][n].ms = (u16)(el < 0xFFFFu ? el : 0xFFFFu);
    p->tr[i][n].kind = (u8)kind;
    p->tr[i][n].mode = p->tmp.status ? 0xEEu : p->tmp.telemetry[0x22];
    p->tr[i][n].tx = (s16)pxs_s16(p->tmp.telemetry + 0);
    p->tr[i][n].ty = (s16)pxs_s16(p->tmp.telemetry + 2);
    p->tr[i][n].mx = (s16)pxs_s16(p->tmp.telemetry + 0x24);
    p->tr[i][n].my = (s16)pxs_s16(p->tmp.telemetry + 0x26);
}

/* X18 positions (user 2026-12-09, plan A). c = i & 3 walks the 1-pixel square (0,0) (1,0) (1,1) (0,1); the
 * half-pixel sub-position is added on top (sx >> 1, sy >> 1 = half a pixel):
 *   4  shots: the square once                                      -> 24 MP true colour
 *   8  shots: the square twice (summed in the merge)               -> 24 MP, finer
 *   16 shots: square at (0,0) and at diagonal (1/2,1/2), each twice -> ~48 MP quincunx (merge not yet)
 *   24 shots: square at the 4 sub-positions (0,0) (1/2,0) (1/2,1/2) (0,1/2), then the diagonal square twice more
 *             -> 96 MP (merge not yet) */
IMG_FN static void pxs_target(u32 i, u32 shots, u32 sx, u32 sy, s32 *ox, s32 *oy)
{
    u32 c = i & 3u;
    u32 cx = (c == 1u || c == 2u) ? 1u : 0u;
    u32 cy = (c == 2u || c == 3u) ? 1u : 0u;
    u32 px = 0u, py = 0u;
    if (shots == 16u) {
        px = py = (i >> 2) & 1u;                  /* 0-3 (0,0), 4-7 diag, 8-11 (0,0), 12-15 diag */
    } else if (shots == 24u) {
        if (i < 16u) {
            u32 f = (i >> 2) & 3u;
            px = (f == 1u || f == 2u) ? 1u : 0u;
            py = (f == 2u || f == 3u) ? 1u : 0u;
        } else {
            px = py = 1u;                         /* 16-23: diagonal square twice more */
        }
    }
    *ox = (s32)(sx * cx + (sx >> 1) * px);
    *oy = (s32)(sy * cy + (sy >> 1) * py);
}

/* X34: pixel-shift CPU1 worker ("Z5PXW1", pinned to CPU1, prio 0x32, 8 KB stack), created on first use. Same
 * scheme as the removed bird engine's Z5BRD1: poll w_seq, call w_fn(w_arg), publish w_done. Idle: 2 ms sleeps;
 * while w_busy (a merge is running) it spins for low latency. */
IMG_FN static void pxs_worker_entry(void)
{
    u32 last = 0u;
    pxs_t *p = 0;
    for (;;) {
        if (!p) {
            cm_t *c = cm_get();
            if (c && BTP(c) && BTP(c)->pxs_mem) { p = (pxs_t *)BTP(c)->pxs_mem; p->w_active = 1u; last = p->w_seq; }
            else { pxs_sleep(50u); continue; }
        }
        u32 seq = p->w_seq;
        if (seq != last) {
            __asm__ volatile ("dmb sy" ::: "memory");
            ((void (*)(u32, u32, u32, u32))(p->w_fn | 1u))(p->w_arg, 0u, 0u, 0u);
            __asm__ volatile ("dmb sy" ::: "memory");
            p->w_done = seq;
            p->w_jobs++;
            last = seq;
        } else if (!p->w_busy) {
            pxs_sleep(2u);
        }
    }
}

IMG_FN static void pxs_worker_start(bt_t *bt, pxs_t *p)
{
    if (!bt || !bt->pxs_worker_fn || p->w_rc == 1u) return;
    u8 *obj = (u8 *)FW(alloc_fn, FW_ALLOC)(0x100u, 0);
    u8 *args = (u8 *)FW(alloc_fn, FW_ALLOC)(0x20u, 0);
    if (!obj || !args) { p->w_rc = 0xE1u; return; }
    for (u32 i = 0u; i < 0x100u; ++i) ((volatile u8 *)obj)[i] = 0u;
    for (u32 i = 0u; i < 0x20u; ++i) ((volatile u8 *)args)[i] = 0u;
    void *desc = Z5_TASK_REG_LOOKUP(0x40u);
    if (desc) for (u32 i = 0u; i < 0x1Cu; ++i) args[i] = ((const volatile u8 *)desc)[i];
    args[0] = 2u;                                   /* CPU1 (bird engine: 0 SMP, 1 CPU0, 2 CPU1) */
    *(u32 *)(args + 4u) = 0x32u;
    *(u32 *)(args + 8u) = 0x2000u;
    args[0x10] = 'Z'; args[0x11] = '5'; args[0x12] = 'P'; args[0x13] = 'X'; args[0x14] = 'W'; args[0x15] = '1';
    args[0x16] = 0u; args[0x17] = 0u;
    *(u32 *)(obj + Z5_TCB_MSGSIZE) = 0x1FFu;
    int rc = Z5_TASK_CREATE(obj, bt->pxs_worker_fn | 1u, args);
    if (rc == 0) rc = Z5_TASK_START(obj);
    p->w_rc = rc == 0 ? 1u : (0xE000u | ((u32)rc & 0xFFu));
}

/* Hand fn(arg) to CPU1; returns the sequence number to wait for (0: no worker). */
IMG_FN static u32 pxs_smp_post(pxs_t *p, u32 fn, u32 arg)
{
    if (!p->w_active || !fn) return 0u;
    u32 seq = p->w_seq + 1u;
    if (!seq) seq = 1u;
    p->w_fn = fn; p->w_arg = arg;
    __asm__ volatile ("dmb sy" ::: "memory");
    p->w_seq = seq;
    return seq;
}

IMG_FN static pxs_t *pxs_ensure(bt_t *bt)
{
    if (!bt || bt->pxs_cb < 0xC0000000u || !(bt->pxs_cb & 1u)) return 0;
    if (!bt->pxs_mem) {
        pxs_t *n = (pxs_t *)FW(alloc_fn, FW_ALLOC)(sizeof(pxs_t), 0);
        if (!n) return 0;
        u32 *w = (u32 *)n;
        for (u32 i = 0u; i < sizeof(pxs_t) / 4u; ++i) w[i] = 0u;
        n->cb_addr = bt->pxs_cb;
        n->err_stage = 0xFFu;
        n->merge_on = 0u;                        /* C140 (user): no in-camera merge unless chosen */
        __asm__ volatile ("dsb sy" ::: "memory");
        bt->pxs_mem = (u32)n;
        pxs_worker_start(bt, n);                     /* X34: own CPU1 worker */
    }
    return (pxs_t *)bt->pxs_mem;
}

IMG_FN static volatile u32 *pxs_pop_log(cm_t *c)
{
    return (volatile u32 *)((pxs_t *)BTP(c)->pxs_mem)->pop;
}

#include "pxs_popup.inc"

/* X14: progress box on the live view while merging (pct 0..100); removed when leaving live view or done. */
/* X19 (user 2026-12-09: the box flashes - shows, vanishes, shows - instead of staying like the LUT box; X18 log:
 * 30 paints, 9.6 s of merge time). During the merge live view keeps running and the stock OSD rewrites its overlay
 * buffers, so a box drawn once is wiped again. Now, about every 100 ms, only the buffers on screen right now are
 * checked with sentinel pixels (box corners, bar fill edge): the box is redrawn only where it was wiped, the bar only
 * where it is missing or shows an older value. No clear on buffer switches. Log 'POPP' (pxs_t.pop):
 * [1] repairs drawn [3] refusals [6] progress 0..16 [19] page [20] non-LV ticks [22] alpha [23] colour shown
 * [24] box repaints [25] ticks [26] bar repaints [8..11] alpha planes seen (for the final clear). */
IMG_FN static u32 pp_at(const pp_geom *g, u32 plane, u32 lx, u32 ly, u32 luma)
{
    u32 x = lx, y = ly;
    if (g->rot == 2u) { x = ly; y = g->h - 1u - lx; }
    else if (g->rot == 1u) { x = g->w - 1u - ly; y = lx; }
    if (!luma) return *(volatile u8 *)(plane + y * g->as + x);
    return *(volatile u8 *)(plane + y * g->cs + (x & ~1u) * 2u + (x & 1u));
}

IMG_FN static void pxs_pop_update(cm_t *c, u32 pct, u32 done)
{
    if (!c || !BTP(c) || !BTP(c)->pxs_mem) return;
    volatile u32 *h = pp_log(c);
    if (((pxs_t *)BTP(c)->pxs_mem)->ov_paints) {          /* X20: the overlay pass draws it; plane route off */
        h[27]++;
        if (pp_shown(c)) pp_clear(c);
        return;
    }
    u32 page = *(volatile u32 *)PXS_PAGE_OBJ_ADDR;
    u32 lv = page == PXS_APPLV_OBJ;
    h[19] = page;
    if (done || !lv) {
        if (!lv) h[20]++;
        if (pp_shown(c)) pp_clear(c);
        return;
    }
    h[25]++;
    pp_geom g;
    if (!pp_geometry(c, &g)) { h[3]++; return; }
    u32 a = PP_R(0x24C0), col = PP_R(0x2440u + 4u * ((PP_R(0x2214) >> 8) & 3u));
    h[22] = a; h[23] = col;
    if (!pp_plane_ok(&g, a, g.as) || !pp_plane_ok(&g, col, g.cs)) { h[3]++; return; }
    pp_remember(h, 8u, a);
    pp_remember(h, 12u, col);
    u32 px, py, pw, ph;
    pp_phys(&g, &px, &py, &pw, &ph);
    h[4] = g.w | g.h << 16; h[5] = g.rot; h[16] = px | py << 16; h[17] = pw | ph << 16;
    g.gate = g.alpha = a; g.color = col;
    if (pct > 100u) pct = 100u;
    u32 prog = (pct * 164u + 512u) >> 10;   /* 0..100 -> 0..16, no divide */
    if (prog > 16u) prog = 16u;
    u32 s2 = g.s * 2u;
    u32 box_ok = pp_at(&g, a, g.x0 + 1u, g.y0 + 1u, 0u) == PP_INK_A &&
                 pp_at(&g, a, g.x0 + g.bw - s2, g.y0 + g.bh - s2, 0u) == PP_INK_A;
    u32 bx = g.x0 + 76u * g.s, by = g.y0 + 22u * g.s + 1u, bwid = 148u * g.s;
    u32 fill = ((bwid >> 4) * prog) & ~1u;
    u32 bar_ok = box_ok;
    if (bar_ok && fill) bar_ok = pp_at(&g, col, bx + fill - 1u, by, 1u) == 0xA1u;
    if (bar_ok && fill < bwid) bar_ok = pp_at(&g, col, bx + fill, by, 1u) == 0x50u;
    if (box_ok && bar_ok) return;
    if (!box_ok) { pp_box(&g); h[24]++; }
    pp_bar(&g, prog);
    h[26]++;
    pp_clean_plane(&g, col, g.cs, 2u);
    pp_clean_plane(&g, a, g.as, 1u);
    PP_DSB();
    h[1]++; h[6] = prog; h[7] = *(volatile u32 *)CM_MS_CLOCK | 1u;
}

/* A102, C140 bench build. Keep the A/B discriminator outside the actual DCF number. */
#define PXS_CARD_B 0x10000u
#define PXS_ALT_NAME 0x20000u
#define PXS_WAITING 0x80000000u
#define PXS_TIMEOUT 0x40000000u
#define PXS_REFRESHED 0x20000000u


#include "pxs_merge.inc"

/* ===== Bilingual UTF-16 label helpers (zero .rodata references for imgcheck) ===== */
IMG_FN static void pxs_put_u(u16 *b, u32 *n, u32 v)
{
    u32 h = 0u, t = 0u;
    while (v >= 100u) { v -= 100u; ++h; }
    while (v >= 10u)  { v -= 10u;  ++t; }
    if (h) b[(*n)++] = (u16)('0' + h);
    if (h || t) b[(*n)++] = (u16)('0' + t);
    b[(*n)++] = (u16)('0' + v);
}

IMG_FN static void pxs_put_hex2(u16 *b, u32 *n, u32 v)
{
    u32 hi = (v >> 4) & 0xFu, lo = v & 0xFu;
    b[(*n)++] = (u16)(hi < 10u ? '0' + hi : 'A' + hi - 10u);
    b[(*n)++] = (u16)(lo < 10u ? '0' + lo : 'A' + lo - 10u);
}

IMG_FN static void pxs_set_slot(u16 *b, u32 n, u32 slot)
{
    b[n] = 0u;
    d7_menu_set(b, slot, HANS_STYLE);
    *(volatile u8 *)RUNTIME_STYLE = CM_RUSSIAN ? 16u : HANS_FONT;
}

IMG_FN static void pxs_put_title(u16 *b, u32 *n, u32 hans)
{
    if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[(*n)++] = 0x30D4u; ((volatile u16 *)b)[(*n)++] = 0x30AFu; ((volatile u16 *)b)[(*n)++] = 0x30BBu; ((volatile u16 *)b)[(*n)++] = 0x30EBu; ((volatile u16 *)b)[(*n)++] = 0x30B7u; ((volatile u16 *)b)[(*n)++] = 0x30D5u; ((volatile u16 *)b)[(*n)++] = 0x30C8u; } else { ((volatile u16 *)b)[(*n)++] = 0x0421u; ((volatile u16 *)b)[(*n)++] = 0x0434u; ((volatile u16 *)b)[(*n)++] = 0x0432u; ((volatile u16 *)b)[(*n)++] = 0x0438u; ((volatile u16 *)b)[(*n)++] = 0x0433u; ((volatile u16 *)b)[(*n)++] = 0x0020u; ((volatile u16 *)b)[(*n)++] = 0x043Fu; ((volatile u16 *)b)[(*n)++] = 0x0438u; ((volatile u16 *)b)[(*n)++] = 0x043Au; ((volatile u16 *)b)[(*n)++] = 0x0441u; ((volatile u16 *)b)[(*n)++] = 0x0435u; ((volatile u16 *)b)[(*n)++] = 0x043Bu; ((volatile u16 *)b)[(*n)++] = 0x0435u; ((volatile u16 *)b)[(*n)++] = 0x0439u; } } else if (hans) {
        b[(*n)++] = 0x50CFu; b[(*n)++] = 0x7D20u; /* 像素 */
        b[(*n)++] = 0x4F4Du; b[(*n)++] = 0x79FBu; /* 位移 */
        b[(*n)++] = 0x62CDu; b[(*n)++] = 0x6444u; /* 拍摄 */
    } else {
        b[(*n)++] = 'P'; b[(*n)++] = 'i'; b[(*n)++] = 'x'; b[(*n)++] = 'e'; b[(*n)++] = 'l';
        b[(*n)++] = ' '; b[(*n)++] = 's'; b[(*n)++] = 'h'; b[(*n)++] = 'i'; b[(*n)++] = 'f'; b[(*n)++] = 't';
    }
}

IMG_FN static void pxs_entry_label(cm_t *c)
{
    u16 b[24];
    u32 n = 0u;
    pxs_put_title(b, &n, CM_HANS);
    pxs_set_slot(b, n, PXS_SLOT_ENTRY);
}

IMG_FN static void pxs_sub_labels(cm_t *c)
{
    bt_t *bt = BTP(c);
    pxs_t *p = pxs_ensure(bt);
    u32 hans = CM_HANS;
    u32 st = p ? p->state : PXS_ST_IDLE;
    u32 shots = p ? pxs_shots_val(p->shots_idx) : 4u;
    u32 dsec = p ? pxs_delay_sec(p->delay_idx) : 2u;
    u16 b[28];
    u32 n;

    /* Row 0: Start / Stop */
    n = 0u;
    if (st == PXS_ST_ARMED || st == PXS_ST_RUNNING || st == PXS_ST_MERGING) {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30C6u; ((volatile u16 *)b)[n++] = 0x30A4u; ((volatile u16 *)b)[n++] = 0x30B7u; } else { ((volatile u16 *)b)[n++] = 0x041Eu; ((volatile u16 *)b)[n++] = 0x0441u; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x043Du; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0432u; ((volatile u16 *)b)[n++] = 0x0438u; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x044Cu; } } else if (hans) { b[n++] = 0x505Cu; b[n++] = 0x6B62u; b[n++] = 0x62CDu; b[n++] = 0x6444u; } /* 停止拍摄 */
        else { b[n++] = 'S'; b[n++] = 't'; b[n++] = 'o'; b[n++] = 'p'; }
    } else {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30B5u; ((volatile u16 *)b)[n++] = 0x30C4u; ((volatile u16 *)b)[n++] = 0x30A8u; ((volatile u16 *)b)[n++] = 0x30A4u; ((volatile u16 *)b)[n++] = 0x30ABu; ((volatile u16 *)b)[n++] = 0x30A4u; ((volatile u16 *)b)[n++] = 0x30B7u; } else { ((volatile u16 *)b)[n++] = 0x041Du; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x0447u; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x044Cu; ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x0441u; ((volatile u16 *)b)[n++] = 0x044Au; ((volatile u16 *)b)[n++] = 0x0451u; ((volatile u16 *)b)[n++] = 0x043Cu; ((volatile u16 *)b)[n++] = 0x043Au; ((volatile u16 *)b)[n++] = 0x0443u; } } else if (hans) { b[n++] = 0x5F00u; b[n++] = 0x59CBu; b[n++] = 0x62CDu; b[n++] = 0x6444u; } /* 开始拍摄 */
        else { b[n++] = 'S'; b[n++] = 't'; b[n++] = 'a'; b[n++] = 'r'; b[n++] = 't'; }
    }
    pxs_set_slot(b, n, PXS_SLOT_ROW0 + 0u);

    /* Row 1: Shots */
    n = 0u;
    if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30DEu; ((volatile u16 *)b)[n++] = 0x30A4u; ((volatile u16 *)b)[n++] = 0x30B9u; ((volatile u16 *)b)[n++] = 0x30A6u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } else { ((volatile u16 *)b)[n++] = 0x041Au; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x0434u; ((volatile u16 *)b)[n++] = 0x0440u; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0432u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } } else if (hans) { b[n++] = 0x5F20u; b[n++] = 0x6570u; b[n++] = 0xFF1Au; } /* 张数： */
    else { b[n++] = 'S'; b[n++] = 'h'; b[n++] = 'o'; b[n++] = 't'; b[n++] = 's'; b[n++] = ':'; b[n++] = ' '; }
    pxs_put_u(b, &n, shots);
    pxs_set_slot(b, n, PXS_SLOT_ROW0 + 1u);

    /* Row 2: Delay */
    n = 0u;
    if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30C7u; ((volatile u16 *)b)[n++] = 0x30A3u; ((volatile u16 *)b)[n++] = 0x30ECu; ((volatile u16 *)b)[n++] = 0x30A4u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } else { ((volatile u16 *)b)[n++] = 0x0417u; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x0434u; ((volatile u16 *)b)[n++] = 0x0435u; ((volatile u16 *)b)[n++] = 0x0440u; ((volatile u16 *)b)[n++] = 0x0436u; ((volatile u16 *)b)[n++] = 0x043Au; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } } else if (hans) { b[n++] = 0x5EF6u; b[n++] = 0x8FDFu; b[n++] = 0xFF1Au; } /* 延迟： */
    else { b[n++] = 'D'; b[n++] = 'e'; b[n++] = 'l'; b[n++] = 'a'; b[n++] = 'y'; b[n++] = ':'; b[n++] = ' '; }
    pxs_put_u(b, &n, dsec);
    if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x30D3u; ((volatile u16 *)b)[n++] = 0x30E7u; ((volatile u16 *)b)[n++] = 0x30A6u; } else { ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x0441u; } } else if (hans) b[n++] = 0x79D2u; else b[n++] = 's'; /* 秒 / s */
    pxs_set_slot(b, n, PXS_SLOT_ROW0 + 2u);

    /* Row 3: In-camera DNG merge toggle (4/8 true colour, X28: 16/24 high-res) */
    n = 0u;
    u32 mg = p ? (p->merge_on & 3u) : 0u;   /* X29: 0 off, 1 DNG, 2 JPG, 3 DNG+JPG */
    if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30B4u; ((volatile u16 *)b)[n++] = 0x30A6u; ((volatile u16 *)b)[n++] = 0x30BBu; ((volatile u16 *)b)[n++] = 0x30A4u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } else { ((volatile u16 *)b)[n++] = 0x0421u; ((volatile u16 *)b)[n++] = 0x0431u; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0440u; ((volatile u16 *)b)[n++] = 0x043Au; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } } else if (hans) {
        b[n++] = 0x5408u; b[n++] = 0x6210u; b[n++] = 0xFF1Au;                 /* 合成： */
    } else {
        b[n++] = 'M'; b[n++] = 'e'; b[n++] = 'r'; b[n++] = 'g'; b[n++] = 'e'; b[n++] = ':'; b[n++] = ' ';
    }
    if (!mg) {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30AAu; ((volatile u16 *)b)[n++] = 0x30D5u; } else { ((volatile u16 *)b)[n++] = 0x0412u; ((volatile u16 *)b)[n++] = 0x044Bu; ((volatile u16 *)b)[n++] = 0x043Au; ((volatile u16 *)b)[n++] = 0x043Bu; ((volatile u16 *)b)[n++] = 0x002Eu; } } else if (hans) { b[n++] = 0x5173u; }                                          /* 关 */
        else { b[n++] = 'O'; b[n++] = 'F'; b[n++] = 'F'; }
    } else {
        if (mg & 1u) { b[n++] = 'D'; b[n++] = 'N'; b[n++] = 'G'; }
        if (mg == 3u) b[n++] = '+';
        if (mg & 2u) { b[n++] = 'J'; b[n++] = 'P'; b[n++] = 'G'; }
        if (shots > 8u) {                                                        /* X28: （4800万）/（9600万） */
            if (CM_RUSSIAN || CM_JAPANESE) { b[n++] = ' '; b[n++] = '('; if (shots >= 24u) { b[n++] = '9'; b[n++] = '6'; } else { b[n++] = '4'; b[n++] = '8'; } if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x004Du; ((volatile u16 *)b)[n++] = 0x0050u; ((volatile u16 *)b)[n++] = 0x0029u; } else { ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x041Cu; ((volatile u16 *)b)[n++] = 0x043Fu; ((volatile u16 *)b)[n++] = 0x0029u; } } else if (hans) {
                b[n++] = 0xFF08u;
                if (shots >= 24u) { b[n++] = '9'; b[n++] = '6'; } else { b[n++] = '4'; b[n++] = '8'; }
                b[n++] = '0'; b[n++] = '0'; b[n++] = 0x4E07u; b[n++] = 0xFF09u;
            } else {
                b[n++] = ' '; b[n++] = '(';
                if (shots >= 24u) { b[n++] = '9'; b[n++] = '6'; } else { b[n++] = '4'; b[n++] = '8'; }
                b[n++] = ' '; b[n++] = 'M'; b[n++] = 'P'; b[n++] = ')';
            }
        }
    }
    pxs_set_slot(b, n, PXS_SLOT_ROW0 + 3u);

    /* Row 4: Status */
    n = 0u;
    if (p && (p->card_status & PXS_WAITING)) {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30ABu; ((volatile u16 *)b)[n++] = 0x30FCu; ((volatile u16 *)b)[n++] = 0x30C9u; ((volatile u16 *)b)[n++] = 0x30CBu; ((volatile u16 *)b)[n++] = 0x30ADu; ((volatile u16 *)b)[n++] = 0x30EDu; ((volatile u16 *)b)[n++] = 0x30AFu; } else { ((volatile u16 *)b)[n++] = 0x0417u; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x043Fu; ((volatile u16 *)b)[n++] = 0x0438u; ((volatile u16 *)b)[n++] = 0x0441u; ((volatile u16 *)b)[n++] = 0x044Cu; ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x043Du; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x043Au; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x0440u; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x0443u; } } else if (hans) { b[n++]=0x7B49u; b[n++]=0x5F85u; b[n++]=0x5199u; b[n++]=0x5361u; }
        else { b[n++]='W'; b[n++]='r'; b[n++]='i'; b[n++]='t'; b[n++]='i'; b[n++]='n'; b[n++]='g'; }
    } else if (st == PXS_ST_DONE && (p->card_status & PXS_TIMEOUT)) {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30ABu; ((volatile u16 *)b)[n++] = 0x30FCu; ((volatile u16 *)b)[n++] = 0x30C9u; ((volatile u16 *)b)[n++] = 0x30ABu; ((volatile u16 *)b)[n++] = 0x30AFu; ((volatile u16 *)b)[n++] = 0x30CBu; ((volatile u16 *)b)[n++] = 0x30F3u; } else { ((volatile u16 *)b)[n++] = 0x041Fu; ((volatile u16 *)b)[n++] = 0x0440u; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0432u; ((volatile u16 *)b)[n++] = 0x0435u; ((volatile u16 *)b)[n++] = 0x0440u; ((volatile u16 *)b)[n++] = 0x044Cu; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x0435u; ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x043Au; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x0440u; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x0443u; } } else if (hans) { b[n++]=0x5B8Cu; b[n++]=0x6210u; b[n++]=' '; b[n++]=0x8BF7u; b[n++]=0x67E5u; b[n++]=0x5361u; }
        else { b[n++]='C'; b[n++]='h'; b[n++]='e'; b[n++]='c'; b[n++]='k'; b[n++]=' '; b[n++]='c'; b[n++]='a'; b[n++]='r'; b[n++]='d'; }
    } else if (st == PXS_ST_MERGING && p) {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30B7u; ((volatile u16 *)b)[n++] = 0x30E7u; ((volatile u16 *)b)[n++] = 0x30EAu; ((volatile u16 *)b)[n++] = 0x30C1u; ((volatile u16 *)b)[n++] = 0x30E5u; ((volatile u16 *)b)[n++] = 0x30A6u; ((volatile u16 *)b)[n++] = 0x0020u; } else { ((volatile u16 *)b)[n++] = 0x041Eu; ((volatile u16 *)b)[n++] = 0x0431u; ((volatile u16 *)b)[n++] = 0x0440u; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x0431u; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x043Au; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x0020u; } } else if (hans) { b[n++] = 0x5408u; b[n++] = 0x6210u; b[n++] = 0x4E2Du; b[n++] = ' '; } /* 合成中  */
        else { b[n++] = 'D'; b[n++] = 'N'; b[n++] = 'G'; b[n++] = ' '; }
        pxs_put_u(b, &n, p->merge_pct); b[n++] = '%';
    } else if (st == PXS_ST_DONE && p) {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30ABu; ((volatile u16 *)b)[n++] = 0x30F3u; ((volatile u16 *)b)[n++] = 0x30EAu; ((volatile u16 *)b)[n++] = 0x30E7u; ((volatile u16 *)b)[n++] = 0x30A6u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } else { ((volatile u16 *)b)[n++] = 0x0413u; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0432u; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } } else if (hans) { b[n++] = 0x5B8Cu; b[n++] = 0x6210u; b[n++] = 0xFF1Au; } /* 完成： */
        else { b[n++] = 'D'; b[n++] = 'o'; b[n++] = 'n'; b[n++] = 'e'; b[n++] = ':'; b[n++] = ' '; }
        if (p->dng_num) {
            b[n++] = 'D'; b[n++] = 'N'; b[n++] = 'G'; b[n++] = ' ';
            char digits[4];
            pxs_put_dig(digits, p->dng_num & 0xFFFFu, 4u);
            for (u32 i = 0; i < 4u; ++i) b[n++] = (u16)digits[i];
        } else {
            pxs_put_u(b, &n, p->shots_done); b[n++] = '/'; pxs_put_u(b, &n, p->shots);
        }
    } else if (st == PXS_ST_ERR && p) {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30A8u; ((volatile u16 *)b)[n++] = 0x30E9u; ((volatile u16 *)b)[n++] = 0x30FCu; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } else { ((volatile u16 *)b)[n++] = 0x041Eu; ((volatile u16 *)b)[n++] = 0x0448u; ((volatile u16 *)b)[n++] = 0x0438u; ((volatile u16 *)b)[n++] = 0x0431u; ((volatile u16 *)b)[n++] = 0x043Au; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; } } else if (hans) { b[n++] = 0x5931u; b[n++] = 0x8D25u; b[n++] = 0xFF1Au; } /* 失败： */
        else { b[n++] = 'E'; b[n++] = 'r'; b[n++] = 'r'; b[n++] = ':'; b[n++] = ' '; }
        pxs_put_u(b, &n, p->shots_done); b[n++] = '/'; pxs_put_u(b, &n, p->shots);
        b[n++] = ' '; b[n++] = 'E'; pxs_put_hex2(b, &n, p->err_code);
    } else if (st == PXS_ST_ARMED) {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30BFu; ((volatile u16 *)b)[n++] = 0x30A4u; ((volatile u16 *)b)[n++] = 0x30ADu; } else { ((volatile u16 *)b)[n++] = 0x041Eu; ((volatile u16 *)b)[n++] = 0x0436u; ((volatile u16 *)b)[n++] = 0x0438u; ((volatile u16 *)b)[n++] = 0x0434u; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x043Du; ((volatile u16 *)b)[n++] = 0x0438u; ((volatile u16 *)b)[n++] = 0x0435u; } } else if (hans) { b[n++] = 0x7B49u; b[n++] = 0x5F85u; b[n++] = 0x4E2Du; } /* 等待中 */
        else { b[n++] = 'A'; b[n++] = 'r'; b[n++] = 'm'; b[n++] = 'e'; b[n++] = 'd'; }
    } else if (st == PXS_ST_RUNNING) {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30B5u; ((volatile u16 *)b)[n++] = 0x30C4u; ((volatile u16 *)b)[n++] = 0x30A8u; ((volatile u16 *)b)[n++] = 0x30A4u; } else { ((volatile u16 *)b)[n++] = 0x0421u; ((volatile u16 *)b)[n++] = 0x044Au; ((volatile u16 *)b)[n++] = 0x0451u; ((volatile u16 *)b)[n++] = 0x043Cu; ((volatile u16 *)b)[n++] = 0x043Au; ((volatile u16 *)b)[n++] = 0x0430u; } } else if (hans) { b[n++] = 0x8FD0u; b[n++] = 0x884Cu; b[n++] = 0x4E2Du; } /* 运行中 */
        else { b[n++] = 'R'; b[n++] = 'u'; b[n++] = 'n'; b[n++] = 'n'; b[n++] = 'i'; b[n++] = 'n'; b[n++] = 'g'; }
    } else {
        if (CM_RUSSIAN || CM_JAPANESE) { if (CM_JAPANESE) { ((volatile u16 *)b)[n++] = 0x30B8u; ((volatile u16 *)b)[n++] = 0x30E7u; ((volatile u16 *)b)[n++] = 0x30A6u; ((volatile u16 *)b)[n++] = 0x30BFu; ((volatile u16 *)b)[n++] = 0x30A4u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x30B8u; ((volatile u16 *)b)[n++] = 0x30E5u; ((volatile u16 *)b)[n++] = 0x30F3u; ((volatile u16 *)b)[n++] = 0x30D3u; ((volatile u16 *)b)[n++] = 0x004Fu; ((volatile u16 *)b)[n++] = 0x004Bu; } else { ((volatile u16 *)b)[n++] = 0x0421u; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x0430u; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x0443u; ((volatile u16 *)b)[n++] = 0x0441u; ((volatile u16 *)b)[n++] = 0x003Au; ((volatile u16 *)b)[n++] = 0x0020u; ((volatile u16 *)b)[n++] = 0x0433u; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0442u; ((volatile u16 *)b)[n++] = 0x043Eu; ((volatile u16 *)b)[n++] = 0x0432u; ((volatile u16 *)b)[n++] = 0x043Eu; } } else if (hans) { b[n++] = 0x72B6u; b[n++] = 0x6001u; b[n++] = 0xFF1Au; b[n++] = 0x5C31u; b[n++] = 0x7EEAu; } /* 状态：就绪 */
        else { b[n++] = 'R'; b[n++] = 'e'; b[n++] = 'a'; b[n++] = 'd'; b[n++] = 'y'; }
    }
    pxs_set_slot(b, n, PXS_SLOT_ROW0 + 4u);
}

/* PAGE0 is shared by the extension pages. It can retain the old header when
 * the user goes back or half-presses. Require the actual top of the menu stack
 * (C1.50, see research/qemu/q3_display.py native_menu_snapshot). */
IMG_FN static u32 pxs_top(cm_t *c)
{
    if (*(volatile u32 *)CURRENT_PAGE != PAGE_MENU || !BTP(c) || !BTP(c)->pxs_hdr) return 0u;
    u32 a = *(volatile u32 *)0xC181DFD0u;
    if ((a & 3u) || a < RAM_LO || a > RAM_HI-16u) return 0u;
    volatile u32 *s = (volatile u32 *)a;
    u32 stride = s[0], count = s[2], base = s[3];
    if (stride < 4u || stride > 256u || !count || count > 256u ||
        ((stride | base) & 3u) || base < RAM_LO || base > RAM_HI-count*stride) return 0u;
    u32 top = *(volatile u32 *)(base+(count-1u)*stride);
    if ((top & 3u) || top < RAM_LO || top > RAM_HI-44u) return 0u;
    return *(volatile u32 *)top == 2u && ((volatile u32 *)top)[10] == BTP(c)->pxs_hdr &&
           ((volatile u32 *)PAGE0)[10] == BTP(c)->pxs_hdr;
}

/* Never issue OPEN_PAGE from the capture task. Repaint only an existing page. */
IMG_FN static void pxs_update_open(cm_t *c, pxs_t *p)
{
    if (!pxs_top(c)) return;
    pxs_sub_labels(c);
    if (!pxs_top(c)) return;
    FW(refresh_fn, REFRESH)(REFRESH_ARG, 3u, 7u);
    p->card_status |= PXS_REFRESHED;
}

IMG_FN static u32 pxs_probe_num(u32 route, u32 num, u32 jpeg)
{
    char path[48];
    pxs_nef_path(path, route, num);
    if (jpeg) {
        u32 n = 0;
        while (path[n]) ++n;
        path[n-3]='J'; path[n-2]='P'; path[n-1]='G';
    }
    return pxs_file_exists(path);
}

/* Require a complete consecutive set on one drive. Never count a backup
 * twice or assemble a set across cards. Only poll the missing tail while
 * writing. Verify the other files once the tail is visible. */
IMG_FN static u32 pxs_wait_cards(cm_t *c, pxs_t *p, u32 folder, u32 before, u32 shots, u32 merge)
{
    u32 start = *(volatile u32 *)CM_MS_CLOCK;
    u32 limit = shots >= 16u ? 40000u : 15000u;
    u32 jpeg = !merge && *(volatile u32 *)0xC252856Cu == 3u;
    u32 found = 0u, chosen = 0u, seen = 0u, complete = 0u, single_at = 0u;
    p->card_status = PXS_WAITING;
    pxs_update_open(c,p);
    for (u32 pass=0; pass<160u && !p->cancel; ++pass) {
        if (merge) pxs_pop_update(c,0u,0u);
        u32 tail = *(volatile u16 *)PXS_DCF_LASTNUM;
        u32 tf = *(volatile u16 *)(PXS_DCF_LASTNUM-2u);
        u32 cand[4];
        cand[0] = (p->pf_dcf & 65535u)==folder ? p->pf_dcf>>16 : 0u;
        cand[1] = before+1u;
        cand[2] = tf==folder && tail>=shots ? tail+1u-shots : 0u;
        cand[3] = p->out_folder ? 1u : 0u;
        if (found) cand[0]=found+1u-shots;
        for (u32 k=0; k<4u && !p->cancel; ++k) {
            u32 first=cand[k], last=first+shots-1u;
            if (!first || last>9999u || (!p->out_folder && first<=before)) continue;
            u32 dup=0u;
            for (u32 j=0; j<k; ++j) if (first==cand[j]) dup=1u;
            if (dup) continue;
            if (found && last != found) continue;
            u32 have=0u, done=0u, route=0u;
            for (u32 drive=0; drive<2u; ++drive) {
                if (complete & (1u<<drive)) {
                    have |= 1u<<drive; done |= 1u<<drive;
                    if (!route) route=chosen;
                    continue;
                }
                u32 r=folder | (drive ? PXS_CARD_B : 0u);
                if (!pxs_probe_num(r,first,jpeg)) {
                    r |= PXS_ALT_NAME;
                    if (!pxs_probe_num(r,first,jpeg)) continue;
                }
                have |= 1u<<drive;
                if (!pxs_probe_num(r,last,jpeg)) continue;
                u32 n=first+1u;
                for (; n<last && !p->cancel; ++n) if (!pxs_probe_num(r,n,jpeg)) break;
                if (n!=last) continue;
                done |= 1u<<drive;
                if (!route) route=r;
            }
            seen |= have;
            if (done) {
                u32 now=*(volatile u32 *)CM_MS_CLOCK;
                if (!found) single_at=now;
                found=last; chosen=route; complete=done;
                /* A short burst can finish on A before B exposes its first file.
                 * Once both drives have been seen, wait for both complete sets. */
                if (done==3u || (seen==done && now-single_at>=(shots<16u ? 2500u : 1500u))) goto ready;
                break;
            }
        }
        if ((u32)(*(volatile u32 *)CM_MS_CLOCK-start)>=limit) break;
        pxs_sleep(250u);
    }
    if (!p->cancel) p->card_status |= PXS_TIMEOUT;
ready:
    if (!p->cancel && found) pxs_sleep(merge ? 1000u : 500u);
    p->mstat[PXM_WAIT_MS]=*(volatile u32 *)CM_MS_CLOCK-start;
    p->mstat[PXM_FIND_N]=jpeg ? 0u : found;
    p->card_status=(p->card_status & PXS_TIMEOUT) | seen | (complete<<2) |
        (chosen & (PXS_CARD_B|PXS_ALT_NAME)) | (jpeg<<8);
    if (!jpeg && found) { p->hint_folder=folder; p->nef_hint=found; }
    return found;
}

IMG_FN static void pxs_show(cm_t *c, u32 refresh)
{
    u16 b[24];
    u32 n = 0u;
    pxs_entry_label(c);
    pxs_sub_labels(c);
    pxs_put_title(b, &n, CM_HANS);
    pxs_set_slot(b, n, SLOT_TITLE_V);
    if (c->title) ((volatile u32 *)c->title)[1] = 3u; /* LP/PXS title slots always UTF-16. */
    c->title_slot = SLOT_TITLE_V;
    /* X17 (user 2026-12-09: shot count showed 1/3/4/8 and "8" took 16): the light REFRESH redraw showed the
     * previous text clipped to its old width. Reopen the page every time, as 定时B门 bt_show does (camera-OK). */
    (void)refresh;
    ((volatile u32 *)PAGE0)[10] = BTP(c)->pxs_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
}

IMG_FN static u32 pxs_entry_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !BTP(c) || !BTP(c)->pxs_hdr) return 0u;
    pxs_show(c, 0u);
    return 0u;
}

IMG_FN static u32 pxs_start_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !BTP(c)) return 0u;
    pxs_t *p = pxs_ensure(BTP(c));
    if (!p) return 0u;
    if (p->state == PXS_ST_ARMED || p->state == PXS_ST_RUNNING || p->state == PXS_ST_MERGING) {
        p->cancel = 1u;
        if (p->state == PXS_ST_ARMED) p->state = PXS_ST_CANCELLED;
        pxs_show(c, 1u);
        return 0u;
    }
    if (pxs_prologue_mask() != 0x7FFFu) {
        p->state = PXS_ST_ERR;
        p->err_code = 0xFEu;
        pxs_show(c, 1u);
        return 0u;
    }
#ifdef LIVE_PHOTO
    if (lp_blocks_pxs(c)) {   /* C115: Live Photo on (16:9 area, release counting) */
        p->state = PXS_ST_ERR;
        p->err_code = 0x3Au;
        pxs_show(c, 1u);
        return 0u;
    }
#endif
    p->card_status = 0u;
    p->cancel = 0u;
    p->lv_ticks = 0u;
    p->pre_done = 0u;
    p->bench_done = 0u;
    p->lv_seen = 0u; p->wake_at = 0u; p->wakes = 0u;
    p->st_lv = p->st_scan = p->st_total = 0u;
    p->shots = pxs_shots_val(p->shots_idx);
    p->shots_done = 0u;
    p->err_stage = 0xFFu;
    p->err_code = 0u;
    p->arm_t0 = *(volatile u32 *)CM_MS_CLOCK;
    p->state = PXS_ST_ARMED;
#if defined(BULB_MENU) && defined(BT_CLOSE_TASK) && defined(BT_HALF_PRESS)
    /* X14 (user 2026-12-09): leave the menu by itself like 定时B门 (A19, camera-OK): burst_task's bulb_step sends a
     * simulated half press 0.2 s after "开始拍摄" (released 0.3 s later); pxs_watch then waits for steady live view
     * plus the chosen delay as before. */
    BTP(c)->close_at = (*(volatile u32 *)CM_MS_CLOCK + 200u) | 1u;
#endif
    pxs_show(c, 1u);
    return 0u;
}

IMG_FN static void pxs_cycle(u32 field, u32 up)
{
    cm_t *c = cm_get();
    if (!c || !BTP(c)) return;
    pxs_t *p = pxs_ensure(BTP(c));
    if (!p) return;
    if (p->state != PXS_ST_ARMED && p->state != PXS_ST_RUNNING && p->state != PXS_ST_MERGING) {
        if (field == 2u) {
            p->merge_on = up ? ((p->merge_on + 1u) & 3u) : ((p->merge_on + 3u) & 3u);   /* X29: 关/DNG/JPG/DNG+JPG */
        } else {
            u32 *v = field == 0u ? &p->shots_idx : &p->delay_idx;
            *v = up ? ((*v + 1u) & 3u) : ((*v + 3u) & 3u);
        }
    }
    pxs_show(c, 1u);
}

IMG_FN static u32 pxs_shots_up(u32 a, u32 b, u32 d, u32 e) { (void)a;(void)b;(void)d;(void)e; pxs_cycle(0u, 1u); return 0u; }
IMG_FN static u32 pxs_shots_dn(u32 a, u32 b, u32 d, u32 e) { (void)a;(void)b;(void)d;(void)e; pxs_cycle(0u, 0u); return 0u; }
IMG_FN static u32 pxs_delay_up(u32 a, u32 b, u32 d, u32 e) { (void)a;(void)b;(void)d;(void)e; pxs_cycle(1u, 1u); return 0u; }
IMG_FN static u32 pxs_delay_dn(u32 a, u32 b, u32 d, u32 e) { (void)a;(void)b;(void)d;(void)e; pxs_cycle(1u, 0u); return 0u; }
IMG_FN static u32 pxs_step_up (u32 a, u32 b, u32 d, u32 e) { (void)a;(void)b;(void)d;(void)e; pxs_cycle(2u, 1u); return 0u; }
IMG_FN static u32 pxs_step_dn (u32 a, u32 b, u32 d, u32 e) { (void)a;(void)b;(void)d;(void)e; pxs_cycle(2u, 0u); return 0u; }
IMG_FN static u32 pxs_stat_ok (u32 a, u32 b, u32 d, u32 e) { (void)a;(void)b;(void)d;(void)e; cm_t *c = cm_get(); if (c) pxs_show(c, 1u); return 0u; }

/* ===== Capture sequence engine (called every 50 ms from burst_task) ===== */
/* X30: NEF pre-scan (last NEF before the series) - run during the start delay so it adds no time. */
IMG_FN static void pxs_prescan(pxs_t *p)
{
    u32 dcf_folder = 100u;
    u32 fl = *(volatile u16 *)PXS_DCF_FOLDER;
    if (fl >= 100u && fl <= 999u) dcf_folder = fl;
    for (u32 i = 0u; i < 48u; ++i) p->mstat[i] = 0u;   /* X19: before the scan (it sets PXM_HINT) */
    u32 ft0 = *(volatile u32 *)CM_MS_CLOCK;
    /* A102: a prior folder's last NEF may be many sets behind the global
       DCF counter. Use DCF as a hint only; validate the actual set after release. */
    u32 num = *(volatile u16 *)PXS_DCF_LASTNUM;
    u32 folder = *(volatile u16 *)(PXS_DCF_LASTNUM - 2u);
    p->pre_dcf = num | (folder << 16);
    p->pre_nef = num && num<=9999u ? num : (p->hint_folder==dcf_folder ? p->nef_hint : 0u);
    p->mstat[PXM_PRESCAN_MS] = *(volatile u32 *)CM_MS_CLOCK - ft0;
    p->pre_folder = dcf_folder;
    p->pre_done = 1u;
}

/* X24 (X23 camera: 18 of 24 first D7s lost): after a shot the camera drops HOLD back to NORMAL and recentres,
 * which wipes a D7 sent too early. Wait for that drop (NORMAL + settled) before the next D7; if it does not come
 * within PXS_DROP_WAIT_MS, go on in HOLD as X23 did (the D7 resend still covers it). */
#define PXS_DROP_WAIT_MS 300u
IMG_FN static u32 pxs_wait_between_frames(pxs_t *p, u32 timeout_ms, u32 i)
{
    u32 t0 = *(volatile u32 *)CM_MS_CLOCK;
    p->tr_t0 = t0;
    if (i < 32u) p->drop_ms[i] = 0xFFFFu;
    for (;;) {
        if (p->cancel || PXS_W(PXS_VR_D4_CACHE)) return 0u;
        if (PXS_W(PXS_VR_D2_CACHE) == 1u && pxs_admission_ready()) {
            pxs_read_f040(p, &p->tmp);
            if (p->tmp.status == 0x102u) return 0u;
            pxs_tr(p, i, 1u);
            u8 m = p->tmp.telemetry[0x22];
            u32 el = *(volatile u32 *)CM_MS_CLOCK - t0;
            if (!p->tmp.status && m == PXS_VR_NORMAL && i < 32u && p->drop_ms[i] == 0xFFFFu)
                p->drop_ms[i] = (u16)(el < 0xFFFEu ? el : 0xFFFEu);
            u32 may_go = m == PXS_VR_NORMAL || el >= PXS_DROP_WAIT_MS;
            if (!p->tmp.status && may_go && (m == PXS_VR_NORMAL || m == PXS_VR_HOLD) && pxs_settled(&p->tmp)) {
                if (m == PXS_VR_NORMAL && p->tmp.d2_cache == 1u) {
                    p->saved_sel[0] = PXS_B(PXS_VR_D2_CACHE + 4u);
                    p->saved_sel[1] = PXS_B(PXS_VR_D2_CACHE + 5u);
                    p->saved_flags  = PXS_B(PXS_VR_D2_CACHE + 0xCu);
                }
                return 1u;
            }
        }
        if (*(volatile u32 *)CM_MS_CLOCK - t0 >= timeout_ms) return 0u;
        pxs_sleep(10u);   /* X22: was 100 ms; X24: 10 ms */
    }
}

IMG_FN static void pxs_run_series(cm_t *c, bt_t *bt, pxs_t *p)
{
    u32 run_t0 = *(volatile u32 *)CM_MS_CLOCK;
    u32 shots = p->shots;
    if (shots > PXS_MAX_SHOTS) shots = PXS_MAX_SHOTS;
    u32 sx = pxs_step_x(p->step_idx);
    u32 sy = pxs_step_y(p->step_idx);
    u32 issued = 0u, pcm_on = 0u;
    u32 do_merge = ((p->merge_on & 3u) && (shots == 4u || shots == 8u || shots == 16u || shots == 24u)) ? 1u : 0u;   /* X18: 8 = summed; X28: 16/24 high-res */
    u32 dcf_folder = 100u, before_nef = 0u, last_nef = 0u;
    u32 orig_silent = ((u32 (*)(u32))(PXS_FN_SET_READ | 1u))(PXS_KEY_SILENT);
    u32 orig_comp   = ((u32 (*)(u32))(PXS_FN_SET_READ | 1u))(PXS_KEY_RAW_COMP);
    u32 orig_depth  = ((u32 (*)(u32))(PXS_FN_SET_READ | 1u))(PXS_KEY_RAW_DEPTH);
    u32 forced_silent = 0u, forced_comp = 0u, forced_depth = 0u;
    u32 orig_area = ((u32 (*)(u32))(PXS_FN_SET_READ | 1u))(0x0402u) & 0xFFu, forced_area = 0u;   /* S110 */
    p->dng_num = 0u;
    p->merge_rc = 0u;
    p->merge_ms = 0u;
    p->merge_pct = 0u;

    if (!p->pre_done) pxs_prescan(p);                       /* X30: normally already done during the delay */
    dcf_folder = p->pre_folder;                             /* C140: also without a merge (wait for the NEFs) */
    before_nef = p->pre_nef;
    p->pre_done = 0u;

    /* Force Silent Photography (0x057A = 1) + Uncompressed 14-bit NEF (0x0506 = 0, 0x0507 = 1) for merge */
    if (orig_silent != 1u) {
        ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_SILENT, 1u);
        forced_silent = 1u;
    }
    u32 force_raw = 1u;   /* C140: every set can be merged on the PC, which reads uncompressed 14-bit NEF only */
    if (force_raw && orig_comp != 0u) {
        ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_RAW_COMP, 0u);
        forced_comp = 1u;
    }
    if (force_raw && orig_depth != 1u) {
        ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_RAW_DEPTH, 1u);
        forced_depth = 1u;
    }
    if (orig_area != 0u) {                         /* S110: FX only (PC tool + merge); e.g. 16:9 left by Live Photo */
        ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(0x0402u, 0u);
        forced_area = 1u;
    }
    if (forced_silent || forced_comp || forced_depth || forced_area) pxs_sleep(250u);

    for (u32 i = 0u; i < PXS_MAX_SHOTS; ++i) {
        u32 *fw = (u32 *)&p->frames[i];
        for (u32 k = 0u; k < sizeof(pxs_frame_t) / 4u; ++k) fw[k] = 0u;
    }
    p->d7_center_rc = 0xFFu;
    p->restore_rc = 0u;
    p->busy_retries = 0u;
    p->d7_resends = 0u;
    for (u32 k = 0u; k < PXS_TR_FRAMES; ++k) p->tr_n[k] = 0u;
    p->d2_after_pcm = 0u;
    p->last_9207_code = 0u;
    p->rest_mode = 0; p->rest_tx = 0; p->rest_mx = 0; p->rest_my1 = 0;

    /* Snapshot D2 settings & baseline F040 */
    p->saved_sel[0] = PXS_B(PXS_VR_D2_CACHE + 4u);
    p->saved_sel[1] = PXS_B(PXS_VR_D2_CACHE + 5u);
    p->saved_flags  = PXS_B(PXS_VR_D2_CACHE + 0xCu);
    pxs_read_f040(p, &p->tmp);
    p->base_tx  = (s16)pxs_s16(p->tmp.telemetry + 0);
    p->base_ty1 = (s16)pxs_s16(p->tmp.telemetry + 2);
    if (p->tmp.status || p->tmp.d2_cache != 1u) {
        if (forced_silent) ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_SILENT, orig_silent);
        if (forced_comp)   ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_RAW_COMP, orig_comp);
        if (forced_area) ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(0x0402u, orig_area);
        if (forced_depth)  ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_RAW_DEPTH, orig_depth);
        p->err_stage = 0u;
        p->err_code = p->tmp.status ? p->tmp.status : 0x11u;
        p->state = PXS_ST_ERR;
        p->total_ms = *(volatile u32 *)CM_MS_CLOCK - run_t0;
        return;
    }

    /* Enter native computer-control mode for 0x9207 single-shot capture (camera-verified in Timed Bulb) */
    pxs_pc_mode(1u);
    pcm_on = 1u;
    pxs_sleep(250u);
    p->d2_after_pcm = PXS_W(PXS_VR_D2_CACHE);
    if (!p->d2_after_pcm || PXS_W(PXS_VR_D4_CACHE)) {
        p->err_stage = 0u;
        p->err_code = 0x15u;   /* pc_mode(1) paused IBIS/LV */
        pxs_pc_mode(0u);
        if (forced_silent) ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_SILENT, orig_silent);
        if (forced_comp)   ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_RAW_COMP, orig_comp);
        if (forced_area) ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(0x0402u, orig_area);
        if (forced_depth)  ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_RAW_DEPTH, orig_depth);
        p->state = PXS_ST_ERR;
        p->total_ms = *(volatile u32 *)CM_MS_CLOCK - run_t0;
        return;
    }

    /* X44: this run's own storage folder (next number after the current one and the last pixel-shift folder);
     * restored after the run. Diagnostics: read-back, RAM value, DCF block folder after the first shot, and
     * whether a directory path "exists" through the file API (bit 0 current folder, bit 1 folder 998). */
    p->out_folder = 0u; p->pf_new = 0u; p->pf_restored = 0u; p->pf_dcf = 0u;
    p->pf_orig = ((u32 (*)(u32))(PXS_FN_SET_READ | 1u))(PXS_KEY_FOLDER) & 0xFFFFu;
    {
        char dp[48];
        u32 n = pxs_dir_prefix(dp, p->pf_orig >= 100u && p->pf_orig <= 999u ? p->pf_orig : dcf_folder);
        dp[n - 1u] = 0;                                   /* without the trailing backslash */
        p->pf_probe = pxs_file_exists(dp) ? 1u : 0u;
        n = pxs_dir_prefix(dp, 998u); dp[n - 1u] = 0;
        p->pf_probe |= pxs_file_exists(dp) ? 2u : 0u;
    }
    /* X47: original suffix / prefix (restored after the run) */
    p->nm_wrc = 0u; p->nm_probes = 0u; p->nm_restored = 0u;
    p->nm_suf_orig[0] = p->nm_suf_orig[1] = 0u; p->nm_pfx_orig = 0u;
    u32 nm_ok = ((u32 (*)(u32, void *, u32))(PXS_FN_SET_READ_BUF | 1u))(PXS_KEY_SUFFIX, p->nm_suf_orig, 6u) == 1u &&
                ((u32 (*)(u32, void *, u32))(PXS_FN_SET_READ_BUF | 1u))(PXS_KEY_PREFIX, &p->nm_pfx_orig, 4u) == 1u;
    if (p->pf_orig >= 100u && p->pf_orig <= 999u) {
        /* X47: next number with no folder of this camera (original suffix) or of a pixel-shift run (PXS04/08/16/24):
         * NC_FLLST.DAT is in every folder the camera made. Also right after a power-off (pf_last lost). */
        u32 nf = (p->pf_last > p->pf_orig ? p->pf_last : p->pf_orig) + 1u;
        /* S109: reuse an existing folder of this shot count (one folder per count, not one per set) */
        u32 ri = shots >= 20u ? 3u : shots >= 10u ? 2u : shots >= 8u ? 1u : 0u, reuse = 0u;
        {
            u32 rw[2];
            rw[0] = 0x00535850u | ((shots >= 20u ? '2' : shots >= 10u ? '1' : '0') << 24);
            rw[1] = (u32)(shots >= 20u ? '4' : shots >= 10u ? '6' : shots >= 8u ? '8' : '4');
            u32 hi = p->pf_orig + 60u > 999u ? 999u : p->pf_orig + 60u;
            u32 k = p->reuse_nf[ri], again = 0u;
            for (u32 cand = (k > p->pf_orig && k <= 999u) ? k : p->pf_orig + 1u; cand <= hi && !reuse; ++cand) {
                char dp[64];
                u32 n = pxs_dir_prefix_s(dp, cand, (const volatile char *)rw);
                dp[n++] = 'N'; dp[n++] = 'C'; dp[n++] = '_'; dp[n++] = 'F'; dp[n++] = 'L'; dp[n++] = 'L'; dp[n++] = 'S';
                dp[n++] = 'T'; dp[n++] = '.'; dp[n++] = 'D'; dp[n++] = 'A'; dp[n++] = 'T'; dp[n] = 0;
                p->nm_probes++;
                u32 hit = pxs_file_exists(dp);
                if (!hit) { dp[0] = 'B'; hit = pxs_file_exists(dp); }
                if (hit) reuse = cand;
                else if (cand == k && !again) { again = 1u; cand = p->pf_orig; }   /* cached one gone: rescan once */
            }
        }
        if (reuse) nf = reuse;
        else
        for (; nf <= 999u; ++nf) {
            u32 used = 0u;
            for (u32 s = 0u; s < 5u && !used; ++s) {
                u32 sw[2];
                if (s == 0u) { sw[0] = p->nm_suf_orig[0]; sw[1] = p->nm_suf_orig[1]; }
                else {   /* "PXS04" "PXS08" "PXS16" "PXS24" */
                    sw[0] = 0x00535850u | ((s == 1u ? '0' : s == 2u ? '0' : s == 3u ? '1' : '2') << 24);
                    sw[1] = (u32)(s == 1u ? '4' : s == 2u ? '8' : s == 3u ? '6' : '4');
                }
                char dp[64];
                u32 n = pxs_dir_prefix_s(dp, nf, (const volatile char *)sw);
                dp[n++] = 'N'; dp[n++] = 'C'; dp[n++] = '_'; dp[n++] = 'F'; dp[n++] = 'L'; dp[n++] = 'L'; dp[n++] = 'S';
                dp[n++] = 'T'; dp[n++] = '.'; dp[n++] = 'D'; dp[n++] = 'A'; dp[n++] = 'T'; dp[n] = 0;
                p->nm_probes++;
                used = pxs_file_exists(dp);
                if (!used) { dp[0]='B'; used=pxs_file_exists(dp); }
            }
            if (!used) break;
        }
        if (nf <= 999u) {
            ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_FOLDER, nf);
            if (nm_ok) {
                u32 suf[2], pfx;
                suf[0] = 0x00535850u | ((shots >= 20u ? '2' : shots >= 10u ? '1' : '0') << 24);   /* "PXSn" */
                suf[1] = (u32)(shots >= 20u ? '4' : shots >= 10u ? '6' : shots >= 8u ? '8' : '4');  /* "n\0" */
                pfx = 0x00535850u;                                                                  /* "PXS\0" */
                p->nm_wrc  = ((u32 (*)(u32, const void *, u32))(PXS_FN_SET_WRITE_BUF | 1u))(PXS_KEY_SUFFIX, suf, 6u) & 0xFFu;
                p->nm_wrc |= (((u32 (*)(u32, const void *, u32))(PXS_FN_SET_WRITE_BUF | 1u))(PXS_KEY_PREFIX, &pfx, 4u) & 0xFFu) << 8;
            }
            pxs_sleep(200u);
            p->pf_rb = ((u32 (*)(u32))(PXS_FN_SET_READ | 1u))(PXS_KEY_FOLDER) & 0xFFFFu;
            p->pf_ram = *(volatile u16 *)PXS_DCF_FOLDER;
            p->nm_suf_rb[0] = ((volatile u32 *)PXS_DCF_SUFFIX)[0]; p->nm_suf_rb[1] = ((volatile u16 *)PXS_DCF_SUFFIX)[2];
            p->nm_pfx_rb = *(volatile u32 *)PXS_DCF_PREFIX;
            p->pf_new = nf;
            if (p->pf_rb == nf) { dcf_folder = nf; p->out_folder = nf; p->pf_last = nf; p->reuse_nf[ri] = nf; }
        }
    }

    for (u32 i = 0u; i < shots; ++i) {
        pxs_frame_t *f = &p->frames[i];
        if (i == 1u) p->pf_dcf = *(volatile u16 *)(PXS_DCF_LASTNUM - 2u) | ((u32)*(volatile u16 *)PXS_DCF_LASTNUM << 16);
        if (p->cancel || PXS_W(PXS_VR_D4_CACHE)) {
            p->err_stage = i;
            p->err_code = 0x20u;
            break;
        }
        /* Between frames: wait for VR idle + settled */
        u32 wt0 = *(volatile u32 *)CM_MS_CLOCK;
        if (i > 0u && !pxs_wait_between_frames(p, 8000u, i)) {
            f->wait_ms = *(volatile u32 *)CM_MS_CLOCK - wt0;
            p->err_stage = i;
            p->err_code = 0x21u;
            break;
        }
        f->wait_ms = *(volatile u32 *)CM_MS_CLOCK - wt0;

        /* Compute target (x, y) and send 0xF1F1 */
        s32 x = 0, y = 0;
        pxs_target(i, shots, sx, sy, &x, &y);
        f->x = (s16)x;
        f->y = (s16)y;
        u32 st0 = *(volatile u32 *)CM_MS_CLOCK;
        if (i == 0u) p->tr_t0 = st0;
        u32 d7_rc = pxs_send_d7(p, x, y);
        pxs_tr(p, i, 2u);
        f->d7_rc = (u8)(d7_rc & 0xFFu);
        if (d7_rc != 0x100u && d7_rc != 0x104u && d7_rc != 0x106u) issued = 1u;
        if (d7_rc) {
            f->shift_ms = *(volatile u32 *)CM_MS_CLOCK - st0;
            p->err_stage = i;
            p->err_code = 0x22u;
            break;
        }

        /* Poll F040 until VR_HOLD & settled at (-4*x, -4*y) on 3 consecutive reads.
         * X23 (X22 camera E23 at F02, 2026-12-09): without the 500 ms pause the D7 can land while the camera is still
         * finishing the previous exposure; it then drops HOLD to NORMAL and recentres, wiping our target (F02 ended
         * mode 0x01, target (0,0)). When the target is not ours on 5 reads (100 ms) in a row, send the D7 again (<= 4 times). */
        /* X26 (X25 trace): the camera drops HOLD ~135-150 ms after the D7 unless a release is already pending; with
         * ~32 ms polls the 3rd OK read often came too late. 10 ms sleep (~22 ms per poll): 3 OK reads by ~70 ms. */
        u32 ok_n = 0u, settled_ok = 0u, lost_n = 0u, resends = 0u;
        for (u32 k = 0u; k < 200u; ++k) {   /* X26: 200 x ~22 ms polls (was 120 x ~32 ms) */
            pxs_sleep(10u);
            pxs_read_f040(p, &p->tmp);
            f->polls = (u8)(k + 1u);
            f->mode  = p->tmp.telemetry[0x22];
            f->tx    = (s16)pxs_s16(p->tmp.telemetry + 0);
            f->ty1   = (s16)pxs_s16(p->tmp.telemetry + 2);
            f->mx    = (s16)pxs_s16(p->tmp.telemetry + 0x24);
            f->my1   = (s16)pxs_s16(p->tmp.telemetry + 0x26);
            pxs_tr(p, i, 3u);
            if (p->tmp.status == 0x102u) break;
            ok_n = pxs_pos_ok(&p->tmp, -4 * x, -4 * y) ? ok_n + 1u : 0u;
            if (ok_n >= 3u) { settled_ok = 1u; break; }   /* X22: 3 in a row = 60 ms stable (was 2 x 100 ms) */
            u32 ours = !p->tmp.status && p->tmp.telemetry[0x22] == PXS_VR_HOLD &&
                       pxs_s16(p->tmp.telemetry + 0) == -4 * x && pxs_s16(p->tmp.telemetry + 2) == -4 * y;
            lost_n = ours ? 0u : lost_n + 1u;
            if (lost_n >= 7u && resends < 4u && !p->cancel && !PXS_W(PXS_VR_D4_CACHE) &&
                PXS_W(PXS_VR_D2_CACHE) == 1u && pxs_admission_ready()) {
                resends += 1u;
                p->d7_resends += 1u;
                lost_n = 0u;
                ok_n = 0u;
                d7_rc = pxs_send_d7(p, x, y);
                pxs_tr(p, i, 4u);
                f->d7_rc = (u8)(0x80u | (resends << 4) | (d7_rc & 0x0Fu));   /* X23: 0x80 | resend count << 4 | rc */
                if (d7_rc) break;
            }
        }
        f->shift_ms = *(volatile u32 *)CM_MS_CLOCK - st0;
        if (!settled_ok) {
            p->err_stage = i;
            p->err_code = 0x23u;
            break;
        }

        /* Trigger single exposure via native 0x9207 (NO AF, save to SD card) */
        u32 sh0 = *(volatile u32 *)CM_MS_CLOCK;
        u32 seq0 = bt->pxs_rel_seq;
        u32 rc9207 = pxs_release_9207();
        u32 ptp_code = (rc9207 >> 16) & 0xFFFFu;
        pxs_tr(p, i, ptp_code == 0x2019u ? 6u : 5u);
        for (u32 tr = 0u; ptp_code == 0x2019u && tr < 200u && !p->cancel; ++tr) {   /* X22: busy (buffer) -> retry <= 10 s */
            p->busy_retries += 1u;
            pxs_sleep(50u);
            seq0 = bt->pxs_rel_seq;
            rc9207 = pxs_release_9207();
            ptp_code = (rc9207 >> 16) & 0xFFFFu;
            pxs_tr(p, i, ptp_code == 0x2019u ? 6u : 5u);
        }
        p->last_9207_code = ptp_code;
        u32 fired = 0u;
        if (ptp_code == 0x2001u) {
            for (u32 w = 0u; w < 400u; ++w) {   /* up to 4000 ms for release_cb; X22: 10 ms polls (was 50) */
                if (bt->pxs_rel_seq != seq0) { fired = 1u; pxs_tr(p, i, 7u); break; }
                if (p->cancel || PXS_W(PXS_VR_D4_CACHE)) break;
                pxs_sleep(10u);
            }
        }
        f->shot_ms = *(volatile u32 *)CM_MS_CLOCK - sh0;
        f->rel_seq = bt->pxs_rel_seq;
        f->shot_ok = (u8)fired;
        if (ptp_code != 0x2001u || !fired) {
            p->err_stage = i;
            p->err_code = ptp_code != 0x2001u ? 0x31u : 0x30u;
            break;
        }
        p->shots_done = i + 1u;
        /* X28 (user 2026-12-10: 16/24 shots favour position over speed): let the camera finish the previous frame
         * (~250 ms after the release in the X25/X26 traces) so the next release is taken at once, not queued busy
         * (X26 bright set: some queued 4th-of-square frames landed off target). ~0.55 s per frame. */
        if (shots >= 16u && i + 1u < shots) pxs_sleep(300u);
        /* X22 (user 2026-12-09 "e-shutter does 3.3 fps"): the fixed 500 ms pause is gone; a full buffer now shows
         * up as 0x9207 busy and is retried above. */
    }

    /* Cleanup: ALWAYS recenter + restore_d2 if any D7 position was issued.
     * X37 (X36 camera, 24 shots: the last frame measured at ~(0,0) while F19 with the same command was at
     * (-0.15,1.26)): the release callback comes before the e-shutter readout is over; recentring at once moved the
     * sensor during the last exposure. Wait 400 ms first. */
    if (issued) pxs_sleep(400u);
    if (issued && !PXS_W(PXS_VR_D4_CACHE)) {
        pxs_wait_bus(2000u);
        p->d7_center_rc = pxs_send_d7(p, 0, 0);
        if (!p->d7_center_rc) {
            u32 ok_n = 0u;
            for (u32 k = 0u; k < 12u; ++k) {
                pxs_sleep(100u);
                pxs_read_f040(p, &p->tmp);
                if (p->tmp.status == 0x102u) break;
                ok_n = pxs_pos_ok(&p->tmp, 0, 0) ? ok_n + 1u : 0u;
                if (ok_n >= 2u) break;
            }
        }
        if (pxs_wait_bus(1000u)) {
            ((void (*)(u32, u32))(PXS_FN_CLEAR_DUP | 1u))(0xAu, 0x80u);
            p->restore_rc = ((u32 (*)(const u8 *, u32, void *))(PXS_FN_RESTORE_D2 | 1u))(
                p->saved_sel, (u32)p->saved_flags, 0);
            if (p->restore_rc) {
                for (u32 k = 0u; k < 12u; ++k) {
                    pxs_sleep(100u);
                    pxs_read_f040(p, &p->tmp);
                    p->rest_mode = (s16)p->tmp.telemetry[0x22];
                    p->rest_tx   = (s16)pxs_s16(p->tmp.telemetry + 0);
                    p->rest_mx   = (s16)pxs_s16(p->tmp.telemetry + 0x24);
                    p->rest_my1  = (s16)pxs_s16(p->tmp.telemetry + 0x26);
                    if (!p->tmp.status && p->tmp.telemetry[0x22] == PXS_VR_NORMAL &&
                        p->tmp.d2_cache == 1u && pxs_settled(&p->tmp))
                        break;
                }
            }
        }
    }

    if (pcm_on) pxs_pc_mode(0u);
    if (forced_silent || forced_comp || forced_depth || forced_area) {
        pxs_sleep(100u);
        if (forced_silent) ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_SILENT, orig_silent);
        if (forced_comp)   ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_RAW_COMP, orig_comp);
        if (forced_area) ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(0x0402u, orig_area);
        if (forced_depth)  ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_RAW_DEPTH, orig_depth);
    }

    /* Phase 4 (X12): In-camera 4-shot 24MP True-Color Linear DNG streaming merge */
    if (do_merge && p->shots_done == shots && !p->err_code && !p->cancel) {
        p->ov_paints = 0u; p->ov_passes = 0u;   /* X20: per-run counters (owned surfaces stay until erased) */
        __asm__ volatile ("dmb sy" ::: "memory");
        p->state = PXS_ST_MERGING;
        last_nef = pxs_wait_cards(c,p,dcf_folder,before_nef,shots,1u);
        if (p->cancel) goto restore_folder;
        pxs_update_open(c,p);
        u32 route = dcf_folder | (p->card_status & (PXS_CARD_B | PXS_ALT_NAME));
        u32 mt0 = *(volatile u32 *)CM_MS_CLOCK;
        if (last_nef < shots) p->merge_rc = 0x42u;
        else if (shots >= 4u) {   /* X46: 4 / 8 shots by measured shifts too (pxs_merge_4shot kept, unused) */
            p->merge_rc = pxs_merge_hires(c, p, route, last_nef - (shots - 1u), shots);   /* X28 */
            p->w_busy = 0u;                                                                       /* X35 */
        }
        else p->merge_rc = pxs_merge_4shot(c, p, dcf_folder, last_nef - (shots - 1u), shots);
        p->merge_ms = *(volatile u32 *)CM_MS_CLOCK - mt0;
        p->mstat[PXM_RC] = p->merge_rc;
        p->mstat[PXM_MS] = p->merge_ms;
        if (p->merge_rc) {
            p->err_stage = 4u;
            p->err_code = p->merge_rc;
        }
    }

    /* C140: no merge: the run's folder / file prefix stay until its last NEF is on the card (the merge waits too) */
    if (!do_merge && p->pf_new && p->shots_done == shots && !p->err_code && !p->cancel) {
        pxs_wait_cards(c,p,dcf_folder,before_nef,shots,0u);
    }
restore_folder:
    if (p->pf_new && p->pf_orig >= 100u && p->pf_orig <= 999u) {   /* X44: back to the user's folder */
        ((u32 (*)(u32, u32))(PXS_FN_SET_WRITE | 1u))(PXS_KEY_FOLDER, p->pf_orig);
        p->pf_restored = ((u32 (*)(u32))(PXS_FN_SET_READ | 1u))(PXS_KEY_FOLDER) & 0xFFFFu;
        if (p->nm_wrc) {   /* X47: original suffix and file prefix back */
            u32 r1 = ((u32 (*)(u32, const void *, u32))(PXS_FN_SET_WRITE_BUF | 1u))(PXS_KEY_SUFFIX, p->nm_suf_orig, 6u);
            u32 r2 = ((u32 (*)(u32, const void *, u32))(PXS_FN_SET_WRITE_BUF | 1u))(PXS_KEY_PREFIX, &p->nm_pfx_orig, 4u);
            p->nm_restored = (r1 & 0xFFu) | ((r2 & 0xFFu) << 8) | 0x10000u;
        }
    }
    p->total_ms = *(volatile u32 *)CM_MS_CLOCK - run_t0;
    if (p->cancel) p->state = PXS_ST_CANCELLED;
    else if (p->shots_done == shots && !p->err_code) p->state = PXS_ST_DONE;
    else p->state = PXS_ST_ERR;
    (void)c;
}

/* X34 (X33 camera: a 16 KB read-modify-write loop cost ~48 cycles per element, the splat ~360 per sample):
 * where does the time go? Runs once per arm in burst_task (the merge's task), bird CNN paused like the merge.
 * Ticks at 3 MHz. [0] 4 M independent adds (4 chains)  [1] 1 M dependent multiply-adds  [2] 1 M loads, 16 KB
 * [3] 1 M stores, 16 KB  [4] 1 M RMW, 16 KB  [5] 1 M RMW on a 1 KB stack array  [6] 1 M counter reads (total)
 * [7] longest gap between two counter reads  [8..10] loads / stores / RMW on CPU1 (bird SMP worker)
 * [11] CPU1: 0 none, 1 done, 2 timeout  [12] buffer address  [13] stack address. */
#define PXS_BENCH_MAGIC 0xBE4C0001u
typedef struct { u32 magic; volatile u32 *buf; u32 res[3]; } pxs_bench_job_t;

IMG_FN static void pxs_bench_mem(volatile u32 *a, u32 *res)
{
    u32 t, x = 0u;
    t = pxs_ticks();
    for (u32 pass = 0u; pass < 256u; ++pass) for (u32 i = 0u; i < 4096u; ++i) x += a[i];
    res[0] = pxs_ticks() - t;
    t = pxs_ticks();
    for (u32 pass = 0u; pass < 256u; ++pass) for (u32 i = 0u; i < 4096u; ++i) a[i] = pass;
    res[1] = pxs_ticks() - t;
    t = pxs_ticks();
    for (u32 pass = 0u; pass < 256u; ++pass) for (u32 i = 0u; i < 4096u; ++i) a[i] += pass;
    res[2] = pxs_ticks() - t;
    a[0] += x;
}

IMG_FN static void pxs_bench_cpu1(u32 job)
{
    pxs_bench_job_t *j = (pxs_bench_job_t *)job;
    u32 r[3];
    pxs_bench_mem(j->buf, r);
    j->res[0] = r[0]; j->res[1] = r[1]; j->res[2] = r[2];
    pxs_dcache_clean(j, sizeof(*j));
}

IMG_FN static void pxs_bench(cm_t *c, pxs_t *p)
{
    u32 *b = p->bench2;
    for (u32 i = 0u; i < 16u; ++i) b[i] = 0u;
    u8 *mem = (u8 *)FW(alloc_fn, FW_ALLOC)(64u * 1024u, 0);
    if (!mem) return;
    volatile u32 *a = (volatile u32 *)(((u32)mem + 63u) & ~63u);
    volatile u32 *a1 = a + 8192u;                       /* CPU1 area, 32 KB further */
    b[12] = (u32)a;
    pxs_sleep(50u);
    u32 t = pxs_ticks();
    u32 x0 = 1u, x1 = 2u, x2 = 3u, x3 = 4u;
    for (u32 i = 0u; i < 1000000u; ++i) { x0 += i; x1 ^= i; x2 += x0; x3 ^= x1; }
    b[0] = pxs_ticks() - t;
    t = pxs_ticks();
    u32 y = 1u;
    for (u32 i = 0u; i < 1000000u; ++i) y = y * 1664525u + 1013904223u;
    b[1] = pxs_ticks() - t;
    a[1] = x0 + x1 + x2 + x3 + y;
    u32 r3[3];
    pxs_bench_mem(a, r3);
    b[2] = r3[0]; b[3] = r3[1]; b[4] = r3[2];
    volatile u32 st[256];
    b[13] = (u32)st;
    for (u32 i = 0u; i < 256u; ++i) st[i] = i;
    t = pxs_ticks();
    for (u32 pass = 0u; pass < 4096u; ++pass) for (u32 i = 0u; i < 256u; ++i) st[i] += pass;
    b[5] = pxs_ticks() - t;
    u32 maxg = 0u, prev = pxs_ticks();
    t = prev;
    for (u32 i = 0u; i < 1000000u; ++i) {
        u32 now = pxs_ticks();
        if (now - prev > maxg) maxg = now - prev;
        prev = now;
    }
    b[6] = pxs_ticks() - t;
    b[7] = maxg;
    /* CPU1 through the pixel-shift worker (X34) */
    if (p->w_active && BTP(c) && BTP(c)->pxs_job_fn) {
        pxs_bench_job_t *job = (pxs_bench_job_t *)(a1 + 8192u);   /* own cache lines */
        job->magic = PXS_BENCH_MAGIC; job->buf = a1; job->res[0] = job->res[1] = job->res[2] = 0u;
        p->w_busy = 1u;
        u32 seq = pxs_smp_post(p, BTP(c)->pxs_job_fn, (u32)job);
        u32 m0 = *(volatile u32 *)CM_MS_CLOCK;
        while (p->w_done != seq && *(volatile u32 *)CM_MS_CLOCK - m0 < 5000u) pxs_sleep(5u);
        p->w_busy = 0u;
        __asm__ volatile ("dmb sy" ::: "memory");
        if (p->w_done == seq) { b[8] = job->res[0]; b[9] = job->res[1]; b[10] = job->res[2]; b[11] = 1u; }
        else b[11] = 2u;
    }
    b[14] = p->w_rc; b[15] = p->w_active | (p->w_jobs << 8);
    if (b[11] != 2u) FW(free_fn, FW_FREE)(mem);   /* a late CPU1 job may still use it: leak 64 KB instead */
}

IMG_FN static void pxs_watch(cm_t *c)
{
    bt_t *bt = BTP(c);
    if (!bt || !bt->pxs_mem) return;
    pxs_t *p = (pxs_t *)bt->pxs_mem;
    if (p->state != PXS_ST_ARMED) return;
    /* X34's arm-time benchmark is off from X37 (it added 1-2 s before every start; user 2026-12-12). */

    u32 now = *(volatile u32 *)CM_MS_CLOCK;
    u32 ready = PXS_W(PXS_VR_D2_CACHE) == 1u && !PXS_W(PXS_VR_D4_CACHE) && pxs_admission_ready();
    /* Wait for the user to leave the menu to Photo Live View with VR ON (first time) */
    if (!p->lv_seen) {
        if (!ready) {
            if (now - p->arm_t0 >= 30000u) {
                p->err_stage = 0u;
                p->err_code = 0x10u;   /* VR OFF or did not exit menu within 30 s */
                p->state = PXS_ST_ERR;
                pxs_update_open(c,p);
            }
            return;
        }
        p->lv_seen = 1u; p->lv_t0 = now; p->wake_at = 0u;
        p->st_lv = now - p->arm_t0;
    }
    p->lv_ticks += 1u;

    /* X30: the delay is measured on the ms clock and the NEF pre-scan runs inside it.
     * X37 (user 2026-12-12: 5 s / 10 s always ended in E10): the VR sleeps a few seconds after the simulated half
     * press, and the old code restarted the delay whenever VR was not ready, so it never ended. Now the delay runs
     * from the first steady live view; when it is over and VR sleeps, one more simulated half press wakes it, then
     * 0.6 s settle. E10 only if VR stays off 8 s after that. */
    u32 need_ms = pxs_delay_sec(p->delay_idx) * 1000u;
    if (need_ms < 1000u) need_ms = 1000u;     /* at least 1.0 s steady Live View */
    if (!p->pre_done) {                                     /* C140: with and without a merge */
        u32 t0s = *(volatile u32 *)CM_MS_CLOCK;
        pxs_prescan(p);
        p->st_scan = *(volatile u32 *)CM_MS_CLOCK - t0s;
        return;
    }
    if (*(volatile u32 *)CM_MS_CLOCK - p->lv_t0 < need_ms) return;
    now = *(volatile u32 *)CM_MS_CLOCK;
    if (!ready) {
        if (!p->wake_at) {
#if defined(BULB_MENU) && defined(BT_CLOSE_TASK) && defined(BT_HALF_PRESS)
            BTP(c)->close_at = (now + 50u) | 1u;   /* simulated half press (burst_task bulb_step) */
#endif
            p->wake_at = now | 1u;
            p->wakes++;
        } else if (now - p->wake_at >= 8000u) {
            p->err_stage = 1u;
            p->err_code = 0x10u;   /* VR did not wake after the delay */
            p->state = PXS_ST_ERR;
            pxs_update_open(c,p);
        }
        return;
    }
    if (p->wake_at && now - p->wake_at < 600u) return;   /* VR just woke: let it settle */
    p->st_total = now - p->arm_t0;

    p->state = PXS_ST_RUNNING;
    pxs_run_series(c, bt, p);
    pxs_update_open(c,p);
}

/* Write 'PXSV' v3 diagnostic block at DIAG + 0x3F800 (2 KB clean region). */
IMG_FN static void pxs_diag(cm_t *c, u32 *b)
{
    bt_t *bt = BTP(c);
    u32 *out = b + (PXS_DIAG_OFF >> 2);
    for (u32 i = 0u; i < 300u; ++i) out[i] = 0u;
    out[0] = PXS_MAGIC;
    out[1] = 3u;
    out[2] = pxs_prologue_mask();
    out[3] = PXS_W(PXS_VR_STATE);
    out[4] = PXS_W(PXS_VR_D2_CACHE);
    out[5] = PXS_W(PXS_VR_D4_CACHE);
    out[6] = PXS_W(PXS_VR_QUEUE);
    out[7] = PXS_W(PXS_VR_QUEUE + 4u);
    if (!bt || !bt->pxs_mem) return;
    pxs_t *p = (pxs_t *)bt->pxs_mem;
    out[8]  = p->state;
    out[9]  = (p->shots << 16) | (p->shots_done << 8) | (p->step_idx & 0xFFu);
    out[10] = p->err_stage;
    out[11] = p->err_code;
    out[12] = (p->d7_center_rc & 0xFFFFu) | ((p->d2_after_pcm & 0xFFFFu) << 16);
    out[13] = (p->restore_rc & 0xFFFFu) | ((p->last_9207_code & 0xFFFFu) << 16);
    out[14] = (u32)p->saved_sel[0] | ((u32)p->saved_sel[1] << 8) | ((u32)p->saved_flags << 16);
    out[15] = bt->pxs_rel_seq;
    out[16] = p->total_ms;
    out[17] = (u32)(u16)p->base_tx | ((u32)(u16)p->base_ty1 << 16);
    out[18] = (u32)(u16)p->rest_mode | ((u32)(u16)p->rest_tx << 16);
    out[19] = (u32)(u16)p->rest_mx | ((u32)(u16)p->rest_my1 << 16);

    u32 n = p->shots <= PXS_MAX_SHOTS ? p->shots : PXS_MAX_SHOTS;
    for (u32 i = 0u; i < n; ++i) {
        const pxs_frame_t *f = &p->frames[i];
        u32 *d = out + 20u + i * 8u;
        d[0] = (u32)(u16)f->x  | ((u32)(u16)f->y  << 16);
        d[1] = (u32)(u16)f->tx | ((u32)(u16)f->ty1 << 16);
        d[2] = (u32)(u16)f->mx | ((u32)(u16)f->my1 << 16);
        d[3] = (u32)f->mode | ((u32)f->polls << 8) | ((u32)f->d7_rc << 16) | ((u32)f->shot_ok << 24);
        d[4] = f->shift_ms;
        d[5] = f->shot_ms;
        d[6] = f->wait_ms;
        d[7] = f->rel_seq;
    }
    for (u32 i = 0u; i < 48u; ++i) out[276u + i] = p->mstat[i];
    for (u32 i = 0u; i < 32u; ++i) out[360u + i] = p->pop[i];
}
