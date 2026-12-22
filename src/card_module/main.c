/* Z5 card extensions: portrait UI, custom DISP, cached histogram and custom DISP level.
 * Target: C1.50 group-108 firmware; A39 uses the existing C1.50 release loader.
 * The stage0 loader invokes boot setup and the MY MENU status row. Callbacks
 * retained after loading live in copied Z5_IMAGE code; persistent data lives
 * in the SDK state or explicit heap allocations, not in the freed loader image.
 * See docs/CUSTOM_DISP_HANDOFF.md for ownership, drawing order and settings.
 * camera_verified: false for this A39 integration.
 */
#include "z5/audio.h"
#include "z5/fs.h"
#include "z5/image.h"
#include "z5/module.h"
#include "z5/state.h"
#include "z5/str.h"
#include "z5/ui.h"
#include "z5/task.h"
#include "custom_disp.h"
#include "custom_disp/settings.h"

#ifdef BULB_MENU
/* "B门定时" in the photo shooting menu (burst_speed.inc / burst_speed_install.inc): the timed Bulb of A14/A15
 * (computer-control switch + full 0x9207 executor sequence), time set in the menu instead of at build time. */
#ifndef BULB_TIMER_MS
#define BULB_TIMER_MS 0u
#endif
#define BULB_PCMODE
#define BULB_FULLEXEC
/* A18 (camera OK 2026-11-16): after "开始" the module task simulates a half press to leave the menu; the run
 * starts BT_DELAY_MS after "开始" (A18 had 6 s, too long once the menu closes by itself). */
#define BT_CLOSE_TASK
#define BT_HALF_PRESS
#ifndef BT_DELAY_MS
#define BT_DELAY_MS 1500u
#endif
/* Its state lives on the heap: the SDK state block is full (0x20 + cm_t 0xAC0 + audio 0x5E0 = 0x1000), so cm_t
 * must not grow. The pointer is kept in burst_viewall_off (unused since L56; only the A11 test reads it). */
typedef struct {
    u32 q[12];                      /* timed Bulb state, same layout as the 'TB12' record block */
    u32 h, m, s, secs;              /* menu time; seconds of the armed run */
    u32 stop, msg;                  /* end request; refusal on the start row (1 not Bulb, 2 zero time) */
    u32 hdr, install;               /* page header; install result (1 or why not) */
    u32 map0;                       /* start row's key map (heap): its OK destination is set per press */
    u32 close_at;                   /* ms clock: close the menu then (after the key handling ended), 0 none */
    u32 half_off;                   /* ms clock: release the simulated half press then, 0 none */
    u32 pcl;                        /* PC_HIDE_CREATIVE install result (1 or why not) */
    u32 pcl_n[3];                   /* calls of pcl_init / pcl_cb1 / pcl_cb4 */
    u32 snap_at;                    /* A22: ms clock of the next RAM snapshot, 0 none */
    u32 pk_hdr;                     /* BT_PICKER: header of the h:m:s picker view (copy of the date/time page) */
    u32 im_n, im_runs;              /* PC_IMPORT: files imported by the last run; runs this power-up */
    u32 im_hdr;                     /* PC_IMPORT: header of the "导入配方" page */
    u32 im_log[1 + 4 * 9];          /* PC_IMPORT: 'PCIM', then per file {card id | slot << 16, data rc, store rc, busy} */
    u32 entry_row;                  /* A54: the photo-menu row, for its text kind */
    u32 cnt_i, gap_i;               /* A55: series steps (MENU.DAT word 1 bits 11-15 / 19-23), see bt_count / bt_gap */
    u32 total, done;                /* A55: shots of the running series; shots finished */
    u32 wait_from, ready;           /* A55: end of the last shot (ms clock); consecutive ready passes */
    u32 a43_sel, a43_status;        /* A69: photo aspect (0 off, 1 4:3; MENU.DAT word 4 bits 12-15); prepare result */
    u32 a43_copy, a43_hdr;          /* A69: 4:3 table copies (record buffer 0x36A40); "照片画幅" page header */
    u32 a43_entry_row;              /* A69: the photo-menu row, for its text kind */
    u32 a43_loaded;                 /* A81: ratio whose tables are in the active groups (1 4:3, 2 2.33:1) */
#ifdef B2_LVSZ
    u32 a43_lv_poke;                /* B11: pending FX live-view refresh (tries | settle_ticks << 4) */
    u32 a43_lv_inject;              /* B12: mark 0x1624 present in the next live-view manager message (aspect_fw.inc) */
#endif
#ifdef BOOT_ANIM_MENU
    u32 boot_anim_on, boot_anim_row; /* B27: boot animation switch (MENU.DAT word 2 bit 22 = off) */
#endif
#ifdef ASYNC_CLIP_LOAD
    volatile u32 clip_pending, clip_busy; /* B27: defer 1.WAV read from boot GUI callback to burst_task */
#endif
    u32 dx_none;                    /* C139: was dx4k_mem, always 0 (firmware: lp_mem follows at +0x15C) */
#ifdef LIVE_PHOTO   /* C118: firmware (S56/S77 hooks) reads lp_mem at bt_t + 0x15C */
    u32 lp_mem, lp_hdr;             /* S1: lp_t + menu hdr */
    u32 lp_worker_fn;               /* S3: heap address of lp_worker_entry (CPU1 task) */
    volatile u32 lp_rel_seq;        /* S1: incremented in release_cb */
#endif
#ifdef PXS_CAPTURE
    u32 pxs_mem, pxs_cb, pxs_hdr;   /* C60: pxs_t + cb + menu hdr */
    volatile u32 pxs_rel_seq;       /* C60: incremented in release_cb */
    u32 pxs_job_fn;                 /* X16: heap address of pxs_job_entry (CPU1 jobs) */
    u32 pxs_worker_fn;              /* X34: heap address of pxs_worker_entry (own CPU1 task) */
#endif
    u32 clip_old, clip_old_t;       /* C116 (audit N22): replaced shutter-sound buffer, freed 3 s later */
} bt_t;
#define BTP(c)        ((bt_t *)(c)->burst_viewall_off)
#ifdef LIVE_PHOTO
_Static_assert(__builtin_offsetof(bt_t, dx_none) == 0x158u && __builtin_offsetof(bt_t, lp_mem) == 0x15Cu,
               "C118: S77 firmware reads lp_mem at bt_t + 0x15C");
#endif
#if defined(LIVE_PHOTO) && defined(PXS_CAPTURE)
_Static_assert(__builtin_offsetof(bt_t, pxs_mem) == 0x16Cu, "C118: research/pixel-shift/ptp_read_pxs.py --bt-off 0x16C");
#endif
#endif

#define SEQ_BOOT      2u

/* --- firmware, Z5 C1.50 -------------------------------------------------- */
#define SLOT_C        0xC18A7664u      /* capture-sequence release slot          */
#define SILENT_BYTE   0xC239F67Au      /* 2 = silent photography                 */
#define CODE_RELEASE  0x04200005u
#define AUDIO_MAGIC   0x5A3550BFu
#define CODE_LO       0x10020000u
#define CODE_HI       0x12100000u
#define RAM_LO        0xC1800000u
#define RAM_HI        0xC8700000u

#define SETTING_READ  0x10456098u      /* u32 read(key)                          */
/* Menu language follows the camera UI (user 2026-11-23): Simplified Chinese when the UI resource is Simplified
 * (8) or Traditional (9) Chinese, English otherwise. The resource index is what 0x10525C88 returns (RAM
 * 0xC180FFE4 + 0x0C, set at boot from setting 0x1200 through the table 0x10746D00 and by the language page):
 * setting 26 -> 8 Simplified, 27 -> 9 Traditional, 4 -> 1 English. 0x1400 is image quality, not language. */
#define UI_LANG_RESOURCE (*(volatile const u32 *)(0xC180FFE4u + 0x0Cu))
#define CM_JAPANESE (UI_LANG_RESOURCE == 0u)
#define CM_RUSSIAN (UI_LANG_RESOURCE == 11u) /* Actual Russian; resource 23 is Romanian. */
#define CM_HANT (UI_LANG_RESOURCE == 9u)
#define CM_HANS       (UI_LANG_RESOURCE == 8u || UI_LANG_RESOURCE == 9u)
#define ASCII_SET     0x10447BAAu      /* (text, slot, style)                    */
#define UTF16_SET     0x10447C06u
#define HANS_STYLE    114u
#define HANS_FONT     (CM_JAPANESE ? 13u : CM_RUSSIAN ? 16u : CM_HANT ? 0u : 2u)
#define RUNTIME_STYLE (0xC2024C04u + 0xE10u + HANS_STYLE * 16u)
#define OPEN_PAGE     0x10450814u      /* (kind, index)                          */
#define REFRESH       0x10446C54u      /* (0x1044676B, 3, 7), as stock handlers   */
#define REFRESH_ARG   0x1044676Bu
#define TITLE_SLOT    ENTRY_SLOT       /* same text as the entry row */
#define TITLE_WORDS   24u              /* 3 page elements of 8 words: title, back icon, end */
#define EL_WORDS      8u
#define FW_ALLOC      0x1021C9E0u
#define FW_FREE       0x1021C9F2u
#define FW_BIND       0x1033A82Au
#define FW_OPEN       0x1033A82Eu
#define FW_CLOSE      0x1033A8BAu
#define FW_READAT     0x1020B0DEu
#define FW_WRITE      0x102CB162u
#define FW_SEEK       0x102CB190u
#define MEDIA_STATE   0xC1805A10u      /* engine buffer slot (see sdk/src/audio.c) */

#define SETUP_HDR     0xC18750C0u      /* runtime header of SETUP page 0x1CB     */
#define SETUP_ROWS    0x114A3A38u
#define SETUP_DISP    0x114DF54Cu
#define SETUP_COUNT   0x00080029u
#define STOCK_ROWS    41u
#define ROW_SIZE      0x1Cu
#define ROW_WORDS     7u
#define TEMPLATE_HDR  0x1209955Cu      /* ROM header of template page 0x1FE      */
#define PAGE0         0xC18324DCu      /* kind-2 page-0 slot (unused, 44 zero B) */
#define PAGE_PARENT   0xC1832508u
#define PAGE_CB       0x10764328u      /* template page 0x1FE's stub callbacks   */
#define WIDGET_FIND   0x10446EB8u      /* (widget id, [page + 0x0C]), as 0x1059E0F8 */
#define WIDGET_SLOT   0x1044736Eu      /* (widget, text slot)                     */
#define WIDGET_SHOW   0x10447358u      /* (widget, 1)                             */
#define TITLE_WIDGET  0x0A95u          /* template page title element, +0x1E      */
#define PAGE_CB_WORDS 5u
/* Histogram on the level page (research/overlay-investigation/z5_dual_display.py). */
#define HIST_MASKS    0xC1826118u      /* nine visibility masks of descriptor 32  */
#define HIST_COUNT    9u
#define HIST_STOCK    0x444u
#define HIST_DUAL     0xCCCu
#define HOOK_SAMPLING 0x1042E1BCu      /* present only on the firmware with hooks */
#define HOOK_WIDGET   0x103482A4u
#define HOOK_JUMP     0xF000F8DFu      /* ldr.w pc, [pc, #0]                      */
#define PAGE_CB_INIT  0x104D436Cu      /* word 0 of the template's callback table */
/* Grid styles and photo zebra (research/overlay-investigation/z5_grid_zebra.py). */
#define FX_ZEBRA_SITE 0x101782B2u      /* present only on the firmware with hooks */
#define FX_GRID_SITE  0x10388DCAu
#define FX_HOOK_HI    0xF8DFu          /* ldr.w pc, [pc, #4]                      */
#define FX_HOOK_LO    0xF004u
#define ZEBRA_WORD    (Z5_ANCHOR + 0x14u)
#define ZEBRA_ON      0x5A454252u
#define GRID_WORD     (Z5_ANCHOR + 0x18u)  /* template pointer, then its complement */
#define GRID_TEMPLATE 0x1074AD10u      /* three display modes, 32 bytes each      */
#define GRID_MODES    3u
#define GRID_REC      32u
#define GRID_COUNT_X  0x0Au
#define GRID_COUNT_Y  0x16u
#define STYLE_STOCK   0u
#define STYLE_3X3     1u
#define STYLE_CROSS   2u
#define GRID_HDR      0xC1871E80u      /* runtime header of the framing-grid page */
#define GRID_ROWS     0x113C1280u
#define GRID_DISP     0x113F375Cu
#define GRID_COUNT    0x00020002u
#define GRID_STOCK    2u
#define GRID_TOTAL    4u
#define GRID_ON_FN    0x10482397u      /* stock "On" handler                      */
#define LAYOUTS_2ROW  0x11547838u      /* row layouts of the stock 2-row grid page */
#define SLOT_TITLE_Z  238u             /* group 116: the sub views share one title slot (238) */
#define SLOT_SAVE     239u             /* group 116: hub row "save test record" */
#define SLOT_Z_ON     240u
#define SLOT_Z_OFF    241u
#define SLOT_Z_ENTRY  242u
#define SLOT_3X3      243u
#define SLOT_CROSS    244u
#define ID_Z_ON       0x2FF5u
#define ID_Z_OFF      0x2FF6u
#define ID_Z_ENTRY    0x2FF7u
#define ID_3X3        0x2FF8u
#define ID_CROSS      0x2FF9u
#define SLOT_TITLE_V  238u
#define SLOT_V_ENTRY  245u
#define ID_V_ON       0x2FF2u
#define ID_V_OFF      0x2FF3u
#define ID_V_ENTRY    0x2FF4u
#define SLOT_TITLE_F  238u             /* group 104: focal-length switch page title (group 116: shared) */
#define SLOT_B_ENTRY  236u             /* group 116: hub row "battery display" */
#define SLOT_SOUND    251u             /* group 116: hub row "shutter sound" */
#define SLOT_T_ENTRY  252u             /* group 119: hub row "portrait touch" */
#define ID_T_ON       0x2FE7u
#define ID_T_OFF      0x2FE8u
#define ID_T_ENTRY    0x2FE9u
#define ID_B_ON       0x2FECu
#define ID_B_OFF      0x2FEDu
#define ID_B_ENTRY    0x2FEEu
#define ID_SAVE       0x2FEBu
#define ID_SOUND      0x2FEAu
#define DG_FILES      20u              /* group 116: A:\SHUTTER\DIAG01.BIN .. DIAG20.BIN */
#define SLOT_F_ENTRY  237u
#define ID_F_ON       0x2FEFu
#define ID_F_OFF      0x2FF0u
#define ID_F_ENTRY    0x2FF1u
#define VUI_SITE      0x104A673Cu      /* B.W on the firmware with portrait hooks */
#define PLAIN_ROW     0x1000u          /* no value column, as the stock On/Off rows */
#define OWN_INDEX     0u

#define OPEN_SUBPAGE  0x10450B63u
#define EV_END        0x305u
#define STAY          0x406u
#define BACK          0x407u
#define MAP_MAX       400u

#define F_ASCII       0x200u
#define F_UTF16       0x2000u
#define ENTRY_ID      0x2FFFu
#define ENTRY_SLOT    250u
#define ENTRY_FLAGS   0x1001u
#define ROW_FIRST_ID  0x2FFBu          /* owned rows: ids 0x2FFB.., slots 246..  */
#define CUSTOM_MENU_FIRST_SLOT 266u    /* five DISP rows; 257..265 belong to Bulb and recipe menus */
#define ROW_FIRST_SLOT 246u
#define NROWS         4u
#define R_ONOFF       0u
#define R_TYPE        1u
#define R_VOL         2u
#define R_RELOAD      3u
#define R_ENTRY       4u
#define R_TITLE       5u                /* page title (experiment)               */
#define R_MECH        6u                /* A55: page row "机械快门：开/关" (text built from immediates) */
#define SND_ROWS      5u                /* A55: page rows electronic, mechanical, type, volume, reload */
#define SLOT_SND_MECH 264u              /* A55: free slot from the reserved 262..265 */
#define ID_SND_MECH   0x2FE2u

#define WAV_CAP       (240u * 1024u)   /* 1.28 s of 48 kHz stereo                */
#define WAV_MIN       2000u
#ifndef BOOT_CLASS
#define BOOT_CLASS    4u               /* the draw class of the normal boot run   */
#endif
#define CURRENT_PAGE  0xC1819F90u      /* current page object (SDK, emulator)     */
#define PAGE_SHOOTING 0xC18216A0u      /* APPLV                                   */
#define PAGE_MENU     0xC182DC14u      /* APPMENU, emulator-observed              */
#define CM_MS_CLOCK   0xC18EB388u      /* firmware ms since this power-up         */
#ifndef CM_START_WINDOW_MS
#define CM_START_WINDOW_MS 60000u      /* boot runs come at 1.2-1.4 s; slow cards / quick power cycles went past 6 s ("X3 A1", 2026-11-29) */
#endif
#define PH_CFG        1u               /* first-run progress, shown as P<n>       */
#define PH_DUAL       2u
#define PH_IMAGE      3u
#define PH_AUDIO      4u
#define PH_MENU       5u
#define PH_DONE       6u
#define SILENT_LEN    4800u            /* 25 ms placeholder clip                 */
#define CHUNK         512u

#define FS_OPEN_OK    0x043A0080u
#define FS_CREATE     0x30Au
#define FS_WRITE_EXISTING 0x00Au /* existing file, no create/truncate; seek before overwrite */

/* --- persistent state (z5_state_user) ------------------------------------- */
#define CM_MAGIC      0x554E4D43u      /* 'CMNU' */
#define BURST_CFG_MECH_OFF 0x10u        /* MENU.DAT word 2: mechanical burst speed-up off (burst_speed.inc) */
#define BURST_CFG_SIL_OFF  0x20u        /* MENU.DAT word 2: electronic (silent) burst speed-up off */
#ifdef BOOT_ANIM_MENU
#define BOOT_ANIM_CFG_OFF  0x00400000u  /* B27: MENU.DAT word 2 bit 22 = boot animation off */
#define BOOT_ANIM_SLOT     265u         /* free slot from reserved 262..265 */
#define BOOT_ANIM_ID       0x2FE3u
#endif
#define CFG_MAGIC     0x4D53355Au      /* 'Z5SM' */
#ifdef ASPECT43_FX
#ifdef B2_LVSZ
#define A43_PROFILES  3u               /* B18: 1 = 4:3, 2 = 2.33:1, 3 = 5:4 */
#else
#define A43_PROFILES  2u               /* A69: photo aspects after "off" (1 = 4:3); A81: 2 = 2.33:1 */
#endif
#else
#define A43_PROFILES  0u               /* no photo-aspect option: word 4 bits 12-15 must stay 0 */
#endif
#define L_EN          20u
#define L_HZ          8u
#define TEXT_CHARS    40u

#define ERR_NOFILE    1u
#define ERR_FORMAT    2u
#define ERR_MEM       3u
#define ERR_AUDIO     4u

typedef struct {
    u32 magic;
    u32 vui_fn;             /* portrait UI entry, +4: read by firmware stubs */
    u32 orig;               /* firmware release callback                     */
    u32 image;              /* heap image base (Thumb bit clear)             */
    u32 reqs;               /* play requests raised                          */
    u32 on, type, vol;      /* settings                                      */
    u32 hans;               /* labels in Simplified Chinese                  */
    u32 err;                /* last clip load result                         */
    u32 reload;             /* 0 not pressed, 1 done, 2 failed               */
    u32 saves, save_err;    /* settings writes                               */
    u32 install;            /* 0 not yet, 1 installed, >= 10 refused (why)   */
    u32 len;                /* current clip length, 0 = nothing to play      */
    u32 oks[5];             /* OK presses per handler (diagnostics)          */
    u32 stage;              /* last handler step reached (diagnostics)       */
    u32 cfg_state;          /* MENU.DAT: 0 valid, 1 open, 2 format, 3 seek/read failure */
    u32 boot_hook;          /* release slot held a callback at the first run */
    u32 edited;             /* the user changed a value this session         */
    u32 snd_mech;           /* A55: shutter sound also for mechanical-shutter shots (was lang_reserved) */
    u32 boot_class;         /* draw class of the run that started the module */
    u32 dual;               /* histogram enabled on the level page           */
    u32 grid;               /* STYLE_ grid style                             */
    u32 zebra;              /* photo zebra on                                */
    u32 fx;                 /* firmware has the grid and zebra hooks         */
    u32 grid_tab;           /* heap copy of the grid template                */
    u32 grid_install;       /* 1 installed, >= 30 refused (why)              */
    u32 zebra_install;      /* 1 installed, >= 40 refused (why)              */
    u32 title_slot;         /* text slot of the owned page's current title   */
    u32 own_hdr;            /* owned page: shutter-sound view                */
    u32 zebra_hdr;          /* owned page: photo-zebra view                  */
    u32 vui;                /* portrait UI switch                            */
    u32 focal_on;           /* group 104: focal length shown for every CPU lens */
    u32 vui_t_ori, vui_t_ui, vui_t_on;  /* group 109: layout state for the touch entry; a press mapped */
    int vui_t_ox, vui_t_oy;             /* group 109: landscape - portrait offset of the pressed control */
    u32 vui_t_n, vui_t_x;               /* group 109: presses mapped, presses cancelled */
    u32 focal_hdr;          /* owned page: focal-length view                 */
    u32 vui_state, vui_pending;   /* last layout and a pending full clear    */
    u32 vui_sub;            /* an i-menu setting page is showing             */
    u32 vui_half, vui_half_ms;    /* synthetic half-press in progress        */
    u32 vui_sw[13];         /* switch snapshot passed to the firmware        */
    u32 vui_ok_open;        /* a page was opened from the i menu with OK     */
    u32 vui_bd_top, vui_min, vui_max;   /* setting page: top edge, option rows */
    int vui_hl_c, vui_hl_w, vui_idx;    /* setting page: highlight, cursor     */
    u32 vui_test;           /* only used by -DVUI_TEST_IMG3                  */
    u32 vui_bd_h;           /* setting page: backdrop height                 */
    u32 vui_bar_min, vui_bar_max, vui_bar_dirty, vui_band_dirty;   /* setting page: bottom bar, row moved */
    u32 vui_evf, vui_evf_ms;   /* the viewfinder is in use                   */
    u32 vui_zoom, vui_fit;     /* magnified view; row scaled to the screen   */
    u32 vui_zoom_ms;           /* last time the magnified-view navigator was drawn */
    u32 vui_fbox[32], vui_fpos;   /* last 16 focus frames drawn in place: x | y << 16, w | h << 16 */
    u32 vui_af, vui_af_ok, vui_af_ms, vui_af_win;   /* AF-area mode, last read, end of the extra-clear window */
    u32 vui_occ[128], vui_occ_pos;   /* last 64 moved items, native top-down: x | y << 16, w | h << 16 */
    u32 vui_af_rep, vui_af_p;       /* redraw the page once the extra-clear window has ended; redraws done */
    u32 vui_mv[80], vui_mv_pos;     /* last 16 moved clears: x, y-up, w, h at their own place, time */
    u32 vui_zoom_n;                 /* -DVUI_DIAG_FOCUS: navigator recognitions */
    u32 vui_af_cut;                 /* an extra clear in this window overlapped a moved portrait item */
    u32 vui_pl[32], vui_pl_pos, vui_pl_n;   /* last 16 polyline boxes drawn in place: x | y << 16, w | h << 16 */
    u32 vui_pk[3], vui_pl_rep;      /* -DVUI_DIAG_FOCUS: calls of the three path entries; clears repeated in place */
    u32 vui_i3_n;                   /* -DVUI_DIAG_FOCUS: renderer-3 calls on the portrait shooting page */
    u32 vui_fill_n, vui_fill_red, vui_fhit_n;   /* -DVUI_DIAG_FOCUS: fills, red fills noted, clears run in place */
    u32 vui_bat_n;                  /* -DVUI_DIAG_FOCUS: battery icons drawn by the module (group 115) */
    u32 vui_af_m, vui_af_n, vui_af_s;   /* -DVUI_DIAG_FOCUS counters: changes, extra clears, skipped */
    u32 vui_drawing, vui_hist_on, vui_hist_ms, vui_hist_ori;   /* own portrait histogram */
    int vui_hist_x, vui_hist_y;    /* where it was last drawn                   */
    u32 vui_hist_due, vui_hist_dirty, vui_hist_nori;   /* drawn at the end of a clear's hook, unless it covers the box */
    int vui_hist_nx, vui_hist_ny;
    u32 vui_hist_zero;              /* group 97: all-zero readings kept back in a row */
    u32 vui_strip, vui_strip_end;   /* group 100: quick-adjust strip (ui_mode 9) open; it has just closed */
    u32 vui_adj;                    /* group 111: shutter/aperture/ISO adjust page (ui 11-13) open */
    u32 vui_lk;                     /* group 111: grip kept while the i menu is open (grip | 0x100) */
    u32 vui_bat_xy, vui_bat_k, vui_bat_st, vui_bat_pc, vui_bat_ms;   /* group 115: battery percent icon */
    u32 bat_on;                     /* group 116: battery percent shown (MENU.DAT bit 29 = off) */
    u32 touch_on, touch_hdr;        /* group 119: portrait touch (MENU.DAT bit 30 = off); its view */
    u32 hub_hdr, bat_hdr, hub_rows, hub_n;   /* group 116: owned page views: hub, battery switch; hub rows */
    u32 dg_ix;                      /* group 116: last test record: 1-20 DIAGnn.BIN, 0x80 DIAG.BIN, 0xFE failed, 0xFF full */
    u32 vui_det;                    /* group 116: third-level setting page (whole page at 2/3) */
    u32 vui_wk_ms, vui_wk_due;      /* group 116: last hook call; repaint due after a quiet spell (standby) */
    u32 vui_wk_key;                 /* group 117: last key (not half-press) | 1 */
    u32 vui_cp[6], vui_cp_ok, vui_ps[2], vui_dr_n;   /* group 117/118: drag texture copies (origin, box x0|x1) x 3, last paste */
    u32 vui_wk_st;                  /* group 118: start-up/wake repaint: scheduled | run << 8 | key-cancelled << 16 | overdue << 24 */
    u32 vui_wk_two;                 /* group 118: a second repaint is still to come after this one; B50: 2 = after a quiet spell, waiting for a real half-press */
    u32 vui_wk_t0, vui_bat_seen;    /* group 118: when the repaint was scheduled; last battery icon call | 1 */
    int vui_t_bx, vui_t_by, vui_t_px;   /* group 112: setting-page touch: landscape point and portrait x at the press */
    u32 vui_t_fit;                      /* group 112: that press was on a fit (2/3) row */
    u32 vui_ct[3], vui_ct_ok;           /* group 112: last stock clear's arguments 4-6 (template for our own clears) */
    u32 vui_ro, vui_ro_o, vui_ro_ms;    /* group 112: i-menu reopen: state, new grip seen | 0x100, its time */
    u32 vui_mt[4], vui_mt_n;        /* -DVUI_DIAG_FOCUS: metering icon's placed rectangle, its draws */
    u32 dg_ec, dg_ef;                   /* group 107: last failing create-open result, file status halfword */
    u32 dg_buf, dg_i, dg_n, dg_ori, dg_writes, dg_res;   /* -DVUI_DIAG_FOCUS: draw-call ring and DIAG.BIN writes */
    u32 dg_left;                    /* calls still recorded after an AF-area change; 0 with dg_frozen set: stopped */
    u32 dg_st[14];                  /* last ui_mode, app, DISP page, orientation, zoom, switch snapshot (group 95) */
    u32 dg_sw[9], dg_sw_ms;         /* -DVUI_DIAG_FOCUS: switch snapshot values, read every 50 ms */
    u32 dg_wbuf, dg_w_ms, dg_w_init;   /* -DVUI_DIAG_FOCUS: wide watch copies (heap), last pass, first pass done */
    u32 vui_vid, vui_vid_ms;        /* group 95: video mode (switch snapshot +0x7C bit 0), last read */
    u32 vui_ff_n;                       /* group 102 readout: focal show byte set by us (VUI_FOCAL_FORCE) */
    u32 vui_ic, vui_ic_pos, vui_ic_n;   /* group 96: kept icon image calls (heap, 64 x 0x70, group 102), draw sequence, redraws */
    int vui_tr_dx, vui_tr_dy, vui_tr_x1, vui_tr_f;   /* group 96: last glyph's offset, end and baseline */
    u32 vui_arm_n, vui_arm_due;     /* bracket-arm clears still to run after leaving auto-area, and when */
    u32 dg_frozen;
    u32 vui_tp_fn, vui_tp_n, vui_tp_i;   /* group 91 readout: touch recorder entry, presses seen, roots wrapped */
    u32 vui_hm_saved, vui_hm[9];   /* stock histogram masks while hidden       */
#ifdef VUI_DIAG
    u32 vui_d_tup[4], vui_d_n, vui_d_k, vui_d_i2, vui_d_i3, vui_d_t, vui_d_h, vui_d_hs[4];   /* -DVUI_DIAG only */
#endif
    u32 vui_install;        /* 1 installed, >= 50 refused (why)              */
    u32 vui_hdr;            /* owned page: portrait-UI view                  */
    u16 hz_vui[L_HZ];
    char en_vui[L_EN];
    u16 hz_fl[L_HZ];
    char en_fl[L_EN];
    u16 hz_zebra[L_HZ];
    char en_zebra[L_EN];
    u32 phase;              /* first-run progress, PH_DONE when finished     */
    u32 start_ms, took_ms;  /* first run: start time and duration            */
    u32 entry_row;          /* heap SETUP row 42                             */
    u32 own_rows;           /* heap owned rows                               */
    u32 title;              /* heap title record                             */
    char wav_path[20];      /* "A:\SHUTTER\1.WAV"                            */
    char cfg_path[24];      /* "A:\SHUTTER\MENU.DAT"                         */
    char dg_path[24];       /* "A:\SHUTTER\DIAG.BIN" (-DVUI_DIAG_FOCUS)      */
    char en[NROWS + 1][L_EN];
    u16 hz[NROWS + 1][L_HZ];
    char en_on[4], en_off[4], en_bad[4], en_done[8], en_fail[12];
    u16 hz_on[2], hz_off[2], hz_bad[4], hz_done[4], hz_fail[4];
    char text[TEXT_CHARS * 2];   /* MY MENU diagnostics line (UTF-16)        */
    u32 vui_mtd;                    /* group 90: heap block, 4 kept image calls (metering x2, battery x2) */
    u32 vui_mtd_ok, vui_mtd_go, vui_mtd_due, vui_mtd_pg, vui_mtd_n, vui_bat_go;
    void *custom_disp;            /* Custom DISP owner; preserve the portrait-hook ABI. */
    int custom_disp_rc;
    u32 vui_hist_sample_calls, vui_hist_sample_state, vui_hist_sample_busy, vui_hist_sample_max;
    u32 vui_hist_bank;
    char hist_text[48u * 2u];  /* L9: room for the existing metrics plus histogram wait H. */
    u32 vui_hist_last_publication; /* L11: packet last rasterized into the current LCD bank */
    u32 custom_flags, custom_control, custom_hdr, custom_state;
    /* Burst speed-up (burst_speed.inc). Switches: D7 MENU.DAT word 2 bits 20/21 = mechanical/electronic off. */
    u8 burst_mech, burst_sil;      /* switches, default on */
#ifdef B50_DATE_STAMP
    u8 date_stamp_style;          /* existing alignment padding, initialized on boot */
#endif
#ifdef B51_GROUP_MENU
    u8 date_stamp_drive;          /* 'A'/'B'; B82: bit 7 = burst hold-frame switch (cm_t is at the SDK size limit) */
#endif
    u32 burst_removed, burst_tick;  /* holds this module took out of the blocking set; task passes */
    u32 burst_viewall_off;          /* times "view all in continuous mode" was switched off */
    u32 burst_task_rc;              /* 0 or why the task did not start / stopped */
    u32 burst_row, burst_rows, burst_hdr;   /* setup row; the switch page's rows and header */
    u32 d6_locale_last, d6_locale_fn, d6_locale_check, d7_save_row;
} cm_t;
_Static_assert(__builtin_offsetof(cm_t,d6_locale_last)==0xAC0u, "D6 Setup ABI tag");
_Static_assert(__builtin_offsetof(cm_t,d6_locale_fn)==0xAC4u, "D6 Setup ABI fn");
_Static_assert(__builtin_offsetof(cm_t,d6_locale_check)==0xAC8u, "D6 Setup ABI fn complement");
_Static_assert(sizeof(cm_t)==0xAD0u, "D6 Setup ABI size");

typedef signed short s16;
typedef u32 (*fn4)(u32, u32, u32, u32);
typedef u32 (*read_fn)(u32);
typedef void *(*alloc_fn)(u32, u32);
typedef void (*free_fn)(void *);
typedef int (*bind_fn)(void *, const char *);
typedef int (*open_fn)(void *, u32, u32);
typedef int (*close_fn)(void *);
typedef int (*readat_fn)(void *, void *, u32, u32);
typedef int (*write_fn)(u32, const void *, u32, u32 *);
typedef int (*seek_fn)(u32, u32, u32, u32 *);
typedef void (*set_fn)(const void *, u32, u32);
typedef void (*page_fn)(u32, u32);
typedef void (*refresh_fn)(u32, u32, u32);
typedef u32 (*find_fn)(u32, u32);
typedef void (*widget_fn)(u32, u32);

#define FW(t, a) ((t)((a) | 1u))
#ifdef A84_FW
#define VUI_ENTRY vui_entry            /* A84m: kinds 19-23 to aspect_fw.inc, the rest to vui_hook */
#else
#define VUI_ENTRY vui_hook
#endif
#define IMG_FN __attribute__((section(".z5img.cm"), noinline, used, \
                              optimize("no-tree-loop-distribute-patterns")))

/* ===== heap image: everything from here to release_cb_end runs from the heap ===== */

Z5_IMAGE(cm)
static u32 release_cb(u32 a0, u32 a1, u32 a2, u32 a3)
{
    u32 orig = 0u;
    u32 p = *(volatile u32 *)Z5_STATE_SLOT;
    if (p >= RAM_LO && p < RAM_HI && *(volatile u32 *)Z5_STATE_CHECK == ~p) {
        u32 u = *(volatile u32 *)(p + 0x0Cu);              /* z5_state_user() block */
        if (u >= RAM_LO && u < RAM_HI && *(volatile u32 *)u == CM_MAGIC) {
            volatile cm_t *c = (volatile cm_t *)u;
            orig = c->orig;
#ifdef LIVE_PHOTO
            if (a0 == CODE_RELEASE && BTP(c)) BTP(c)->lp_rel_seq += 1u;
#endif
#ifdef PXS_CAPTURE
            if (a0 == CODE_RELEASE && BTP(c)) BTP(c)->pxs_rel_seq += 1u;
#endif
            /* A55: electronic (silent, byte 2) and mechanical shots have their own switch; the slot fires for both
             * (research/shutter-slots: 0x102042F4 calls it unconditionally). */
            if (a0 == CODE_RELEASE && c->len &&
                (*(volatile u8 *)SILENT_BYTE == 2u ? c->on : c->snd_mech)) {
                u32 s = *(volatile u32 *)Z5_ANCHOR_AUDIO;
                if (s >= RAM_LO && s < RAM_HI && *(volatile u32 *)(s + 0x08u) == AUDIO_MAGIC) {
                    u32 play=1u;
                    if (c->dg_buf) {
                        volatile u32 *a=(volatile u32 *)(c->dg_buf+0x1BE00u);
                        u32 now=*(volatile u32 *)CM_MS_CLOCK;
                        u32 both=c->on && c->snd_mech;
                        /* Encode zero as 1 to reserve zero for an unused guard. */
                        u32 stamp=now ? now : 1u;
                        u32 prev=__atomic_load_n(a+1,__ATOMIC_RELAXED);
                        if (both) {
                            if (prev && stamp-prev<75u) play=0u;
                            else play=__atomic_compare_exchange_n(a+1,&prev,stamp,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED);
                        } else __atomic_store_n(a+1,0u,__ATOMIC_RELAXED);
                        a[0]=0x30394453u; a[2]++; a[3]=now-a[4]; a[4]=now;
                        a[5]=*(volatile u8 *)SILENT_BYTE; a[6]=both;
                        if (!play) a[7]++;
                        a[8]=*(volatile u32 *)(s+0x48u);
                        u32 msgs89=*(volatile u32 *)(s+0x2cu);
                        if (msgs89>=RAM_LO && msgs89<RAM_HI-0x240u) {
                            a[9]=*(volatile u32 *)(msgs89+0x160u);
                            a[10]=*(volatile u32 *)(msgs89+0x1c0u);
                            a[11]=*(volatile u32 *)(s+0x4cu);
                        }
                    }
                    if (play) {
                        *(volatile u32 *)(s+0x48u)+=1u;
                        c->reqs+=1u;
                    }
                }
            }
        }
    }
    if (orig >= CODE_LO && orig < CODE_HI)
        return ((fn4)orig)(a0, a1, a2, a3);
    return 0u;
}

IMG_FN static cm_t *cm_get(void)
{
    u32 p = *(volatile u32 *)Z5_STATE_SLOT;
    if (p >= RAM_LO && p < RAM_HI && *(volatile u32 *)Z5_STATE_CHECK == ~p) {
        u32 u = *(volatile u32 *)(p + 0x0Cu);
        if (u >= RAM_LO && u < RAM_HI && *(volatile u32 *)u == CM_MAGIC) return (cm_t *)u;
    }
    return 0;
}

IMG_FN static void snd_switch_label(cm_t *c, u32 mech);

/* Rewrite one row label (R_ONOFF..R_RELOAD, R_MECH, or R_ENTRY) from the settings. */
/* D2 UI localization, relative code only. */
IMG_FN static u32 d2_word(u8 c)
{
    return (c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9');
}
IMG_FN static void d2_ru_text(const char *p, volatile u16 *q)
{
    u32 n=0, boundary=1;
    while(*p && n<24u) {
        if (boundary || *p==' ') {
        if (p[0]==83u && p[1]==111u && p[2]==102u && p[3]==116u && p[4]==32u && p[5]==102u && p[6]==111u && p[7]==99u && p[8]==117u && p[9]==115u && p[10]==58u && p[11]==32u && p[12]==66u && p[13]==108u && p[14]==97u && p[15]==99u && p[16]==107u && p[17]==32u && p[18]==77u && p[19]==105u && p[20]==115u && p[21]==116u && !d2_word((u8)p[22])) { if(n+12u>24u) break; q[n++]=1063u; q[n++]=1105u; q[n++]=1088u; q[n++]=1085u; q[n++]=1072u; q[n++]=1103u; q[n++]=32u; q[n++]=1076u; q[n++]=1099u; q[n++]=1084u; q[n++]=1082u; q[n++]=1072u; p+=22u; continue; }
        if (p[0]==83u && p[1]==111u && p[2]==102u && p[3]==116u && p[4]==32u && p[5]==102u && p[6]==111u && p[7]==99u && p[8]==117u && p[9]==115u && p[10]==58u && p[11]==32u && p[12]==87u && p[13]==104u && p[14]==105u && p[15]==116u && p[16]==101u && p[17]==32u && p[18]==77u && p[19]==105u && p[20]==115u && p[21]==116u && !d2_word((u8)p[22])) { if(n+11u>24u) break; q[n++]=1041u; q[n++]=1077u; q[n++]=1083u; q[n++]=1072u; q[n++]=1103u; q[n++]=32u; q[n++]=1076u; q[n++]=1099u; q[n++]=1084u; q[n++]=1082u; q[n++]=1072u; p+=22u; continue; }
        if (p[0]==87u && p[1]==97u && p[2]==105u && p[3]==116u && p[4]==105u && p[5]==110u && p[6]==103u && p[7]==32u && p[8]==40u && p[9]==79u && p[10]==75u && p[11]==32u && p[12]==99u && p[13]==97u && p[14]==110u && p[15]==99u && p[16]==101u && p[17]==108u && p[18]==115u && p[19]==41u && !d2_word((u8)p[20])) { if(n+21u>24u) break; q[n++]=1054u; q[n++]=1078u; q[n++]=1080u; q[n++]=1076u; q[n++]=1072u; q[n++]=1085u; q[n++]=1080u; q[n++]=1077u; q[n++]=32u; q[n++]=40u; q[n++]=79u; q[n++]=75u; q[n++]=58u; q[n++]=32u; q[n++]=1086u; q[n++]=1090u; q[n++]=1084u; q[n++]=1077u; q[n++]=1085u; q[n++]=1072u; q[n++]=41u; p+=20u; continue; }
        if (p[0]==83u && p[1]==101u && p[2]==116u && p[3]==32u && p[4]==66u && p[5]==117u && p[6]==108u && p[7]==98u && p[8]==32u && p[9]==109u && p[10]==111u && p[11]==100u && p[12]==101u && p[13]==32u && p[14]==102u && p[15]==105u && p[16]==114u && p[17]==115u && p[18]==116u && !d2_word((u8)p[19])) { if(n+13u>24u) break; q[n++]=1042u; q[n++]=1099u; q[n++]=1073u; q[n++]=1077u; q[n++]=1088u; q[n++]=1080u; q[n++]=1090u; q[n++]=1077u; q[n++]=32u; q[n++]=66u; q[n++]=117u; q[n++]=108u; q[n++]=98u; p+=19u; continue; }
        if (p[0]==89u && p[1]==101u && p[2]==97u && p[3]==114u && p[4]==32u && p[5]==77u && p[6]==111u && p[7]==110u && p[8]==116u && p[9]==104u && p[10]==32u && p[11]==68u && p[12]==97u && p[13]==121u && p[14]==32u && p[15]==84u && p[16]==105u && p[17]==109u && p[18]==101u && !d2_word((u8)p[19])) { if(n+12u>24u) break; q[n++]=1043u; q[n++]=1043u; q[n++]=32u; q[n++]=1052u; q[n++]=1052u; q[n++]=32u; q[n++]=1044u; q[n++]=1044u; q[n++]=32u; q[n++]=1095u; q[n++]=58u; q[n++]=1084u; p+=19u; continue; }
        if (p[0]==80u && p[1]==111u && p[2]==114u && p[3]==116u && p[4]==114u && p[5]==97u && p[6]==105u && p[7]==116u && p[8]==32u && p[9]==102u && p[10]==101u && p[11]==97u && p[12]==116u && p[13]==117u && p[14]==114u && p[15]==101u && p[16]==115u && !d2_word((u8)p[17])) { if(n+14u>24u) break; q[n++]=1042u; q[n++]=1077u; q[n++]=1088u; q[n++]=1090u; q[n++]=1080u; q[n++]=1082u; q[n++]=46u; q[n++]=32u; q[n++]=1089u; q[n++]=1098u; q[n++]=1105u; q[n++]=1084u; q[n++]=1082u; q[n++]=1072u; p+=17u; continue; }
        if (p[0]==66u && p[1]==117u && p[2]==114u && p[3]==115u && p[4]==116u && p[5]==32u && p[6]==104u && p[7]==111u && p[8]==108u && p[9]==100u && p[10]==32u && p[11]==102u && p[12]==114u && p[13]==97u && p[14]==109u && p[15]==101u && !d2_word((u8)p[16])) { if(n+12u>24u) break; q[n++]=1059u; q[n++]=1076u; q[n++]=1077u; q[n++]=1088u; q[n++]=1078u; q[n++]=46u; q[n++]=32u; q[n++]=1082u; q[n++]=1072u; q[n++]=1076u; q[n++]=1088u; q[n++]=1072u; p+=16u; continue; }
        if (p[0]==68u && p[1]==105u && p[2]==115u && p[3]==112u && p[4]==108u && p[5]==97u && p[6]==121u && p[7]==32u && p[8]==102u && p[9]==101u && p[10]==97u && p[11]==116u && p[12]==117u && p[13]==114u && p[14]==101u && p[15]==115u && !d2_word((u8)p[16])) { if(n+16u>24u) break; q[n++]=1053u; q[n++]=1072u; q[n++]=1089u; q[n++]=1090u; q[n++]=1088u; q[n++]=1086u; q[n++]=1081u; q[n++]=1082u; q[n++]=1080u; q[n++]=32u; q[n++]=1101u; q[n++]=1082u; q[n++]=1088u; q[n++]=1072u; q[n++]=1085u; q[n++]=1072u; p+=16u; continue; }
        if (p[0]==83u && p[1]==101u && p[2]==116u && p[3]==32u && p[4]==97u && p[5]==32u && p[6]==116u && p[7]==105u && p[8]==109u && p[9]==101u && p[10]==32u && p[11]==102u && p[12]==105u && p[13]==114u && p[14]==115u && p[15]==116u && !d2_word((u8)p[16])) { if(n+16u>24u) break; q[n++]=1047u; q[n++]=1072u; q[n++]=1076u; q[n++]=1072u; q[n++]=1081u; q[n++]=1090u; q[n++]=1077u; q[n++]=32u; q[n++]=1074u; q[n++]=1099u; q[n++]=1076u; q[n++]=1077u; q[n++]=1088u; q[n++]=1078u; q[n++]=1082u; q[n++]=1091u; p+=16u; continue; }
        if (p[0]==70u && p[1]==105u && p[2]==108u && p[3]==109u && p[4]==32u && p[5]==100u && p[6]==97u && p[7]==116u && p[8]==101u && p[9]==32u && p[10]==115u && p[11]==116u && p[12]==97u && p[13]==109u && p[14]==112u && !d2_word((u8)p[15])) { if(n+14u>24u) break; q[n++]=1044u; q[n++]=1072u; q[n++]=1090u; q[n++]=1072u; q[n++]=32u; q[n++]=1085u; q[n++]=1072u; q[n++]=32u; q[n++]=1087u; q[n++]=1083u; q[n++]=1105u; q[n++]=1085u; q[n++]=1082u; q[n++]=1077u; p+=15u; continue; }
        if (p[0]==66u && p[1]==117u && p[2]==114u && p[3]==115u && p[4]==116u && p[5]==32u && p[6]==115u && p[7]==112u && p[8]==101u && p[9]==101u && p[10]==100u && p[11]==45u && p[12]==117u && p[13]==112u && !d2_word((u8)p[14])) { if(n+15u>24u) break; q[n++]=1059u; q[n++]=1089u; q[n++]=1082u; q[n++]=1086u; q[n++]=1088u; q[n++]=1077u; q[n++]=1085u; q[n++]=1080u; q[n++]=1077u; q[n++]=32u; q[n++]=1089u; q[n++]=1077u; q[n++]=1088u; q[n++]=1080u; q[n++]=1080u; p+=14u; continue; }
        if (p[0]==68u && p[1]==97u && p[2]==121u && p[3]==32u && p[4]==77u && p[5]==111u && p[6]==110u && p[7]==116u && p[8]==104u && p[9]==32u && p[10]==89u && p[11]==101u && p[12]==97u && p[13]==114u && !d2_word((u8)p[14])) { if(n+8u>24u) break; q[n++]=1044u; q[n++]=1044u; q[n++]=32u; q[n++]=1052u; q[n++]=1052u; q[n++]=32u; q[n++]=1043u; q[n++]=1043u; p+=14u; continue; }
        if (p[0]==77u && p[1]==111u && p[2]==110u && p[3]==116u && p[4]==104u && p[5]==32u && p[6]==68u && p[7]==97u && p[8]==121u && p[9]==32u && p[10]==89u && p[11]==101u && p[12]==97u && p[13]==114u && !d2_word((u8)p[14])) { if(n+8u>24u) break; q[n++]=1052u; q[n++]=1052u; q[n++]=32u; q[n++]=1044u; q[n++]=1044u; q[n++]=32u; q[n++]=1043u; q[n++]=1043u; p+=14u; continue; }
        if (p[0]==80u && p[1]==111u && p[2]==114u && p[3]==116u && p[4]==114u && p[5]==97u && p[6]==105u && p[7]==116u && p[8]==32u && p[9]==116u && p[10]==111u && p[11]==117u && p[12]==99u && p[13]==104u && !d2_word((u8)p[14])) { if(n+14u>24u) break; q[n++]=1057u; q[n++]=1077u; q[n++]=1085u; q[n++]=1089u; q[n++]=1086u; q[n++]=1088u; q[n++]=32u; q[n++]=1074u; q[n++]=1077u; q[n++]=1088u; q[n++]=1090u; q[n++]=1080u; q[n++]=1082u; q[n++]=46u; p+=14u; continue; }
        if (p[0]==83u && p[1]==107u && p[2]==105u && p[3]==110u && p[4]==32u && p[5]==115u && p[6]==109u && p[7]==111u && p[8]==111u && p[9]==116u && p[10]==104u && p[11]==105u && p[12]==110u && p[13]==103u && !d2_word((u8)p[14])) { if(n+11u>24u) break; q[n++]=1057u; q[n++]=1075u; q[n++]=1083u; q[n++]=1072u; q[n++]=1078u; q[n++]=46u; q[n++]=32u; q[n++]=1082u; q[n++]=1086u; q[n++]=1078u; q[n++]=1080u; p+=14u; continue; }
        if (p[0]==89u && p[1]==101u && p[2]==97u && p[3]==114u && p[4]==32u && p[5]==77u && p[6]==111u && p[7]==110u && p[8]==116u && p[9]==104u && p[10]==32u && p[11]==68u && p[12]==97u && p[13]==121u && !d2_word((u8)p[14])) { if(n+8u>24u) break; q[n++]=1043u; q[n++]=1043u; q[n++]=32u; q[n++]=1052u; q[n++]=1052u; q[n++]=32u; q[n++]=1044u; q[n++]=1044u; p+=14u; continue; }
        if (p[0]==68u && p[1]==101u && p[2]==116u && p[3]==97u && p[4]==105u && p[5]==108u && p[6]==101u && p[7]==100u && p[8]==32u && p[9]==105u && p[10]==110u && p[11]==102u && p[12]==111u && !d2_word((u8)p[13])) { if(n+14u>24u) break; q[n++]=1055u; q[n++]=1086u; q[n++]=1076u; q[n++]=1088u; q[n++]=1086u; q[n++]=1073u; q[n++]=1085u; q[n++]=1072u; q[n++]=1103u; q[n++]=32u; q[n++]=1080u; q[n++]=1085u; q[n++]=1092u; q[n++]=1086u; p+=13u; continue; }
        if (p[0]==70u && p[1]==105u && p[2]==108u && p[3]==109u && p[4]==32u && p[5]==102u && p[6]==101u && p[7]==97u && p[8]==116u && p[9]==117u && p[10]==114u && p[11]==101u && p[12]==115u && !d2_word((u8)p[13])) { if(n+17u>24u) break; q[n++]=1055u; q[n++]=1083u; q[n++]=1105u; q[n++]=1085u; q[n++]=1086u; q[n++]=1095u; q[n++]=1085u; q[n++]=1099u; q[n++]=1077u; q[n++]=32u; q[n++]=1101u; q[n++]=1092u; q[n++]=1092u; q[n++]=1077u; q[n++]=1082u; q[n++]=1090u; q[n++]=1099u; p+=13u; continue; }
        if (p[0]==73u && p[1]==109u && p[2]==97u && p[3]==103u && p[4]==101u && p[5]==32u && p[6]==101u && p[7]==102u && p[8]==102u && p[9]==101u && p[10]==99u && p[11]==116u && p[12]==115u && !d2_word((u8)p[13])) { if(n+7u>24u) break; q[n++]=1069u; q[n++]=1092u; q[n++]=1092u; q[n++]=1077u; q[n++]=1082u; q[n++]=1090u; q[n++]=1099u; p+=13u; continue; }
        if (p[0]==83u && p[1]==104u && p[2]==117u && p[3]==116u && p[4]==116u && p[5]==101u && p[6]==114u && p[7]==32u && p[8]==115u && p[9]==111u && p[10]==117u && p[11]==110u && p[12]==100u && !d2_word((u8)p[13])) { if(n+12u>24u) break; q[n++]=1047u; q[n++]=1074u; q[n++]=1091u; q[n++]=1082u; q[n++]=32u; q[n++]=1079u; q[n++]=1072u; q[n++]=1090u; q[n++]=1074u; q[n++]=1086u; q[n++]=1088u; q[n++]=1072u; p+=13u; continue; }
        if (p[0]==70u && p[1]==111u && p[2]==99u && p[3]==97u && p[4]==108u && p[5]==32u && p[6]==108u && p[7]==101u && p[8]==110u && p[9]==103u && p[10]==116u && p[11]==104u && !d2_word((u8)p[12])) { if(n+14u>24u) break; q[n++]=1060u; q[n++]=1086u; q[n++]=1082u; q[n++]=1091u; q[n++]=1089u; q[n++]=1085u; q[n++]=46u; q[n++]=32u; q[n++]=1088u; q[n++]=1072u; q[n++]=1089u; q[n++]=1089u; q[n++]=1090u; q[n++]=46u; p+=12u; continue; }
        if (p[0]==76u && p[1]==85u && p[2]==84u && p[3]==32u && p[4]==115u && p[5]==116u && p[6]==114u && p[7]==101u && p[8]==110u && p[9]==103u && p[10]==116u && p[11]==104u && !d2_word((u8)p[12])) { if(n+11u>24u) break; q[n++]=1057u; q[n++]=1090u; q[n++]=1077u; q[n++]=1087u; q[n++]=1077u; q[n++]=1085u; q[n++]=1100u; q[n++]=32u; q[n++]=76u; q[n++]=85u; q[n++]=84u; p+=12u; continue; }
        if (p[0]==80u && p[1]==104u && p[2]==111u && p[3]==116u && p[4]==111u && p[5]==32u && p[6]==97u && p[7]==115u && p[8]==112u && p[9]==101u && p[10]==99u && p[11]==116u && !d2_word((u8)p[12])) { if(n+12u>24u) break; q[n++]=1060u; q[n++]=1086u; q[n++]=1088u; q[n++]=1084u; q[n++]=1072u; q[n++]=1090u; q[n++]=32u; q[n++]=1082u; q[n++]=1072u; q[n++]=1076u; q[n++]=1088u; q[n++]=1072u; p+=12u; continue; }
        if (p[0]==67u && p[1]==117u && p[2]==115u && p[3]==116u && p[4]==111u && p[5]==109u && p[6]==32u && p[7]==68u && p[8]==73u && p[9]==83u && p[10]==80u && !d2_word((u8)p[11])) { if(n+14u>24u) break; q[n++]=1053u; q[n++]=1072u; q[n++]=1089u; q[n++]=1090u; q[n++]=1088u; q[n++]=1086u; q[n++]=1081u; q[n++]=1082u; q[n++]=1072u; q[n++]=32u; q[n++]=68u; q[n++]=73u; q[n++]=83u; q[n++]=80u; p+=11u; continue; }
        if (p[0]==80u && p[1]==104u && p[2]==111u && p[3]==116u && p[4]==111u && p[5]==32u && p[6]==122u && p[7]==101u && p[8]==98u && p[9]==114u && p[10]==97u && !d2_word((u8)p[11])) { if(n+10u>24u) break; q[n++]=1047u; q[n++]=1077u; q[n++]=1073u; q[n++]=1088u; q[n++]=1072u; q[n++]=32u; q[n++]=1092u; q[n++]=1086u; q[n++]=1090u; q[n++]=1086u; p+=11u; continue; }
        if (p[0]==80u && p[1]==111u && p[2]==114u && p[3]==116u && p[4]==114u && p[5]==97u && p[6]==105u && p[7]==116u && p[8]==32u && p[9]==85u && p[10]==73u && !d2_word((u8)p[11])) { if(n+13u>24u) break; q[n++]=1069u; q[n++]=1082u; q[n++]=1088u; q[n++]=1072u; q[n++]=1085u; q[n++]=32u; q[n++]=1074u; q[n++]=1077u; q[n++]=1088u; q[n++]=1090u; q[n++]=1080u; q[n++]=1082u; q[n++]=46u; p+=11u; continue; }
        if (p[0]==83u && p[1]==105u && p[2]==109u && p[3]==112u && p[4]==108u && p[5]==101u && p[6]==32u && p[7]==105u && p[8]==110u && p[9]==102u && p[10]==111u && !d2_word((u8)p[11])) { if(n+12u>24u) break; q[n++]=1050u; q[n++]=1088u; q[n++]=1072u; q[n++]=1090u; q[n++]=1082u; q[n++]=1072u; q[n++]=1103u; q[n++]=32u; q[n++]=1080u; q[n++]=1085u; q[n++]=1092u; q[n++]=1086u; p+=11u; continue; }
        if (p[0]==32u && p[1]==40u && p[2]==79u && p[3]==75u && p[4]==32u && p[5]==101u && p[6]==110u && p[7]==100u && p[8]==115u && p[9]==41u && !d2_word((u8)p[10])) { if(n+8u>24u) break; q[n++]=32u; q[n++]=79u; q[n++]=75u; q[n++]=32u; q[n++]=1089u; q[n++]=1090u; q[n++]=1086u; q[n++]=1087u; p+=10u; continue; }
        if (p[0]==66u && p[1]==108u && p[2]==97u && p[3]==99u && p[4]==107u && p[5]==32u && p[6]==77u && p[7]==105u && p[8]==115u && p[9]==116u && !d2_word((u8)p[10])) { if(n+12u>24u) break; q[n++]=1063u; q[n++]=1105u; q[n++]=1088u; q[n++]=1085u; q[n++]=1072u; q[n++]=1103u; q[n++]=32u; q[n++]=1076u; q[n++]=1099u; q[n++]=1084u; q[n++]=1082u; q[n++]=1072u; p+=10u; continue; }
        if (p[0]==68u && p[1]==97u && p[2]==116u && p[3]==101u && p[4]==32u && p[5]==115u && p[6]==116u && p[7]==97u && p[8]==109u && p[9]==112u && !d2_word((u8)p[10])) { if(n+10u>24u) break; q[n++]=1064u; q[n++]=1090u; q[n++]=1072u; q[n++]=1084u; q[n++]=1087u; q[n++]=32u; q[n++]=1076u; q[n++]=1072u; q[n++]=1090u; q[n++]=1099u; p+=10u; continue; }
        if (p[0]==69u && p[1]==108u && p[2]==101u && p[3]==99u && p[4]==116u && p[5]==114u && p[6]==111u && p[7]==110u && p[8]==105u && p[9]==99u && !d2_word((u8)p[10])) { if(n+14u>24u) break; q[n++]=1069u; q[n++]=1083u; q[n++]=1077u; q[n++]=1082u; q[n++]=1090u; q[n++]=1088u; q[n++]=46u; q[n++]=32u; q[n++]=1079u; q[n++]=1072u; q[n++]=1090u; q[n++]=1074u; q[n++]=1086u; q[n++]=1088u; p+=10u; continue; }
        if (p[0]==69u && p[1]==120u && p[2]==116u && p[3]==101u && p[4]==110u && p[5]==115u && p[6]==105u && p[7]==111u && p[8]==110u && p[9]==115u && !d2_word((u8)p[10])) { if(n+10u>24u) break; q[n++]=1056u; q[n++]=1072u; q[n++]=1089u; q[n++]=1096u; q[n++]=1080u; q[n++]=1088u; q[n++]=1077u; q[n++]=1085u; q[n++]=1080u; q[n++]=1103u; p+=10u; continue; }
        if (p[0]==71u && p[1]==114u && p[2]==105u && p[3]==100u && p[4]==32u && p[5]==115u && p[6]==116u && p[7]==121u && p[8]==108u && p[9]==101u && !d2_word((u8)p[10])) { if(n+9u>24u) break; q[n++]=1042u; q[n++]=1080u; q[n++]=1076u; q[n++]=32u; q[n++]=1089u; q[n++]=1077u; q[n++]=1090u; q[n++]=1082u; q[n++]=1080u; p+=10u; continue; }
        if (p[0]==77u && p[1]==101u && p[2]==99u && p[3]==104u && p[4]==97u && p[5]==110u && p[6]==105u && p[7]==99u && p[8]==97u && p[9]==108u && !d2_word((u8)p[10])) { if(n+11u>24u) break; q[n++]=1052u; q[n++]=1077u; q[n++]=1093u; q[n++]=46u; q[n++]=32u; q[n++]=1079u; q[n++]=1072u; q[n++]=1090u; q[n++]=1074u; q[n++]=1086u; q[n++]=1088u; p+=10u; continue; }
        if (p[0]==83u && p[1]==111u && p[2]==102u && p[3]==116u && p[4]==32u && p[5]==102u && p[6]==111u && p[7]==99u && p[8]==117u && p[9]==115u && !d2_word((u8)p[10])) { if(n+12u>24u) break; q[n++]=1052u; q[n++]=1103u; q[n++]=1075u; q[n++]=1082u; q[n++]=1080u; q[n++]=1081u; q[n++]=32u; q[n++]=1092u; q[n++]=1086u; q[n++]=1082u; q[n++]=1091u; q[n++]=1089u; p+=10u; continue; }
        if (p[0]==84u && p[1]==105u && p[2]==109u && p[3]==101u && p[4]==100u && p[5]==32u && p[6]==66u && p[7]==117u && p[8]==108u && p[9]==98u && !d2_word((u8)p[10])) { if(n+10u>24u) break; q[n++]=1058u; q[n++]=1072u; q[n++]=1081u; q[n++]=1084u; q[n++]=46u; q[n++]=32u; q[n++]=66u; q[n++]=117u; q[n++]=108u; q[n++]=98u; p+=10u; continue; }
        if (p[0]==87u && p[1]==104u && p[2]==105u && p[3]==116u && p[4]==101u && p[5]==32u && p[6]==77u && p[7]==105u && p[8]==115u && p[9]==116u && !d2_word((u8)p[10])) { if(n+11u>24u) break; q[n++]=1041u; q[n++]=1077u; q[n++]=1083u; q[n++]=1072u; q[n++]=1103u; q[n++]=32u; q[n++]=1076u; q[n++]=1099u; q[n++]=1084u; q[n++]=1082u; q[n++]=1072u; p+=10u; continue; }
        if (p[0]==66u && p[1]==97u && p[2]==116u && p[3]==116u && p[4]==101u && p[5]==114u && p[6]==121u && p[7]==32u && p[8]==37u && !d2_word((u8)p[9])) { if(n+13u>24u) break; q[n++]=1047u; q[n++]=1072u; q[n++]=1088u; q[n++]=1103u; q[n++]=1076u; q[n++]=32u; q[n++]=1073u; q[n++]=1072u; q[n++]=1090u; q[n++]=1072u; q[n++]=1088u; q[n++]=1077u; q[n++]=1080u; p+=9u; continue; }
        if (p[0]==66u && p[1]==111u && p[2]==111u && p[3]==116u && p[4]==32u && p[5]==97u && p[6]==110u && p[7]==105u && p[8]==109u && !d2_word((u8)p[9])) { if(n+8u>24u) break; q[n++]=1047u; q[n++]=1072u; q[n++]=1089u; q[n++]=1090u; q[n++]=1072u; q[n++]=1074u; q[n++]=1082u; q[n++]=1072u; p+=9u; continue; }
        if (p[0]==72u && p[1]==105u && p[2]==115u && p[3]==116u && p[4]==111u && p[5]==103u && p[6]==114u && p[7]==97u && p[8]==109u && !d2_word((u8)p[9])) { if(n+11u>24u) break; q[n++]=1043u; q[n++]=1080u; q[n++]=1089u; q[n++]=1090u; q[n++]=1086u; q[n++]=1075u; q[n++]=1088u; q[n++]=1072u; q[n++]=1084u; q[n++]=1084u; q[n++]=1072u; p+=9u; continue; }
        if (p[0]==78u && p[1]==69u && p[2]==70u && p[3]==32u && p[4]==119u && p[5]==114u && p[6]==105u && p[7]==116u && p[8]==101u && !d2_word((u8)p[9])) { if(n+12u>24u) break; q[n++]=1047u; q[n++]=1072u; q[n++]=1087u; q[n++]=1080u; q[n++]=1089u; q[n++]=1100u; q[n++]=32u; q[n++]=1074u; q[n++]=32u; q[n++]=78u; q[n++]=69u; q[n++]=70u; p+=9u; continue; }
        if (p[0]==68u && p[1]==97u && p[2]==121u && p[3]==32u && p[4]==84u && p[5]==105u && p[6]==109u && p[7]==101u && !d2_word((u8)p[8])) { if(n+6u>24u) break; q[n++]=1044u; q[n++]=1044u; q[n++]=32u; q[n++]=1095u; q[n++]=58u; q[n++]=1084u; p+=8u; continue; }
        if (p[0]==69u && p[1]==120u && p[2]==112u && p[3]==111u && p[4]==115u && p[5]==105u && p[6]==110u && p[7]==103u && !d2_word((u8)p[8])) { if(n+10u>24u) break; q[n++]=1069u; q[n++]=1082u; q[n++]=1089u; q[n++]=1087u; q[n++]=1086u; q[n++]=1079u; q[n++]=1080u; q[n++]=1094u; q[n++]=1080u; q[n++]=1103u; p+=8u; continue; }
        if (p[0]==73u && p[1]==110u && p[2]==116u && p[3]==101u && p[4]==114u && p[5]==118u && p[6]==97u && p[7]==108u && !d2_word((u8)p[8])) { if(n+8u>24u) break; q[n++]=1048u; q[n++]=1085u; q[n++]=1090u; q[n++]=1077u; q[n++]=1088u; q[n++]=1074u; q[n++]=1072u; q[n++]=1083u; p+=8u; continue; }
        if (p[0]==83u && p[1]==97u && p[2]==118u && p[3]==101u && p[4]==32u && p[5]==108u && p[6]==111u && p[7]==103u && !d2_word((u8)p[8])) { if(n+16u>24u) break; q[n++]=1057u; q[n++]=1086u; q[n++]=1093u; q[n++]=1088u; q[n++]=1072u; q[n++]=1085u; q[n++]=1080u; q[n++]=1090u; q[n++]=1100u; q[n++]=32u; q[n++]=1078u; q[n++]=1091u; q[n++]=1088u; q[n++]=1085u; q[n++]=1072u; q[n++]=1083u; p+=8u; continue; }
        if (p[0]==83u && p[1]==116u && p[2]==114u && p[3]==101u && p[4]==110u && p[5]==103u && p[6]==116u && p[7]==104u && !d2_word((u8)p[8])) { if(n+7u>24u) break; q[n++]=1057u; q[n++]=1090u; q[n++]=1077u; q[n++]=1087u; q[n++]=1077u; q[n++]=1085u; q[n++]=1100u; p+=8u; continue; }
        if (p[0]==69u && p[1]==110u && p[2]==97u && p[3]==98u && p[4]==108u && p[5]==101u && p[6]==100u && !d2_word((u8)p[7])) { if(n+12u>24u) break; q[n++]=1042u; q[n++]=1082u; q[n++]=1083u; q[n++]=46u; q[n++]=32u; q[n++]=1092u; q[n++]=1091u; q[n++]=1085u; q[n++]=1082u; q[n++]=1094u; q[n++]=1080u; q[n++]=1080u; p+=7u; continue; }
        if (p[0]==77u && p[1]==105u && p[2]==110u && p[3]==117u && p[4]==116u && p[5]==101u && p[6]==115u && !d2_word((u8)p[7])) { if(n+6u>24u) break; q[n++]=1052u; q[n++]=1080u; q[n++]=1085u; q[n++]=1091u; q[n++]=1090u; q[n++]=1099u; p+=7u; continue; }
        if (p[0]==78u && p[1]==111u && p[2]==32u && p[3]==102u && p[4]==105u && p[5]==108u && p[6]==101u && !d2_word((u8)p[7])) { if(n+9u>24u) break; q[n++]=1053u; q[n++]=1077u; q[n++]=1090u; q[n++]=32u; q[n++]=1092u; q[n++]=1072u; q[n++]=1081u; q[n++]=1083u; q[n++]=1072u; p+=7u; continue; }
        if (p[0]==83u && p[1]==101u && p[2]==99u && p[3]==111u && p[4]==110u && p[5]==100u && p[6]==115u && !d2_word((u8)p[7])) { if(n+7u>24u) break; q[n++]=1057u; q[n++]=1077u; q[n++]=1082u; q[n++]=1091u; q[n++]=1085u; q[n++]=1076u; q[n++]=1099u; p+=7u; continue; }
        if (p[0]==67u && p[1]==117u && p[2]==115u && p[3]==116u && p[4]==111u && p[5]==109u && !d2_word((u8)p[6])) { if(n+11u>24u) break; q[n++]=1057u; q[n++]=1074u; q[n++]=1086u; q[n++]=1081u; q[n++]=32u; q[n++]=1087u; q[n++]=1088u; q[n++]=1077u; q[n++]=1089u; q[n++]=1077u; q[n++]=1090u; p+=6u; continue; }
        if (p[0]==70u && p[1]==111u && p[2]==114u && p[3]==109u && p[4]==97u && p[5]==116u && !d2_word((u8)p[6])) { if(n+6u>24u) break; q[n++]=1060u; q[n++]=1086u; q[n++]=1088u; q[n++]=1084u; q[n++]=1072u; q[n++]=1090u; p+=6u; continue; }
        if (p[0]==78u && p[1]==97u && p[2]==116u && p[3]==105u && p[4]==118u && p[5]==101u && !d2_word((u8)p[6])) { if(n+8u>24u) break; q[n++]=1057u; q[n++]=1090u; q[n++]=1072u; q[n++]=1085u; q[n++]=1076u; q[n++]=1072u; q[n++]=1088u; q[n++]=1090u; p+=6u; continue; }
        if (p[0]==79u && p[1]==114u && p[2]==97u && p[3]==110u && p[4]==103u && p[5]==101u && !d2_word((u8)p[6])) { if(n+9u>24u) break; q[n++]=1054u; q[n++]=1088u; q[n++]=1072u; q[n++]=1085u; q[n++]=1078u; q[n++]=1077u; q[n++]=1074u; q[n++]=1099u; q[n++]=1081u; p+=6u; continue; }
        if (p[0]==82u && p[1]==101u && p[2]==108u && p[3]==111u && p[4]==97u && p[5]==100u && !d2_word((u8)p[6])) { if(n+14u>24u) break; q[n++]=1054u; q[n++]=1073u; q[n++]=1085u; q[n++]=1086u; q[n++]=1074u; q[n++]=1080u; q[n++]=1090u; q[n++]=1100u; q[n++]=32u; q[n++]=1079u; q[n++]=1074u; q[n++]=1091u; q[n++]=1082u; q[n++]=1080u; p+=6u; continue; }
        if (p[0]==86u && p[1]==111u && p[2]==108u && p[3]==117u && p[4]==109u && p[5]==101u && !d2_word((u8)p[6])) { if(n+9u>24u) break; q[n++]=1043u; q[n++]=1088u; q[n++]=1086u; q[n++]=1084u; q[n++]=1082u; q[n++]=1086u; q[n++]=1089u; q[n++]=1090u; q[n++]=1100u; p+=6u; continue; }
        if (p[0]==89u && p[1]==101u && p[2]==108u && p[3]==108u && p[4]==111u && p[5]==119u && !d2_word((u8)p[6])) { if(n+6u>24u) break; q[n++]=1046u; q[n++]=1105u; q[n++]=1083u; q[n++]=1090u; q[n++]=1099u; q[n++]=1081u; p+=6u; continue; }
        if (p[0]==102u && p[1]==97u && p[2]==105u && p[3]==108u && p[4]==101u && p[5]==100u && !d2_word((u8)p[6])) { if(n+4u>24u) break; q[n++]=1057u; q[n++]=1073u; q[n++]=1086u; q[n++]=1081u; p+=6u; continue; }
        if (p[0]==66u && p[1]==108u && p[2]==97u && p[3]==99u && p[4]==107u && !d2_word((u8)p[5])) { if(n+6u>24u) break; q[n++]=1063u; q[n++]=1105u; q[n++]=1088u; q[n++]=1085u; q[n++]=1099u; q[n++]=1081u; p+=5u; continue; }
        if (p[0]==66u && p[1]==117u && p[2]==114u && p[3]==115u && p[4]==116u && !d2_word((u8)p[5])) { if(n+15u>24u) break; q[n++]=1057u; q[n++]=1077u; q[n++]=1088u; q[n++]=1080u; q[n++]=1081u; q[n++]=1085u; q[n++]=1072u; q[n++]=1103u; q[n++]=32u; q[n++]=1089u; q[n++]=1098u; q[n++]=1105u; q[n++]=1084u; q[n++]=1082u; q[n++]=1072u; p+=5u; continue; }
        if (p[0]==67u && p[1]==111u && p[2]==108u && p[3]==111u && p[4]==114u && !d2_word((u8)p[5])) { if(n+4u>24u) break; q[n++]=1062u; q[n++]=1074u; q[n++]=1077u; q[n++]=1090u; p+=5u; continue; }
        if (p[0]==72u && p[1]==111u && p[2]==117u && p[3]==114u && p[4]==115u && !d2_word((u8)p[5])) { if(n+4u>24u) break; q[n++]=1063u; q[n++]=1072u; q[n++]=1089u; q[n++]=1099u; p+=5u; continue; }
        if (p[0]==76u && p[1]==101u && p[2]==118u && p[3]==101u && p[4]==108u && !d2_word((u8)p[5])) { if(n+8u>24u) break; q[n++]=1043u; q[n++]=1086u; q[n++]=1088u; q[n++]=1080u; q[n++]=1079u; q[n++]=1086u; q[n++]=1085u; q[n++]=1090u; p+=5u; continue; }
        if (p[0]==83u && p[1]==104u && p[2]==111u && p[3]==116u && p[4]==115u && !d2_word((u8)p[5])) { if(n+5u>24u) break; q[n++]=1050u; q[n++]=1072u; q[n++]=1076u; q[n++]=1088u; q[n++]=1099u; p+=5u; continue; }
        if (p[0]==83u && p[1]==116u && p[2]==97u && p[3]==114u && p[4]==116u && !d2_word((u8)p[5])) { if(n+5u>24u) break; q[n++]=1057u; q[n++]=1090u; q[n++]=1072u; q[n++]=1088u; q[n++]=1090u; p+=5u; continue; }
        if (p[0]==84u && p[1]==121u && p[2]==112u && p[3]==101u && p[4]==65u && !d2_word((u8)p[5])) { if(n+5u>24u) break; q[n++]=1058u; q[n++]=1080u; q[n++]=1087u; q[n++]=32u; q[n++]=65u; p+=5u; continue; }
        if (p[0]==87u && p[1]==104u && p[2]==105u && p[3]==116u && p[4]==101u && !d2_word((u8)p[5])) { if(n+5u>24u) break; q[n++]=1041u; q[n++]=1077u; q[n++]=1083u; q[n++]=1099u; q[n++]=1081u; p+=5u; continue; }
        if (p[0]==32u && p[1]==109u && p[2]==105u && p[3]==110u && !d2_word((u8)p[4])) { if(n+4u>24u) break; q[n++]=32u; q[n++]=1084u; q[n++]=1080u; q[n++]=1085u; p+=4u; continue; }
        if (p[0]==70u && p[1]==73u && p[2]==76u && p[3]==77u && !d2_word((u8)p[4])) { if(n+12u>24u) break; q[n++]=1047u; q[n++]=1077u; q[n++]=1088u; q[n++]=1085u; q[n++]=1086u; q[n++]=32u; q[n++]=1087u; q[n++]=1083u; q[n++]=1105u; q[n++]=1085u; q[n++]=1082u; q[n++]=1080u; p+=4u; continue; }
        if (p[0]==71u && p[1]==108u && p[2]==111u && p[3]==119u && !d2_word((u8)p[4])) { if(n+8u>24u) break; q[n++]=1057u; q[n++]=1074u; q[n++]=1077u; q[n++]=1095u; q[n++]=1077u; q[n++]=1085u; q[n++]=1080u; q[n++]=1077u; p+=4u; continue; }
        if (p[0]==72u && p[1]==105u && p[2]==103u && p[3]==104u && !d2_word((u8)p[4])) { if(n+7u>24u) break; q[n++]=1042u; q[n++]=1099u; q[n++]=1089u; q[n++]=1086u; q[n++]=1082u; q[n++]=1072u; q[n++]=1103u; p+=4u; continue; }
        if (p[0]==84u && p[1]==121u && p[2]==112u && p[3]==101u && !d2_word((u8)p[4])) { if(n+9u>24u) break; q[n++]=1058u; q[n++]=1080u; q[n++]=1087u; q[n++]=32u; q[n++]=1079u; q[n++]=1074u; q[n++]=1091u; q[n++]=1082u; q[n++]=1072u; p+=4u; continue; }
        if (p[0]==102u && p[1]==97u && p[2]==105u && p[3]==108u && !d2_word((u8)p[4])) { if(n+4u>24u) break; q[n++]=1057u; q[n++]=1073u; q[n++]=1086u; q[n++]=1081u; p+=4u; continue; }
        if (p[0]==102u && p[1]==117u && p[2]==108u && p[3]==108u && !d2_word((u8)p[4])) { if(n+9u>24u) break; q[n++]=1053u; q[n++]=1077u; q[n++]=1090u; q[n++]=32u; q[n++]=1084u; q[n++]=1077u; q[n++]=1089u; q[n++]=1090u; q[n++]=1072u; p+=4u; continue; }
        if (p[0]==76u && p[1]==85u && p[2]==84u && !d2_word((u8)p[3])) { if(n+3u>24u) break; q[n++]=76u; q[n++]=85u; q[n++]=84u; p+=3u; continue; }
        if (p[0]==76u && p[1]==111u && p[2]==119u && !d2_word((u8)p[3])) { if(n+6u>24u) break; q[n++]=1053u; q[n++]=1080u; q[n++]=1079u; q[n++]=1082u; q[n++]=1072u; q[n++]=1103u; p+=3u; continue; }
        if (p[0]==77u && p[1]==105u && p[2]==100u && !d2_word((u8)p[3])) { if(n+7u>24u) break; q[n++]=1057u; q[n++]=1088u; q[n++]=1077u; q[n++]=1076u; q[n++]=1085u; q[n++]=1103u; q[n++]=1103u; p+=3u; continue; }
        if (p[0]==79u && p[1]==102u && p[2]==102u && !d2_word((u8)p[3])) { if(n+5u>24u) break; q[n++]=1042u; q[n++]=1099u; q[n++]=1082u; q[n++]=1083u; q[n++]=46u; p+=3u; continue; }
        if (p[0]==82u && p[1]==101u && p[2]==100u && !d2_word((u8)p[3])) { if(n+7u>24u) break; q[n++]=1050u; q[n++]=1088u; q[n++]=1072u; q[n++]=1089u; q[n++]=1085u; q[n++]=1099u; q[n++]=1081u; p+=3u; continue; }
        if (p[0]==32u && p[1]==115u && !d2_word((u8)p[2])) { if(n+2u>24u) break; q[n++]=32u; q[n++]=1089u; p+=2u; continue; }
        if (p[0]==79u && p[1]==110u && !d2_word((u8)p[2])) { if(n+4u>24u) break; q[n++]=1042u; q[n++]=1082u; q[n++]=1083u; q[n++]=46u; p+=2u; continue; }
        }
        u8 ch=(u8)*p++;
        q[n++]=ch;
        boundary=!d2_word(ch);
    }
    q[n]=0;
}
IMG_FN static void d2_jp_text(const char *p, volatile u16 *q)
{
    u32 n=0, boundary=1;
    while(*p && n<24u) {
        if (boundary || *p==' ') {
        if (p[0]==83u && p[1]==111u && p[2]==102u && p[3]==116u && p[4]==32u && p[5]==102u && p[6]==111u && p[7]==99u && p[8]==117u && p[9]==115u && p[10]==58u && p[11]==32u && p[12]==66u && p[13]==108u && p[14]==97u && p[15]==99u && p[16]==107u && p[17]==32u && p[18]==77u && p[19]==105u && p[20]==115u && p[21]==116u && !d2_word((u8)p[22])) { if(n+7u>24u) break; q[n++]=12502u; q[n++]=12521u; q[n++]=12483u; q[n++]=12463u; q[n++]=12511u; q[n++]=12473u; q[n++]=12488u; p+=22u; continue; }
        if (p[0]==83u && p[1]==111u && p[2]==102u && p[3]==116u && p[4]==32u && p[5]==102u && p[6]==111u && p[7]==99u && p[8]==117u && p[9]==115u && p[10]==58u && p[11]==32u && p[12]==87u && p[13]==104u && p[14]==105u && p[15]==116u && p[16]==101u && p[17]==32u && p[18]==77u && p[19]==105u && p[20]==115u && p[21]==116u && !d2_word((u8)p[22])) { if(n+7u>24u) break; q[n++]=12507u; q[n++]=12527u; q[n++]=12452u; q[n++]=12488u; q[n++]=12511u; q[n++]=12473u; q[n++]=12488u; p+=22u; continue; }
        if (p[0]==87u && p[1]==97u && p[2]==105u && p[3]==116u && p[4]==105u && p[5]==110u && p[6]==103u && p[7]==32u && p[8]==40u && p[9]==79u && p[10]==75u && p[11]==32u && p[12]==99u && p[13]==97u && p[14]==110u && p[15]==99u && p[16]==101u && p[17]==108u && p[18]==115u && p[19]==41u && !d2_word((u8)p[20])) { if(n+14u>24u) break; q[n++]=12479u; q[n++]=12452u; q[n++]=12461u; q[n++]=32u; q[n++]=40u; q[n++]=79u; q[n++]=75u; q[n++]=58u; q[n++]=32u; q[n++]=12488u; q[n++]=12522u; q[n++]=12465u; q[n++]=12471u; q[n++]=41u; p+=20u; continue; }
        if (p[0]==83u && p[1]==101u && p[2]==116u && p[3]==32u && p[4]==66u && p[5]==117u && p[6]==108u && p[7]==98u && p[8]==32u && p[9]==109u && p[10]==111u && p[11]==100u && p[12]==101u && p[13]==32u && p[14]==102u && p[15]==105u && p[16]==114u && p[17]==115u && p[18]==116u && !d2_word((u8)p[19])) { if(n+8u>24u) break; q[n++]=12496u; q[n++]=12523u; q[n++]=12502u; q[n++]=12491u; q[n++]=12461u; q[n++]=12522u; q[n++]=12459u; q[n++]=12456u; p+=19u; continue; }
        if (p[0]==89u && p[1]==101u && p[2]==97u && p[3]==114u && p[4]==32u && p[5]==77u && p[6]==111u && p[7]==110u && p[8]==116u && p[9]==104u && p[10]==32u && p[11]==68u && p[12]==97u && p[13]==121u && p[14]==32u && p[15]==84u && p[16]==105u && p[17]==109u && p[18]==101u && !d2_word((u8)p[19])) { if(n+11u>24u) break; q[n++]=12493u; q[n++]=12531u; q[n++]=32u; q[n++]=12484u; q[n++]=12461u; q[n++]=32u; q[n++]=12498u; q[n++]=32u; q[n++]=12472u; q[n++]=12467u; q[n++]=12463u; p+=19u; continue; }
        if (p[0]==80u && p[1]==111u && p[2]==114u && p[3]==116u && p[4]==114u && p[5]==97u && p[6]==105u && p[7]==116u && p[8]==32u && p[9]==102u && p[10]==101u && p[11]==97u && p[12]==116u && p[13]==117u && p[14]==114u && p[15]==101u && p[16]==115u && !d2_word((u8)p[17])) { if(n+8u>24u) break; q[n++]=12479u; q[n++]=12486u; q[n++]=12452u; q[n++]=12481u; q[n++]=12475u; q[n++]=12483u; q[n++]=12486u; q[n++]=12452u; p+=17u; continue; }
        if (p[0]==66u && p[1]==117u && p[2]==114u && p[3]==115u && p[4]==116u && p[5]==32u && p[6]==104u && p[7]==111u && p[8]==108u && p[9]==100u && p[10]==32u && p[11]==102u && p[12]==114u && p[13]==97u && p[14]==109u && p[15]==101u && !d2_word((u8)p[16])) { if(n+7u>24u) break; q[n++]=12524u; q[n++]=12531u; q[n++]=12471u; q[n++]=12515u; q[n++]=12467u; q[n++]=12486u; q[n++]=12452u; p+=16u; continue; }
        if (p[0]==68u && p[1]==105u && p[2]==115u && p[3]==112u && p[4]==108u && p[5]==97u && p[6]==121u && p[7]==32u && p[8]==102u && p[9]==101u && p[10]==97u && p[11]==116u && p[12]==117u && p[13]==114u && p[14]==101u && p[15]==115u && !d2_word((u8)p[16])) { if(n+8u>24u) break; q[n++]=12498u; q[n++]=12519u; q[n++]=12454u; q[n++]=12472u; q[n++]=12475u; q[n++]=12483u; q[n++]=12486u; q[n++]=12452u; p+=16u; continue; }
        if (p[0]==83u && p[1]==101u && p[2]==116u && p[3]==32u && p[4]==97u && p[5]==32u && p[6]==116u && p[7]==105u && p[8]==109u && p[9]==101u && p[10]==32u && p[11]==102u && p[12]==105u && p[13]==114u && p[14]==115u && p[15]==116u && !d2_word((u8)p[16])) { if(n+7u>24u) break; q[n++]=12472u; q[n++]=12459u; q[n++]=12531u; q[n++]=12475u; q[n++]=12483u; q[n++]=12486u; q[n++]=12452u; p+=16u; continue; }
        if (p[0]==70u && p[1]==105u && p[2]==108u && p[3]==109u && p[4]==32u && p[5]==100u && p[6]==97u && p[7]==116u && p[8]==101u && p[9]==32u && p[10]==115u && p[11]==116u && p[12]==97u && p[13]==109u && p[14]==112u && !d2_word((u8)p[15])) { if(n+7u>24u) break; q[n++]=12501u; q[n++]=12451u; q[n++]=12523u; q[n++]=12512u; q[n++]=12491u; q[n++]=12481u; q[n++]=12472u; p+=15u; continue; }
        if (p[0]==66u && p[1]==117u && p[2]==114u && p[3]==115u && p[4]==116u && p[5]==32u && p[6]==115u && p[7]==112u && p[8]==101u && p[9]==101u && p[10]==100u && p[11]==45u && p[12]==117u && p[13]==112u && !d2_word((u8)p[14])) { if(n+8u>24u) break; q[n++]=12524u; q[n++]=12531u; q[n++]=12471u; q[n++]=12515u; q[n++]=12467u; q[n++]=12454u; q[n++]=12477u; q[n++]=12463u; p+=14u; continue; }
        if (p[0]==68u && p[1]==97u && p[2]==121u && p[3]==32u && p[4]==77u && p[5]==111u && p[6]==110u && p[7]==116u && p[8]==104u && p[9]==32u && p[10]==89u && p[11]==101u && p[12]==97u && p[13]==114u && !d2_word((u8)p[14])) { if(n+7u>24u) break; q[n++]=12498u; q[n++]=32u; q[n++]=12484u; q[n++]=12461u; q[n++]=32u; q[n++]=12493u; q[n++]=12531u; p+=14u; continue; }
        if (p[0]==77u && p[1]==111u && p[2]==110u && p[3]==116u && p[4]==104u && p[5]==32u && p[6]==68u && p[7]==97u && p[8]==121u && p[9]==32u && p[10]==89u && p[11]==101u && p[12]==97u && p[13]==114u && !d2_word((u8)p[14])) { if(n+7u>24u) break; q[n++]=12484u; q[n++]=12461u; q[n++]=32u; q[n++]=12498u; q[n++]=32u; q[n++]=12493u; q[n++]=12531u; p+=14u; continue; }
        if (p[0]==80u && p[1]==111u && p[2]==114u && p[3]==116u && p[4]==114u && p[5]==97u && p[6]==105u && p[7]==116u && p[8]==32u && p[9]==116u && p[10]==111u && p[11]==117u && p[12]==99u && p[13]==104u && !d2_word((u8)p[14])) { if(n+7u>24u) break; q[n++]=12479u; q[n++]=12486u; q[n++]=12452u; q[n++]=12481u; q[n++]=12479u; q[n++]=12483u; q[n++]=12481u; p+=14u; continue; }
        if (p[0]==83u && p[1]==107u && p[2]==105u && p[3]==110u && p[4]==32u && p[5]==115u && p[6]==109u && p[7]==111u && p[8]==111u && p[9]==116u && p[10]==104u && p[11]==105u && p[12]==110u && p[13]==103u && !d2_word((u8)p[14])) { if(n+9u>24u) break; q[n++]=12473u; q[n++]=12461u; q[n++]=12531u; q[n++]=12473u; q[n++]=12512u; q[n++]=12540u; q[n++]=12472u; q[n++]=12531u; q[n++]=12464u; p+=14u; continue; }
        if (p[0]==89u && p[1]==101u && p[2]==97u && p[3]==114u && p[4]==32u && p[5]==77u && p[6]==111u && p[7]==110u && p[8]==116u && p[9]==104u && p[10]==32u && p[11]==68u && p[12]==97u && p[13]==121u && !d2_word((u8)p[14])) { if(n+7u>24u) break; q[n++]=12493u; q[n++]=12531u; q[n++]=32u; q[n++]=12484u; q[n++]=12461u; q[n++]=32u; q[n++]=12498u; p+=14u; continue; }
        if (p[0]==68u && p[1]==101u && p[2]==116u && p[3]==97u && p[4]==105u && p[5]==108u && p[6]==101u && p[7]==100u && p[8]==32u && p[9]==105u && p[10]==110u && p[11]==102u && p[12]==111u && !d2_word((u8)p[13])) { if(n+10u>24u) break; q[n++]=12471u; q[n++]=12519u; q[n++]=12454u; q[n++]=12469u; q[n++]=12452u; q[n++]=12472u; q[n++]=12519u; q[n++]=12454u; q[n++]=12507u; q[n++]=12454u; p+=13u; continue; }
        if (p[0]==70u && p[1]==105u && p[2]==108u && p[3]==109u && p[4]==32u && p[5]==102u && p[6]==101u && p[7]==97u && p[8]==116u && p[9]==117u && p[10]==114u && p[11]==101u && p[12]==115u && !d2_word((u8)p[13])) { if(n+9u>24u) break; q[n++]=12501u; q[n++]=12451u; q[n++]=12523u; q[n++]=12512u; q[n++]=12456u; q[n++]=12501u; q[n++]=12455u; q[n++]=12463u; q[n++]=12488u; p+=13u; continue; }
        if (p[0]==73u && p[1]==109u && p[2]==97u && p[3]==103u && p[4]==101u && p[5]==32u && p[6]==101u && p[7]==102u && p[8]==102u && p[9]==101u && p[10]==99u && p[11]==116u && p[12]==115u && !d2_word((u8)p[13])) { if(n+8u>24u) break; q[n++]=12460u; q[n++]=12478u; q[n++]=12454u; q[n++]=12456u; q[n++]=12501u; q[n++]=12455u; q[n++]=12463u; q[n++]=12488u; p+=13u; continue; }
        if (p[0]==83u && p[1]==104u && p[2]==117u && p[3]==116u && p[4]==116u && p[5]==101u && p[6]==114u && p[7]==32u && p[8]==115u && p[9]==111u && p[10]==117u && p[11]==110u && p[12]==100u && !d2_word((u8)p[13])) { if(n+9u>24u) break; q[n++]=12471u; q[n++]=12515u; q[n++]=12483u; q[n++]=12479u; q[n++]=12540u; q[n++]=12469u; q[n++]=12454u; q[n++]=12531u; q[n++]=12489u; p+=13u; continue; }
        if (p[0]==70u && p[1]==111u && p[2]==99u && p[3]==97u && p[4]==108u && p[5]==32u && p[6]==108u && p[7]==101u && p[8]==110u && p[9]==103u && p[10]==116u && p[11]==104u && !d2_word((u8)p[12])) { if(n+8u>24u) break; q[n++]=12471u; q[n++]=12519u; q[n++]=12454u; q[n++]=12486u; q[n++]=12531u; q[n++]=12461u; q[n++]=12519u; q[n++]=12522u; p+=12u; continue; }
        if (p[0]==76u && p[1]==85u && p[2]==84u && p[3]==32u && p[4]==115u && p[5]==116u && p[6]==114u && p[7]==101u && p[8]==110u && p[9]==103u && p[10]==116u && p[11]==104u && !d2_word((u8)p[12])) { if(n+6u>24u) break; q[n++]=76u; q[n++]=85u; q[n++]=84u; q[n++]=12524u; q[n++]=12505u; q[n++]=12523u; p+=12u; continue; }
        if (p[0]==80u && p[1]==104u && p[2]==111u && p[3]==116u && p[4]==111u && p[5]==32u && p[6]==97u && p[7]==115u && p[8]==112u && p[9]==101u && p[10]==99u && p[11]==116u && !d2_word((u8)p[12])) { if(n+4u>24u) break; q[n++]=12460u; q[n++]=12513u; q[n++]=12531u; q[n++]=12498u; p+=12u; continue; }
        if (p[0]==67u && p[1]==117u && p[2]==115u && p[3]==116u && p[4]==111u && p[5]==109u && p[6]==32u && p[7]==68u && p[8]==73u && p[9]==83u && p[10]==80u && !d2_word((u8)p[11])) { if(n+8u>24u) break; q[n++]=12459u; q[n++]=12473u; q[n++]=12479u; q[n++]=12512u; q[n++]=68u; q[n++]=73u; q[n++]=83u; q[n++]=80u; p+=11u; continue; }
        if (p[0]==80u && p[1]==104u && p[2]==111u && p[3]==116u && p[4]==111u && p[5]==32u && p[6]==122u && p[7]==101u && p[8]==98u && p[9]==114u && p[10]==97u && !d2_word((u8)p[11])) { if(n+6u>24u) break; q[n++]=12501u; q[n++]=12457u; q[n++]=12488u; q[n++]=12476u; q[n++]=12502u; q[n++]=12521u; p+=11u; continue; }
        if (p[0]==80u && p[1]==111u && p[2]==114u && p[3]==116u && p[4]==114u && p[5]==97u && p[6]==105u && p[7]==116u && p[8]==32u && p[9]==85u && p[10]==73u && !d2_word((u8)p[11])) { if(n+8u>24u) break; q[n++]=12479u; q[n++]=12486u; q[n++]=12452u; q[n++]=12481u; q[n++]=12498u; q[n++]=12519u; q[n++]=12454u; q[n++]=12472u; p+=11u; continue; }
        if (p[0]==83u && p[1]==105u && p[2]==109u && p[3]==112u && p[4]==108u && p[5]==101u && p[6]==32u && p[7]==105u && p[8]==110u && p[9]==102u && p[10]==111u && !d2_word((u8)p[11])) { if(n+8u>24u) break; q[n++]=12459u; q[n++]=12531u; q[n++]=12452u; q[n++]=12472u; q[n++]=12519u; q[n++]=12454u; q[n++]=12507u; q[n++]=12454u; p+=11u; continue; }
        if (p[0]==32u && p[1]==40u && p[2]==79u && p[3]==75u && p[4]==32u && p[5]==101u && p[6]==110u && p[7]==100u && p[8]==115u && p[9]==41u && !d2_word((u8)p[10])) { if(n+6u>24u) break; q[n++]=32u; q[n++]=79u; q[n++]=75u; q[n++]=12486u; q[n++]=12452u; q[n++]=12471u; p+=10u; continue; }
        if (p[0]==66u && p[1]==108u && p[2]==97u && p[3]==99u && p[4]==107u && p[5]==32u && p[6]==77u && p[7]==105u && p[8]==115u && p[9]==116u && !d2_word((u8)p[10])) { if(n+7u>24u) break; q[n++]=12502u; q[n++]=12521u; q[n++]=12483u; q[n++]=12463u; q[n++]=12511u; q[n++]=12473u; q[n++]=12488u; p+=10u; continue; }
        if (p[0]==68u && p[1]==97u && p[2]==116u && p[3]==101u && p[4]==32u && p[5]==115u && p[6]==116u && p[7]==97u && p[8]==109u && p[9]==112u && !d2_word((u8)p[10])) { if(n+7u>24u) break; q[n++]=12491u; q[n++]=12481u; q[n++]=12472u; q[n++]=12473u; q[n++]=12479u; q[n++]=12531u; q[n++]=12503u; p+=10u; continue; }
        if (p[0]==69u && p[1]==108u && p[2]==101u && p[3]==99u && p[4]==116u && p[5]==114u && p[6]==111u && p[7]==110u && p[8]==105u && p[9]==99u && !d2_word((u8)p[10])) { if(n+8u>24u) break; q[n++]=12487u; q[n++]=12531u; q[n++]=12471u; q[n++]=12471u; q[n++]=12515u; q[n++]=12483u; q[n++]=12479u; q[n++]=12540u; p+=10u; continue; }
        if (p[0]==69u && p[1]==120u && p[2]==116u && p[3]==101u && p[4]==110u && p[5]==115u && p[6]==105u && p[7]==111u && p[8]==110u && p[9]==115u && !d2_word((u8)p[10])) { if(n+5u>24u) break; q[n++]=12459u; q[n++]=12463u; q[n++]=12481u; q[n++]=12519u; q[n++]=12454u; p+=10u; continue; }
        if (p[0]==71u && p[1]==114u && p[2]==105u && p[3]==100u && p[4]==32u && p[5]==115u && p[6]==116u && p[7]==121u && p[8]==108u && p[9]==101u && !d2_word((u8)p[10])) { if(n+7u>24u) break; q[n++]=12464u; q[n++]=12522u; q[n++]=12483u; q[n++]=12489u; q[n++]=12479u; q[n++]=12452u; q[n++]=12503u; p+=10u; continue; }
        if (p[0]==77u && p[1]==101u && p[2]==99u && p[3]==104u && p[4]==97u && p[5]==110u && p[6]==105u && p[7]==99u && p[8]==97u && p[9]==108u && !d2_word((u8)p[10])) { if(n+7u>24u) break; q[n++]=12513u; q[n++]=12459u; q[n++]=12471u; q[n++]=12515u; q[n++]=12483u; q[n++]=12479u; q[n++]=12540u; p+=10u; continue; }
        if (p[0]==83u && p[1]==111u && p[2]==102u && p[3]==116u && p[4]==32u && p[5]==102u && p[6]==111u && p[7]==99u && p[8]==117u && p[9]==115u && !d2_word((u8)p[10])) { if(n+8u>24u) break; q[n++]=12477u; q[n++]=12501u; q[n++]=12488u; q[n++]=12501u; q[n++]=12457u; q[n++]=12540u; q[n++]=12459u; q[n++]=12473u; p+=10u; continue; }
        if (p[0]==84u && p[1]==105u && p[2]==109u && p[3]==101u && p[4]==100u && p[5]==32u && p[6]==66u && p[7]==117u && p[8]==108u && p[9]==98u && !d2_word((u8)p[10])) { if(n+7u>24u) break; q[n++]=12496u; q[n++]=12523u; q[n++]=12502u; q[n++]=12479u; q[n++]=12452u; q[n++]=12510u; q[n++]=12540u; p+=10u; continue; }
        if (p[0]==87u && p[1]==104u && p[2]==105u && p[3]==116u && p[4]==101u && p[5]==32u && p[6]==77u && p[7]==105u && p[8]==115u && p[9]==116u && !d2_word((u8)p[10])) { if(n+7u>24u) break; q[n++]=12507u; q[n++]=12527u; q[n++]=12452u; q[n++]=12488u; q[n++]=12511u; q[n++]=12473u; q[n++]=12488u; p+=10u; continue; }
        if (p[0]==66u && p[1]==97u && p[2]==116u && p[3]==116u && p[4]==101u && p[5]==114u && p[6]==121u && p[7]==32u && p[8]==37u && !d2_word((u8)p[9])) { if(n+10u>24u) break; q[n++]=12496u; q[n++]=12483u; q[n++]=12486u; q[n++]=12522u; q[n++]=12540u; q[n++]=12470u; q[n++]=12531u; q[n++]=12522u; q[n++]=12519u; q[n++]=12454u; p+=9u; continue; }
        if (p[0]==66u && p[1]==111u && p[2]==111u && p[3]==116u && p[4]==32u && p[5]==97u && p[6]==110u && p[7]==105u && p[8]==109u && !d2_word((u8)p[9])) { if(n+6u>24u) break; q[n++]=12461u; q[n++]=12489u; q[n++]=12454u; q[n++]=12450u; q[n++]=12491u; q[n++]=12513u; p+=9u; continue; }
        if (p[0]==72u && p[1]==105u && p[2]==115u && p[3]==116u && p[4]==111u && p[5]==103u && p[6]==114u && p[7]==97u && p[8]==109u && !d2_word((u8)p[9])) { if(n+6u>24u) break; q[n++]=12498u; q[n++]=12473u; q[n++]=12488u; q[n++]=12464u; q[n++]=12521u; q[n++]=12512u; p+=9u; continue; }
        if (p[0]==78u && p[1]==69u && p[2]==70u && p[3]==32u && p[4]==119u && p[5]==114u && p[6]==105u && p[7]==116u && p[8]==101u && !d2_word((u8)p[9])) { if(n+6u>24u) break; q[n++]=78u; q[n++]=69u; q[n++]=70u; q[n++]=12461u; q[n++]=12525u; q[n++]=12463u; p+=9u; continue; }
        if (p[0]==68u && p[1]==97u && p[2]==121u && p[3]==32u && p[4]==84u && p[5]==105u && p[6]==109u && p[7]==101u && !d2_word((u8)p[8])) { if(n+5u>24u) break; q[n++]=12498u; q[n++]=32u; q[n++]=12472u; q[n++]=12467u; q[n++]=12463u; p+=8u; continue; }
        if (p[0]==69u && p[1]==120u && p[2]==112u && p[3]==111u && p[4]==115u && p[5]==105u && p[6]==110u && p[7]==103u && !d2_word((u8)p[8])) { if(n+6u>24u) break; q[n++]=12525u; q[n++]=12467u; q[n++]=12454u; q[n++]=12481u; q[n++]=12517u; q[n++]=12454u; p+=8u; continue; }
        if (p[0]==73u && p[1]==110u && p[2]==116u && p[3]==101u && p[4]==114u && p[5]==118u && p[6]==97u && p[7]==108u && !d2_word((u8)p[8])) { if(n+6u>24u) break; q[n++]=12452u; q[n++]=12531u; q[n++]=12479u; q[n++]=12540u; q[n++]=12496u; q[n++]=12523u; p+=8u; continue; }
        if (p[0]==83u && p[1]==97u && p[2]==118u && p[3]==101u && p[4]==32u && p[5]==108u && p[6]==111u && p[7]==103u && !d2_word((u8)p[8])) { if(n+5u>24u) break; q[n++]=12525u; q[n++]=12464u; q[n++]=12507u; q[n++]=12478u; q[n++]=12531u; p+=8u; continue; }
        if (p[0]==83u && p[1]==116u && p[2]==114u && p[3]==101u && p[4]==110u && p[5]==103u && p[6]==116u && p[7]==104u && !d2_word((u8)p[8])) { if(n+3u>24u) break; q[n++]=12524u; q[n++]=12505u; q[n++]=12523u; p+=8u; continue; }
        if (p[0]==69u && p[1]==110u && p[2]==97u && p[3]==98u && p[4]==108u && p[5]==101u && p[6]==100u && !d2_word((u8)p[7])) { if(n+3u>24u) break; q[n++]=12461u; q[n++]=12494u; q[n++]=12454u; p+=7u; continue; }
        if (p[0]==77u && p[1]==105u && p[2]==110u && p[3]==117u && p[4]==116u && p[5]==101u && p[6]==115u && !d2_word((u8)p[7])) { if(n+2u>24u) break; q[n++]=12501u; q[n++]=12531u; p+=7u; continue; }
        if (p[0]==78u && p[1]==111u && p[2]==32u && p[3]==102u && p[4]==105u && p[5]==108u && p[6]==101u && !d2_word((u8)p[7])) { if(n+6u>24u) break; q[n++]=12501u; q[n++]=12449u; q[n++]=12452u; q[n++]=12523u; q[n++]=12490u; q[n++]=12471u; p+=7u; continue; }
        if (p[0]==83u && p[1]==101u && p[2]==99u && p[3]==111u && p[4]==110u && p[5]==100u && p[6]==115u && !d2_word((u8)p[7])) { if(n+3u>24u) break; q[n++]=12499u; q[n++]=12519u; q[n++]=12454u; p+=7u; continue; }
        if (p[0]==67u && p[1]==117u && p[2]==115u && p[3]==116u && p[4]==111u && p[5]==109u && !d2_word((u8)p[6])) { if(n+4u>24u) break; q[n++]=12459u; q[n++]=12473u; q[n++]=12479u; q[n++]=12512u; p+=6u; continue; }
        if (p[0]==70u && p[1]==111u && p[2]==114u && p[3]==109u && p[4]==97u && p[5]==116u && !d2_word((u8)p[6])) { if(n+4u>24u) break; q[n++]=0x30B1u; q[n++]=0x30A4u; q[n++]=0x30B7u; q[n++]=0x30ADu; p+=6u; continue; }
        if (p[0]==78u && p[1]==97u && p[2]==116u && p[3]==105u && p[4]==118u && p[5]==101u && !d2_word((u8)p[6])) { if(n+6u>24u) break; q[n++]=12498u; q[n++]=12519u; q[n++]=12454u; q[n++]=12472u; q[n++]=12517u; q[n++]=12531u; p+=6u; continue; }
        if (p[0]==79u && p[1]==114u && p[2]==97u && p[3]==110u && p[4]==103u && p[5]==101u && !d2_word((u8)p[6])) { if(n+4u>24u) break; q[n++]=12458u; q[n++]=12524u; q[n++]=12531u; q[n++]=12472u; p+=6u; continue; }
        if (p[0]==82u && p[1]==101u && p[2]==108u && p[3]==111u && p[4]==97u && p[5]==100u && !d2_word((u8)p[6])) { if(n+4u>24u) break; q[n++]=12522u; q[n++]=12525u; q[n++]=12540u; q[n++]=12489u; p+=6u; continue; }
        if (p[0]==86u && p[1]==111u && p[2]==108u && p[3]==117u && p[4]==109u && p[5]==101u && !d2_word((u8)p[6])) { if(n+5u>24u) break; q[n++]=12458u; q[n++]=12531u; q[n++]=12522u; q[n++]=12519u; q[n++]=12454u; p+=6u; continue; }
        if (p[0]==89u && p[1]==101u && p[2]==108u && p[3]==108u && p[4]==111u && p[5]==119u && !d2_word((u8)p[6])) { if(n+3u>24u) break; q[n++]=12461u; q[n++]=12452u; q[n++]=12525u; p+=6u; continue; }
        if (p[0]==102u && p[1]==97u && p[2]==105u && p[3]==108u && p[4]==101u && p[5]==100u && !d2_word((u8)p[6])) { if(n+4u>24u) break; q[n++]=12471u; q[n++]=12483u; q[n++]=12497u; q[n++]=12452u; p+=6u; continue; }
        if (p[0]==66u && p[1]==108u && p[2]==97u && p[3]==99u && p[4]==107u && !d2_word((u8)p[5])) { if(n+2u>24u) break; q[n++]=12463u; q[n++]=12525u; p+=5u; continue; }
        if (p[0]==66u && p[1]==117u && p[2]==114u && p[3]==115u && p[4]==116u && !d2_word((u8)p[5])) { if(n+4u>24u) break; q[n++]=12524u; q[n++]=12531u; q[n++]=12471u; q[n++]=12515u; p+=5u; continue; }
        if (p[0]==67u && p[1]==111u && p[2]==108u && p[3]==111u && p[4]==114u && !d2_word((u8)p[5])) { if(n+3u>24u) break; q[n++]=12459u; q[n++]=12521u; q[n++]=12540u; p+=5u; continue; }
        if (p[0]==72u && p[1]==111u && p[2]==117u && p[3]==114u && p[4]==115u && !d2_word((u8)p[5])) { if(n+1u>24u) break; q[n++]=12472u; p+=5u; continue; }
        if (p[0]==76u && p[1]==101u && p[2]==118u && p[3]==101u && p[4]==108u && !d2_word((u8)p[5])) { if(n+6u>24u) break; q[n++]=12473u; q[n++]=12452u; q[n++]=12472u; q[n++]=12517u; q[n++]=12531u; q[n++]=12461u; p+=5u; continue; }
        if (p[0]==83u && p[1]==104u && p[2]==111u && p[3]==116u && p[4]==115u && !d2_word((u8)p[5])) { if(n+8u>24u) break; q[n++]=12469u; q[n++]=12484u; q[n++]=12456u; q[n++]=12452u; q[n++]=12510u; q[n++]=12452u; q[n++]=12473u; q[n++]=12454u; p+=5u; continue; }
        if (p[0]==83u && p[1]==116u && p[2]==97u && p[3]==114u && p[4]==116u && !d2_word((u8)p[5])) { if(n+4u>24u) break; q[n++]=12473u; q[n++]=12479u; q[n++]=12540u; q[n++]=12488u; p+=5u; continue; }
        if (p[0]==84u && p[1]==121u && p[2]==112u && p[3]==101u && p[4]==65u && !d2_word((u8)p[5])) { if(n+4u>24u) break; q[n++]=12479u; q[n++]=12452u; q[n++]=12503u; q[n++]=65u; p+=5u; continue; }
        if (p[0]==87u && p[1]==104u && p[2]==105u && p[3]==116u && p[4]==101u && !d2_word((u8)p[5])) { if(n+2u>24u) break; q[n++]=12471u; q[n++]=12525u; p+=5u; continue; }
        if (p[0]==32u && p[1]==109u && p[2]==105u && p[3]==110u && !d2_word((u8)p[4])) { if(n+3u>24u) break; q[n++]=32u; q[n++]=12501u; q[n++]=12531u; p+=4u; continue; }
        if (p[0]==70u && p[1]==73u && p[2]==76u && p[3]==77u && !d2_word((u8)p[4])) { if(n+8u>24u) break; q[n++]=12501u; q[n++]=12451u; q[n++]=12523u; q[n++]=12512u; q[n++]=12464u; q[n++]=12524u; q[n++]=12452u; q[n++]=12531u; p+=4u; continue; }
        if (p[0]==71u && p[1]==108u && p[2]==111u && p[3]==119u && !d2_word((u8)p[4])) { if(n+4u>24u) break; q[n++]=12495u; q[n++]=12483u; q[n++]=12467u; q[n++]=12454u; p+=4u; continue; }
        if (p[0]==72u && p[1]==105u && p[2]==103u && p[3]==104u && !d2_word((u8)p[4])) { if(n+2u>24u) break; q[n++]=12495u; q[n++]=12452u; p+=4u; continue; }
        if (p[0]==84u && p[1]==121u && p[2]==112u && p[3]==101u && !d2_word((u8)p[4])) { if(n+7u>24u) break; q[n++]=12469u; q[n++]=12454u; q[n++]=12531u; q[n++]=12489u; q[n++]=12479u; q[n++]=12452u; q[n++]=12503u; p+=4u; continue; }
        if (p[0]==102u && p[1]==97u && p[2]==105u && p[3]==108u && !d2_word((u8)p[4])) { if(n+4u>24u) break; q[n++]=12471u; q[n++]=12483u; q[n++]=12497u; q[n++]=12452u; p+=4u; continue; }
        if (p[0]==102u && p[1]==117u && p[2]==108u && p[3]==108u && !d2_word((u8)p[4])) { if(n+4u>24u) break; q[n++]=12450u; q[n++]=12461u; q[n++]=12490u; q[n++]=12471u; p+=4u; continue; }
        if (p[0]==76u && p[1]==85u && p[2]==84u && !d2_word((u8)p[3])) { if(n+3u>24u) break; q[n++]=76u; q[n++]=85u; q[n++]=84u; p+=3u; continue; }
        if (p[0]==76u && p[1]==111u && p[2]==119u && !d2_word((u8)p[3])) { if(n+2u>24u) break; q[n++]=12525u; q[n++]=12540u; p+=3u; continue; }
        if (p[0]==77u && p[1]==105u && p[2]==100u && !d2_word((u8)p[3])) { if(n+6u>24u) break; q[n++]=12498u; q[n++]=12519u; q[n++]=12454u; q[n++]=12472u; q[n++]=12517u; q[n++]=12531u; p+=3u; continue; }
        if (p[0]==79u && p[1]==102u && p[2]==102u && !d2_word((u8)p[3])) { if(n+2u>24u) break; q[n++]=12458u; q[n++]=12501u; p+=3u; continue; }
        if (p[0]==82u && p[1]==101u && p[2]==100u && !d2_word((u8)p[3])) { if(n+2u>24u) break; q[n++]=12450u; q[n++]=12459u; p+=3u; continue; }
        if (p[0]==32u && p[1]==115u && !d2_word((u8)p[2])) { if(n+4u>24u) break; q[n++]=32u; q[n++]=12499u; q[n++]=12519u; q[n++]=12454u; p+=2u; continue; }
        if (p[0]==79u && p[1]==110u && !d2_word((u8)p[2])) { if(n+2u>24u) break; q[n++]=12458u; q[n++]=12531u; p+=2u; continue; }
        }
        u8 ch=(u8)*p++;
        q[n++]=ch;
        boundary=!d2_word(ch);
    }
    q[n]=0;
}
/* D7 Hant: translate only our programmatic Chinese captions.  Native setting
 * text and user-owned LUT labels bypass this helper.  Glyph coverage was
 * verified on the paired MAIN's actual #0 HIF index. */
IMG_FN static u32 d7_hant_cp(volatile u32 ch)
{
    if (ch==0x4E3Au) return 0x70BAu;
    if (ch==0x5173u) return 0x95DCu;
    if (ch==0x5199u) return 0x5BEBu;
    if (ch==0x51B5u) return 0x6CC1u;
    if (ch==0x52A8u) return 0x52D5u;
    if (ch==0x5355u) return 0x55AEu;
    if (ch==0x542Fu) return 0x555Fu;
    if (ch==0x56FEu) return 0x5716u;
    if (ch==0x58F0u) return 0x8072u;
    if (ch==0x5B9Eu) return 0x5BE6u;
    if (ch==0x5F00u) return 0x958Bu;
    if (ch==0x5F02u) return 0x7570u;
    if (ch==0x5F20u) return 0x5F35u;
    if (ch==0x5F3Au) return 0x5F37u;
    if (ch==0x5F55u) return 0x9304u;
    if (ch==0x6001u) return 0x614Bu;
    if (ch==0x603Bu) return 0x7E3Du;
    if (ch==0x6269u) return 0x64F4u;
    if (ch==0x6444u) return 0x651Du;
    if (ch==0x6570u) return 0x6578u;
    if (ch==0x65E0u) return 0x7121u;
    if (ch==0x65F6u) return 0x6642u;
    if (ch==0x663Eu) return 0x986Fu;
    if (ch==0x6655u) return 0x6688u;
    if (ch==0x673Au) return 0x6A5Fu;
    if (ch==0x6D4Bu) return 0x6E2Cu;
    if (ch==0x6EE1u) return 0x6EFFu;
    if (ch==0x72B6u) return 0x72C0u;
    if (ch==0x7535u) return 0x96FBu;
    if (ch==0x753Bu) return 0x756Bu;
    if (ch==0x7AD6u) return 0x8C4Eu;
    if (ch==0x7B80u) return 0x7C21u;
    if (ch==0x7C7Bu) return 0x985Eu;
    if (ch==0x7EA2u) return 0x7D05u;
    if (ch==0x7EBFu) return 0x7DDAu;
    if (ch==0x7EC6u) return 0x7D30u;
    if (ch==0x7ED3u) return 0x7D50u;
    if (ch==0x89E6u) return 0x89F8u;
    if (ch==0x8BB0u) return 0x8A18u;
    if (ch==0x8BBEu) return 0x8A2Du;
    if (ch==0x8BD5u) return 0x8A66u;
    if (ch==0x8BE6u) return 0x8A73u;
    if (ch==0x8BF7u) return 0x8ACBu;
    if (ch==0x8D25u) return 0x6557u;
    if (ch==0x8F7Du) return 0x8F09u;
    if (ch==0x8FD0u) return 0x904Bu;
    if (ch==0x8FDEu) return 0x9023u;
    if (ch==0x8FDFu) return 0x9072u;
    if (ch==0x949Fu) return 0x9418u;
    if (ch==0x957Fu) return 0x9577u;
    if (ch==0x95E8u) return 0x9580u;
    if (ch==0x95EDu) return 0x9589u;
    if (ch==0x95F4u) return 0x9593u;
    if (ch==0x9EC4u) return 0x9EC3u;
    return ch;
}
IMG_FN static void d7_hant_copy(const volatile u16 *p,volatile u16 *q)
{
    u32 n=0;
    while (*p && n<24u) {
        if (p[0]==0x0034u && p[1]==0x0038u && p[2]==0x0030u && p[3]==0x0030u && p[4]==0x4E07u) { if (n+4u>24u) break; q[n++]=0x0034u; q[n++]=0x0038u; q[n++]=0x004Du; q[n++]=0x0050u; p+=5u; continue; }
        if (p[0]==0x0039u && p[1]==0x0036u && p[2]==0x0030u && p[3]==0x0030u && p[4]==0x4E07u) { if (n+4u>24u) break; q[n++]=0x0039u; q[n++]=0x0036u; q[n++]=0x004Du; q[n++]=0x0050u; p+=5u; continue; }
        if (p[0]==0x80F6u && p[1]==0x7247u && p[2]==0x9897u && p[3]==0x7C92u) { if (n+4u>24u) break; q[n++]=0x7C92u; q[n++]=0x72C0u; q[n++]=0x6548u; q[n++]=0x679Cu; p+=4u; continue; }
        if (p[0]==0x80F6u && p[1]==0x7247u && p[2]==0x65E5u && p[3]==0x671Fu) { if (n+4u>24u) break; q[n++]=0x65E5u; q[n++]=0x671Fu; q[n++]=0x5370u; q[n++]=0x8A18u; p+=4u; continue; }
        if (p[0]==0x80F6u && p[1]==0x7247u && p[2]==0x529Fu && p[3]==0x80FDu) { if (n+4u>24u) break; q[n++]=0x5F71u; q[n++]=0x50CFu; q[n++]=0x6548u; q[n++]=0x679Cu; p+=4u; continue; }
        if (p[0]==0x8FDEu && p[1]==0x62CDu && p[2]==0x4FDDu && p[3]==0x5E27u) { if (n+6u>24u) break; q[n++]=0x9023u; q[n++]=0x62CDu; q[n++]=0x4FDDu; q[n++]=0x7559u; q[n++]=0x756Bu; q[n++]=0x9762u; p+=4u; continue; }
        if (p[0]==0x81EAu && p[1]==0x5B9Au && p[2]==0x4E49u) { if (n+2u>24u) break; q[n++]=0x81EAu; q[n++]=0x8A02u; p+=3u; continue; }
        if (p[0]==0x989Cu && p[1]==0x8272u) { if (n+2u>24u) break; q[n++]=0x8272u; q[n++]=0x5F69u; p+=2u; continue; }
        if (p[0]==0x5C31u && p[1]==0x7EEAu) { if (n+2u>24u) break; q[n++]=0x5C31u; q[n++]=0x4F4Du; p+=2u; continue; }
        q[n++]=(u16)d7_hant_cp(*p++);
    }
    q[n]=0;
}
/* D39: the shared title element reads its slot as ASCII (2) or UTF-16 (3) */
IMG_FN static void title_kind(u32 slot,u32 kind)
{
    cm_t *c=cm_get();
    if (slot==SLOT_TITLE_V && c && c->title) ((volatile u32 *)c->title)[1]=kind;
}
IMG_FN static void d7_menu_set(const u16 *s,u32 slot,u32 style)
{
    title_kind(slot,3u);
    if (CM_HANT) {
        u16 b[25];
        d7_hant_copy(s,b);
        FW(set_fn,UTF16_SET)(b,slot,style);
        return;
    }
    if (CM_JAPANESE) {
        u16 b[73];
        u32 n=0;
        for (; n<72u && s[n]; n++) b[n]=s[n]=='!' ? 0x00D7u : s[n];
        b[n]=0;
        FW(set_fn,UTF16_SET)(b,slot,style);
        return;
    }
    FW(set_fn,UTF16_SET)(s,slot,style);
}

IMG_FN static void d2_ascii_set(const char *s,u32 slot,u32 style)
{
    if (CM_JAPANESE) {
        u16 buf[25];
        d2_jp_text(s,buf);
        d7_menu_set(buf,slot,HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
        return;
    }
    if (!CM_RUSSIAN) {
        char b[52];
        u32 n=0;
        for (; n<51u && *s; s++) {
            if (s[0]=='t' && s[1]=='h' && s[2]==' ' && s[3]=='D' && s[4]=='a' && s[5]=='y' && s[6]==' ' && s[7]=='T') s+=2;
            b[n++]=*s;
        }
        b[n]=0;
        FW(set_fn, ASCII_SET)(b,slot,style);
        title_kind(slot,2u);
        return;
    }
    u16 buf[25];
    d2_ru_text(s,buf);
    d7_menu_set(buf,slot,HANS_STYLE);
    *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
}
/* LUT preset names are user data, not translatable UI labels. */
IMG_FN static void d2_lut_name(const char *s,u32 slot)
{
    u16 buf[25];
    u32 k=0;
    while (k<24u && s[k]) { buf[k]=(u8)s[k]; ++k; }
    buf[k]=0;
    d7_menu_set(buf,slot,HANS_STYLE);
    *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
}

/* D6: only the Setup entry labels and matching page title use these captions.
 * Fixed glyph stores keep these callbacks self-contained in the heap image. */
IMG_FN static u32 d6_top_caption(u32 slot,u32 burst)
{
    u16 b[16];
    volatile u16 *w=b;
    if (CM_JAPANESE) {
        if (burst) { w[0]=0x30b3u; w[1]=0x30a6u; w[2]=0x30bdu; w[3]=0x30afu; w[4]=0x30ecu; w[5]=0x30f3u; w[6]=0x30b7u; w[7]=0x30e3u; w[8]=0x0000u; }
        else { w[0]=0x30abu; w[1]=0x30afu; w[2]=0x30c1u; w[3]=0x30e7u; w[4]=0x30a6u; w[5]=0x30adu; w[6]=0x30ceu; w[7]=0x30a6u; w[8]=0x0000u; }
    } else if (CM_RUSSIAN) {
        if (burst) { w[0]=0x0411u; w[1]=0x044bu; w[2]=0x0441u; w[3]=0x0442u; w[4]=0x0440u; w[5]=0x0430u; w[6]=0x044fu; w[7]=0x0020u; w[8]=0x0441u; w[9]=0x0435u; w[10]=0x0440u; w[11]=0x0438u; w[12]=0x044fu; w[13]=0x0000u; }
        else { w[0]=0x0414u; w[1]=0x043eu; w[2]=0x043fu; w[3]=0x002eu; w[4]=0x0020u; w[5]=0x0444u; w[6]=0x0443u; w[7]=0x043du; w[8]=0x043au; w[9]=0x0446u; w[10]=0x0438u; w[11]=0x0438u; w[12]=0x0000u; }
    } else return 0u;
    d7_menu_set(b,slot,HANS_STYLE);
    *(volatile u8 *)RUNTIME_STYLE=HANS_FONT;
    return 1u;
}

IMG_FN static void set_label(cm_t *c, u32 row)
{
    if (row == R_ONOFF || row == R_MECH) { snd_switch_label(c, row == R_MECH); return; }   /* A55 */
    u32 slot = row == R_ENTRY ? ENTRY_SLOT : row == R_TITLE ? TITLE_SLOT : ROW_FIRST_SLOT + row;
    if (row == R_TITLE) row = R_ENTRY;                    /* same text as the entry row */
    u32 value = row == R_TYPE ? c->type : c->vol;
    if (row==R_ENTRY && d6_top_caption(slot,0u)) return;
    if (row==R_ENTRY ? CM_HANS : c->hans) {
        u16 b[24];
        u32 n = 0, i;
        for (i = 0; i < L_HZ && c->hz[row][i]; i++) b[n++] = c->hz[row][i];
        if (row == R_ONOFF) {
            const u16 *s = c->on ? c->hz_on : c->hz_off;
            for (i = 0; i < 2 && s[i]; i++) b[n++] = s[i];
            if (c->cfg_state)                 /* unread settings: changes blocked */
                for (i = 0; i < 4 && c->hz_bad[i]; i++) b[n++] = c->hz_bad[i];
        } else if (row == R_TYPE || row == R_VOL) {
            b[n++] = (u16)('0' + value);
            if (row == R_TYPE && c->err)
                for (i = 0; i < 4 && c->hz_bad[i]; i++) b[n++] = c->hz_bad[i];
        } else if (row == R_RELOAD && c->reload) {
            const u16 *s = c->reload == 1u ? c->hz_done : c->hz_fail;
            for (i = 0; i < 4 && s[i]; i++) b[n++] = s[i];
        }
        b[n] = 0;
        d7_menu_set(b, slot, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;           /* CJK font for the style */
    } else {
        char b[40];
        u32 n = 0, i;
        for (i = 0; i < L_EN && c->en[row][i]; i++) b[n++] = c->en[row][i];
        if (row == R_ONOFF) {
            const char *s = c->on ? c->en_on : c->en_off;
            for (i = 0; i < 4 && s[i]; i++) b[n++] = s[i];
            if (c->cfg_state)
                for (i = 0; i < 4 && c->en_bad[i]; i++) b[n++] = c->en_bad[i];
        } else if (row == R_TYPE || row == R_VOL) {
            b[n++] = (char)('0' + value);
            if (row == R_TYPE && c->err)
                for (i = 0; i < 4 && c->en_bad[i]; i++) b[n++] = c->en_bad[i];
        } else if (row == R_RELOAD && c->reload) {
            const char *s = c->reload == 1u ? c->en_done : c->en_fail;
            for (i = 0; i < 12 && s[i]; i++) b[n++] = s[i];
        }
        b[n] = 0;
        d2_ascii_set(b, slot, 0u);
    }
}

/* Extension menu labels in the camera's language (see CM_HANS). */
#ifdef PXS_CAPTURE
IMG_FN static void pxs_entry_label(cm_t *c);
#endif
#ifdef LIVE_PHOTO
IMG_FN static void lp_entry_label(cm_t *c);
IMG_FN static void lp_vui_toast(cm_t *c);
IMG_FN static u32 lp_vui_suppress(cm_t *c, u32 kind, u32 *r);
IMG_FN static u32 lp_blocks_pxs(cm_t *c);       /* C115 */
IMG_FN static u32 pxs_blocks_lp(cm_t *c);       /* C115 */
#endif
IMG_FN static void refresh_labels(cm_t *c)
{
    u32 hans = CM_HANS;
    u32 kind = (hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII;
    c->hans = hans;
#ifdef LIVE_PHOTO
    lp_entry_label(c);
#endif
#ifdef PXS_CAPTURE
    pxs_entry_label(c);
#endif
    if (c->entry_row) {
        volatile u32 *r = (volatile u32 *)c->entry_row;
        r[4] = (r[4] & ~(F_ASCII | F_UTF16)) | kind;
    }
    if (c->title) ((volatile u32 *)c->title)[1] = (hans || CM_RUSSIAN || CM_JAPANESE) ? 3u : 2u;
    for (u32 k = 0; c->own_rows && k < SND_ROWS; k++) {
        volatile u32 *r = (volatile u32 *)(c->own_rows + k * ROW_SIZE);
        r[4] = (r[4] & ~(F_ASCII | F_UTF16)) | kind;
    }
    for (u32 k = 0; k <= R_MECH; k++) set_label(c, k);
}

IMG_FN static void zero_words(u32 *p, u32 words)
{
    for (u32 i = 0; i < words; i++) p[i] = 0;
}

#define DG_SIZE    0x40000u            /* -DVUI_DIAG_FOCUS: DIAG.BIN image (group 87: 256 KiB) */
#ifndef DG_POST
#define DG_POST    3000u               /* records kept after a trigger before the ring freezes */
#endif
#define DG_MAGIC   0x4744355Au         /* 'Z5DG' */
#define DG_SEQ_OFF 0xBCu               /* record sequence number (cycling records, 2026-11-14) */
#define DG_EV_OFF  0x1000u
#define DG_EV_SIZE 48u
#define DG_TE_OFF  (DG_SIZE + 0x10200u)  /* group 92: touch events, 256 x 16 bytes, count at 0xDF8 */
#define DG_WL_OFF  (DG_SIZE - 0x3000u)  /* group 95: wide watch log, 512 x 16 bytes, count at 0xDF4 */
#define DG_KR_OFF  (DG_WL_OFF - 0x2000u)  /* group 106: key/touch ring, 128 x 64 bytes, count at 0xDF0 */
#define DG_EV_CAP  ((DG_KR_OFF - DG_EV_OFF) / DG_EV_SIZE)
#ifdef JPEG_A42
#if !defined(JPEG_LOG) || defined(JPEG_MARK) || defined(DIAG_SETTINGS_DUMP) || defined(DIAG_RAM_DUMP) || defined(VUI_DIAG_RAMDUMP)
#error JPEG_A42 requires JPEG_LOG and its own diagnostic layout
#endif
#undef DG_EV_CAP
#if defined(SKIN_F7)
#define DG_EV_CAP ((0x04000u - DG_EV_OFF) / DG_EV_SIZE)   /* F7: 0x08000 64 KiB scratch, 0x18000 log, then F2/F1 */
#elif defined(SKIN_F5)
#define DG_EV_CAP ((0x14000u - DG_EV_OFF) / DG_EV_SIZE)   /* F5: 0x14000 scratch, 0x18000 log, then F2/F1 */
#elif defined(SKIN_F2)
#define DG_EV_CAP ((0x1C000u - DG_EV_OFF) / DG_EV_SIZE)   /* F2: 0x1C000 latch ring, then the F1 rings */
#elif defined(SKIN_F1)
#define DG_EV_CAP ((0x1E000u - DG_EV_OFF) / DG_EV_SIZE)   /* F1: 0x1E000..0x33000 hold the skin capture rings */
#else
#define DG_EV_CAP ((0x33000u - DG_EV_OFF) / DG_EV_SIZE)
#endif
#endif
#ifdef JPEG_A44
#include "a44_strength.inc"
#define A44_LOG(c) ((volatile u32 *)((c)->dg_buf + 0x33000u))
#define A44_MODE 9u
#define A44_LEVEL 11u
#ifdef LIGHTROOM_GRAIN
#define A47_LIGHTROOM 14u
#define A47_CFG_BIT (1u << 13)
#endif
#endif
#define DG_AFAREA  0xC1819D28u         /* AF_AREA task state */
#define DG_LAYERS  0xC1D61388u         /* GUI layer enables, LCD (0xC1D61160 + 0x228) */

/* Write MENU.DAT: header, common settings, DISP flags, A19 timer, DISP routing. */
IMG_FN static u32 *og33_set(cm_t *c, u32 video);
IMG_FN static void og33_swap(cm_t *c, u32 video);
IMG_FN static void save_cfg(cm_t *c)
{
    u32 f[16];
    u32 data[5], check[5];
    u32 out = 0;
    /* A failed/partial startup read must never become a default-filled save.
     * Every settings mutator first calls cfg_ready(), before changing RAM. */
    if (c->cfg_state) {
        c->save_err += 1u;
        return;
    }
    zero_words(f, 16);
    data[0] = CFG_MAGIC;
    data[3] = 0u;
#ifdef BULB_MENU
    if (BTP(c)) data[3] = 0xB7000000u | (BTP(c)->h << 16) | (BTP(c)->m << 8) | BTP(c)->s;
#endif
    data[4] = CUSTOM_CONTROL_TAG | (og33_set(c, 0u)[1] & CUSTOM_CONTROL_MASK);
#ifdef ASPECT43_FX
    if (BTP(c)) data[4] |= (BTP(c)->a43_sel & 15u) << 12;   /* A69: photo aspect; 0 keeps the older word */
#endif
    data[2] = CUSTOM_CFG_TAG | CUSTOM_NORMALIZE(og33_set(c, 0u)[0] | CUSTOM_ENABLE_MASK) |
              (c->burst_mech ? 0u : CUSTOM_CFG_MECH_OFF) | (c->burst_sil ? 0u : CUSTOM_CFG_SIL_OFF)
#ifdef BOOT_ANIM_MENU
              | ((BTP(c) && !BTP(c)->boot_anim_on) ? BOOT_ANIM_CFG_OFF : 0u)
#endif
              ;
    data[1] = c->on | (c->type << 8) | (c->vol << 16) | (c->grid << 24) | (c->zebra << 26) | (c->vui << 27) |
              ((c->focal_on ? 0u : 1u) << 28) |  /* group 104: bit 28 = focal display off */
              ((c->bat_on ? 0u : 1u) << 29) |    /* group 116: bit 29 = battery display off */
              ((c->touch_on ? 0u : 1u) << 30) |  /* group 119: bit 30 = portrait touch off */
              ((c->snd_mech ? 1u : 0u) << 31);   /* A55: bit 31 = sound for mechanical shots */
#ifdef BULB_MENU
    if (BTP(c)) data[1] |= (BTP(c)->cnt_i & 31u) << 11 | (BTP(c)->gap_i & 31u) << 19;   /* A55: see cfg_load */
#endif
#ifdef JPEG_A44
    if (c->dg_buf)                             /* FILM (A52): see cfg_load */
        data[1] |= 0x80u | (A44_LOG(c)[A44_MODE] << 1) | (a44_strength(A44_LOG(c)[A44_LEVEL]) << 3)
#ifdef LIGHTROOM_GRAIN
                   | (A44_LOG(c)[A47_LIGHTROOM] ? 0x40u : 0u)
#endif
                   ;
#endif
    FW(bind_fn, FW_BIND)(f, c->cfg_path);
    c->stage = 10u;
    if ((u32)FW(open_fn, FW_OPEN)(f, FS_WRITE_EXISTING, 0) != FS_OPEN_OK) {
        c->save_err += 1u;
        return;
    }
    /* 0x30A truncated the valid file before the write could succeed. Use the
     * existing-file mode and seek to zero, preserving it on open/seek failure. */
    u32 position = 0xFFFFFFFFu;
    if (FW(seek_fn, FW_SEEK)(f[2], 0u, 0u, &position) != 1 || position != 0u) {
        FW(close_fn, FW_CLOSE)(f);
        c->save_err += 1u;
        return;
    }
    FW(write_fn, FW_WRITE)(f[2], data, sizeof(data), &out);
    FW(close_fn, FW_CLOSE)(f);
    if (out != sizeof(data)) { c->save_err += 1u; return; }
    zero_words(f, 16);
    FW(bind_fn, FW_BIND)(f, c->cfg_path);
    if ((u32)FW(open_fn, FW_OPEN)(f, 0u, 0u) != FS_OPEN_OK) {
        c->save_err += 1u;
        return;
    }
    u32 length = 0u;
    u32 ok = FW(seek_fn, FW_SEEK)(f[2], 0u, 2u, &length) == 1 &&
        length == sizeof(check) && FW(readat_fn, FW_READAT)(f, check, 0u, sizeof(check)) == 1;
    FW(close_fn, FW_CLOSE)(f);
    for (u32 i = 0; ok && i < sizeof(data) / sizeof(data[0]); i++) ok = check[i] == data[i];
    if (ok) {
        c->saves += 1u; c->edited = 1u;
    } else c->save_err += 1u;
}

#ifdef VUI_DIAG_FOCUS
/* Write the recorder image to A:\SHUTTER\DIAG.BIN; like MENU.DAT, only an existing file is overwritten. */
#if defined(B23_PERIPH) && !defined(B22_SYSMAP)
#error "B23_PERIPH needs B22_SYSMAP"
#endif
#ifdef B22_SYSMAP
#if defined(B6_LVSNAP) || defined(AF_RAMDUMP) || defined(VUI_DIAG_RAMDUMP)
#error "B22_SYSMAP uses the record's 0x4000 .. 0x10000 like B6 / AF_RAMDUMP / VUI_DIAG_RAMDUMP"
#endif
#include "b22_sysmap.inc"      /* B22 readout: page tables, IRQ tables, GIC variables -> DIAG 0x4000 at save */
#ifdef B23_PERIPH
#include "b23_periph.inc"      /* B23 readout: peripheral ID / status registers (abort-protected) -> DIAG 0x8000 */
#endif
#endif
#ifdef LIVE_PHOTO
IMG_FN static void lp_diag(cm_t *c, u32 *b);     /* S1: livephoto.inc */
#endif
#ifdef PXS_CAPTURE
IMG_FN static void pxs_diag(cm_t *c, u32 *b);    /* C60: pxs_capture.inc */
#endif
IMG_FN static void diag_write(cm_t *c)
{
    u32 f[16], out = 0u, i, n;
    u32 *b = (u32 *)c->dg_buf;
    if (!b) { c->dg_res = 4u; return; }
    b[0] = DG_MAGIC; b[1] = 1u; b[2] = sizeof(cm_t)<0xA00u ? sizeof(cm_t) : 0xA00u; b[3] = c->dg_i; b[4] = c->dg_n;
    b[5] = *(volatile u32 *)CM_MS_CLOCK; b[6] = c->dg_writes + 1u; b[7] = DG_EV_OFF; b[8] = DG_EV_SIZE;
    b[9] = DG_EV_CAP; b[10] = 0x200u; b[11] = 0xC00u; b[12] = 0xD00u;
    n = sizeof(cm_t) < 0xA00u ? sizeof(cm_t) : 0xA00u;
    for (i = 0; i < n / 4u; i++) b[0x200u / 4u + i] = ((const u32 *)c)[i];
    for (i = 0; i < 0x80u / 4u; i++) b[0xC00u / 4u + i] = ((const volatile u32 *)DG_AFAREA)[i];
    for (i = 0; i < 0x14u / 4u; i++) b[0xC80u / 4u + i] = ((const volatile u32 *)DG_LAYERS)[i];
    b[13] = c->dg_frozen; b[14] = c->dg_left;
    b[15] = 119u;                              /* group 116: module group that wrote this record */
    {   /* burst speed-up state, 6 words at 0xDA0 (free: layers end at 0xD94, ring counters start at 0xDF0):
         * q0 = 'BS' << 16 | list-A bits of the five holds << 11 | holds removed << 6 | silent byte (4 bits) << 2
         *      | switches (bit 0 mechanical, bit 1 electronic); q1 task result; q2 P + 0x14; q3 P + 0x18;
         * q4 task passes; q5 sizeof(cm_t) */
        u32 *q = b + 0xDA0u / 4u;
        u32 p = *(volatile u32 *)Z5_STATE_SLOT, ok = p >= RAM_LO && p < RAM_HI && *(volatile u32 *)Z5_STATE_CHECK == ~p;
        u32 words = *(volatile u32 *)0xC18A89E4u, bits = 0u;
        if (words >= RAM_LO && words < RAM_HI)
            for (u32 k = 0u; k < 5u; k++) {
                u32 id = k ? (0x3F593D3Cu >> (8u * (k - 1u))) & 0xFFu : 0x56u;
                if (((volatile u32 *)words)[id >> 5] & (1u << (id & 31u))) bits |= 1u << k;
            }
        q[0] = 0x53420000u | (bits << 11) | ((c->burst_removed & 31u) << 6) | ((*(volatile u8 *)SILENT_BYTE & 15u) << 2) |
               (c->burst_mech & 1u) | ((c->burst_sil & 1u) << 1);
        q[1] = c->burst_task_rc; q[2] = ok ? *(volatile u32 *)(p + 0x14u) : 0xFFFFFFFFu;
        q[3] = ok ? *(volatile u32 *)(p + 0x18u) : 0xFFFFFFFFu; q[4] = c->burst_tick; q[5] = sizeof(cm_t);
    }
    {   /* group 106: firmware words at the two touch entries, hook calls per kind, header 0x40-0x8F */
        u32 *q = b + 0x40u / 4u;
        q[0] = 0x4B4F4F48u;                    /* 'HOOK' */
        q[1] = *(const volatile u32 *)0x102BFAFCu; q[2] = *(const volatile u32 *)0x1049BD44u;
        /* q[4]..q[23] (0x50-0x9F): hook calls per kind, counted in place (group 112) */
        q[24] = *(const volatile u32 *)0x103B4F4Eu; q[25] = *(const volatile u32 *)0x1036C7E8u;   /* group 108, 0xA0 */
    }
    {   /* group 104: touch page state at write time, header 0xC0-0xFF */
        u32 *q = b + 0xC0u / 4u;
        q[0] = 0x50484354u;                    /* 'TCHP' */
        q[1] = *(volatile u32 *)(0xC2071154u + 0x24u); q[2] = *(volatile u32 *)(0xC2071154u + 0x0Cu);
        q[3] = c->vui_tp_i; q[4] = c->vui_tp_n;
        for (i = 0; i < 11u; i++) q[5u + i] = ((const volatile u32 *)0xC2071154u)[i];
    }
    {   /* group 101: focal-length widget 0x3C (descriptor, show flags) and the focal words, header 0x100-0x1DF */
        u32 *q = b + 0x100u / 4u, dsc = *(const u32 *)(0x10748504u + 0x3Cu * 4u), el = 0u, n = 0u;
        for (i = 0; i < 0xE0u / 4u; i++) q[i] = 0u;
        q[0] = 0x4C434F46u;                    /* 'FOCL' */
        q[1] = *(volatile u32 *)0xC2028608u;
        q[2] = *(volatile u32 *)0xC2028D78u; q[3] = *(volatile u32 *)0xC2028D7Cu; q[4] = *(volatile u32 *)0xC2028D80u;
        q[5] = dsc;
        if (dsc >= 0xC0000000u && dsc < 0xCFFFFF00u && !(dsc & 3u)) {
            for (i = 0; i < 0x30u / 4u; i++) q[8u + i] = ((const volatile u32 *)dsc)[i];
            n = *(const volatile u8 *)(dsc + 0x28u);
            el = *(const volatile u32 *)(dsc + 0x2Cu);
            if (el >= 0xC0000000u && el < 0xCFFFFF00u && !(el & 3u)) {
                u32 m = n < 3u ? n : 3u;
                for (i = 0; i < m * 12u; i++) q[20u + i] = ((const volatile u32 *)el)[i];
            }
        }
        q[6] = el; q[7] = n;
        q[56] = 0x32303146u;                   /* 'F102', header 0x1E0 */
        q[57] = c->vui_ff_n;                   /* group 102: times the show byte was set by the module */
        q[58] = c->vui_cp[0]; q[59] = c->vui_cp[1]; q[60] = c->vui_cp[2]; q[61] = c->vui_cp[3];   /* group 117, 0x1E8 */
        q[62] = c->vui_ps[0]; q[63] = c->vui_ps[1];
    }
    {   /* group 115: battery block 0xC2370E44 (charge at +0x18), header 0xCA0-0xCFF */
        u32 *q = b + 0xCA0u / 4u;
        q[0] = 0x54544142u;                    /* 'BATT' */
        q[1] = 0xC2370E44u; q[2] = c->vui_bat_n; q[3] = c->vui_bat_pc; q[4] = c->vui_bat_k; q[5] = c->vui_bat_xy;
        for (i = 0; i < 0x38u / 4u; i++) q[6u + i] = ((const volatile u32 *)0xC2370E44u)[i];
        q[20] = c->vui_cp[4]; q[21] = c->vui_cp[5];   /* group 118, 0xCF0: third drag copy */
        q[22] = c->vui_wk_st; q[23] = c->vui_dr_n;    /* 0xCF8: repaint counters, module drag pastes */
    }
#ifdef LIVE_PHOTO
    lp_diag(c, b);
#endif
#ifdef PXS_CAPTURE
    pxs_diag(c, b);
#endif
    {   /* the card driver reads RAM: write the cached lines back first (third capture: header lost) */
        u32 a = (u32)b, e = (u32)b + DG_SIZE;
        for (a &= ~31u; a < e; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
        __asm__ volatile ("dsb sy" ::: "memory");
    }
    zero_words(f, 16);
    FW(bind_fn, FW_BIND)(f, c->dg_path);
    if ((u32)FW(open_fn, FW_OPEN)(f, 0, 0) != FS_OPEN_OK) { c->dg_res = 1u; return; }
    FW(close_fn, FW_CLOSE)(f);
    zero_words(f, 16);
    FW(bind_fn, FW_BIND)(f, c->dg_path);
    {   /* group 107: keep the error, then one more try with a fresh file object */
        u32 rc = (u32)FW(open_fn, FW_OPEN)(f, FS_CREATE, 0);
        if (rc != FS_OPEN_OK) {
            c->dg_ec = rc; c->dg_ef = f[1] & 0xFFFFu;
            FW(close_fn, FW_CLOSE)(f);
            zero_words(f, 16);
            FW(bind_fn, FW_BIND)(f, c->dg_path);
            if ((u32)FW(open_fn, FW_OPEN)(f, FS_CREATE, 0) != FS_OPEN_OK) { c->dg_res = 2u; return; }
        }
    }
#ifdef AF_RAMDUMP
    {   /* A57 (2026-11-23, readout only): with the A56 firmware the 4:3 photos (stock 1:1 area 8) keep the 1:1 limits
           for the focus point. Three RAM blocks are copied into the event ring part of the record (0x4000-0x30000;
           the JPGL / A44 block at 0x33000 is not touched), only after the file is open, so the user can compare
           FX and 4:3 with the focus point at the left / right end. Header 'AFRD' at 0x4000: {magic, ms, n, then
           (source, length, record offset) x n}. Reading does not dirty the source lines; the buffer is cleaned. */
        u32 *h = b + 0x4000u / 4u, off = 0x4100u, a, k, s, n;
        h[0] = 0x44524641u; h[1] = *(volatile u32 *)CM_MS_CLOCK; h[2] = 3u;
        for (k = 0; k < 3u; k++) {   /* no constant table: the module runs from a copied image */
            s = k == 0u ? 0xC1810000u : k == 1u ? 0xC1880000u : 0xC18C6000u;
            n = k == 0u ? 0x18000u : k == 1u ? 0x10000u : 0x4000u;
            h[3u + 3u * k] = s; h[4u + 3u * k] = n; h[5u + 3u * k] = off;
            for (i = 0; i < n / 4u; i++) b[off / 4u + i] = ((const volatile u32 *)s)[i];
            off += n;
        }
        for (a = (u32)b & ~31u; a < (u32)b + DG_SIZE; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
        __asm__ volatile ("dsb sy" ::: "memory");
    }
#endif
#ifdef B6_LVSNAP
    {   /* B6 (2026-11-26, readout only): small RAM snapshots in the saved record (as A57's AF_RAMDUMP, event ring part
           0x4000-0x30000, after the file is open) to compare stock FX, stock 1:1 and our 4:3 live view: the live-view
           pipeline parameters 0xC18EC000 (1536 -> 1024 wide in 1:1, B5), the live-view state that 0x10190598 works on
           (pointer from the kind-28 crop call, DIAG 0x37D00), the display descriptors, the view block. Header 'B6SN'
           at 0x4000: {magic, ms, n, then (source, length, record offset) x n}; a block whose source is not in RAM is
           recorded with length 0. B5's 16 MiB file image is not used (B5 camera: a card error during the third). */
        u32 *h = b + 0x4000u / 4u, off = 0x4100u, a, k, s, n, st = ((const volatile u32 *)(b + 0x37D00u / 4u))[0] == 0x54503642u ?
                 ((const volatile u32 *)(b + 0x37D00u / 4u))[1] : 0u;
        h[0] = 0x4E533642u; h[1] = *(volatile u32 *)CM_MS_CLOCK; h[2] = 8u;
        for (k = 0; k < 8u; k++) {   /* no constant table: the module runs from a copied image */
            s = k == 0u ? 0xC18EC000u : k == 1u ? st : k == 2u ? 0xC1885000u : k == 3u ? 0xC1D9A000u :
                k == 4u ? 0xC1D5B000u : k == 5u ? 0xC236F000u : k == 6u ? 0xC2380000u : 0xC18A6000u;
            n = k == 0u ? 0x3000u : k == 1u ? 0x3000u : 0x1000u;
            if (s < RAM_LO || s > RAM_HI - n) n = 0u;
            h[3u + 3u * k] = s; h[4u + 3u * k] = n; h[5u + 3u * k] = off;
            for (i = 0; i < n / 4u; i++) b[off / 4u + i] = ((const volatile u32 *)s)[i];
            off += n ? n : 0u;
        }
        for (a = (u32)b & ~31u; a < (u32)b + DG_SIZE; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
        __asm__ volatile ("dsb sy" ::: "memory");
    }
#endif
#ifdef B22_SYSMAP
    {   /* B22: system map (b22_sysmap.inc), after the file is open like B6; then clean the record to memory */
        u32 a;
        /* No raw snapshots in summary mode. */
#ifdef B23_PERIPH
        /* No peripheral probe in summary mode. */
#endif
        for (a = (u32)b & ~31u; a < (u32)b + DG_SIZE; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
        __asm__ volatile ("dsb sy" ::: "memory");
    }
#endif
#ifdef VUI_DIAG_RAMDUMP
    {   /* group 104/105 probe: two RAM blocks for the focus-distance search, over the draw-call ring; copied only
           after the file is open (camera: R2 when copied before), then the cache is left as it was found */
        u32 *q = b + 0x1E8u / 4u, a;
        q[0] = 0x444D4152u;                    /* 'RAMD' */
        q[1] = 0xC2018000u; q[2] = 0x18000u; q[3] = 0xC1810000u; q[4] = 0x20000u; q[5] = 0x1C000u;
        for (i = 0; i < 0x18000u / 4u; i++) b[0x4000u / 4u + i] = ((const volatile u32 *)0xC2018000u)[i];
        for (i = 0; i < 0x20000u / 4u; i++) b[0x1C000u / 4u + i] = ((const volatile u32 *)0xC1810000u)[i];
        b[3] = 0u; b[4] = 0u;                  /* no draw-call records in this image */
        for (a = 0xC2018000u; a < 0xC2030000u; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1" :: "r"(a) : "memory");
        for (a = 0xC1810000u; a < 0xC1830000u; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1" :: "r"(a) : "memory");
        for (a = (u32)b & ~31u; a < (u32)b + DG_SIZE; a += 32u) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
        __asm__ volatile ("dsb sy" ::: "memory");
    }
#endif
    {   /* group 107: 512 bytes per call, the largest transfer the FS accepts (SDK fs.c) */
        u32 off, got;
        /* Export only scalar counters. Never write the live arena to the card. */
        u32 *safe=(u32 *)(c->dg_buf+DG_SIZE+0x10000u);
        zero_words(safe,128u);
        safe[0]=0x3139445au; safe[1]=1u; safe[2]=c->reqs; safe[3]=c->save_err;
        safe[4]=b[0x1a030u/4u]; safe[5]=b[0x1a034u/4u]; safe[6]=b[0x1a038u/4u];
        safe[7]=b[0x1bda0u/4u]; safe[8]=b[0x1be1cu/4u];
        for (off = 0; off < DG_SIZE; off += 512u) {
            if (off==512u) zero_words(safe,128u);
            if (off<=512u) {
                for (u32 a=(u32)safe & ~31u;a<(u32)safe+512u;a+=32u)
                    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1"::"r"(a):"memory");
                __asm__ volatile ("dsb sy":::"memory");
            }
            got = 0u;
            FW(write_fn, FW_WRITE)(f[2], (const u8 *)safe, 512u, &got);
            if (got != 512u) break;
            out += got;
        }
    }
    FW(close_fn, FW_CLOSE)(f);
    c->dg_writes++;
    c->dg_res = out == DG_SIZE ? 0u : 3u;
    c->dg_frozen = 0u; c->dg_left = 0u;     /* recording resumes for the next test */
}
#endif

/* Swap a new clip into the running SDK audio task; frees the old buffer. */
IMG_FN static u32 audio_swap(u32 buf, u32 len)
{
    u32 s = *(volatile u32 *)Z5_ANCHOR_AUDIO;
    if (!(s >= RAM_LO && s < RAM_HI && *(volatile u32 *)(s + 0x08u) == AUDIO_MAGIC &&
          *(volatile u32 *)(s + 0x1Cu) == s))
        return 1u;
    u32 old = *(volatile u32 *)(s + 0x28u);
    u32 msgs = *(volatile u32 *)(s + 0x2Cu);
    for (u32 i = 3u; i <= 4u; i++) {                       /* the two buffer messages */
        volatile u32 *d = (volatile u32 *)(msgs + i * 0x60u + 0x40u);
        /* Keep both descriptors, but queue the clip only once. */
        d[0] = i==4u ? buf : buf+len;
        d[1] = len;
    }
    *(volatile u32 *)(s + 0x28u) = buf;
    *(volatile u32 *)(s + 0x4Cu) = len;
    *(volatile u32 *)(s + 0x54u) = len / 192u + 40u;
    volatile u32 *media = (volatile u32 *)MEDIA_STATE;
    media[2] = len;
    media[3] = len;
    if (old >= RAM_LO && old < RAM_HI && old != buf) {
        cm_t *cc = cm_get();                /* C116: the audio task may still hold it: free it later */
        bt_t *bt = cc ? BTP(cc) : 0;
        if (bt) {
            u32 prev = __atomic_exchange_n(&bt->clip_old, old, __ATOMIC_ACQ_REL);
            bt->clip_old_t = *(volatile u32 *)CM_MS_CLOCK;
            if (prev && prev != buf) FW(free_fn, FW_FREE)((void *)prev);
        } else FW(free_fn, FW_FREE)((void *)old);
    }
    return 0u;
}

IMG_FN static u32 rd32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

/* Load A:\SHUTTER\<type>.WAV, scale it to the volume and hand it to the audio
 * task in a buffer of five times its length (silence after the clip, as
 * z5_audio_init builds it). Returns 0 or an ERR_ code; c->len follows. */
#ifdef LOAD_CLIP_FIX
/* B20 (2026-11-27): -Os turned the volume -> gain chain below into a .rodata table (CSWTCH) outside the heap image,
 * so changing type / volume or "reload" at run time read the freed original image. No jump tables or switch
 * conversion here, so the gain comes from immediates. */
#define CLIP_FN __attribute__((section(".z5img.cm"), noinline, used, optimize("no-tree-loop-distribute-patterns", \
                               "no-jump-tables", "no-tree-switch-conversion")))
#else
#define CLIP_FN IMG_FN
#endif
#if defined(ASYNC_CLIP_LOAD) && defined(BULB_MENU)
CLIP_FN static u32 load_clip_body(cm_t *c)
#else
CLIP_FN static u32 load_clip(cm_t *c)
#endif
{
    u32 f[16];
    u8 h[64];
    zero_words(f, 16);
    zero_words((u32 *)h, 16);
    c->wav_path[11] = (char)('0' + c->type);
    FW(bind_fn, FW_BIND)(f, c->wav_path);
    if ((u32)FW(open_fn, FW_OPEN)(f, 0, 0) != FS_OPEN_OK) { c->len = 0; return ERR_NOFILE; }
    u32 wav_size=0u;
    if (FW(seek_fn, FW_SEEK)(f[2],0u,2u,&wav_size)!=1 || wav_size<44u ||
        FW(readat_fn, FW_READAT)(f,h,0,sizeof(h))!=1) {
        FW(close_fn,FW_CLOSE)(f); c->len=0; return ERR_FORMAT;
    }
    u32 dlen = rd32(h + 40);
    if (rd32(h) != 0x46464952u || rd32(h + 8) != 0x45564157u ||      /* RIFF, WAVE */
        rd32(h + 12) != 0x20746D66u || rd32(h + 36) != 0x61746164u || /* fmt , data */
        rd32(h + 20) != 0x00020001u || rd32(h + 24) != 48000u ||      /* PCM, 2 ch  */
        (rd32(h + 32) >> 16) != 16u) {
        FW(close_fn, FW_CLOSE)(f);
        c->len = 0;
        return ERR_FORMAT;
    }
    if (dlen>wav_size-44u) { FW(close_fn,FW_CLOSE)(f); c->len=0; return ERR_FORMAT; }
    if (dlen > WAV_CAP) dlen = WAV_CAP;
    dlen &= ~3u;
    if (dlen < WAV_MIN) { FW(close_fn, FW_CLOSE)(f); c->len = 0; return ERR_FORMAT; }
    /* Never allocate with a file open: z5mod docs/loader.md records that the file and
     * memory services busy at once froze an earlier loader. Close, allocate, reopen. */
    FW(close_fn, FW_CLOSE)(f);
    u8 *buf = (u8 *)FW(alloc_fn, FW_ALLOC)(dlen * 5u, 0);
    if (!buf) return ERR_MEM;
    zero_words(f, 16);
    FW(bind_fn, FW_BIND)(f, c->wav_path);
    if ((u32)FW(open_fn, FW_OPEN)(f, 0, 0) != FS_OPEN_OK) {
        FW(free_fn, FW_FREE)(buf);
        c->len = 0;
        return ERR_NOFILE;
    }
    for (u32 off = 0; off < dlen; off += CHUNK) {
        u32 n = dlen - off;
        if (n > CHUNK) n = CHUNK;
        if (FW(readat_fn, FW_READAT)(f,buf+off,44u+off,n)!=1) {
            FW(close_fn,FW_CLOSE)(f); FW(free_fn,FW_FREE)(buf); c->len=0; return ERR_FORMAT;
        }
    }
    FW(close_fn, FW_CLOSE)(f);
    /* Volume 1-5: about -12, -8, -5, -2.5 and 0 dB. */
    s32 gain = c->vol >= 5u ? 256 : c->vol == 4u ? 192 : c->vol == 3u ? 144 : c->vol == 2u ? 102 : 64;
    if (gain != 256) {
        s16 *pcm = (s16 *)buf;
        for (u32 i = 0; i < dlen / 2u; i++) pcm[i] = (s16)(((s32)pcm[i] * gain) >> 8);
    }
    zero_words((u32 *)(buf + dlen), (dlen * 4u) / 4u);
    if (audio_swap((u32)buf, dlen)) {
        FW(free_fn, FW_FREE)(buf);
        return ERR_AUDIO;
    }
    c->len = dlen;
    return 0;
}

#if defined(ASYNC_CLIP_LOAD) && defined(BULB_MENU)
CLIP_FN static u32 load_clip(cm_t *c)
{
    if (BTP(c)) {
        if (!__sync_bool_compare_and_swap(&BTP(c)->clip_busy, 0u, 1u)) return c->err;
        BTP(c)->clip_pending = 0u;
    }
    u32 rc = load_clip_body(c);
    if (BTP(c)) BTP(c)->clip_busy = 0u;
    return rc;
}
#endif

/* --- menu event handlers (event map functions; arguments unused) --------- */

/* Defaults are installed once at startup, never as a side effect of failed IO. */
IMG_FN static void cfg_defaults(cm_t *c)
{
#ifdef BULB_MENU
    if (BTP(c)) { BTP(c)->h = 0u; BTP(c)->m = 1u; BTP(c)->s = 0u; }
#endif
    c->custom_flags = CUSTOM_DEFAULT_FLAGS;
    c->custom_control = 0u;
    c->snd_mech = 0u;                          /* A55: mechanical shots stay quiet unless switched on */
    c->on = 0u; c->type = 1u; c->vol = 5u; c->grid = STYLE_STOCK; c->zebra = 0u; c->vui = 0u; c->focal_on = 0u;
    c->bat_on = 0u; c->touch_on = 0u;          /* C139: all extensions off until the user switches them on */
#ifdef BOOT_ANIM_MENU
    if (BTP(c)) BTP(c)->boot_anim_on = 1u;
#endif
#ifdef BURST_BOOT_OFF
    c->burst_mech = 0u; c->burst_sil = 0u;     /* A50: speed-up off at every power-on */
#else
    c->burst_mech = 1u; c->burst_sil = 1u;
#endif
}

IMG_FN static u32 cfg_timer_valid(u32 word)
{
    return word == 0u || ((word >> 24) == 0xB7u && ((word >> 16) & 0xFFu) <= 23u &&
        ((word >> 8) & 0xFFu) <= 59u && (word & 0xFFu) <= 59u);
}

/* Transactional read: 0 valid, 1 open failure, 2 format, 3 seek/read failure.
 * The native readat returns 1 only after the complete transfer was copied.
 * Query exact size so a failed 12-byte read cannot masquerade as legacy 8. */
IMG_FN static u32 cfg_load(cm_t *c)
{
    u32 f[16], data[5], length = 0u;
    zero_words(data, 5u);
    u32 state = 1u;
    zero_words(f, 16);
    FW(bind_fn, FW_BIND)(f, c->cfg_path);
    if ((u32)FW(open_fn, FW_OPEN)(f, 0, 0) == FS_OPEN_OK) {
        state = 3u;
        if (FW(seek_fn, FW_SEEK)(f[2], 0u, 2u, &length) == 1) {
            if (length != 8u && length != 12u && length != 16u && length != 20u) state = 2u;
            else if (FW(readat_fn, FW_READAT)(f, data, 0u, length) == 1) {
                u32 tag = data[2] & 0xFFFF0000u;
                u32 third = data[2] & 0xFF000000u;
                u32 legacy_tag = tag == 0xD2150000u || tag == 0xD2160000u;
                u32 legacy = length == 8u || (length == 12u && (legacy_tag || third == CUSTOM_CFG_OLD_TAG));
                u32 timer_ok = cfg_timer_valid(data[3]);
                u32 a19 = length == 16u && legacy_tag && timer_ok;
                u32 control_word = length == 16u ? data[3] : data[4];
                u32 control = control_word & CUSTOM_CONTROL_MASK;
                u32 current = (length == 16u || (length == 20u && timer_ok)) &&
#ifdef BOOT_ANIM_MENU
                    third == CUSTOM_CFG_TAG && (data[2] & 0x00800000u) == 0u &&
#else
                    third == CUSTOM_CFG_TAG && (data[2] & 0x00C00000u) == 0u &&
#endif
                    (control_word & ~0xF000u) == (CUSTOM_CONTROL_TAG | control) &&
                    ((control_word >> 12) & 15u) <= A43_PROFILES &&   /* A69: photo aspect */
                    CUSTOM_LOGICAL(control, 0u) <= 4u && CUSTOM_LOGICAL(control, 1u) <= 4u;
                state = data[0] == CFG_MAGIC && (legacy || a19 || current) ? 0u : 2u;
            }
        }
        FW(close_fn, FW_CLOSE)(f);
    }
    if (!state) {
        og33_swap(c, 0u);                      /* D33: what is read here is the photo set */
        cfg_defaults(c);
        u32 tag = data[2] & 0xFFFF0000u;
        if (tag == 0xD2150000u || tag == 0xD2160000u) {
            c->custom_flags = (data[2] & 15u) | (tag == 0xD2160000u ? ((data[2] >> 2) & 16u) : 0u);
#ifndef BURST_BOOT_OFF
            c->burst_mech = !(data[2] & BURST_CFG_MECH_OFF);
            c->burst_sil = !(data[2] & BURST_CFG_SIL_OFF);
#endif
        }
        if ((data[2] & 0xFF000000u) == CUSTOM_CFG_TAG ||
            (data[2] & 0xFF000000u) == CUSTOM_CFG_OLD_TAG) {
            c->custom_flags = data[2] & CUSTOM_PAGES_MASK;
#ifndef BURST_BOOT_OFF
            c->burst_mech = !(data[2] & CUSTOM_CFG_MECH_OFF);
            c->burst_sil = !(data[2] & CUSTOM_CFG_SIL_OFF);
#endif
#ifdef BOOT_ANIM_MENU
            if (BTP(c)) BTP(c)->boot_anim_on = !(data[2] & BOOT_ANIM_CFG_OFF);
#endif
        }
        if (length == 20u) c->custom_control = data[4] & CUSTOM_CONTROL_MASK;
        else if (length == 16u && (data[2] & 0xFF000000u) == CUSTOM_CFG_TAG)
            c->custom_control = data[3] & CUSTOM_CONTROL_MASK;
        else if (length == 12u && (tag == 0xD2160000u || (data[2] & 0xFF000000u) == CUSTOM_CFG_OLD_TAG))
            c->custom_control = (c->custom_flags & CUSTOM_ENABLE_MASK) ? CUSTOM_CONTROL_ON : 0u;
        c->custom_flags = CUSTOM_NORMALIZE(c->custom_flags | CUSTOM_ENABLE_MASK);
#ifdef BULB_MENU
        if (BTP(c)) {
            BTP(c)->a43_sel = length == 20u ? (data[4] >> 12) & 15u : 0u;   /* A69: photo aspect */
#ifdef B2_LVSZ
            if (BTP(c)->a43_sel) BTP(c)->a43_lv_poke = 1u;                      /* B11: apply native 4:3 after boot */
#endif
        }
#endif
#ifdef JPEG_A44
        /* FILM (A52): word 1 bit 7 marks bits 1-2 style, 3-5 strength, 6 NEF write; the shutter-sound switch
         * keeps bit 0. Files from A44-A51 (tag 0xD215) kept them in word 2 bits 8-9, 10-12 and 13. */
        if (c->dg_buf) {
            u32 g = 0u;
            if (data[1] & 0x80u)
                g = data[1] & 0x7Eu;
            else if (tag == 0xD2150000u)
                g = (((data[2] >> 8) & 3u) << 1) | (((data[2] >> 10) & 7u) << 3) | (((data[2] >> 13) & 1u) << 6);
            u32 mode = (g >> 1) & 3u;
            A44_LOG(c)[A44_MODE] = mode < 3u ? mode : 0u;
            A44_LOG(c)[A44_LEVEL] = a44_strength((g >> 3) & 7u);
#ifdef LIGHTROOM_GRAIN
            A44_LOG(c)[A47_LIGHTROOM] = (g >> 6) & 1u;
#endif
        }
        u32 on = data[1] & ((data[1] & 0x80u) ? 1u : 0xFFu), type = (data[1] >> 8) & 7u, vol = (data[1] >> 16) & 7u;
#else
        u32 on = data[1] & 0xFFu, type = (data[1] >> 8) & 7u, vol = (data[1] >> 16) & 7u;
#endif
        /* A55: word 1 bit 31 = sound for mechanical shots; bits 11-15 / 19-23 = timed-Bulb shot count / interval
         * steps (0 = 1 shot / no wait, the older meaning). Older modules read type and volume as whole bytes and
         * fall back to their defaults for those two when a series is set; nothing else changes for them. */
        c->snd_mech = data[1] >> 31;
#ifdef BULB_MENU
        if (BTP(c)) { BTP(c)->cnt_i = (data[1] >> 11) & 31u; BTP(c)->gap_i = (data[1] >> 19) & 31u; }
#endif
        if (on <= 1u) c->on = on;
        if (type >= 1u && type <= 5u) c->type = type;
        if (vol >= 1u && vol <= 5u) c->vol = vol;
        if (((data[1] >> 24) & 3u) <= STYLE_CROSS) c->grid = (data[1] >> 24) & 3u;
        c->zebra = (data[1] >> 26) & 1u;
        c->vui = (data[1] >> 27) & 1u;
        c->focal_on = !((data[1] >> 28) & 1u);
        c->bat_on = !((data[1] >> 29) & 1u);   /* group 116 */
        c->touch_on = !((data[1] >> 30) & 1u); /* group 119 */
#ifdef BULB_MENU
        if (BTP(c) && (data[3] >> 24) == 0xB7u) {
            BTP(c)->h = (data[3] >> 16) & 0xFFu; BTP(c)->m = (data[3] >> 8) & 0xFFu; BTP(c)->s = data[3] & 0xFFu;
        }
#endif
    }
#ifdef CM_EMU_CFG_OK
    /* Emulator-only test builds (A55): the card standin cannot seek, so MENU.DAT never reads; take the defaults so
     * menu values can be changed and seen. Never in a camera build. */
    if (state) { cfg_defaults(c); state = 0u; }
#endif
    __sync_synchronize();
    c->cfg_state = state;
    return state;
}

IMG_FN static u32 cfg_ready(cm_t *c);
IMG_FN static void cfg_retry(cm_t *c);

/* Install the release hook if the firmware has (re)filled the slot since. */
IMG_FN static void ensure_hook(cm_t *c)
{
    volatile u32 *slot = (volatile u32 *)SLOT_C;
    u32 cb = c->image | 1u;                    /* release_cb is the image's first function */
    u32 cur = *slot;
    if (cur != cb && cur >= CODE_LO && cur < CODE_HI) {
        c->orig = cur;
        *slot = cb;
    }
}

/* Page callback word 0, the place stock pages bind their text widgets (0x1059E0D4):
 * find the title widget, attach the text slot, show it. */
IMG_FN static u32 title_cb(u32 page, u32 a1, u32 a2, u32 a3)
{
    u32 result = FW(fn4, PAGE_CB_INIT)(page, a1, a2, a3);    /* the template's own word 0 */
    u32 w = FW(find_fn, WIDGET_FIND)(TITLE_WIDGET, *(volatile u32 *)(page + 0x0Cu));
    if (w) {
        cm_t *c = cm_get();
        FW(widget_fn, WIDGET_SLOT)(w, c ? c->title_slot : TITLE_SLOT);
        FW(widget_fn, WIDGET_SHOW)(w, 1u);
    }
    return result;
}

IMG_FN static void hub_labels(cm_t *c);
IMG_FN static void burst_label(cm_t *c);     /* burst_speed.inc */
IMG_FN static u32 og32_on(void);             /* D32: og32_tab.inc */
IMG_FN static void og33_photo_open(cm_t *c);
IMG_FN static u32 og32_boot_slot(void);
IMG_FN static u32 og32_count(u32 photo, u32 all);
IMG_FN static void og32_labels(cm_t *c);
IMG_FN static void hub_open(cm_t *c);
#ifdef B51_GROUP_MENU
IMG_FN static u32 __attribute__((noipa)) b51_portrait(u32, u32, u32, u32);
IMG_FN static u32 __attribute__((noipa)) b51_display(u32, u32, u32, u32);
IMG_FN static u32 __attribute__((noipa)) b51_film(u32, u32, u32, u32);
#endif

IMG_FN static void sub_title(cm_t *c, const u16 *hz, const char *en);
/* Only called at the point a private, dynamically labelled page is opened.
 * Change its encoding together with its text, including the shared title. */
IMG_FN __attribute__((noinline)) static void d8_page(cm_t *c,u32 hdr)
{
    if ((hdr&3u) || hdr<RAM_LO || hdr>RAM_HI-28u) return;
    const volatile u32 *h=(const volatile u32 *)hdr;
    u32 count=h[5]&0xffffu, rows=h[3];
    if (!count || count>6u || (rows&3u) || rows<RAM_LO ||
        rows>RAM_HI-count*ROW_SIZE) return;
    u32 utf=CM_HANS || CM_RUSSIAN || CM_JAPANESE;
    for (u32 i=0; i<count; i++) {
        volatile u32 *r=(volatile u32 *)(rows+i*ROW_SIZE);
        r[4]=(r[4]&~(F_UTF16|F_ASCII))|(utf?F_UTF16:F_ASCII);
    }
    if (c->title && h[2]==c->title && !(c->title&3u) &&
        c->title>=RAM_LO && c->title<=RAM_HI-8u)
        ((volatile u32 *)c->title)[1]=utf?3u:2u;
}
#include "custom_disp_runtime.inc"

IMG_FN static u32 entry_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c) return 0;
    c->oks[4] += 1u;
    ensure_hook(c);
    cfg_ready(c);
    if (!c->len) c->err = load_clip(c);        /* the start-up load may have failed */
    c->reload = 0;
    refresh_labels(c);
    hub_labels(c);
    if (c->hub_hdr) { hub_open(c); return 0; }   /* group 116: the hub */
    c->title_slot = TITLE_SLOT;
    ((volatile u32 *)PAGE0)[10] = c->own_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
    return 0;
}

IMG_FN static u32 onoff_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !cfg_ready(c)) return 0;
    c->oks[0] += 1u;
    c->stage = 1u;
    c->on = !c->on;
    set_label(c, R_ONOFF);
    c->stage = 2u;
    save_cfg(c);
    c->stage = 3u;
#ifdef CM_REFRESH_FN
    FW(refresh_fn, REFRESH)(REFRESH_ARG, 3u, 7u);       /* redraw the rows */
#else
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);             /* rebuild the rows (labels are cached) */
#endif
    return 0;
}

IMG_FN static u32 mech_ok(u32 a0, u32 a1, u32 a2, u32 a3)      /* A55: sound for mechanical-shutter shots */
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !cfg_ready(c)) return 0;
    c->snd_mech = !c->snd_mech;
    set_label(c, R_MECH);
    save_cfg(c);
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);             /* rebuild the rows (labels are cached) */
    return 0;
}

IMG_FN static u32 type_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !cfg_ready(c)) return 0;
    c->oks[1] += 1u;
    c->type = c->type >= 5u ? 1u : c->type + 1u;
    c->err = load_clip(c);
    c->reload = 0;
    set_label(c, R_TYPE);
    set_label(c, R_RELOAD);
    save_cfg(c);
#ifdef CM_REFRESH_FN
    FW(refresh_fn, REFRESH)(REFRESH_ARG, 3u, 7u);       /* redraw the rows */
#else
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);             /* rebuild the rows (labels are cached) */
#endif
    return 0;
}

IMG_FN static u32 vol_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !cfg_ready(c)) return 0;
    c->oks[2] += 1u;
    c->vol = c->vol >= 5u ? 1u : c->vol + 1u;
    c->err = load_clip(c);
    set_label(c, R_VOL);
    set_label(c, R_TYPE);
    save_cfg(c);
#ifdef CM_REFRESH_FN
    FW(refresh_fn, REFRESH)(REFRESH_ARG, 3u, 7u);       /* redraw the rows */
#else
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);             /* rebuild the rows (labels are cached) */
#endif
    return 0;
}

IMG_FN static u32 reload_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c) return 0;
    c->oks[3] += 1u;
    c->err = load_clip(c);
    c->reload = c->err ? 2u : 1u;
    set_label(c, R_TYPE);
    set_label(c, R_RELOAD);
#ifdef CM_REFRESH_FN
    FW(refresh_fn, REFRESH)(REFRESH_ARG, 3u, 7u);       /* redraw the rows */
#else
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);             /* rebuild the rows (labels are cached) */
#endif
    return 0;
}

/* Publish the zebra switch and the grid template the firmware hooks read. */
IMG_FN static void fx_apply(cm_t *c)
{
    volatile u32 *grid = (volatile u32 *)GRID_WORD;
    *(volatile u32 *)ZEBRA_WORD = c->fx && c->zebra ? ZEBRA_ON : 0u;
    grid[0] = 0u;                              /* invalid while the table changes */
    if (c->fx && c->grid != STYLE_STOCK && c->grid_tab) {
        u16 lines = c->grid == STYLE_3X3 ? 2u : 1u;
        for (u32 m = 0; m < GRID_MODES; m++) {
            u8 *r = (u8 *)c->grid_tab + m * GRID_REC;
            *(u16 *)(r + GRID_COUNT_X) = lines;
            *(u16 *)(r + GRID_COUNT_Y) = lines;
        }
        grid[1] = ~c->grid_tab;
        grid[0] = c->grid_tab;
    } else {
        grid[1] = 0u;
    }
}

/* Group 116: a sub view's title in the shared slot: the row text up to its colon. */
IMG_FN static void sub_title(cm_t *c, const u16 *hz, const char *en)
{
    u32 n = 0;
    if (c->hans) {
        u16 b[12];
        while (n < L_HZ && hz[n] && hz[n] != 0xFF1Au && hz[n] != ':') { b[n] = hz[n]; n++; }
        b[n] = 0;
        d7_menu_set(b, SLOT_TITLE_V, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[24];
        while (n < L_EN && en[n] && en[n] != ':') { b[n] = en[n]; n++; }
        b[n] = 0;
        d2_ascii_set(b, SLOT_TITLE_V, 0u);
    }
}

IMG_FN static void hub_open(cm_t *c)
{
    if (!c->hub_hdr) return;
    if (og32_on()) { og33_photo_open(c); return; }     /* D33: the photo extras page */
    c->title_slot = TITLE_SLOT;                /* "扩展功能", as the SETUP row */
    ((volatile u32 *)PAGE0)[10] = c->hub_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
}

/* SETUP row text: "photo zebra: on/off". */
IMG_FN static void zebra_label(cm_t *c)
{
    u32 n = 0, i;
    if (c->hans) {
        u16 b[12];
        const u16 *v = c->zebra ? c->hz_on : c->hz_off;
        for (i = 0; i < L_HZ && c->hz_zebra[i]; i++) b[n++] = c->hz_zebra[i];
        for (i = 0; i < 2 && v[i]; i++) b[n++] = v[i];
        b[n] = 0;
        d7_menu_set(b, SLOT_Z_ENTRY, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[28];
        const char *v = c->zebra ? c->en_on : c->en_off;
        for (i = 0; i < L_EN && c->en_zebra[i]; i++) b[n++] = c->en_zebra[i];
        for (i = 0; i < 4 && v[i]; i++) b[n++] = v[i];
        b[n] = 0;
        d2_ascii_set(b, SLOT_Z_ENTRY, 0u);
    }
}

IMG_FN static u32 zebra_entry_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !c->zebra_hdr) return 0;
    sub_title(c, c->hz_zebra, c->en_zebra);    /* group 116 */
    c->title_slot = SLOT_TITLE_Z;
    d8_page(c,c->zebra_hdr);
    ((volatile u32 *)PAGE0)[10] = c->zebra_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
    return 0;
}

IMG_FN static u32 zebra_set(u32 on)
{
    cm_t *c = cm_get();
    if (c && cfg_ready(c)) {
        c->zebra = on;
        fx_apply(c);
        zebra_label(c);
        save_cfg(c);
#ifdef B51_GROUP_MENU
        return b51_display(0u, 0u, 0u, 0u);
#else
        hub_open(c);                           /* group 116: back to the hub */
#endif
    }
    return 0;
}

IMG_FN static u32 zebra_on_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    (void)a0; (void)a1; (void)a2; (void)a3;
    return zebra_set(1u);
}

IMG_FN static u32 zebra_off_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    (void)a0; (void)a1; (void)a2; (void)a3;
    return zebra_set(0u);
}

/* SETUP row text: "portrait display: on/off". */
IMG_FN static void vui_label(cm_t *c)
{
    u32 n = 0, i;
    if (c->hans) {
        u16 b[12];
        const u16 *v = c->vui ? c->hz_on : c->hz_off;
        for (i = 0; i < L_HZ && c->hz_vui[i]; i++) b[n++] = c->hz_vui[i];
        for (i = 0; i < 2 && v[i]; i++) b[n++] = v[i];
        b[n] = 0;
        d7_menu_set(b, SLOT_V_ENTRY, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[28];
        const char *v = c->vui ? c->en_on : c->en_off;
        for (i = 0; i < L_EN && c->en_vui[i]; i++) b[n++] = c->en_vui[i];
        for (i = 0; i < 4 && v[i]; i++) b[n++] = v[i];
        b[n] = 0;
        d2_ascii_set(b, SLOT_V_ENTRY, 0u);
    }
}

IMG_FN static u32 vui_entry_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !c->vui_hdr) return 0;
    sub_title(c, c->hz_vui, c->en_vui);        /* group 116 */
    c->title_slot = SLOT_TITLE_V;
    d8_page(c,c->vui_hdr);
    ((volatile u32 *)PAGE0)[10] = c->vui_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
    return 0;
}

IMG_FN static u32 vui_set(u32 on)
{
    cm_t *c = cm_get();
    if (c && cfg_ready(c)) {
        c->vui = on;
        vui_label(c);
        save_cfg(c);
#ifdef B51_GROUP_MENU
        return b51_portrait(0u, 0u, 0u, 0u);
#else
        hub_open(c);                           /* group 116 */
#endif
    }
    return 0;
}

IMG_FN static u32 vui_on_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    (void)a0; (void)a1; (void)a2; (void)a3;
    return vui_set(1u);
}

IMG_FN static u32 vui_off_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    (void)a0; (void)a1; (void)a2; (void)a3;
    return vui_set(0u);
}

/* Group 104: SETUP row text "focal length: on/off" and its page, like the portrait switch. */
IMG_FN static void focal_label(cm_t *c)
{
    u32 n = 0, i;
    if (c->hans) {
        u16 b[12];
        const u16 *v = c->focal_on ? c->hz_on : c->hz_off;
        for (i = 0; i < L_HZ && c->hz_fl[i]; i++) b[n++] = c->hz_fl[i];
        for (i = 0; i < 2 && v[i]; i++) b[n++] = v[i];
        b[n] = 0;
        d7_menu_set(b, SLOT_F_ENTRY, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[28];
        const char *v = c->focal_on ? c->en_on : c->en_off;
        for (i = 0; i < L_EN && c->en_fl[i]; i++) b[n++] = c->en_fl[i];
        for (i = 0; i < 4 && v[i]; i++) b[n++] = v[i];
        b[n] = 0;
        d2_ascii_set(b, SLOT_F_ENTRY, 0u);
    }
}

IMG_FN static u32 focal_entry_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !c->focal_hdr) return 0;
    sub_title(c, c->hz_fl, c->en_fl);          /* group 116 */
    c->title_slot = SLOT_TITLE_F;
    d8_page(c,c->focal_hdr);
    ((volatile u32 *)PAGE0)[10] = c->focal_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
    return 0;
}

IMG_FN static u32 focal_set(u32 on)
{
    cm_t *c = cm_get();
    if (c && cfg_ready(c)) {
        c->focal_on = on;
        focal_label(c);
        save_cfg(c);
#ifdef B51_GROUP_MENU
        return b51_display(0u, 0u, 0u, 0u);
#else
        hub_open(c);                           /* group 116 */
#endif
    }
    return 0;
}

IMG_FN static u32 focal_on_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    (void)a0; (void)a1; (void)a2; (void)a3;
    return focal_set(1u);
}

IMG_FN static u32 focal_off_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    (void)a0; (void)a1; (void)a2; (void)a3;
    return focal_set(0u);
}

/* Group 116: labels built from character constants (string literals are not in the copied image). */
IMG_FN static void hz_put(u16 *b, u32 *n, u32 ch) { b[(*n)++] = (u16)ch; }
IMG_FN static void en_put(char *b, u32 *n, u32 ch) { b[(*n)++] = (char)ch; }
/* Up to four ASCII characters packed little-endian in an immediate (no .rodata in hook-image code). */
IMG_FN static void en_w(char *b, u32 *n, u32 w) { while (w & 255u) { b[(*n)++] = (char)w; w >>= 8; } }

/* A55: shutter-sound page rows "电子快门：开/关" (mech = 0, slot 246) and "机械快门：开/关" (mech = 1, slot 264);
 * " !" while MENU.DAT is unread (changes blocked). The page title stays "快门声音". */
IMG_FN static void snd_switch_label(cm_t *c, u32 mech)
{
    u32 n = 0, on = mech ? c->snd_mech : c->on, slot = mech ? SLOT_SND_MECH : ROW_FIRST_SLOT + R_ONOFF;
    if (c->hans) {
        u16 b[12];
        if (mech) { hz_put(b, &n, 0x673Au); hz_put(b, &n, 0x68B0u); }
        else { hz_put(b, &n, 0x7535u); hz_put(b, &n, 0x5B50u); }
        hz_put(b, &n, 0x5FEBu); hz_put(b, &n, 0x95E8u); hz_put(b, &n, 0xFF1Au); hz_put(b, &n, on ? 0x5F00u : 0x5173u);
        if (c->cfg_state) { hz_put(b, &n, ' '); hz_put(b, &n, '!'); }
        b[n] = 0;
        d7_menu_set(b, slot, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[24];
        if (mech) { en_w(b, &n, 0x6863654Du); en_w(b, &n, 0x63696E61u); en_w(b, &n, 0x00006C61u); }   /* Mechanical */
        else { en_w(b, &n, 0x63656C45u); en_w(b, &n, 0x6E6F7274u); en_w(b, &n, 0x00006369u); }       /* Electronic */
        en_w(b, &n, 0x0000203Au);
        if (on) en_w(b, &n, 0x00006E4Fu); else en_w(b, &n, 0x0066664Fu);
        if (c->cfg_state) en_w(b, &n, 0x00002120u);
        b[n] = 0;
        d2_ascii_set(b, slot, 0u);
    }
}

IMG_FN static void bat_label(cm_t *c)          /* "电量显示：开/关" */
{
    u32 n = 0;
    if (c->hans) {
        u16 b[12];
        hz_put(b, &n, 0x7535u); hz_put(b, &n, 0x91CFu); hz_put(b, &n, 0x663Eu); hz_put(b, &n, 0x793Au);
        hz_put(b, &n, 0xFF1Au); hz_put(b, &n, c->bat_on ? 0x5F00u : 0x5173u);
        b[n] = 0;
        d7_menu_set(b, SLOT_B_ENTRY, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[20];
        en_put(b, &n, 'B'); en_put(b, &n, 'a'); en_put(b, &n, 't'); en_put(b, &n, 't'); en_put(b, &n, 'e');
        en_put(b, &n, 'r'); en_put(b, &n, 'y'); en_put(b, &n, ' '); en_put(b, &n, '%'); en_put(b, &n, ':');
        en_put(b, &n, ' ');
        if (c->bat_on) { en_put(b, &n, 'O'); en_put(b, &n, 'n'); }
        else { en_put(b, &n, 'O'); en_put(b, &n, 'f'); en_put(b, &n, 'f'); }
        b[n] = 0;
        d2_ascii_set(b, SLOT_B_ENTRY, 0u);
    }
}

IMG_FN static void sound_label(cm_t *c)        /* hub row: the shutter-sound row's text up to its colon */
{
    u32 n = 0;
    if (c->hans) {
        u16 b[12];
        while (n < L_HZ && c->hz[R_ONOFF][n] && c->hz[R_ONOFF][n] != 0xFF1Au) { b[n] = c->hz[R_ONOFF][n]; n++; }
        b[n] = 0;
        d7_menu_set(b, SLOT_SOUND, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[24];
        while (n < L_EN && c->en[R_ONOFF][n] && c->en[R_ONOFF][n] != ':') { b[n] = c->en[R_ONOFF][n]; n++; }
        b[n] = 0;
        d2_ascii_set(b, SLOT_SOUND, 0u);
    }
}

#ifdef VUI_DIAG_FOCUS
IMG_FN static void save_label(cm_t *c)         /* "保存测试记录" [：已存 NN / ：已满 / ：失败] */
{
    u32 n = 0, ix = c->dg_ix, t = 0;
    if (ix >= 1u && ix <= DG_FILES) while (ix >= 10u) { ix -= 10u; t++; }
    if (CM_HANS) {
        u16 b[16];
        hz_put(b, &n, 0x4FDDu); hz_put(b, &n, 0x5B58u); hz_put(b, &n, 0x6D4Bu); hz_put(b, &n, 0x8BD5u);
        hz_put(b, &n, 0x8BB0u); hz_put(b, &n, 0x5F55u);
        if (c->dg_ix) hz_put(b, &n, 0xFF1Au);
        if (c->dg_ix >= 1u && c->dg_ix <= DG_FILES) {
            hz_put(b, &n, 0x5DF2u); hz_put(b, &n, 0x5B58u); hz_put(b, &n, ' ');
            hz_put(b, &n, '0' + t); hz_put(b, &n, '0' + ix);
        } else if (c->dg_ix == 0x80u) { hz_put(b, &n, 0x5DF2u); hz_put(b, &n, 0x5B58u); }
        else if (c->dg_ix == 0xFFu) { hz_put(b, &n, 0x5DF2u); hz_put(b, &n, 0x6EE1u); }
        else if (c->dg_ix == 0xFEu) { hz_put(b, &n, 0x5931u); hz_put(b, &n, 0x8D25u); }
        b[n] = 0;
        d7_menu_set(b, SLOT_SAVE, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[28];
        en_put(b, &n, 'S'); en_put(b, &n, 'a'); en_put(b, &n, 'v'); en_put(b, &n, 'e'); en_put(b, &n, ' ');
        en_put(b, &n, 'l'); en_put(b, &n, 'o'); en_put(b, &n, 'g');
        if (c->dg_ix) { en_put(b, &n, ':'); en_put(b, &n, ' '); }
        if (c->dg_ix >= 1u && c->dg_ix <= DG_FILES) { en_put(b, &n, '0' + t); en_put(b, &n, '0' + ix); }
        else if (c->dg_ix == 0x80u) { en_put(b, &n, 'O'); en_put(b, &n, 'K'); }
        else if (c->dg_ix == 0xFFu) { en_put(b, &n, 'f'); en_put(b, &n, 'u'); en_put(b, &n, 'l'); en_put(b, &n, 'l'); }
        else if (c->dg_ix == 0xFEu) { en_put(b, &n, 'f'); en_put(b, &n, 'a'); en_put(b, &n, 'i'); en_put(b, &n, 'l'); }
        b[n] = 0;
        d2_ascii_set(b, SLOT_SAVE, 0u);
    }
}

/* Group 117: "A:\Z5LOG\DIAGnn.BIN" (folder 0) or "A:\SHUTTER\DIAGnn.BIN" (folder 1); i = 0 gives DIAG.BIN.
   Characters one by one: string literals are not in the copied image. */
IMG_FN static void dg_name(char *p, u32 shutter, u32 i)
{
    u32 n = 0, t = 0;
    p[n++] = 'A'; p[n++] = ':'; p[n++] = '\\';
    if (shutter) { p[n++] = 'S'; p[n++] = 'H'; p[n++] = 'U'; p[n++] = 'T'; p[n++] = 'T'; p[n++] = 'E'; p[n++] = 'R'; }
    else { p[n++] = 'Z'; p[n++] = '5'; p[n++] = 'L'; p[n++] = 'O'; p[n++] = 'G'; }
    p[n++] = '\\'; p[n++] = 'D'; p[n++] = 'I'; p[n++] = 'A'; p[n++] = 'G';
    if (i) {
        while (i >= 10u) { i -= 10u; t++; }
        p[n++] = (char)('0' + t); p[n++] = (char)('0' + i);
    }
    p[n++] = '.'; p[n++] = 'B'; p[n++] = 'I'; p[n++] = 'N'; p[n] = 0;
}

/* Group 116/117: the record goes to the first DIAGnn.BIN that does not hold one yet: A:\Z5LOG first, then
   A:\SHUTTER (group 116 cards); a folder whose DIAG01.BIN is missing is skipped. Without numbered files, the old
   A:\SHUTTER\DIAG.BIN. */
#if defined(VUI_DIAG_AUTOWRITE) || defined(VUI_DIAG_RAMDUMP) || defined(AF_RAMDUMP) || defined(B6_LVSNAP)
#error Incompatible C69 diagnostic layout or bypass
#endif
IMG_FN static void diag_save(cm_t *c);

#if defined(BULB_TIMER_MS) && !defined(BULB_MENU)
IMG_FN static void bulb_arm(cm_t *c);          /* A12, burst_speed.inc */
#endif
#ifdef B5_RAMDUMP
IMG_FN static void b5_request(cm_t *c);        /* B5 readout, b5_ramdump.inc */
#endif
IMG_FN static u32 og33_root_ok(u32 a, u32 b, u32 d, u32 e);
IMG_FN static u32 save_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c) return 0;
    diag_save(c);
#ifdef B5_RAMDUMP
    if (c->dg_res == 0u) b5_request(c);       /* B5: the module task writes the RAM image next */
#endif
#if defined(BULB_TIMER_MS) && !defined(BULB_MENU)
    bulb_arm(c);                               /* A12: in Bulb, arm the timed remote Bulb */
#endif
    save_label(c);
#if defined(JPEG_A44) && defined(SETUP_SAVE_REOPEN)
    if (og32_on()) og33_root_ok(0u, 0u, 0u, 0u);        /* D39 */
    else FW(page_fn, OPEN_PAGE)(2u, 0x1CBu); /* Rebuild the cached rows of the stock SETUP page. */
#elif defined(JPEG_A44)
    FW(refresh_fn, REFRESH)(REFRESH_ARG, 3u, 7u);
#else
    hub_open(c);
#endif
    return 0;
}
#endif

IMG_FN static u32 bat_entry_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !c->bat_hdr) return 0;
    if (c->hans) {
        u16 b[6];
        u32 n = 0;
        hz_put(b, &n, 0x7535u); hz_put(b, &n, 0x91CFu); hz_put(b, &n, 0x663Eu); hz_put(b, &n, 0x793Au);
        b[n] = 0;
        d7_menu_set(b, SLOT_TITLE_V, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[12];
        u32 n = 0;
        en_put(b, &n, 'B'); en_put(b, &n, 'a'); en_put(b, &n, 't'); en_put(b, &n, 't'); en_put(b, &n, 'e');
        en_put(b, &n, 'r'); en_put(b, &n, 'y'); en_put(b, &n, ' '); en_put(b, &n, '%');
        b[n] = 0;
        d2_ascii_set(b, SLOT_TITLE_V, 0u);
    }
    c->title_slot = SLOT_TITLE_V;
    d8_page(c,c->bat_hdr);
    ((volatile u32 *)PAGE0)[10] = c->bat_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
    return 0;
}

IMG_FN static u32 bat_set(u32 on)
{
    cm_t *c = cm_get();
    if (c && cfg_ready(c)) {
        c->bat_on = on;
        c->vui_bat_k = 0u;                     /* the stock icon comes back on its next redraw */
        bat_label(c);
        save_cfg(c);
#ifdef B51_GROUP_MENU
        return b51_display(0u, 0u, 0u, 0u);
#else
        hub_open(c);
#endif
    }
    return 0;
}

IMG_FN static u32 bat_on_ok(u32 a0, u32 a1, u32 a2, u32 a3) { (void)a0; (void)a1; (void)a2; (void)a3; return bat_set(1u); }
IMG_FN static u32 bat_off_ok(u32 a0, u32 a1, u32 a2, u32 a3) { (void)a0; (void)a1; (void)a2; (void)a3; return bat_set(0u); }

/* Group 119: "竖拍触控：开/关". */
IMG_FN static void touch_label(cm_t *c)
{
    u32 n = 0;
    if (c->hans) {
        u16 b[10];
        hz_put(b, &n, 0x7ad6u); hz_put(b, &n, 0x62cdu); hz_put(b, &n, 0x89e6u); hz_put(b, &n, 0x63a7u);
        hz_put(b, &n, 0xFF1Au); hz_put(b, &n, c->touch_on ? 0x5F00u : 0x5173u);
        b[n] = 0;
        d7_menu_set(b, SLOT_T_ENTRY, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[24];
        en_put(b, &n, 'P'); en_put(b, &n, 'o'); en_put(b, &n, 'r'); en_put(b, &n, 't'); en_put(b, &n, 'r');
        en_put(b, &n, 'a'); en_put(b, &n, 'i'); en_put(b, &n, 't'); en_put(b, &n, ' '); en_put(b, &n, 't');
        en_put(b, &n, 'o'); en_put(b, &n, 'u'); en_put(b, &n, 'c'); en_put(b, &n, 'h'); en_put(b, &n, ':');
        en_put(b, &n, ' ');
        if (c->touch_on) { en_put(b, &n, 'O'); en_put(b, &n, 'n'); }
        else { en_put(b, &n, 'O'); en_put(b, &n, 'f'); en_put(b, &n, 'f'); }
        b[n] = 0;
        d2_ascii_set(b, SLOT_T_ENTRY, 0u);
    }
}

IMG_FN static u32 touch_entry_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !c->touch_hdr) return 0;
    if (c->hans) {
        u16 b[6];
        u32 n = 0;
        hz_put(b, &n, 0x7ad6u); hz_put(b, &n, 0x62cdu); hz_put(b, &n, 0x89e6u); hz_put(b, &n, 0x63a7u);
        b[n] = 0;
        d7_menu_set(b, SLOT_TITLE_V, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[16];
        u32 n = 0;
        en_put(b, &n, 'P'); en_put(b, &n, 'o'); en_put(b, &n, 'r'); en_put(b, &n, 't'); en_put(b, &n, 'r');
        en_put(b, &n, 'a'); en_put(b, &n, 'i'); en_put(b, &n, 't'); en_put(b, &n, ' '); en_put(b, &n, 't');
        en_put(b, &n, 'o'); en_put(b, &n, 'u'); en_put(b, &n, 'c'); en_put(b, &n, 'h');
        b[n] = 0;
        d2_ascii_set(b, SLOT_TITLE_V, 0u);
    }
    c->title_slot = SLOT_TITLE_V;
    d8_page(c,c->touch_hdr);
    ((volatile u32 *)PAGE0)[10] = c->touch_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
    return 0;
}

IMG_FN static u32 touch_set(u32 on)
{
    cm_t *c = cm_get();
    if (c && cfg_ready(c)) {
        c->touch_on = on;
        touch_label(c);
        save_cfg(c);
#ifdef B51_GROUP_MENU
        return b51_portrait(0u, 0u, 0u, 0u);
#else
        hub_open(c);
#endif
    }
    return 0;
}

IMG_FN static u32 touch_on_ok(u32 a0, u32 a1, u32 a2, u32 a3) { (void)a0; (void)a1; (void)a2; (void)a3; return touch_set(1u); }
IMG_FN static u32 touch_off_ok(u32 a0, u32 a1, u32 a2, u32 a3) { (void)a0; (void)a1; (void)a2; (void)a3; return touch_set(0u); }

IMG_FN static u32 sound_entry_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c) return 0;
    refresh_labels(c); /* restore shared row slots after the custom DISP view */
    sub_title(c, c->hz[R_ONOFF], c->en[R_ONOFF]);
    c->title_slot = SLOT_TITLE_V;
    ((volatile u32 *)PAGE0)[10] = c->own_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
    return 0;
}

/* Group 116: every hub label, and the hub rows' label kind for the current language. */
#ifdef FONT_EXT
#include "font_ext.inc"
#endif
#ifdef JPEG_A44
#include "a44_menu.inc"
#endif
#ifdef B51_GROUP_MENU
#include "b51_menu.inc"
#ifdef IMAGE_FX_MENU
#include "gfx_menu.inc"
#endif
#endif
#ifdef BOOT_ANIM_MENU
IMG_FN static void boot_anim_label(cm_t *c)
{
    u32 on = BTP(c) ? BTP(c)->boot_anim_on : 1u;
    if (BTP(c) && BTP(c)->boot_anim_row) {
        volatile u32 *r = (volatile u32 *)BTP(c)->boot_anim_row;
        r[4] = (r[4] & ~(F_ASCII | F_UTF16)) | ((c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII);
    }
    u32 n = 0;
    if (c->hans) {
        u16 b[10];
        hz_put(b, &n, 0x5F00u); hz_put(b, &n, 0x673Au); hz_put(b, &n, 0x52A8u); hz_put(b, &n, 0x753Bu);
        hz_put(b, &n, 0xFF1Au); hz_put(b, &n, on ? 0x5F00u : 0x5173u);
        b[n] = 0;
        d7_menu_set(b, og32_boot_slot(), HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[20];
        en_put(b, &n, 'B'); en_put(b, &n, 'o'); en_put(b, &n, 'o'); en_put(b, &n, 't');
        en_put(b, &n, ' '); en_put(b, &n, 'a'); en_put(b, &n, 'n'); en_put(b, &n, 'i'); en_put(b, &n, 'm');
        en_put(b, &n, ':'); en_put(b, &n, ' ');
        if (on) { en_put(b, &n, 'O'); en_put(b, &n, 'n'); }
        else { en_put(b, &n, 'O'); en_put(b, &n, 'f'); en_put(b, &n, 'f'); }
        b[n] = 0;
        d2_ascii_set(b, og32_boot_slot(), 0u);
    }
}

IMG_FN static u32 boot_anim_toggle_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (c && BTP(c) && cfg_ready(c)) {
        BTP(c)->boot_anim_on = !BTP(c)->boot_anim_on;
        boot_anim_label(c);
        save_cfg(c);
        ((void (*)(u32, u32, u32))(REFRESH | 1u))(REFRESH_ARG, 3u, 7u);
    }
    return 0;
}
#endif
IMG_FN static void hub_labels(cm_t *c)
{
    u32 k, kind = (c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII;
    for (k = 0; c->hub_rows && k < c->hub_n; k++) {
        volatile u32 *r = (volatile u32 *)(c->hub_rows + k * ROW_SIZE);
        r[4] = (r[4] & ~(F_ASCII | F_UTF16)) | kind;
    }
    sound_label(c);
    if (c->zebra_hdr) zebra_label(c);
    if (c->vui_hdr) vui_label(c);
    if (c->focal_hdr) focal_label(c);
    if (c->bat_hdr) bat_label(c);
    if (c->custom_hdr) custom_label(c);
    if (c->touch_hdr) touch_label(c);          /* group 119 */
#ifdef JPEG_A44
    a44_label(c);
#endif
#ifdef B51_GROUP_MENU
    b51_labels(c);
#endif
    if (c->burst_row) burst_label(c);          /* burst speed-up setup row */
#ifdef BOOT_ANIM_MENU
    if (BTP(c) && BTP(c)->boot_anim_row) boot_anim_label(c);
#endif
#ifdef VUI_DIAG_FOCUS
    save_label(c);
#endif
}

#ifdef ASPECT43_FX
#include "aspect43_fx_tables.inc"
#include "aspect_a82.inc"           /* A82: stock-plane tables, parameter blocks, Adobe crop texts */
#define A43_PTRS      0xC18C7554u
#define A43_LOG_OFF   0x36A00u
#define A43_COPY_OFF  0x36A40u
#define A43_COPY_BYTES 0x880u /* A68: groups, firmware log from +224; A81: parameter block +0x200, table sets for
                                * 4:3 at +0x280 and 2.33:1 at +0x380 (the active groups are copied from them);
                                * A82: parameter blocks at +0x460 / +0x4C0, Adobe crop texts at +0x520 / +0x6C0 */
#define A43_PRM43     0x460u
#define A43_PRM233    0x4C0u
#define A43_XMP43     0x520u
#define A43_XMP233    0x6C0u
#define A43_STASH43   0x280u
#define A43_STASH233  0x380u
#include "aspect_menu.inc"     /* A69: image code (a43_apply, a43_watch, the "照片画幅" page) */
#ifdef A83_TRACE
#include "a83_trace.inc"       /* A83 readout: firmware trace kinds 19-21 -> DIAG 0x38000 */
#endif
#ifdef A84_FW
#include "aspect_fw.inc"       /* A84m: the photo-aspect hook logic (firmware keeps stubs), kinds 19-23 */
#endif
#ifdef B1_LVWIN
#include "b1_lvwin.inc"       /* B1 readout: stock live-view window / fit rectangles -> DIAG 0x39840 */
#endif
#ifdef B5_RAMDUMP
#include "b5_ramdump.inc"     /* B5 readout: 16 MiB RAM image to A:\Z5LOG\RAMDn.BIN after each saved record */
#endif
#endif
#ifdef B21_PROBE
#include "b21_probe.inc"      /* B21 readout: CPU / cache / timer / FPU ID and micro-benchmarks -> DIAG 0x37D40 */
#endif
#include "dxoff139.inc"     /* C139: no 4K DX; firmware kinds 60-71 return at once */
#ifdef PXS_CAPTURE
#include "pxs_capture.inc"  /* C60: X5 real Pixel Shift capture + menu */
#endif
#ifdef LIVE_PHOTO
#include "livephoto.inc"    /* S1: Smartphone-style Live Photo */
#endif
#include "diag140.inc"
#include "og2k_menu.inc"     /* O2/O3: frame-size row handlers (image) */
#include "burst_speed.inc"  /* image code: must stay before Z5_IMAGE_END */
#ifdef IMENU_EXT
#include "imenu_cells_ids.h"
#endif
#include "vui_card.inc"   /* research/vertical-ui/vui_card.inc in the development tree */

/* GUI-only recovery, after the retained image and menu state exist. No new
 * task writes live settings while the GUI is editing them. */
/* C140: no MENU.DAT (fresh card): create it with every extension off. Mode 0x101 never truncates; nothing is written
 * unless the file is empty. Only after a key press in our menus. */
IMG_FN __attribute__((noinline)) static void cfg_create(cm_t *c)
{
    u32 f[16], data[2], length = ~0u, position = ~0u, out = 0u;
    zero_words(f, 16);
    FW(bind_fn, FW_BIND)(f, c->cfg_path);
    if ((u32)FW(open_fn, FW_OPEN)(f, B51_OPEN_NEW, 0u) != FS_OPEN_OK) return;
    data[0] = CFG_MAGIC;
    data[1] = 0x70050100u;                     /* type 1, volume 5; bits 28-30: focal length, battery, touch off */
    if (FW(seek_fn, FW_SEEK)(f[2], 0u, 2u, &length) == 1 && length == 0u &&
        FW(seek_fn, FW_SEEK)(f[2], 0u, 0u, &position) == 1 && position == 0u)
        FW(write_fn, FW_WRITE)(f[2], data, sizeof(data), &out);
    FW(close_fn, FW_CLOSE)(f);
}

IMG_FN static u32 cfg_ready2(cm_t *c, u32 create)
{
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (s && s->cfg_busy) return 0u;
    if (!c->cfg_state) return 1u;
    if (s && !__sync_bool_compare_and_swap(&s->cfg_busy, 0u, 1u)) return 0u;
    u32 state = cfg_load(c);
    if (create && (state == 1u || state == 2u)) { cfg_create(c); state = cfg_load(c); }
    if (!state) {
        c->err = load_clip(c);
        c->reload = 0u;
        if (c->fx) fx_apply(c);
        custom_apply(c);
        refresh_labels(c);
        hub_labels(c);
    }
    if (s) {
        s->cfg_ms = *(volatile u32 *)CM_MS_CLOCK;
        __sync_synchronize();
        s->cfg_busy = 0u;
    }
    return !state;
}

IMG_FN static u32 cfg_ready(cm_t *c) { return cfg_ready2(c, 1u); }

IMG_FN static void cfg_retry(cm_t *c)
{
    if (!c->cfg_state || c->phase != PH_DONE || !c->custom_state) return;
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    u32 now = *(volatile u32 *)CM_MS_CLOCK;
    if (s->cfg_busy || now - s->cfg_ms < 500u) return;
    s->cfg_ms = now;
    cfg_ready2(c, 0u);
}

/* Grid rows: choose the style, then let the stock "On" handler turn the grid on. */
IMG_FN static u32 grid_pick(u32 style, u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    if (c && cfg_ready(c)) {
        c->grid = style;
        fx_apply(c);
        save_cfg(c);
    }
    return FW(fn4, GRID_ON_FN)(a0, a1, a2, a3);
}

IMG_FN static u32 grid_on_ok(u32 a0, u32 a1, u32 a2, u32 a3) { return grid_pick(STYLE_STOCK, a0, a1, a2, a3); }
IMG_FN static u32 grid_3x3_ok(u32 a0, u32 a1, u32 a2, u32 a3) { return grid_pick(STYLE_3X3, a0, a1, a2, a3); }
IMG_FN static u32 grid_crs_ok(u32 a0, u32 a1, u32 a2, u32 a3) { return grid_pick(STYLE_CROSS, a0, a1, a2, a3); }

/* Never route into native redraw/refresh or child pages from language commit.
 * Only our published rows and guarded render-time cache flag are touched.
 * The old four appended descriptors are validated in full before any write. */
IMG_FN static u32 d7_owned_row(volatile u32 *row,u32 slot,u32 id,u32 template_flags)
{
    return row[0]==slot && row[6]==id &&
           (row[4]&~(F_ASCII|F_UTF16))==template_flags;
}
IMG_FN static void d7_owned_row_kind(volatile u32 *row,u32 kind)
{
    row[4]=(row[4]&~(F_ASCII|F_UTF16))|kind;
}
#if defined(BULB_MENU) && defined(LIVE_PHOTO) && defined(PXS_CAPTURE)
IMG_FN static u32 og33_photo_rows(u32 v);
IMG_FN static void d7_photo_parent_locale(cm_t *c,u32 kind)
{
    const volatile u32 *h=(const volatile u32 *)PHOTO_HDR;
    u32 rows=og33_photo_rows(h[3]), maps=h[4], all=og32_count(1u,h[5]), n=all&0xffffu;
    bt_t *t=BTP(c);
    if ((all&0xffff0000u)!=(PHOTO_COUNT&0xffff0000u) ||
        n < PHOTO_STOCK+3u || n > PHOTO_STOCK+4u ||
        (rows&3u) || rows < RAM_LO || rows > RAM_HI-n*ROW_SIZE ||
        (maps&3u) || maps < RAM_LO || maps > RAM_HI-n*4u ||
        ((u32)t&3u) || (u32)t<RAM_LO || (u32)t>RAM_HI-sizeof(*t) ||
        t->install!=1u) return;
    volatile u32 *b=(volatile u32 *)(rows+PHOTO_STOCK*ROW_SIZE);
    volatile u32 *l=(volatile u32 *)(rows+(n-2u)*ROW_SIZE);
    volatile u32 *p=(volatile u32 *)(rows+(n-1u)*ROW_SIZE);
    /* The four rows have separate owners. Never let an unavailable sibling
     * suppress a valid caption. Preserve unrelated live descriptor bits. */
    if (t->entry_row==(u32)b && t->hdr &&
        d7_owned_row(b,BT_SLOT_ENTRY,BT_ID_ENTRY,ENTRY_FLAGS)) {
        bt_entry_caption(c);
        d7_owned_row_kind(b,kind);
    }
#ifdef ASPECT43_FX
    volatile u32 *a=b+ROW_WORDS;
    if (n==PHOTO_STOCK+4u && t->a43_status==1u &&
        t->a43_entry_row==(u32)a && t->a43_hdr &&
        d7_owned_row(a,A43_SLOT_ENTRY,A43_ID_ENTRY,ENTRY_FLAGS)) {
        a43_entry_caption(t->a43_sel);
        d7_owned_row_kind(a,kind);
    }
#endif
    if (t->lp_hdr && d7_owned_row(l,LP_SLOT_ENTRY,LP_ID_ENTRY,ENTRY_FLAGS)) {
        lp_entry_label(c);
        d7_owned_row_kind(l,F_UTF16);
    }
    if (t->pxs_hdr && d7_owned_row(p,PXS_SLOT_ENTRY,PXS_ID_ENTRY,ENTRY_FLAGS)) {
        pxs_entry_label(c);
        d7_owned_row_kind(p,F_UTF16);
    }

}
#endif
IMG_FN static void d7_grid_locale(cm_t *c,u32 kind)
{
    const volatile u32 *h=(const volatile u32 *)GRID_HDR;
    u32 rows=h[3], maps=h[4];
    if (c->grid_install!=1u || h[5]!=((GRID_TOTAL<<16)|GRID_TOTAL) ||
       (rows&3u) || rows<RAM_LO || rows>RAM_HI-GRID_TOTAL*ROW_SIZE ||
       (maps&3u) || maps<RAM_LO || maps>RAM_HI-GRID_TOTAL*4u) return;
    volatile u32 *a=(volatile u32 *)(rows+2u*ROW_SIZE), *b=a+ROW_WORDS;
    if (!d7_owned_row(a,SLOT_3X3,ID_3X3,PLAIN_ROW) ||
        !d7_owned_row(b,SLOT_CROSS,ID_CROSS,PLAIN_ROW)) return;
    if (CM_HANS) {
        u16 t[4]; volatile u16 *v=t;
        v[0]='3'; v[1]=0x00D7u; v[2]='3'; v[3]=0u;
        d7_menu_set(t,SLOT_3X3,HANS_STYLE);
        v[0]='2'; v[2]='2';
        d7_menu_set(t,SLOT_CROSS,HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE=HANS_FONT;
    } else {
        char t[4]; volatile char *v=t;
        v[0]='3'; v[1]='x'; v[2]='3'; v[3]=0;
        d2_ascii_set(t,SLOT_3X3,0u);
        v[0]='2';v[2]='2';
        d2_ascii_set(t,SLOT_CROSS,0u);
    }
    d7_owned_row_kind(a,kind);
    d7_owned_row_kind(b,kind);
}

/* D6 mailbox: cm+AC0 tag/last locale, +AC4 entry, +AC8 ~entry.
 * The firmware bridge is called after OEM locale publication on the menu task.
 * We never poll, invoke a redraw, allocate or enter another page here. */
#define D6_LOCALE_TAG 0x44364C00u
IMG_FN static u32 d6_setup_locale_commit(u32 resource)
{
    u32 p=*(volatile u32 *)Z5_STATE_SLOT;
    if ((p & 7u) || p < RAM_LO || p > RAM_HI - Z5_STATE_SIZE ||
        *(volatile u32 *)Z5_STATE_CHECK != ~p) return 0u;
    const volatile u32 *m=(const volatile u32 *)p;
    if (resource > 255u || resource!=UI_LANG_RESOURCE) return 0u;
    u32 ptr=m[3], size=m[4];
    if ((ptr & 7u) || ptr < p + Z5_STATE_RESERVED ||
        ptr > p + Z5_STATE_SIZE - sizeof(cm_t) ||
        size != sizeof(cm_t) || size > p + Z5_STATE_SIZE - ptr) return 0u;
    cm_t *c=(cm_t *)ptr;
    if (c->magic!=CM_MAGIC || c->phase!=PH_DONE || c->install!=1u || !c->image) return 0u;
    u32 f=c->d6_locale_fn;
    if (c->image < RAM_LO || c->image > RAM_HI - 0x40000u ||
        !(f & 1u) || f < c->image || f >= c->image + 0x40000u ||
        c->d6_locale_check != ~f) return 0u;
    u32 prev=c->d6_locale_last;
    if ((prev&0xffffff00u)!=D6_LOCALE_TAG || (prev&255u)==resource) return 0u;
    volatile u32 *h=(volatile u32 *)SETUP_HDR;
    u32 rows=h[3], n=og32_count(0u,h[5])&0xffffu;
    if (n < STOCK_ROWS+2u || n > STOCK_ROWS+4u ||
        (rows & 3u) || rows < RAM_LO || rows > RAM_HI - n*ROW_SIZE ||
        c->entry_row!=rows+STOCK_ROWS*ROW_SIZE ||
        c->burst_row!=c->entry_row+ROW_SIZE) return 0u;
    volatile u32 *e=(volatile u32 *)c->entry_row;
    volatile u32 *b=(volatile u32 *)c->burst_row;
    if (e[0]!=ENTRY_SLOT || e[6]!=ENTRY_ID ||
        b[0]!=BURST_SLOT_ENTRY || b[6]!=BURST_ID_ENTRY) return 0u;
    /* Consume once before rendering paths, to reject duplicate/reentrant notifications. */
    c->d6_locale_last=D6_LOCALE_TAG|resource;
    c->hans = CM_HANS; /* shared by all child-page composers */
    u32 kind=(CM_HANS || CM_JAPANESE || CM_RUSSIAN) ? F_UTF16 : F_ASCII;
    set_label(c,R_ENTRY);
    e[4]=(e[4]&~(F_ASCII|F_UTF16))|kind;
    burst_label(c);
#if defined(JPEG_A44) && defined(VUI_DIAG_FOCUS)
    if (n > STOCK_ROWS+2u && c->d7_save_row==rows+(STOCK_ROWS+2u)*ROW_SIZE) {
        volatile u32 *d=(volatile u32 *)c->d7_save_row;
        if (d[0]==SLOT_SAVE && d[6]==ID_SAVE) {
            save_label(c);
            d[4]=(d[4]&~(F_ASCII|F_UTF16))|kind;
        }
    }
#endif
#if defined(BULB_MENU) && defined(LIVE_PHOTO) && defined(PXS_CAPTURE)
    d7_photo_parent_locale(c,kind);
#endif
    d7_grid_locale(c,kind);
#ifdef IMENU_EXT
    custom_disp_state *s=(custom_disp_state *)c->custom_state;
    if (((u32)s&3u)==0 && (u32)s>=RAM_LO &&
        (u32)s<=RAM_HI-sizeof(*s) && s->imenu_ext_f1_rows)
        s->imenu_ext_f1_titled=0u; /* next owner paint uses original prepare + setters */
#endif
    return 1u;
}

Z5_IMAGE_END(cm) static void release_cb_end(void) { }

/* ===== module code: runs only while the loader holds the image ===== */

static u32 img_addr(cm_t *c, const void *fn)
{
    return (c->image + (((u32)fn & ~1u) - ((u32)release_cb & ~1u))) | 1u;
}

static void copy_str(char *dst, u32 cap, const char *s)
{
    u32 i = 0;
    for (; i + 1u < cap && s[i]; i++) dst[i] = s[i];
    dst[i] = 0;
}

static void copy_u16(u16 *dst, u32 cap, const u16 *s)
{
    u32 i = 0;
    for (; i + 1u < cap && s[i]; i++) dst[i] = s[i];
    if (i < cap) dst[i] = 0;
}

static void init_strings(cm_t *c)
{
    copy_str(c->wav_path, sizeof(c->wav_path), "A:\\SHUTTER\\1.WAV");
    copy_str(c->cfg_path, sizeof(c->cfg_path), "A:\\SHUTTER\\MENU.DAT");
    if (!c->vui_mtd) {                         /* group 90: kept image calls for the portrait redraws */
        u32 *b = (u32 *)FW(alloc_fn, FW_ALLOC)(4u * 0x5Cu + 64u, 0);   /* group 96: + 64 histogram heights */
        if (b) { u32 i; for (i = 0; i < (4u * 0x5Cu + 64u) / 4u; i++) b[i] = 0u; c->vui_mtd = (u32)b; }
    }
    if (!c->vui_ic) {                          /* group 96: kept icon image calls */
        u32 *b = (u32 *)FW(alloc_fn, FW_ALLOC)(64u * 0x70u, 0);
        if (b) { u32 i; for (i = 0; i < 64u * 0x70u / 4u; i++) b[i] = 0u; c->vui_ic = (u32)b; }
    }
#ifdef VUI_DIAG_FOCUS
    copy_str(c->dg_path, sizeof(c->dg_path), "A:\\SHUTTER\\DIAG.BIN");   /* group 116: diag_save names DIAGnn.BIN */
    if (!c->dg_buf) {                          /* 64 KiB ring for the draw-call recorder */
        u32 *b = (u32 *)FW(alloc_fn, FW_ALLOC)(DG_SIZE + 0x11220u, 0);
        if (b) {
            for (u32 i = 0; i < (DG_SIZE + 0x11220u) / 4u; ++i) b[i] = 0u;
#if defined(JPEG_A44)
            u8 *data = FW(alloc_fn, FW_ALLOC)(2u * A44_DATA_BYTES, 0);
            u8 *work = data ? FW(alloc_fn, FW_ALLOC)(A44_WORK_BYTES, 0) : 0;
            if (work) {
                a44_prepare(data, work, 1u);
                a44_prepare(data + A44_DATA_BYTES, work, 2u);
                FW(free_fn, FW_FREE)(work);
                b[0x33018u / 4u] = (u32)data;
                b[0x3301Cu / 4u] = (u32)(data + A44_DATA_BYTES);
            } else if (data) FW(free_fn, FW_FREE)(data);
#elif defined(JPEG_A43)
            u8 *data = FW(alloc_fn, FW_ALLOC)(A43_DATA_BYTES, 0);
            short *tmp = data ? FW(alloc_fn, FW_ALLOC)(A43_TEMP_BYTES, 0) : 0;
            if (tmp) {
                a43_prepare(data, tmp);
                FW(free_fn, FW_FREE)(tmp);
                b[0x33018u / 4u] = (u32)data;
            } else if (data) FW(free_fn, FW_FREE)(data);
#endif
            c->dg_buf = (u32)b;
        }
    }
    if (!c->dg_wbuf) {                         /* group 95: wide watch copies and counts */
        u32 *b = (u32 *)FW(alloc_fn, FW_ALLOC)(0xE00u, 0);   /* group 101: 680 words + 680 counts */
        if (b) { u32 i; for (i = 0; i < 0xE00u / 4u; i++) b[i] = 0u; c->dg_wbuf = (u32)b; }
    }
#endif
    copy_str(c->en[R_ONOFF], L_EN, "Shutter sound: ");
    copy_str(c->en[R_TYPE], L_EN, "Type: ");
    copy_str(c->en[R_VOL], L_EN, "Volume: ");
    copy_str(c->en[R_RELOAD], L_EN, "Reload");
    copy_str(c->en[R_ENTRY], L_EN, "Extensions");
    copy_str(c->en_zebra, L_EN, "Photo zebra: ");
    copy_str(c->en_on, sizeof(c->en_on), "On");
    copy_str(c->en_off, sizeof(c->en_off), "Off");
    copy_str(c->en_bad, sizeof(c->en_bad), " !");
    copy_str(c->en_done, sizeof(c->en_done), ": OK");
    copy_str(c->en_fail, sizeof(c->en_fail), ": failed");
    copy_u16(c->hz[R_ONOFF], L_HZ, (const u16 *)u"快门声音：");
    copy_u16(c->hz[R_TYPE], L_HZ, (const u16 *)u"类型：");
    copy_u16(c->hz[R_VOL], L_HZ, (const u16 *)u"音量：");
    copy_u16(c->hz[R_RELOAD], L_HZ, (const u16 *)u"重新载入");
    copy_u16(c->hz[R_ENTRY], L_HZ, (const u16 *)u"扩展功能");
    copy_u16(c->hz_zebra, L_HZ, (const u16 *)u"照片高光显示：");
    copy_u16(c->hz_vui, L_HZ, (const u16 *)u"竖拍显示：");
    copy_str(c->en_vui, L_EN, "Portrait UI: ");
    copy_u16(c->hz_fl, L_HZ, (const u16 *)u"焦距显示：");
    copy_str(c->en_fl, L_EN, "Focal length: ");
    copy_u16(c->hz_on, 2, (const u16 *)u"开");
    copy_u16(c->hz_off, 2, (const u16 *)u"关");
    copy_u16(c->hz_bad, 4, (const u16 *)u" !");
    copy_u16(c->hz_done, 4, (const u16 *)u"：完成");
    copy_u16(c->hz_fail, 4, (const u16 *)u"：失败");
}

static const u32 navigation[] = {
    0x10450B49u, 0x10450B55u, 0x10450B61u, 0x10450B65u, 0x10450B67u, 0x10450B8Du, 0x10450BDBu,
};
static const u32 nav_predicates[] = { 0x10450BF1u, 0x10450BF5u, 0x10450C05u, 0x10450C35u };

static int in_list(u32 v, const u32 *list, u32 n)
{
    for (u32 i = 0; i < n; i++)
        if (list[i] == v) return 1;
    return 0;
}

static int ok_event(u32 ev)
{
    return ev == 0x24Au || ev == 0x24Fu || ev == 0x263u || ev == 0x270u;
}

/* Copy a stock event map up to EV_END: OK-type events call ok_fn and stay,
 * navigation is kept, every other handler is cleared. Returns a heap copy. */
static u32 build_map(u32 src, u32 ok_fn, u32 ok_dest)
{
    u32 n = 0;
    while (n < MAP_MAX && ((const u32 *)src)[n * 4u] != EV_END) n++;
    if (n >= MAP_MAX) return 0;
    u32 *out = (u32 *)z5_alloc((n + 1u) * 16u, 0);
    if (!out) return 0;
    u32 k = 0;
    for (u32 i = 0; i <= n; i++) {
        const u32 *e = (const u32 *)src + i * 4u;
        u32 ev = e[0], fn = e[1], pred = e[2], dest = e[3];
        if (ok_event(ev) || fn == OPEN_SUBPAGE) {
            fn = ok_fn; pred = 0; dest = ok_dest;
        } else if (!in_list(fn, navigation, sizeof(navigation) / 4u)) {
            fn = 0; pred = 0; dest = dest == BACK ? BACK : STAY;
        } else if (pred && !in_list(pred, nav_predicates, sizeof(nav_predicates) / 4u)) {
            pred = 0;
        }
        if (fn || dest != STAY || ev == EV_END) {
            out[k * 4u] = ev; out[k * 4u + 1u] = fn; out[k * 4u + 2u] = pred; out[k * 4u + 3u] = dest;
            k++;
        }
    }
    return (u32)out;
}

static void copy_words(u32 *dst, const u32 *src, u32 words)
{
    for (u32 i = 0; i < words; i++) dst[i] = src[i];
}

/* Photo zebra view of the owned page: two rows like the stock On/Off pages. */
static u32 install_zebra_page(cm_t *c, u32 *title, u32 first_map)
{
    const u32 *th = (const u32 *)TEMPLATE_HDR;
    if (((const u32 *)LAYOUTS_2ROW)[0] != 2u) return 40u;
    u32 *rows = (u32 *)z5_alloc(2u * ROW_SIZE, 0);
    u32 *disp = (u32 *)z5_alloc(2u * 4u, 0);
    u32 *hdr = (u32 *)z5_alloc(7u * 4u, 0);
    if (!rows || !disp || !hdr) return 41u;
    u32 kind = (c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII;
    copy_words(rows, (const u32 *)GRID_ROWS, ROW_WORDS);     /* same row shape as the stock On/Off page */
    copy_words(rows + ROW_WORDS, rows, ROW_WORDS);
    rows[0] = SLOT_Z_ON;  rows[4] = PLAIN_ROW | kind; rows[6] = ID_Z_ON;
    rows[ROW_WORDS] = SLOT_Z_OFF;  rows[ROW_WORDS + 4u] = PLAIN_ROW | kind; rows[ROW_WORDS + 6u] = ID_Z_OFF;
    disp[0] = build_map(first_map, img_addr(c, zebra_on_ok), STAY);
    disp[1] = build_map(first_map, img_addr(c, zebra_off_ok), STAY);
    if (!disp[0] || !disp[1]) return 42u;
    if (c->hans) {
        d7_menu_set((const u16 *)u"照片高光显示", SLOT_TITLE_Z, HANS_STYLE);
        d7_menu_set((const u16 *)u"开", SLOT_Z_ON, HANS_STYLE);
        d7_menu_set((const u16 *)u"关", SLOT_Z_OFF, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        d2_ascii_set("Photo zebra", SLOT_TITLE_Z, 0u);
        d2_ascii_set("On", SLOT_Z_ON, 0u);
        d2_ascii_set("Off", SLOT_Z_OFF, 0u);
    }
    hdr[0] = th[0]; hdr[1] = LAYOUTS_2ROW; hdr[2] = (u32)title;
    hdr[3] = (u32)rows; hdr[4] = (u32)disp; hdr[5] = (2u << 16) | 2u; hdr[6] = th[6];
    c->zebra_hdr = (u32)hdr;
    return 1u;
}

/* Portrait UI view of the owned page: two rows like the stock On/Off pages. */
static u32 install_vui_page(cm_t *c, u32 *title, u32 first_map)
{
    const u32 *th = (const u32 *)TEMPLATE_HDR;
    if (((const u32 *)LAYOUTS_2ROW)[0] != 2u) return 50u;
    u32 *rows = (u32 *)z5_alloc(2u * ROW_SIZE, 0);
    u32 *disp = (u32 *)z5_alloc(2u * 4u, 0);
    u32 *hdr = (u32 *)z5_alloc(7u * 4u, 0);
    if (!rows || !disp || !hdr) return 51u;
    u32 kind = (c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII;
    copy_words(rows, (const u32 *)GRID_ROWS, ROW_WORDS);
    copy_words(rows + ROW_WORDS, rows, ROW_WORDS);
    rows[0] = SLOT_Z_ON;  rows[4] = PLAIN_ROW | kind; rows[6] = ID_V_ON;
    rows[ROW_WORDS] = SLOT_Z_OFF;  rows[ROW_WORDS + 4u] = PLAIN_ROW | kind; rows[ROW_WORDS + 6u] = ID_V_OFF;
    disp[0] = build_map(first_map, img_addr(c, vui_on_ok), STAY);
    disp[1] = build_map(first_map, img_addr(c, vui_off_ok), STAY);
    if (!disp[0] || !disp[1]) return 52u;
    if (c->hans) {
        d7_menu_set((const u16 *)u"竖拍显示", SLOT_TITLE_V, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        d2_ascii_set("Portrait UI", SLOT_TITLE_V, 0u);
    }
    hdr[0] = th[0]; hdr[1] = LAYOUTS_2ROW; hdr[2] = (u32)title;
    hdr[3] = (u32)rows; hdr[4] = (u32)disp; hdr[5] = (2u << 16) | 2u; hdr[6] = th[6];
    c->vui_hdr = (u32)hdr;
    return 1u;
}

/* Group 104: focal-length view of the owned page, two rows like the portrait switch. */
static u32 install_focal_page(cm_t *c, u32 *title, u32 first_map)
{
    const u32 *th = (const u32 *)TEMPLATE_HDR;
    if (((const u32 *)LAYOUTS_2ROW)[0] != 2u) return 50u;
    u32 *rows = (u32 *)z5_alloc(2u * ROW_SIZE, 0);
    u32 *disp = (u32 *)z5_alloc(2u * 4u, 0);
    u32 *hdr = (u32 *)z5_alloc(7u * 4u, 0);
    if (!rows || !disp || !hdr) return 51u;
    u32 kind = (c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII;
    copy_words(rows, (const u32 *)GRID_ROWS, ROW_WORDS);
    copy_words(rows + ROW_WORDS, rows, ROW_WORDS);
    rows[0] = SLOT_Z_ON;  rows[4] = PLAIN_ROW | kind; rows[6] = ID_F_ON;
    rows[ROW_WORDS] = SLOT_Z_OFF;  rows[ROW_WORDS + 4u] = PLAIN_ROW | kind; rows[ROW_WORDS + 6u] = ID_F_OFF;
    disp[0] = build_map(first_map, img_addr(c, focal_on_ok), STAY);
    disp[1] = build_map(first_map, img_addr(c, focal_off_ok), STAY);
    if (!disp[0] || !disp[1]) return 52u;
    if (c->hans) {
        d7_menu_set((const u16 *)u"焦距显示", SLOT_TITLE_F, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        d2_ascii_set("Focal length", SLOT_TITLE_F, 0u);
    }
    hdr[0] = th[0]; hdr[1] = LAYOUTS_2ROW; hdr[2] = (u32)title;
    hdr[3] = (u32)rows; hdr[4] = (u32)disp; hdr[5] = (2u << 16) | 2u; hdr[6] = th[6];
    c->focal_hdr = (u32)hdr;
    return 1u;
}

/* Group 116: battery-display view, two rows like the focal switch. */
static u32 install_bat_page(cm_t *c, u32 *title, u32 first_map)
{
    const u32 *th = (const u32 *)TEMPLATE_HDR;
    if (((const u32 *)LAYOUTS_2ROW)[0] != 2u) return 60u;
    u32 *rows = (u32 *)z5_alloc(2u * ROW_SIZE, 0);
    u32 *disp = (u32 *)z5_alloc(2u * 4u, 0);
    u32 *hdr = (u32 *)z5_alloc(7u * 4u, 0);
    if (!rows || !disp || !hdr) return 61u;
    u32 kind = (c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII;
    copy_words(rows, (const u32 *)GRID_ROWS, ROW_WORDS);
    copy_words(rows + ROW_WORDS, rows, ROW_WORDS);
    rows[0] = SLOT_Z_ON;  rows[4] = PLAIN_ROW | kind; rows[6] = ID_B_ON;
    rows[ROW_WORDS] = SLOT_Z_OFF;  rows[ROW_WORDS + 4u] = PLAIN_ROW | kind; rows[ROW_WORDS + 6u] = ID_B_OFF;
    disp[0] = build_map(first_map, img_addr(c, bat_on_ok), STAY);
    disp[1] = build_map(first_map, img_addr(c, bat_off_ok), STAY);
    if (!disp[0] || !disp[1]) return 62u;
    hdr[0] = th[0]; hdr[1] = LAYOUTS_2ROW; hdr[2] = (u32)title;
    hdr[3] = (u32)rows; hdr[4] = (u32)disp; hdr[5] = (2u << 16) | 2u; hdr[6] = th[6];
    c->bat_hdr = (u32)hdr;
    return 1u;
}

/* Group 119: portrait-touch view, two rows like the battery switch. */
static u32 install_touch_page(cm_t *c, u32 *title, u32 first_map)
{
    const u32 *th = (const u32 *)TEMPLATE_HDR;
    if (((const u32 *)LAYOUTS_2ROW)[0] != 2u) return 80u;
    u32 *rows = (u32 *)z5_alloc(2u * ROW_SIZE, 0);
    u32 *disp = (u32 *)z5_alloc(2u * 4u, 0);
    u32 *hdr = (u32 *)z5_alloc(7u * 4u, 0);
    if (!rows || !disp || !hdr) return 81u;
    u32 kind = (c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII;
    copy_words(rows, (const u32 *)GRID_ROWS, ROW_WORDS);
    copy_words(rows + ROW_WORDS, rows, ROW_WORDS);
    rows[0] = SLOT_Z_ON;  rows[4] = PLAIN_ROW | kind; rows[6] = ID_T_ON;
    rows[ROW_WORDS] = SLOT_Z_OFF;  rows[ROW_WORDS + 4u] = PLAIN_ROW | kind; rows[ROW_WORDS + 6u] = ID_T_OFF;
    disp[0] = build_map(first_map, img_addr(c, touch_on_ok), STAY);
    disp[1] = build_map(first_map, img_addr(c, touch_off_ok), STAY);
    if (!disp[0] || !disp[1]) return 82u;
    hdr[0] = th[0]; hdr[1] = LAYOUTS_2ROW; hdr[2] = (u32)title;
    hdr[3] = (u32)rows; hdr[4] = (u32)disp; hdr[5] = (2u << 16) | 2u; hdr[6] = th[6];
    c->touch_hdr = (u32)hdr;
    return 1u;
}

#include "custom_disp_install.inc"
#include "og2k_menu_install.inc"
#include "og32_tab_install.inc"
#include "burst_speed_install.inc"
#ifdef JPEG_A44
#include "a44_menu_install.inc"
#endif
#ifdef B51_GROUP_MENU
#include "b51_menu_install.inc"
#ifdef IMENU_P2
#include "imenu_tables.inc"
#include "imenu_install.inc"
#ifdef IMENU_EXT
#include "imenu_cells_data.inc"
#include "imenu_ext_install.inc"
#endif
#endif
#endif

/* Group 116: the hub view: one row per feature, each opening its view. Rows shaped like the owned page's. */
static u32 install_hub(cm_t *c, u32 *title, u32 first_map)
{
#ifdef B51_GROUP_MENU
    if (install_b51_menu(c, title, first_map)) return 1u;
#endif
    const u32 *th = (const u32 *)TEMPLATE_HDR;
    u32 slots[8], ids[8], fns[8], n = 0, k;
    slots[n] = SLOT_SOUND; ids[n] = ID_SOUND; fns[n++] = img_addr(c, sound_entry_ok);
    if (c->zebra_hdr) { slots[n] = SLOT_Z_ENTRY; ids[n] = ID_Z_ENTRY; fns[n++] = img_addr(c, zebra_entry_ok); }
    if (c->vui_hdr) { slots[n] = SLOT_V_ENTRY; ids[n] = ID_V_ENTRY; fns[n++] = img_addr(c, vui_entry_ok); }
    if (c->touch_hdr) { slots[n] = SLOT_T_ENTRY; ids[n] = ID_T_ENTRY; fns[n++] = img_addr(c, touch_entry_ok); }   /* group 119 */
    if (c->focal_hdr) { slots[n] = SLOT_F_ENTRY; ids[n] = ID_F_ENTRY; fns[n++] = img_addr(c, focal_entry_ok); }
    if (c->bat_hdr) { slots[n] = SLOT_B_ENTRY; ids[n] = ID_B_ENTRY; fns[n++] = img_addr(c, bat_entry_ok); }
    if (c->custom_hdr) { slots[n] = 253u; ids[n] = 0x2FD0u; fns[n++] = img_addr(c, custom_entry_ok); }
    /* Feature rows go above this line: the save row is always the last one. */
#if defined(JPEG_A44)
    if (c->dg_buf && A44_LOG(c)[8]) {
        slots[n] = A44_ENTRY_SLOT; ids[n] = A44_ENTRY_ID; fns[n++] = img_addr(c, a44_entry);
    }
#elif defined(VUI_DIAG_FOCUS)
    slots[n] = SLOT_SAVE; ids[n] = ID_SAVE; fns[n++] = img_addr(c, save_ok);
#endif
    if (n < 3u) return 70u;                    /* the layout list starts at 3 rows */
    const u32 *layout = 0;
    for (k = 0; k < 8u; k++)                   /* group 119: the list is not in row order (3,4,5,6,6,7,8) */
        if (((const u32 *)(th[1] + k * 0x10u))[0] == n) { layout = (const u32 *)(th[1] + k * 0x10u); break; }
    if (!layout) return 71u;
    u32 *rows = (u32 *)z5_alloc(n * ROW_SIZE, 0);
    u32 *disp = (u32 *)z5_alloc(n * 4u, 0);
    u32 *hdr = (u32 *)z5_alloc(7u * 4u, 0);
    if (!rows || !disp || !hdr) return 72u;
    for (k = 0; k < n; k++) {
        u32 *r = rows + k * ROW_WORDS;
        copy_words(r, (const u32 *)SETUP_ROWS + (STOCK_ROWS - 1u) * ROW_WORDS, ROW_WORDS);
        r[0] = slots[k];
        r[4] = ENTRY_FLAGS | ((c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII);
        r[6] = ids[k];
        disp[k] = build_map(first_map, fns[k], STAY);
        if (!disp[k]) return 73u;
    }
    hdr[0] = th[0]; hdr[1] = (u32)layout; hdr[2] = (u32)title;
    hdr[3] = (u32)rows; hdr[4] = (u32)disp; hdr[5] = (n << 16) | n; hdr[6] = th[6];
    c->hub_rows = (u32)rows; c->hub_n = n;
    c->hub_hdr = (u32)hdr;
    return 1u;
}

/* Build the SETUP entry row and the owned page. Returns 1 or a refusal >= 10. */
static u32 install_menu(cm_t *c)
{
    volatile u32 *hdr = (volatile u32 *)SETUP_HDR;
    volatile u32 *page = (volatile u32 *)PAGE0;
    const u32 *th = (const u32 *)TEMPLATE_HDR;
    if (hdr[3] != SETUP_ROWS || hdr[4] != SETUP_DISP || hdr[5] != SETUP_COUNT) return 10u;
    for (u32 i = 0; i < 11u; i++)
        if (page[i]) return 11u;
    if (th[0] != 0x1002u || th[5] != 0x30003u) return 12u;
    /* th[1] is a list of row layouts indexed by row count ({n, 3 words} each):
     * the template points at the 3-row one, the 4-row one follows it. */
    const u32 *layout5 = (const u32 *)(th[1] + 0x20u);   /* A55: five rows */
    if (((const u32 *)th[1])[0] != 3u || layout5[0] != SND_ROWS) return 18u;

    /* SETUP: 41 stock rows + row 42 (copy of row 41 with our slot, flags, id). */
    u32 vui_ok = c->fx && *(volatile u16 *)VUI_SITE != 0xE92Du;
    u32 extra = 2u;                            /* group 116: "扩展功能" (features on its hub); "连拍提速" */
#ifdef JPEG_A44
    extra += 1u; /* Save diagnostics follows the other two extension rows. */
#endif
#ifdef BOOT_ANIM_MENU
    extra += 1u; /* B27: Boot animation On/Off toggle row. */
#endif
    u32 *rows = (u32 *)z5_alloc((STOCK_ROWS + extra) * ROW_SIZE, 0);
    u32 *disp = (u32 *)z5_alloc((STOCK_ROWS + extra) * 4u, 0);
    if (!rows || !disp) return 13u;
    copy_words(rows, (const u32 *)SETUP_ROWS, (STOCK_ROWS + 1u) * ROW_WORDS - ROW_WORDS);
    u32 *entry = rows + STOCK_ROWS * ROW_WORDS;
    copy_words(entry, (const u32 *)SETUP_ROWS + (STOCK_ROWS - 1u) * ROW_WORDS, ROW_WORDS);
    entry[0] = ENTRY_SLOT;
    entry[4] = ENTRY_FLAGS | ((c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII);
    entry[6] = ENTRY_ID;
    copy_words(disp, (const u32 *)SETUP_DISP, STOCK_ROWS);
    disp[STOCK_ROWS] = build_map(((const u32 *)SETUP_DISP)[STOCK_ROWS - 1u], img_addr(c, entry_ok), STAY);
    if (!disp[STOCK_ROWS]) return 14u;
    c->entry_row = (u32)entry;
    {   /* burst speed-up: its own setup row below "扩展功能" (the hub has no room for a ninth row) */
        u32 *b = entry + ROW_WORDS;
        copy_words(b, entry, ROW_WORDS);
        b[0] = BURST_SLOT_ENTRY;
        b[6] = BURST_ID_ENTRY;
        disp[STOCK_ROWS + 1u] = build_map(((const u32 *)SETUP_DISP)[STOCK_ROWS - 1u], img_addr(c, burst_entry_ok), STAY);
        if (!disp[STOCK_ROWS + 1u]) return 27u;
        c->burst_row = (u32)b;
    }
#ifdef JPEG_A44
    {
        u32 *save = entry + 2u * ROW_WORDS;
        copy_words(save, entry, ROW_WORDS);
        save[0] = SLOT_SAVE;
        save[6] = ID_SAVE;
        disp[STOCK_ROWS + 2u] =
            build_map(((const u32 *)SETUP_DISP)[STOCK_ROWS - 1u], img_addr(c, save_ok), STAY);
        if (!disp[STOCK_ROWS + 2u]) return 28u;
        c->d7_save_row=(u32)save;
        save_label(c);
    }
#endif
#ifdef BOOT_ANIM_MENU
    {
        u32 idx = extra - 1u;
        u32 *ba = entry + idx * ROW_WORDS;
        copy_words(ba, entry, ROW_WORDS);
        ba[0] = BOOT_ANIM_SLOT;
        ba[6] = BOOT_ANIM_ID;
        disp[STOCK_ROWS + idx] =
            build_map(((const u32 *)SETUP_DISP)[STOCK_ROWS - 1u], img_addr(c, boot_anim_toggle_ok), STAY);
        if (!disp[STOCK_ROWS + idx]) return 29u;
        if (BTP(c)) BTP(c)->boot_anim_row = (u32)ba;
        boot_anim_label(c);
    }
#endif
    if (0) {                                   /* group 116: these rows are on the hub now */
        u32 *z = entry + ROW_WORDS;
        copy_words(z, entry, ROW_WORDS);
        z[0] = SLOT_Z_ENTRY;
        z[6] = ID_Z_ENTRY;
        disp[STOCK_ROWS + 1u] = build_map(((const u32 *)SETUP_DISP)[STOCK_ROWS - 1u], img_addr(c, zebra_entry_ok), STAY);
        if (!disp[STOCK_ROWS + 1u]) return 24u;
        if (vui_ok) {
            u32 *v = entry + 2u * ROW_WORDS;
            copy_words(v, entry, ROW_WORDS);
            v[0] = SLOT_V_ENTRY;
            v[6] = ID_V_ENTRY;
            disp[STOCK_ROWS + 2u] = build_map(((const u32 *)SETUP_DISP)[STOCK_ROWS - 1u], img_addr(c, vui_entry_ok), STAY);
            if (!disp[STOCK_ROWS + 2u]) return 25u;
            u32 *fr = entry + 3u * ROW_WORDS;  /* group 104: focal-length switch */
            copy_words(fr, entry, ROW_WORDS);
            fr[0] = SLOT_F_ENTRY;
            fr[6] = ID_F_ENTRY;
            disp[STOCK_ROWS + 3u] = build_map(((const u32 *)SETUP_DISP)[STOCK_ROWS - 1u], img_addr(c, focal_entry_ok), STAY);
            if (!disp[STOCK_ROWS + 3u]) return 26u;
        }
    }

    /* Owned page: 4 rows shaped like SETUP row 41 (plain list row, value column
     * "--"; the template's own rows ask a callback for their value and showed an
     * hourglass), one event map per row. */
    u32 *own = (u32 *)z5_alloc(SND_ROWS * ROW_SIZE, 0);
    u32 *odisp = (u32 *)z5_alloc(SND_ROWS * 4u, 0);
    u32 *ohdr = (u32 *)z5_alloc(7u * 4u, 0);
    if (!own || !odisp || !ohdr) return 15u;
    /* Handler addresses one by one: a static initialiser (array of function
     * pointers) holds link-time addresses in this -fpic module, not runtime ones. */
    /* A55 page order: electronic, mechanical, type, volume, reload; the four older rows keep slots 246..249. */
    u32 handlers[SND_ROWS];
    handlers[0] = img_addr(c, onoff_ok);
    handlers[1] = img_addr(c, mech_ok);
    handlers[2] = img_addr(c, type_ok);
    handlers[3] = img_addr(c, vol_ok);
    handlers[4] = img_addr(c, reload_ok);
    u32 first_map = ((const u32 *)th[4])[0];
    for (u32 k = 0; k < SND_ROWS; k++) {
        u32 *r = own + k * ROW_WORDS;
        u32 old = k ? k - 1u : 0u;              /* R_ONOFF, -, R_TYPE, R_VOL, R_RELOAD */
        copy_words(r, (const u32 *)SETUP_ROWS + (STOCK_ROWS - 1u) * ROW_WORDS, ROW_WORDS);
        r[0] = k == 1u ? SLOT_SND_MECH : ROW_FIRST_SLOT + old;
        r[4] = ENTRY_FLAGS | ((c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII);
        r[6] = k == 1u ? ID_SND_MECH : ROW_FIRST_ID + old;
        odisp[k] = build_map(first_map, handlers[k], STAY);
        if (!odisp[k]) return 16u;
    }
    c->own_rows = (u32)own;
    /* th[2] is the page's element list (32 bytes each, +4 type, type 0 ends it):
     * the template has the title (type 1, string id at +0), the back icon (type 4)
     * and the end marker. +0x1E is the widget id. Type 1 builds a string label
     * (FUN_1044EE90); types 2/3 (FUN_1044EC44 / FUN_1044EBFA) build a text widget
     * that stock code binds to a text slot afterwards (e.g. 0x1050F37E: widget
     * lookup, setter, 0x10447358, 0x1044736E); title_cb does that for this page. */
    u32 *title = (u32 *)z5_alloc(TITLE_WORDS * 4u, 0);
    if (!title) return 19u;
    copy_words(title, (const u32 *)th[2], TITLE_WORDS);
    if (title[1] != 1u || title[EL_WORDS + 1u] != 4u || title[2u * EL_WORDS + 1u] != 0u ||
        (title[7] >> 16) != TITLE_WIDGET) return 20u;
    title[1] = (c->hans || CM_RUSSIAN || CM_JAPANESE) ? 3u : 2u;
    c->title = (u32)title;
    ohdr[0] = th[0]; ohdr[1] = (u32)layout5; ohdr[2] = (u32)title;
    ohdr[3] = (u32)own; ohdr[4] = (u32)odisp; ohdr[5] = (SND_ROWS << 16) | SND_ROWS; ohdr[6] = th[6];
    c->own_hdr = (u32)ohdr;
    c->title_slot = TITLE_SLOT;
#ifndef CM_SKIP_PAGE
        u32 *ready_cb91 = (u32 *)z5_alloc(PAGE_CB_WORDS * 4u, 0);
        if (!ready_cb91) return 22u;
        copy_words(ready_cb91, (const u32 *)PAGE_CB, PAGE_CB_WORDS);
        if (ready_cb91[0] != (PAGE_CB_INIT | 1u)) return 23u;
#endif
    if (c->fx) c->zebra_install = install_zebra_page(c, title, first_map);
    if (vui_ok) c->vui_install = install_vui_page(c, title, first_map);
    if (vui_ok && install_focal_page(c, title, first_map) != 1u) c->focal_hdr = 0u;
    if (vui_ok && install_bat_page(c, title, first_map) != 1u) c->bat_hdr = 0u;   /* group 116 */
    if (vui_ok && install_touch_page(c, title, first_map) != 1u) c->touch_hdr = 0u;   /* group 119 */
    if (install_custom_page(c, title, first_map) != 1u) return 90u;
    if (install_burst_page(c, title, first_map) != 1u) c->burst_hdr = 0u;   /* burst speed-up switches */
#ifdef BULB_MENU
    if (BTP(c)) BTP(c)->install = install_bt(c, title, first_map);   /* B门定时 row in the photo shooting menu */
#endif
#ifdef FONT_EXT
    fx_install(c);                             /* A54: extra glyphs for the stock Simplified Chinese font */
#endif
#ifdef JPEG_A44
    a44_install_menu(c, title, first_map);
#endif
    if (install_hub(c, title, first_map) != 1u) c->hub_hdr = 0u;                   /* group 116 */

    /* Labels before anything can show them. */
    for (u32 k = 0; k <= R_TITLE; k++) set_label(c, k);

#ifndef CM_SKIP_PAGE
    page[0] = (OWN_INDEX << 16) | 2u;
    page[1] = PAGE_PARENT;
    {
        u32 *cb=ready_cb91;
        cb[0] = img_addr(c, title_cb);
        page[4] = (u32)cb;
    }
    page[10] = (u32)ohdr;
#endif

    hdr[3] = (u32)rows;
    hdr[4] = (u32)disp;
    hdr[5] = SETUP_COUNT + extra;              /* count last: tables are complete */
    return 1u;
}

static int fx_hooks_present(void)
{
    return *(volatile u16 *)FX_ZEBRA_SITE == FX_HOOK_HI && *(volatile u16 *)(FX_ZEBRA_SITE + 2u) == FX_HOOK_LO &&
           *(volatile u16 *)FX_GRID_SITE == FX_HOOK_HI && *(volatile u16 *)(FX_GRID_SITE + 2u) == FX_HOOK_LO;
}

/* Extend the stock framing-grid page: On, Off, 3x3, 2x2 (centre cross). Returns 1 or >= 30. */
static u32 install_grid(cm_t *c)
{
    volatile u32 *hdr = (volatile u32 *)GRID_HDR;
    if (hdr[3] != GRID_ROWS || hdr[4] != GRID_DISP || hdr[5] != GRID_COUNT) return 30u;
    const u32 *layout = (const u32 *)(hdr[1] + 0x20u);
    if (((const u32 *)hdr[1])[0] != GRID_STOCK || layout[0] != GRID_TOTAL) return 31u;
    u32 *rows = (u32 *)z5_alloc(GRID_TOTAL * ROW_SIZE, 0);
    u32 *disp = (u32 *)z5_alloc(GRID_TOTAL * 4u, 0);
    if (!rows || !disp) return 32u;
    u32 kind = (c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII;
    const u32 *stock_disp = (const u32 *)GRID_DISP;
    copy_words(rows, (const u32 *)GRID_ROWS, GRID_STOCK * ROW_WORDS);
    copy_words(rows + 2u * ROW_WORDS, (const u32 *)GRID_ROWS, ROW_WORDS);
    copy_words(rows + 3u * ROW_WORDS, (const u32 *)GRID_ROWS, ROW_WORDS);
    rows[2u * ROW_WORDS] = SLOT_3X3;
    rows[2u * ROW_WORDS + 4u] = PLAIN_ROW | kind;
    rows[2u * ROW_WORDS + 6u] = ID_3X3;
    rows[3u * ROW_WORDS] = SLOT_CROSS;
    rows[3u * ROW_WORDS + 4u] = PLAIN_ROW | kind;
    rows[3u * ROW_WORDS + 6u] = ID_CROSS;
    /* Rows with our handlers take the map the owned pages use: build_map clears the stock
     * first-row map's own movement handlers, and the cursor then cannot leave the row. */
    u32 row_map = ((const u32 *)((const u32 *)TEMPLATE_HDR)[4])[0];
    disp[0] = build_map(row_map, img_addr(c, grid_on_ok), BACK);
    disp[1] = stock_disp[1];
    disp[2] = build_map(row_map, img_addr(c, grid_3x3_ok), BACK);
    disp[3] = build_map(row_map, img_addr(c, grid_crs_ok), BACK);
    if (!disp[0] || !disp[2] || !disp[3]) return 33u;
    if (c->hans) {
        d7_menu_set((const u16 *)u"3×3", SLOT_3X3, HANS_STYLE);
        d7_menu_set((const u16 *)u"2×2", SLOT_CROSS, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        d2_ascii_set("3x3", SLOT_3X3, 0u);
        d2_ascii_set("2x2", SLOT_CROSS, 0u);
    }
    hdr[1] = (u32)layout;
    hdr[3] = (u32)rows;
    hdr[4] = (u32)disp;
    hdr[5] = (GRID_TOTAL << 16) | GRID_TOTAL;  /* count last: tables are complete */
    return 1u;
}

#ifdef ASPECT43_FX
/* A66-A68 (2026-11-24): 4:3 photos while the camera stays in FX (research/aspect/z5_aspect43_fx_a68_fw.py,
 * firmware A68; A68 wraps the power-on geometry configuration). The firmware writes area 8 / aspect kind 3 into the capture info for FX captures and takes area 8's
 * offset / trim as 4:3 once area 8's group-1 pointer of the RAM geometry pointer table 0xC18C7554 points into RAM.
 * Here: copies of A56's camera-proven 4:3 tables (aspect43_fx_tables.inc) and area 8's seven pointers -> the copies.
 * The copies live in the record buffer at 0x36A40 (groups at +g * 32, the firmware's counters at +224: calls, last
 * state area, last info area, last info kind, remapped calls, ms), so "save test record" keeps the counters.
 * Only on the A66 / A67 firmware (veneer at 0x105BA37C, a hooked capture-state or capture-info site) and with stock
 * pointers. Record at 0x36A00: 'A43F', status (1 = enabled, other = why not), copy address. camera_verified: false. */
static u32 install_fx43(cm_t *c)
{
    static const u32 stock[A43_GROUPS] = { 0x1167B884u, 0x1167B8F0u, 0x1167B95Cu, 0x1167BA28u, 0x1167BB00u,
                                           0x1167BB00u, 0x1167BBF0u };
    volatile u32 *ptr = (volatile u32 *)A43_PTRS;
    volatile u32 *log = c->dg_buf ? (volatile u32 *)(c->dg_buf + A43_LOG_OFF) : 0;
    u32 status = 1u, g;
    u8 *copy = 0;
    if (!BTP(c)) status = 5u;
    else if (*(volatile u32 *)0x105BA37Cu != 0xF000F8DFu || *(volatile u32 *)0x10142A7Cu == 0x4FF8E92Du)
        status = 2u;                                            /* not the A68 firmware */
    for (g = 0; status == 1u && g < A43_GROUPS; g++)
        if (ptr[g * 9u + 8u] != stock[g]) status = 3u;          /* not the stock pointers */
    if (status == 1u) {
        copy = c->dg_buf ? (u8 *)(c->dg_buf + A43_COPY_OFF) : (u8 *)z5_alloc(A43_COPY_BYTES, 0);
        if (!copy) status = 4u;
    }
    if (status == 1u) {
        for (g = 0; g < A43_COPY_BYTES; g++) copy[g] = g < A43_GROUPS * A43_GROUP_BYTES ? a82_tables43[g] : 0u;
        for (g = 0; g < A43_GROUPS * A43_GROUP_BYTES; g++) {   /* A81/A82: both table sets (stock FX RAW plane) */
            copy[A43_STASH43 + g] = a82_tables43[g];
            copy[A43_STASH233 + g] = a82_tables233[g];
        }
        for (g = 0; g < A82_PRM_BYTES; g++) { copy[A43_PRM43 + g] = a82_params43[g]; copy[A43_PRM233 + g] = a82_params233[g]; }
        for (g = 0; g < sizeof(a82_xmp43) && g < 0x1A0u; g++) copy[A43_XMP43 + g] = (u8)a82_xmp43[g];
        for (g = 0; g < sizeof(a82_xmp233) && g < 0x1A0u; g++) copy[A43_XMP233 + g] = (u8)a82_xmp233[g];
#ifdef B2_LVSZ
        {
            u8 *s54 = (u8 *)z5_alloc(0x360u, 0);
            if (s54) {
                volatile u32 *pv = (volatile u32 *)(s54 + 0x2C0u);
                volatile u32 *bf = (volatile u32 *)(s54 + 0x2D0u);
                for (g = 0; g < 0x360u; g++) s54[g] = 0u;
                for (g = 0; g < A43_GROUPS * A43_GROUP_BYTES; g++) s54[g] = a82_tables54[g];
                for (g = 0; g < A82_PRM_BYTES; g++) s54[0x0E0u + g] = a82_params54[g];
                for (g = 0; g < sizeof(a82_xmp54) && g < 0x180u; g++) s54[0x140u + g] = a82_xmp54[g];
                pv[0] = 600u | (480u << 16);   /* stock Nikon kind-2 5:4 preview selector entries */
                pv[1] = 1350u | (1080u << 16);
                pv[2] = 150u | (120u << 16);
                pv[3] = 468u | (375u << 16);
                for (g = 0; g < 20u; g++) bf[g] = ((volatile const u32 *)0x116489CCu)[g];
                bf[2]  = 600u | (480u << 16);  /* 0x116489CC + 8: small preview (600, 480) */
                bf[7]  = 1200u;                /* 0x116489E0 + 8: small width x 2 */
                bf[12] = 1350u | (1080u << 16);/* 0x116489F4 + 8: large preview (1350, 1080) */
                bf[17] = 2700u;                /* 0x11648A08 + 8: large width x 2 */
                *(volatile u32 *)(copy + 0x1FCu) = (u32)s54;
            }
        }
#endif
        BTP(c)->a43_copy = (u32)copy;
        BTP(c)->a43_loaded = 1u;                               /* the active groups hold 4:3 */
    }
    if (BTP(c)) {
        BTP(c)->a43_status = status;
        if (status != 1u) BTP(c)->a43_sel = 0u;
        a43_apply(c);
    }
    if (log) { log[0] = 0x46333441u; log[1] = status; log[2] = (u32)copy; }   /* 'A43F' */
    return status;
}
#endif

#ifdef ASPECT43_ROW
/* A60 (2026-11-23): with the A60 firmware the "Choose image area" page (81, header 0xC1876980) shows its stock
 * fifth row 0x17AE (Z5 hides it: it is the 5:4 slot, OK sets 0x402 = 2) and image area 2 is a 4:3 crop
 * (research/aspect/z5_area3_fw.py). The row's stock text id 0x4C2 is "Disable"; give it our own text slot 265
 * (free: 262/263 Bulb rows, 264 mechanical sound). Rows are copied to the heap; key maps stay stock.
 * Only when the firmware carries the A60 aspect-kind edit (0x10190590 = movs r0, #3). */
#define AREA_HDR      0xC1876980u
#define AREA_ROWS     0x114EE8ECu
#define AREA_DISP     0x1153DE6Cu
#define AREA_COUNT    0x00050005u
#define AREA_ROW43    2u
#define AREA_SLOT43   265u
static u32 install_area43(cm_t *c)
{
    volatile u32 *hdr = (volatile u32 *)AREA_HDR;
    if (*(volatile u16 *)0x10190590u != 0x2003u) return 40u;          /* not the A60 firmware */
    if (hdr[3] != AREA_ROWS || hdr[4] != AREA_DISP || hdr[5] != AREA_COUNT) return 41u;
    u32 *rows = (u32 *)z5_alloc(5u * ROW_SIZE, 0);
    if (!rows) return 42u;
    copy_words(rows, (const u32 *)AREA_ROWS, 5u * ROW_WORDS);
    if (rows[AREA_ROW43 * ROW_WORDS] != 0x4C2u || rows[AREA_ROW43 * ROW_WORDS + 6u] != 0x17AEu) return 43u;
    rows[AREA_ROW43 * ROW_WORDS] = AREA_SLOT43;
    rows[AREA_ROW43 * ROW_WORDS + 4u] = (rows[AREA_ROW43 * ROW_WORDS + 4u] & ~(F_ASCII | F_UTF16)) | ((c->hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII);
    if (c->hans) {
        d7_menu_set((const u16 *)u"4:3   (32x24)", AREA_SLOT43, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        d2_ascii_set("4:3   (32x24)", AREA_SLOT43, 0u);
    }
    hdr[3] = (u32)rows;                        /* same count and key maps: only the row text changes */
    return 1u;
}
#endif

/* Only with the two firmware gates; otherwise the masks stay as they are. */
static void enable_dual_display(cm_t *c)
{
    volatile u32 *masks = (volatile u32 *)HIST_MASKS;
    if (*(volatile u32 *)HOOK_SAMPLING != HOOK_JUMP || *(volatile u32 *)HOOK_WIDGET != HOOK_JUMP) return;
    for (u32 i = 0; i < HIST_COUNT; i++)
        if (masks[i] != HIST_STOCK) return;
    for (u32 i = 0; i < HIST_COUNT; i++) masks[i] = HIST_DUAL;
    c->dual = 1u;
}

static void hook_release(cm_t *c)
{
    volatile u32 *slot = (volatile u32 *)SLOT_C;
    u32 cb = img_addr(c, release_cb);
    u32 cur = *slot;
    if (cur != cb && cur >= CODE_LO && cur < CODE_HI) {
        c->orig = cur;
        *slot = cb;
    }
}

#if defined(B50_DATE_STAMP) && !defined(B51_GROUP_MENU)
static u32 stamp_load_config(const char *path)
{
    u32 file[16], length = 0u, style = 0u;
    u8 data[5];
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, path);
    if ((u32)FW(open_fn, FW_OPEN)(file, 0u, 0u) != FS_OPEN_OK) return 0u;
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 && length >= 3u &&
        length <= sizeof(data) && FW(readat_fn, FW_READAT)(file, data, 0u, length) == 1 &&
        (length == 3u || (length == 4u && data[3] == '\n') ||
         (length == 5u && data[3] == '\r' && data[4] == '\n')) &&
        data[0] >= '1' && data[0] <= '5' && data[1] >= '0' && data[1] <= '3' &&
        (data[2] == '0' || data[2] == '1')) {
        style = (u32)(data[0] - '0') | ((u32)(data[1] - '0') << 3) |
            ((u32)(data[2] - '0') << 5);
    }
    FW(close_fn, FW_CLOSE)(file);
    return style;
}
#endif

static void first_run(cm_t *c)
{
    u32 cur = *(volatile u32 *)SLOT_C;
    init_strings(c);
#ifdef BULB_MENU
    {
        u32 *b = (u32 *)z5_alloc(sizeof(bt_t), 0);
        if (b) for (u32 i = 0; i < sizeof(bt_t) / 4u; i++) b[i] = 0u;
        c->burst_viewall_off = (u32)b;
    }
#endif
    cfg_defaults(c);
    cfg_load(c); /* Later GUI callbacks retry with elapsed time, not a tight loop. */
#ifdef B51_GROUP_MENU
    c->date_stamp_drive = 'A';
    u32 stamp = b51_read_stamp("A:\\SHUTTER\\Z5STAMP.CFG");
    if (!stamp) {
        stamp = b51_read_stamp("B:\\SHUTTER\\Z5STAMP.CFG");
        if (stamp) c->date_stamp_drive = 'B';
    }
    if (!stamp) {
        stamp = b51_read_stamp("A:\\Z5STAMP.CFG");
        if (!stamp) {
            stamp = b51_read_stamp("B:\\Z5STAMP.CFG");
            if (stamp) c->date_stamp_drive = 'B';
        }
    }
    c->date_stamp_style = stamp ? (u8)stamp : (2u | STAMP_DISABLED);
#ifdef B82_HOLD
    /* Same card as the stamp settings (the menu saves there); default off. */
    if (b82_read_hold(c->date_stamp_drive == 'B' ? "B:\\SHUTTER\\Z5HOLD.CFG" : "A:\\SHUTTER\\Z5HOLD.CFG") == 2u)
        c->date_stamp_drive |= B82_HOLD_ON;
#endif
#ifdef SKIN_F5
    {
        u32 skin = f5_read_skin((c->date_stamp_drive & F5_DRIVE_MASK) == 'B' ? "B:\\SHUTTER\\Z5SKIN.CFG"
                                                                           : "A:\\SHUTTER\\Z5SKIN.CFG");
        if (skin >= 2u) c->date_stamp_drive |= (u8)((skin - 1u) << F5_LEVEL_SHIFT);
    }
#endif
#elif defined(B50_DATE_STAMP)
    c->date_stamp_style = stamp_load_config("A:\\SHUTTER\\Z5STAMP.CFG");
    if (!c->date_stamp_style) c->date_stamp_style = stamp_load_config("B:\\SHUTTER\\Z5STAMP.CFG");
    if (!c->date_stamp_style) c->date_stamp_style = stamp_load_config("A:\\Z5STAMP.CFG");
    if (!c->date_stamp_style) c->date_stamp_style = stamp_load_config("B:\\Z5STAMP.CFG");
#endif
    c->boot_hook = cur >= CODE_LO && cur < CODE_HI;
    c->phase = PH_DUAL;
    enable_dual_display(c);
    c->hans = CM_HANS;
    c->phase = PH_IMAGE;
    c->image = (u32)z5_img_copy(release_cb, release_cb_end) & ~1u;
    if (!c->image) { c->install = 17u; return; }
#ifdef LIVE_PHOTO
    if (BTP(c)) BTP(c)->lp_worker_fn = img_addr(c, lp_worker_entry);
#endif
#ifdef PXS_CAPTURE
    if (BTP(c)) BTP(c)->pxs_cb = img_addr(c, pxs_read_complete);
    if (BTP(c)) BTP(c)->pxs_job_fn = img_addr(c, pxs_job_entry);
    if (BTP(c)) BTP(c)->pxs_worker_fn = img_addr(c, pxs_worker_entry);
#endif
    c->phase = PH_AUDIO;
    u8 *silent = (u8 *)z5_alloc(SILENT_LEN, 0);
    if (silent) {
        z5_memset(silent, 0, SILENT_LEN);
#if defined(ASYNC_CLIP_LOAD) && defined(BULB_MENU)
        if (z5_audio_init(silent, SILENT_LEN) == 0) {
            c->err = 0;
            if (BTP(c) && (c->on || c->snd_mech)) BTP(c)->clip_pending = 1u;
        }
#elif !defined(CM_SKIP_CLIP)
        if (z5_audio_init(silent, SILENT_LEN) == 0) c->err = load_clip(c);
#else
        if (z5_audio_init(silent, SILENT_LEN) == 0) c->err = 0;
#endif
        else c->err = ERR_AUDIO;
        z5_free(silent);
    } else {
        c->err = ERR_MEM;
    }
#ifndef CM_SKIP_MENU
    c->phase = PH_MENU;
    c->fx = fx_hooks_present();
#ifdef ASPECT43_FX
    install_fx43(c);                           /* A69: 4:3 tables ready; the saved choice applied */
#endif
    c->install = install_menu(c);
#ifdef IMENU_P2
    if (c->vui_install == 1u) imenu_install(c);
#ifdef IMENU_EXT
    if (c->vui_install == 1u) imenu_ext_install(c);
#endif
#endif
    if (c->vui_install == 1u) { vui_label(c); focal_label(c); c->vui_fn = img_addr(c, VUI_ENTRY); }
    hub_labels(c);                             /* group 116 */
    og_menu_install(c);                        /* O2/O3: ninth frame-size row */
    { u32 st = og32_install(c); ogm_t *m = ogm_get(); if (m) m->tab_st = st; }     /* D32: our own menu tab */
#ifdef ASPECT43_ROW
    install_area43(c);                         /* A60: label of the 4:3 row in "Choose image area" */
#endif
    if (c->install == 1u) burst_start(c);      /* burst speed-up task */
#ifdef VUI_DIAG_FOCUS
    if (c->vui_install == 1u) c->vui_tp_fn = img_addr(c, vui_tp_hit);   /* group 91: touch recorder */
#endif
    if (c->fx) {
        c->grid_tab = (u32)z5_alloc(GRID_MODES * GRID_REC, 0);
        if (c->grid_tab) {
            copy_words((u32 *)c->grid_tab, (const u32 *)GRID_TEMPLATE, GRID_MODES * GRID_REC / 4u);
            c->grid_install = install_grid(c);
        }
        fx_apply(c);
        zebra_label(c);
    }
#endif
    c->custom_disp_rc = custom_disp_init(&c->custom_disp, img_addr(c, vui_hist_before_level), &c->vui_hist_sample_calls, &c->custom_flags, c->custom_state ? &((custom_disp_state *)c->custom_state)->j3_on : (u32 *)0, &c->vui_zoom, ogm_get() ? &ogm_get()->dist : &c->vui);
    if (!c->custom_disp_rc) {
        ((void (*)(void *))img_addr(c, custom_apply))(c);
#if defined(BOOT_ANIM) && defined(BOOT_ANIM_MENU)
        if (BTP(c) && !BTP(c)->boot_anim_on) custom_disp_disable_boot_anim(c->custom_disp);
#endif
    }
}

static void d6_publish_setup_locale(cm_t *c)
{
    u32 p=*(volatile u32 *)Z5_STATE_SLOT;
    if ((p & 7u) || p < RAM_LO || p > RAM_HI - Z5_STATE_SIZE ||
        *(volatile u32 *)Z5_STATE_CHECK != ~p ||
        c->install!=1u || !c->image || !c->entry_row || !c->burst_row ||
        c->phase!=PH_DONE || UI_LANG_RESOURCE > 255u) return;
    const volatile u32 *m=(const volatile u32 *)p;
    if (m[3]!=(u32)c || m[4]!=sizeof(cm_t) ||
        (u32)c < p + Z5_STATE_RESERVED || (u32)c > p + Z5_STATE_SIZE - sizeof(cm_t) ||
        c->d6_locale_last || c->d6_locale_fn || c->d6_locale_check) return;
    u32 f=img_addr(c,d6_setup_locale_commit);
    if (!(f&1u) || f < RAM_LO || f >= RAM_HI) return;
    c->d6_locale_fn=f;
    c->d6_locale_check=~f;
    __asm__ volatile ("dmb ish" ::: "memory");
    c->d6_locale_last=D6_LOCALE_TAG|UI_LANG_RESOURCE;
}

/* The module's block as this anchor describes it, read without writing anything;
 * 0 when it does not look like ours. */
static cm_t *cm_peek(void)
{
    u32 u = *(volatile u32 *)(*(volatile u32 *)Z5_STATE_SLOT + 0x0Cu);
    if (u < RAM_LO || u >= RAM_HI || *(volatile u32 *)u != CM_MAGIC) return 0;
    return (cm_t *)u;
}

/* Why this power-up has no features, kept in unused anchor words: no state block exists
 * in these sessions. Word 3 is the note, words 4-7 the row text (8 UTF-16 characters).
 * X1 a menu draw came first, X2 boot run during a menu, X3 boot run after the window,
 * X4 anchor from an earlier power-up. A = loader tries, 9 = the loader gave up. */
#define STOP_NOTE     0x53540000u
#define STOP_NOTE_MASK 0xFFFF0000u
#define STOP_TEXT     (Z5_ANCHOR + 0x10u)
#define STOP_CHARS    8u

static void note_stop(u32 why)
{
    volatile u32 *a = (volatile u32 *)Z5_ANCHOR;
    if ((a[3] & STOP_NOTE_MASK) == STOP_NOTE) return;       /* keep the first reason */
    u32 tries = 0u;
    if (a[0] == 0u) tries = a[1] == 0xFFFFFFFFu ? 9u : a[1] <= 8u ? a[1] : 0u;
    a[3] = STOP_NOTE | (tries << 8) | why;
}

static void stop_loader(void)
{
    ((volatile u32 *)Z5_ANCHOR)[0] = 0u;       /* valid pair P = 0, ~P = -1: stop */
    ((volatile u32 *)Z5_ANCHOR)[1] = 0xFFFFFFFFu;
}

static u32 puts16(char *dst, u32 cap, u32 pos, const u16 *s)
{
    u16 *w = (u16 *)dst;
    while (*s && pos < cap) w[pos++] = *s++;
    return pos;
}

static int show_stop(z5_ctx *ctx)
{
    u32 note = ((volatile u32 *)Z5_ANCHOR)[3];
    char *line = (char *)STOP_TEXT;
    u32 pos = CM_HANS
        ? puts16(line, STOP_CHARS, 0u, (const u16 *)u"未启用")
        : z5_puts(line, STOP_CHARS, 0u, "NO ");
    pos = z5_puts(line, STOP_CHARS, pos, "X");
    pos = z5_putdec(line, STOP_CHARS, pos, note & 0xFFu);
    pos = z5_puts(line, STOP_CHARS, pos, " A");
    pos = z5_putdec(line, STOP_CHARS, pos, (note >> 8) & 0xFFu);
    z5_row_set_text(ctx->element, line, pos * 2u);
    z5_row_draw(ctx->element, ctx->r1, ctx->r2, ctx->r3);
    return 0;
}

/* A start that has not finished: its progress and how long it has been running. */
static int show_unfinished(z5_ctx *ctx, cm_t *s)
{
    char *line = (char *)STOP_TEXT;
    u32 ms = *(volatile u32 *)CM_MS_CLOCK - s->start_ms, sec = 0u;
    while (ms >= 1000u && sec < 99u) { ms -= 1000u; sec++; }
    u32 pos = CM_HANS
        ? puts16(line, STOP_CHARS, 0u, (const u16 *)u"未完成")
        : z5_puts(line, STOP_CHARS, 0u, "RUN");
    pos = z5_puts(line, STOP_CHARS, pos, "P");
    pos = z5_putdec(line, STOP_CHARS, pos, *(volatile u32 *)&s->phase);
    pos = z5_puts(line, STOP_CHARS, pos, " ");
    pos = z5_putdec(line, STOP_CHARS, pos, sec);
    z5_row_set_text(ctx->element, line, pos * 2u);
    z5_row_draw(ctx->element, ctx->r1, ctx->r2, ctx->r3);
    return 0;
}

int z5_main(z5_ctx *ctx)
{
    int boot = (ctx->sequence & 0xFFu) == SEQ_BOOT;
    /* Camera report 2026-11-08 (group 22): when the first run waited for the card, it
     * could end up in a menu draw and the camera froze hard. The first run now happens
     * only in the boot run of the class seen on camera, never in a menu draw. */
#ifdef CM_TEST_AFTER_MS   /* emulator reproduction only: hold the first run until a menu is up */
    if (!z5_anchor_valid() && boot &&
        (*(volatile u32 *)0xC18EB388u < CM_TEST_AFTER_MS || (ctx->sequence >> 8) != BOOT_CLASS)) {
        ((volatile u32 *)Z5_ANCHOR)[1] = 1u;   /* keep the loader's attempts */
        return 1;
    }
#endif
    if (!z5_anchor_valid()) {
        /* Camera report 2026-11-09: after a standby wake the module never started, because
         * the first draw that reached here was not class 4 and the old rule stopped the
         * loader for good. Now only a menu stops it (group 22/25 froze with the first run
         * inside a menu draw): the shooting page may start from any class. */
        u32 page = *(volatile u32 *)CURRENT_PAGE;
        u32 cls = ctx->sequence >> 8;
        /* Camera report 2026-11-09 (group 29): the first run came late, while a menu was
         * opening (the entry row appeared only after re-entering the menu), and the camera
         * froze on returning to shooting. All three freezes had a missing entry row, so a
         * start after the power-up window is refused: no features this session, no freeze. */
        if (!boot || page == PAGE_MENU || *(volatile u32 *)CM_MS_CLOCK >= CM_START_WINDOW_MS) {
            note_stop(!boot ? 1u : page == PAGE_MENU ? 2u : 3u);
            stop_loader();
            return boot ? 1 : show_stop(ctx);
        }
        if (cls != BOOT_CLASS && page != PAGE_SHOOTING) return 1;   /* the loader retries */
    } else if (!boot) {
        /* A menu draw never starts or joins a first run, and never writes through an
         * anchor it cannot trust. The anchor lies in RAM that boot does not clear, while
         * the SETUP header is re-initialised at every boot: stock rows with a finished
         * install mean the anchor came from an earlier power-up. */
        cm_t *s = cm_peek();
        if (!s) {                              /* X5: valid anchor, block not recognised */
            note_stop(5u);
            return show_stop(ctx);
        }
        if (*(volatile u32 *)&s->phase != PH_DONE) return show_unfinished(ctx, s);
        if (s->install == 1u && ((volatile u32 *)SETUP_HDR)[3] == SETUP_ROWS) {
            note_stop(4u);
            stop_loader();
            return show_stop(ctx);
        }
    }
    cm_t *c = (cm_t *)z5_state_user(sizeof(cm_t));
    if (!c) return 1;
    if (c->magic != CM_MAGIC) {                /* block is zeroed on first use */
        *(volatile u32 *)&c->phase = PH_CFG;   /* before the magic: a draw on another task
                                                * must see an unfinished start */
        *(volatile u32 *)&c->magic = CM_MAGIC;
        c->boot_class = ctx->sequence >> 8;
        c->start_ms = *(volatile u32 *)CM_MS_CLOCK;
        first_run(c);
        c->took_ms = *(volatile u32 *)CM_MS_CLOCK - c->start_ms;
#ifdef CM_TEST_STUCK_PHASE   /* emulator check of the unfinished-start row only */
        *(volatile u32 *)&c->phase = CM_TEST_STUCK_PHASE;
#else
        *(volatile u32 *)&c->phase = PH_DONE;
        d6_publish_setup_locale(c);
#endif
    }
    if (c->image) hook_release(c);
    if (boot) return 1;                        /* never touch the boot widget */

    /* MY MENU row, one line in either language. Healthy: type, start time + duration (ms),
     * play requests. Otherwise the codes: D<level-page histogram> E<clip> I<install>
     * C<MENU.DAT> P<start progress> B<draw class of the start>. */
    char *line = c->text;
    if (!c->custom_disp_rc) {
        line = c->hist_text;
        u32 count = custom_disp_format(c->custom_disp, line, 48u);
        count = z5_puts(line, 48u, count, " H");
        count = z5_puthex(line, 48u, count, c->vui_hist_sample_max > 0xFFFu ? 0xFFFu : c->vui_hist_sample_max, 3u);
        count = z5_puts(line, 48u, count, " S");
        count = z5_puthex(line, 48u, count, c->vui_hist_sample_state, 1u);
        z5_row_set_text(ctx->element, line, count * 2u);
        z5_row_draw(ctx->element, ctx->r1, ctx->r2, ctx->r3);
        return 0;
    }
    u32 pos = z5_puts(line, TEXT_CHARS, 0u, "AE");
    pos = z5_puthex(line, TEXT_CHARS, pos, (u32)(-c->custom_disp_rc), 2u);
    pos = z5_puts(line, TEXT_CHARS, pos, " ");
    u32 hans = CM_HANS;
    if (c->dual && !c->err && c->install == 1u && !c->cfg_state) {
#ifdef VUI_DIAG         /* oldest first: application.ui.target, then the entries seen in the quality-label area */
        {
            /* Read-only search for the stock histogram: 256 words, all below 2^20, most of them non-zero, going up
               and down (a lookup table only rises). Only around the histogram state block at 0xC2028094 (the Z6II
               counterpart keeps its 256 counts inside that block). Shows the two best windows as
               (address - 0xC2026000) / 4 and their sums. */
            const volatile u32 *m = (const volatile u32 *)0xC2026000u;
            u32 i, nz = 0u, big = 0u, dec = 0u, sum = 0u, prev = 0u;
            u32 a1 = 0u, n1 = 0u, s1 = 0u, a2 = 0u, n2 = 0u, s2 = 0u;
            for (i = 0u; i < 0x1800u; i++) {
                u32 v = m[i];
                if (v) nz++;
                if (v >= 0x100000u) big++; else sum += v;
                if (i && v < prev) dec++;
                if (i >= 256u) {
                    u32 o = m[i - 256u], op = m[i - 257u];
                    if (o) nz--;
                    if (o >= 0x100000u) big--; else sum -= o;
                    if (o < op) dec--;
                }
                prev = v;
                if (i >= 256u && !big && dec >= 16u && sum >= 4096u && nz >= 64u) {
                    u32 at = i - 255u;
                    if (nz > n1) {
                        if (at - a1 >= 256u && a1 - at >= 256u) { a2 = a1; n2 = n1; s2 = s1; }
                        a1 = at; n1 = nz; s1 = sum;
                    } else if (nz > n2 && at - a1 >= 256u && a1 - at >= 256u) {
                        a2 = at; n2 = nz; s2 = sum;
                    }
                }
            }
            pos = z5_puts(line, TEXT_CHARS, pos, "A");
            pos = z5_putdec(line, TEXT_CHARS, pos, a1);
            pos = z5_puts(line, TEXT_CHARS, pos, " S");
            pos = z5_putdec(line, TEXT_CHARS, pos, s1);
            pos = z5_puts(line, TEXT_CHARS, pos, " B");
            pos = z5_putdec(line, TEXT_CHARS, pos, a2);
            pos = z5_puts(line, TEXT_CHARS, pos, " S");
            pos = z5_putdec(line, TEXT_CHARS, pos, s2);
            z5_row_set_text(ctx->element, line, pos * 2);
            z5_row_draw(ctx->element, ctx->r1, ctx->r2, ctx->r3);
            return 0;
        }
#endif
#ifdef VUI_DIAG_FOCUS   /* one red-ish shooting-page draw per opening: n/N kind x y w h colour */
        {
            pos = z5_puts(line, TEXT_CHARS, pos, "A");
            pos = z5_putdec(line, TEXT_CHARS, pos, c->vui_af);
            {   /* draw-call recorder (patch_card_78.py) */
#ifdef VUI_DIAG_AUTOWRITE
                if (!c->dg_writes && c->dg_res == 0u) {
                    diag_write(c);                 /* emulator only */
#ifdef B5_RAMDUMP
                    b5_request(c);         /* B5: exercise the RAM image in the emulator (record path unmapped there) */
#endif
                }
#endif
                pos = z5_puts(line, TEXT_CHARS, pos, " W");
                pos = z5_putdec(line, TEXT_CHARS, pos, c->dg_writes);
                pos = z5_puts(line, TEXT_CHARS, pos, " R");
                pos = z5_putdec(line, TEXT_CHARS, pos, c->dg_res);
                if (c->dg_ec) {                /* group 107: the failing create-open */
                    pos = z5_puts(line, TEXT_CHARS, pos, " X");
                    pos = z5_puthex(line, TEXT_CHARS, pos, c->dg_ec, 8u);
                    pos = z5_puts(line, TEXT_CHARS, pos, "/");
                    pos = z5_puthex(line, TEXT_CHARS, pos, c->dg_ef, 4u);
                }
                pos = z5_puts(line, TEXT_CHARS, pos, " U");   /* group 107: seconds since power-up */
                pos = z5_putdec(line, TEXT_CHARS, pos, *(volatile u32 *)CM_MS_CLOCK / 1000u);
                pos = z5_puts(line, TEXT_CHARS, pos, " F");
                pos = z5_putdec(line, TEXT_CHARS, pos, c->dg_frozen);
                pos = z5_puts(line, TEXT_CHARS, pos, " T");
                pos = z5_putdec(line, TEXT_CHARS, pos, c->vui_tp_n);
                pos = z5_puts(line, TEXT_CHARS, pos, "/");
                pos = z5_putdec(line, TEXT_CHARS, pos, c->vui_tp_i);
            }
            z5_row_set_text(ctx->element, line, pos * 2);
            z5_row_draw(ctx->element, ctx->r1, ctx->r2, ctx->r3);
            return 0;
        }
#endif
#ifdef CM_ORIENT_TEST   /* read-only: stock orientation getter and the two words it reads */
        pos = z5_puts(line, TEXT_CHARS, pos, "ORI ");
        pos = z5_putdec(line, TEXT_CHARS, pos, FW(read_fn, 0x101EA71Eu)(0));
        pos = z5_puts(line, TEXT_CHARS, pos, " S");
        pos = z5_putdec(line, TEXT_CHARS, pos, *(volatile u32 *)(0xC1D4126Cu + 0x1A4u));
        pos = z5_puts(line, TEXT_CHARS, pos, " M");
        pos = z5_putdec(line, TEXT_CHARS, pos, *(volatile u32 *)(0xC1807DDCu + 0xCu));
        z5_row_set_text(ctx->element, line, pos * 2);
        z5_row_draw(ctx->element, ctx->r1, ctx->r2, ctx->r3);
        return 0;
#endif
        if (hans) {
            pos = puts16(line, TEXT_CHARS, pos, (const u16 *)u"正常 类型");
        } else {
            pos = z5_puts(line, TEXT_CHARS, pos, "OK T");
        }
        pos = z5_putdec(line, TEXT_CHARS, pos, c->type);
        if (hans) pos = puts16(line, TEXT_CHARS, pos, (const u16 *)u" 启动");
        else pos = z5_puts(line, TEXT_CHARS, pos, " t");
        pos = z5_putdec(line, TEXT_CHARS, pos, c->start_ms);
        pos = z5_puts(line, TEXT_CHARS, pos, "+");
        pos = z5_putdec(line, TEXT_CHARS, pos, c->took_ms);
        if (hans) pos = puts16(line, TEXT_CHARS, pos, (const u16 *)u" 声");
        else pos = z5_puts(line, TEXT_CHARS, pos, " r");
        pos = z5_putdec(line, TEXT_CHARS, pos, c->reqs);
    } else {
        if (hans) pos = puts16(line, TEXT_CHARS, pos, (const u16 *)u"异常 D");
        else pos = z5_puts(line, TEXT_CHARS, pos, "ERR D");
        pos = z5_putdec(line, TEXT_CHARS, pos, c->dual);
        pos = z5_puts(line, TEXT_CHARS, pos, "E");
        pos = z5_putdec(line, TEXT_CHARS, pos, c->err);
        pos = z5_puts(line, TEXT_CHARS, pos, "I");
        pos = z5_putdec(line, TEXT_CHARS, pos, c->install);
        pos = z5_puts(line, TEXT_CHARS, pos, "C");
        pos = z5_putdec(line, TEXT_CHARS, pos, c->cfg_state);
        pos = z5_puts(line, TEXT_CHARS, pos, "P");
        pos = z5_putdec(line, TEXT_CHARS, pos, c->phase);
        pos = z5_puts(line, TEXT_CHARS, pos, " B");
        pos = z5_putdec(line, TEXT_CHARS, pos, c->boot_class);
    }
    z5_row_set_text(ctx->element, line, pos * 2);
    z5_row_draw(ctx->element, ctx->r1, ctx->r2, ctx->r3);
    return 0;
}
