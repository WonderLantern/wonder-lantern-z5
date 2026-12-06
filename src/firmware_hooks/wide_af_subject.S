/* Z5 C 1.50 Wide-Area AF (L & S) In-Box Subject Detection v11 (B65; v10 = B64, v9 = B63, v8 = B62, v7 = B61, v6 = B59, v5 = B58, v4 = B57)
 *
 * B58: B57 on the camera locked in-box faces but the red wide box vanished (draw_mode 6 draws only subject
 * boxes). Nikon E7 bodies keep the area box and add a subject box. B58 keeps draw_mode 4/3 and hook 4
 * (hook_af_calc, end of file) showed the subject as the extra box of the dynamic-area draw list.
 * B59 (B58 on the camera: the subject box was a filled red/green block, and with several faces in the box
 * the choice kept flipping): hook 4 draws subject + wide box as a two-entry outlined subject-box list, and
 * the search prefers last frame's tracking id (overlay +0x348).
 * B61 (B59 on the camera: stable, but the subject box was red like the wide box): hook 5 gives the subject box
 * the native face-box colour (yellow, green when focused); the wide box keeps red / green.
 * B62: in AF-S, once in focus, only the subject box stays (the wide box is hidden); AF-C keeps both.
 *   Style table 0xC1819DB4 rows come in groups of 5 per focus mode (as Z30 docs/af-frame-colour.md):
 *   AF-S 0-4, AF-C 5-9, AF-F 10-14, MF 15-17; each: AF idle, special, working, in focus, not in focus.
 * B63 (B62 on the camera: the box kept jittering where the stock box is steady): hook 3 freezes the shown
 *   box while AF-S is in focus and otherwise moves it only past a dead band (detector coordinates jitter by
 *   1-2 cells every frame); the shown box lives in overlay +0x344 (packed half cells) next to its id.
 * B64 (B63 on the camera still jittered; PTP series: raw cx/cy +-1 cell, but the face is missing from the
 *   table in 9 of 60 samples, and each miss cleared the box and the dead band): a missing subject keeps its
 *   box and id for up to 12 frames (count in the top byte of +0x348).
 * B65 (B64 on the camera jittered as much: PTP showed the face in every sample, +-1 cell, and the shown box
 *   following each move): the stock publish 0x10365498 copies the producer's whole overlay over +0x344/+0x348
 *   before hook 3 runs, so B59-B64 never kept any state across frames. Hook 6 (end of file) carries the two
 *   words across that copy in wide modes.
 *
 * B55 on the camera (PTP readout 2026-12-02, research/af/HANDOFF-wide-area-subject-20261202.md section 3):
 * the hooks run, but in Wide-L/S the subject struct 0xC238177C holds no face rects (all zero), so nothing
 * was ever "in the box". The live detector table 0xC25A02C4 is fresh every frame (valid=1, 11 items,
 * 384x256 coordinates, item[0] centred in the red box).
 *
 * B57: hooks 2 and 3 read 0xC25A02C4 through find_live_subject_in_box:
 *   - table: +0x0A/+0x0C u16 detector width/height, +0x34 valid, +0x38 count,
 *     items at +0x3C, 0x40 bytes each: +0x04 u8 type (1..4), +0x06/+0x08/+0x0A/+0x0C s16 cx, cy, w, h;
 *   - first item (table order = Nikon's priority) whose centre, scaled to sensor units, lies in the wide box;
 *   - its rect (cx - w/2 .. +w, clipped to the detector frame) scaled to sensor units.
 * Hook 3 (LiveView OSD): on hit, the rect goes to both overlay copies (+0xB4..+0xBF, +0x340 = 1) and
 *   draw_mode 6 (yellow box); on miss the red wide box stays (r4 unchanged).
 * Hook 2 (half-press AF target): on hit, the rect is written to 0xC238177C +0x42 (and +0x3E/+0x40 sensor
 *   size), +0x24 = 0 (not an eye), +0x25 = 1, and 0x10194ABC is called as mode 6 with r9 = 1, so the stock
 *   copy at 0x10194DE0 sends the subject rect to the AF target; on miss the stock wide box is used.
 * Eyes (a4 = 2) are not used yet: the eye sub-record offsets are not camera-verified.
 * Sensor units: LV overlay +0xA8/+0xAA (6016 x 4016 in FX); 0 falls back to 6016 x 4016.
 * Division: udiv (Cortex-A7 has the integer divide extension).
 *
 * camera_verified: false (verified offline with Unicorn).
 */
    .syntax unified
    .thumb
    .text

    .equ DETECT_GATE_STR_R1,      0x10072FD0  /* adr r1, #0x210 at 0x10072DBE */
    .equ DETECT_GATE_FALLTHROUGH, 0x10072DC1
    .equ DETECT_GATE_ALLOW,       0x10072DD3

    .equ AF_TARGET_STRUCT,        0xC23835F8
    .equ AF_USE_SUBJECT_FN,       0x10194ABD
    .equ AF_PACK_RESUME,          0x10194D53

    .equ LIVE_RES_TABLE,          0xC25A02C4
    .equ LV_OVERLAY_SRC,          0xC1FA080C
    .equ LV_OVERLAY_COPY,         0xC1FA1944
    .equ UI_GET_SETTING_FN,       0x10456099
    .equ DEFAULT_SENSOR_WH,       0x0FB01780  /* 4016 << 16 | 6016 */
    .equ MAX_ITEMS,               16
    .equ NO_ID,                   0xFFFFFFFF
    .equ PREF_ID_OFF,             0x348       /* overlay word: shown tracking id (B59), top byte = hold count (B64) */
    .equ HOLD_FRAMES,             12          /* B64: frames a missing subject keeps its box */

    .equ OSD_STATE_STRUCT,        0xC1819D28
    .equ OSD_RESUME_CMP4,         0x1036569F  /* cmp r4, #8 */
    .equ OSD_RESUME_EQ,           0x103656AD  /* strb r4, [r5, #2] */

/* --------------------------------------------------------------------------
 * Hook 1: 0x10072DB6 (nop) + 0x10072DB8 (4-byte aligned, 8B jump)  -- unchanged from B55
 *   Displaced: 0x10072DB6..0x10072DBF:
 *     cmp r6, #6; str.w r9, [r0, #0xf58]; beq 0x10072dd2; adr r1, #0x210
 * -------------------------------------------------------------------------- */
    .balign 4
    .global hook_detect_gate
    .thumb_func
hook_detect_gate:
    str.w   r9, [r0, #0xF58]
    cmp     r6, #6                  /* Auto-area AF */
    beq     1f
    cmp     r6, #4                  /* Wide-area AF (L) */
    beq     1f
    cmp     r6, #3                  /* Wide-area AF (S) */
    beq     1f
    ldr     r1, =DETECT_GATE_STR_R1 /* emulate adr r1, #0x210 at 0x10072DBE */
    ldr     pc, =DETECT_GATE_FALLTHROUGH
1:  ldr     pc, =DETECT_GATE_ALLOW

/* --------------------------------------------------------------------------
 * sensor_wh: r0 = sensor width, r1 = sensor height (LV overlay +0xA8/+0xAA, default 6016 x 4016).
 *   Clobbers r0, r1 only.
 * -------------------------------------------------------------------------- */
    .balign 4
    .thumb_func
sensor_wh:
    ldr     r1, =LV_OVERLAY_SRC
    ldr     r0, [r1, #0xA8]
    lsrs    r1, r0, #16
    beq     1f
    uxth    r0, r0
    cbz     r0, 1f
    bx      lr
1:  ldr     r0, =DEFAULT_SENSOR_WH
    lsrs    r1, r0, #16
    uxth    r0, r0
    bx      lr

/* --------------------------------------------------------------------------
 * find_live_subject_in_box
 *   In:  r0 = sensor width, r1 = sensor height,
 *        r2 = out {u16 x1, y1, x2, y2 (sensor units); u32 id; u16 x1, y1, x2, y2 (detector units, clipped)}
 *             (20 bytes, written on hit only),
 *        r3 = preferred tracking id (the subject chosen last frame), NO_ID = none,
 *        r6 = wide box {u16 x1, y1, x2, y2} (sensor units)
 *   Pass 0 (only when r3 != NO_ID): the item whose id == r3, if it is still in the box.
 *   Pass 1: the first item in the box (table order = Nikon's priority).
 *   B59: pass 0 keeps the choice stable when several faces are in the box (B58 flipped between them,
 *   since the table order changes from frame to frame).
 *   Out: r0 = 1 hit, 0 miss.  Saves r4..r11.
 * -------------------------------------------------------------------------- */
    .balign 4
    .thumb_func
find_live_subject_in_box:
    push    {r4, r5, r6, r7, r8, r9, r10, r11, lr}
    sub     sp, #16                 /* [sp] pref id, [sp+4] pass, [sp+8] item 0, [sp+12] count */
    str     r3, [sp]
    mov     r8, r0                  /* sw */
    mov     r9, r1                  /* sh */
    mov     r10, r2                 /* out */
    ldr     r4, =LIVE_RES_TABLE
    ldr     r0, [r4, #0x34]         /* valid */
    cmp     r0, #0
    beq     .Lf_miss
    ldr     r5, [r4, #0x38]         /* count */
    cmp     r5, #0
    beq     .Lf_miss
    cmp     r5, #MAX_ITEMS
    bls     1f
    movs    r5, #MAX_ITEMS
1:  ldrh    r11, [r4, #0x0A]        /* rw */
    ldrh    r7, [r4, #0x0C]         /* rh */
    cmp     r11, #0
    beq     .Lf_miss
    cmp     r7, #0
    beq     .Lf_miss
    adds    r4, #0x3C               /* item 0 */
    str     r4, [sp, #8]
    str     r5, [sp, #12]
    movs    r0, #0                  /* pass 0 */
    adds    r1, r3, #1              /* r3 == NO_ID (0xFFFFFFFF)? */
    bne     2f
    movs    r0, #1                  /* no preference: straight to pass 1 */
2:  str     r0, [sp, #4]

.Lf_loop:
    ldr     r0, [sp, #4]
    cmp     r0, #0
    bne     .Lf_any
    ldr     r0, [r4, #0]            /* pass 0: only the preferred id */
    ldr     r1, [sp]
    cmp     r0, r1
    bne     .Lf_next
.Lf_any:
    ldrb    r0, [r4, #4]            /* type 1..4 */
    subs    r0, #1
    cmp     r0, #3
    bhi     .Lf_next
    ldrsh   r0, [r4, #6]            /* cx */
    ldrsh   r1, [r4, #8]            /* cy */
    ldrsh   r2, [r4, #10]           /* w */
    ldrsh   r3, [r4, #12]           /* h */
    cmp     r0, #0
    blt     .Lf_next
    cmp     r1, #0
    blt     .Lf_next
    cmp     r2, #0
    ble     .Lf_next
    cmp     r3, #0
    ble     .Lf_next
    cmp     r0, r11                 /* centre inside the detector frame */
    bhs     .Lf_next
    cmp     r1, r7
    bhs     .Lf_next

    mul     r0, r0, r8
    udiv    r0, r0, r11             /* scx */
    ldrh    r12, [r6, #0]
    cmp     r0, r12
    blo     .Lf_next
    ldrh    r12, [r6, #4]
    cmp     r0, r12
    bhi     .Lf_next
    mul     r1, r1, r9
    udiv    r1, r1, r7              /* scy */
    ldrh    r12, [r6, #2]
    cmp     r1, r12
    blo     .Lf_next
    ldrh    r12, [r6, #6]
    cmp     r1, r12
    bhi     .Lf_next

    /* hit: x1 = max(0, cx - w/2), x2 = min(rw, x1 + w); same for y; then scale */
    ldrsh   r0, [r4, #6]
    asrs    r12, r2, #1
    subs    r0, r0, r12             /* x1 */
    it      lt
    movlt   r0, #0
    adds    r12, r0, r2             /* x2 */
    cmp     r12, r11
    it      hi
    movhi   r12, r11
    strh    r0, [r10, #12]          /* B63: detector-unit rect for the display stabiliser */
    strh    r12, [r10, #16]
    mul     r0, r0, r8
    udiv    r0, r0, r11
    mul     r12, r12, r8
    udiv    r12, r12, r11
    cmp     r12, r0
    it      ls
    addls   r12, r0, #1
    strh    r0, [r10, #0]
    strh    r12, [r10, #4]

    ldrsh   r1, [r4, #8]
    asrs    r12, r3, #1
    subs    r1, r1, r12             /* y1 */
    it      lt
    movlt   r1, #0
    adds    r12, r1, r3             /* y2 */
    cmp     r12, r7
    it      hi
    movhi   r12, r7
    strh    r1, [r10, #14]
    strh    r12, [r10, #18]
    mul     r1, r1, r9
    udiv    r1, r1, r7
    mul     r12, r12, r9
    udiv    r12, r12, r7
    cmp     r12, r1
    it      ls
    addls   r12, r1, #1
    strh    r1, [r10, #2]
    strh    r12, [r10, #6]
    ldr     r0, [r4, #0]            /* tracking id */
    str     r0, [r10, #8]
    movs    r0, #1
    add     sp, #16
    pop     {r4, r5, r6, r7, r8, r9, r10, r11, pc}

.Lf_next:
    adds    r4, #0x40
    subs    r5, #1
    bne     .Lf_loop
    ldr     r0, [sp, #4]            /* end of a pass */
    cmp     r0, #0
    bne     .Lf_miss
    movs    r0, #1                  /* preferred id not in the box: pass 1 */
    str     r0, [sp, #4]
    ldr     r4, [sp, #8]
    ldr     r5, [sp, #12]
    b       .Lf_loop
.Lf_miss:
    movs    r0, #0
    add     sp, #16
    pop     {r4, r5, r6, r7, r8, r9, r10, r11, pc}

/* --------------------------------------------------------------------------
 * Hook 2: 0x10194D34 (4-byte aligned, 12B displaced, runs on AF start / half-press)
 *   r0 = AF_TARGET_STRUCT, r4 = 0xC238177C, r5 = area mode, r8 = a4 (stock), [sp+0x10] = wide box.
 * -------------------------------------------------------------------------- */
    .balign 4
    .global hook_af_target
    .thumb_func
hook_af_target:
    mov     r2, r5
    cmp     r5, #4                  /* Wide-area AF (L)? */
    beq     .Lcheck_wide
    cmp     r5, #3                  /* Wide-area AF (S)? */
    bne     .Lstore_and_call

.Lcheck_wide:
    ldrb.w  r3, [r0, #0x362]        /* a4 cached by hook 3 */
    cbnz    r3, 0f
    mov     r3, r8
0:  cmp     r3, #0                  /* a4 == Off? */
    beq     .Lstore_and_call
    mov     r8, r3

    push    {r0, r1, r2, r3, r6, r7, lr}
    sub     sp, #20                 /* out rect + id + detector rect */
    add     r6, sp, #(20 + 0x1C + 0x10)  /* r6 -> caller's [sp+0x10] wide box */
    bl      sensor_wh
    mov     r2, sp
    ldr     r3, =LV_OVERLAY_SRC
    ldr.w   r3, [r3, #PREF_ID_OFF]  /* B59: the subject hook 3 is showing */
    adds    r12, r3, #1
    it      ne
    bicne   r3, r3, #0xFF000000     /* B64: top byte = hold counter */
    bl      find_live_subject_in_box
    cmp     r0, #0
    beq     .Lno_hit

    ldrh    r0, [sp, #0]
    strh    r0, [r4, #0x42]
    ldrh    r0, [sp, #2]
    strh    r0, [r4, #0x44]
    ldrh    r0, [sp, #4]
    strh    r0, [r4, #0x46]
    ldrh    r0, [sp, #6]
    strh    r0, [r4, #0x48]
    bl      sensor_wh
    strh    r0, [r4, #0x3E]         /* reference size the stock copy sends with the rect */
    strh    r1, [r4, #0x40]
    movs    r0, #0
    strb.w  r0, [r4, #0x24]         /* not an eye */
    movs    r0, #1
    strb.w  r0, [r4, #0x25]         /* subject detected */
    add     sp, #20
    pop     {r0, r1, r2, r3, r6, r7, lr}
    movs    r1, #0
    cmp     r8, #3                  /* a4 == 3 (Animal)? */
    bne     2f
    movs    r1, #1
2:  mov.w   r9, #1
    movs    r2, #6
    b       .Lstore_and_call

.Lno_hit:
    add     sp, #20
    pop     {r0, r1, r2, r3, r6, r7, lr}
    movs    r1, #0
    mov.w   r9, #0
    mov     r2, r5

.Lstore_and_call:
    strb    r1, [r0, #0x10]
    strb.w  r5, [r0, #0x361]
    strb.w  r9, [r0, #0x360]

    ldrb.w  r0, [r4, #0x25]
    str     r0, [sp]
    mov     r0, r2
    ldr     r1, [sp, #4]
    mov     r2, r9
    ldrb.w  r3, [r4, #0x24]
    ldr     r12, =AF_USE_SUBJECT_FN
    blx     r12
    ldr     pc, =AF_PACK_RESUME

/* --------------------------------------------------------------------------
 * Hook 3: 0x10365694 (4-byte aligned, 8B displaced)
 *   0x10365692 (`ldr r5, =0xC1819D28`) already ran before entering here.
 *   Displaced 0x10365694..0x1036569B:
 *     ldrb r0, [r5, #2]; cmp r0, r4; beq 0x103656ac; cmp r0, #7
 *   (0x1036569C `beq 0x103656ac` is handled here before resuming at 0x1036569E.)
 * -------------------------------------------------------------------------- */
    .balign 4
    .global hook_osd_mode
    .thumb_func
hook_osd_mode:
    cmp     r4, #4                  /* Wide-L? */
    beq     .Losd_wide
    cmp     r4, #3                  /* Wide-S? */
    bne     .Losd_done

.Losd_wide:
    push    {r0, r1, r2, r3, r5, r6, r7, lr}
    sub     sp, #20                 /* out rect + id + detector rect */
    /* Read a4 (0x1103) via the UI setting getter and cache it at [0xC23835F8+0x362] */
    movw    r0, #0x1103
    ldr     r12, =UI_GET_SETTING_FN
    blx     r12
    uxtb    r0, r0
    ldr     r5, =AF_TARGET_STRUCT
    strb.w  r0, [r5, #0x362]
    cmp     r0, #0                  /* a4 == Off */
    beq     .Losd_no_hit

    ldr     r6, =LV_OVERLAY_SRC
    adds    r6, #0xAC               /* red wide box */
    bl      sensor_wh
    mov     r2, sp
    ldr     r3, =LV_OVERLAY_SRC
    ldr.w   r3, [r3, #PREF_ID_OFF]  /* B59: keep last frame's subject while it stays in the box */
    adds    r12, r3, #1
    it      ne
    bicne   r3, r3, #0xFF000000     /* B64: top byte = hold counter */
    bl      find_live_subject_in_box
    cmp     r0, #0
    beq     .Losd_miss

    /* B63 display stabiliser. [sp+0..7] fresh sensor rect, [sp+8] id, [sp+12..19] detector rect (u16).
     * The shown rect is kept in overlay +0x344 as 4 bytes (x1, y1, x2, y2 in half detector units); +0x348 is
     * its tracking id (NO_ID = nothing shown). The stock code leaves +0x344/+0x348 alone in wide modes.
     *   - AF-S in focus (OSD+1 == 1, OSD+8 == 3) and a box was shown: keep that box and id (focus is locked);
     *   - same id and every edge within T = 2 + width/8 half cells of the shown box: keep the shown box;
     *   - otherwise: show the fresh rect.
     * Half-press AF (hook 2) still uses the fresh rect. */
    ldrh    r0, [sp, #12]
    ldrh    r1, [sp, #14]
    ldrh    r2, [sp, #16]
    ldrh    r3, [sp, #18]
    lsrs    r0, r0, #1
    lsrs    r1, r1, #1
    lsrs    r2, r2, #1
    lsrs    r3, r3, #1
    orr     r0, r0, r1, lsl #8
    orr     r0, r0, r2, lsl #16
    orr     r0, r0, r3, lsl #24     /* r0 = fresh rect, packed */
    ldr     r5, =LV_OVERLAY_SRC
    ldr.w   r6, [r5, #PREF_ID_OFF]  /* id shown last frame */
    adds    r1, r6, #1
    beq     .Lst_apply              /* nothing shown */
    bic     r6, r6, #0xFF000000     /* B64: drop the hold counter */
    ldr.w   r7, [r5, #0x344]        /* rect shown last frame */
    ubfx    r1, r7, #0, #8
    ubfx    r2, r7, #16, #8
    cmp     r2, r1
    bls     .Lst_apply
    ubfx    r1, r7, #8, #8
    ubfx    r2, r7, #24, #8
    cmp     r2, r1
    bls     .Lst_apply
    ldr     r1, =OSD_STATE_STRUCT
    ldrb    r2, [r1, #1]
    cmp     r2, #1                  /* AF-S */
    bne     .Lst_deadband
    ldrb    r2, [r1, #8]
    cmp     r2, #3                  /* in focus */
    bne     .Lst_deadband
    mov     r0, r7                  /* locked: keep box and id */
    str     r6, [sp, #8]
    b       .Lst_apply
.Lst_deadband:
    ldr     r1, [sp, #8]
    cmp     r1, r6
    bne     .Lst_apply              /* another subject: jump to it */
    ubfx    r1, r7, #0, #8
    ubfx    r2, r7, #16, #8
    subs    r2, r2, r1
    lsrs    r2, r2, #3
    adds    r2, #2                  /* T */
    movs    r3, #0
.Lst_edge:
    lsr.w   r1, r0, r3
    uxtb    r1, r1
    lsr.w   r12, r7, r3
    uxtb    r12, r12
    subs    r1, r1, r12
    it      mi
    rsbmi   r1, r1, #0
    cmp     r1, r2
    bhi     .Lst_apply              /* moved: show the fresh rect */
    adds    r3, #8
    cmp     r3, #32
    blo     .Lst_edge
    mov     r0, r7                  /* within the dead band: keep the shown box */
.Lst_apply:
    mov     r7, r0                  /* rect to show, packed */
    bl      sensor_wh               /* r0 = sw, r1 = sh */
    ldr     r6, =LIVE_RES_TABLE
    ldrh    r2, [r6, #0x0A]         /* rw */
    ldrh    r3, [r6, #0x0C]         /* rh */
    cmp     r2, #0                  /* B64: a held box may be shown while the table is empty */
    it      eq
    moveq   r2, #384
    cmp     r3, #0
    it      eq
    moveq   r3, #256
    ubfx    r6, r7, #0, #8
    lsls    r6, r6, #1
    mul     r6, r6, r0
    udiv    r6, r6, r2
    strh    r6, [sp, #0]            /* x1 */
    ubfx    r6, r7, #16, #8
    lsls    r6, r6, #1
    mul     r6, r6, r0
    udiv    r6, r6, r2
    ldrh    r12, [sp, #0]
    cmp     r6, r12
    it      ls
    addls   r6, r12, #1
    strh    r6, [sp, #4]            /* x2 */
    ubfx    r6, r7, #8, #8
    lsls    r6, r6, #1
    mul     r6, r6, r1
    udiv    r6, r6, r3
    strh    r6, [sp, #2]            /* y1 */
    ubfx    r6, r7, #24, #8
    lsls    r6, r6, #1
    mul     r6, r6, r1
    udiv    r6, r6, r3
    ldrh    r12, [sp, #2]
    cmp     r6, r12
    it      ls
    addls   r6, r12, #1
    strh    r6, [sp, #6]            /* y2 */

    /* Both overlay copies: +0xB4 sensor ref, +0xB8..+0xBF rect, +0x340 count 1, +0x344 shown rect (packed),
     * +0x348 its tracking id. draw_mode stays 4/3 (red wide box); hook_af_calc adds this rect as a second box. */
    bl      sensor_wh
    orr     r0, r0, r1, lsl #16
    ldr     r1, [sp, #0]            /* x1, y1 */
    ldr     r2, [sp, #4]            /* x2, y2 */
    movs    r3, #1
    mov     r6, r7                  /* shown rect, packed */
    ldr     r5, =LV_OVERLAY_SRC
    str     r0, [r5, #0xB4]
    str     r1, [r5, #0xB8]
    str     r2, [r5, #0xBC]
    str.w   r3, [r5, #0x340]
    str.w   r6, [r5, #0x344]
    ldr     r7, [sp, #8]            /* shown id */
    str.w   r7, [r5, #PREF_ID_OFF]
    ldr     r5, =LV_OVERLAY_COPY
    str     r0, [r5, #0xB4]
    str     r1, [r5, #0xB8]
    str     r2, [r5, #0xBC]
    str.w   r3, [r5, #0x340]
    str.w   r6, [r5, #0x344]
    str.w   r7, [r5, #PREF_ID_OFF]

    add     sp, #20
    pop     {r0, r1, r2, r3, r5, r6, r7, lr}
    b       .Losd_done              /* B58: keep r4 = 4/3, the red wide box stays */

.Losd_miss:
    /* B64: the detector table drops the face now and then (camera B63, still scene: absent in 9 of 60
     * samples), and B63 cleared the box and the dead band each time -> flicker and jumps. Keep showing the
     * last box (and its id) for up to HOLD_FRAMES frames; the count is the top byte of +0x348. */
    ldr     r5, =LV_OVERLAY_SRC
    ldr.w   r6, [r5, #PREF_ID_OFF]
    adds    r1, r6, #1
    beq     .Losd_no_hit            /* nothing shown */
    lsrs    r1, r6, #24
    cmp     r1, #HOLD_FRAMES
    bhs     .Losd_no_hit            /* lost for good */
    ldr.w   r7, [r5, #0x344]
    ubfx    r2, r7, #0, #8
    ubfx    r3, r7, #16, #8
    cmp     r3, r2
    bls     .Losd_no_hit
    ubfx    r2, r7, #8, #8
    ubfx    r3, r7, #24, #8
    cmp     r3, r2
    bls     .Losd_no_hit
    adds    r1, #1
    bfi     r6, r1, #24, #8
    str     r6, [sp, #8]            /* id with the hold count */
    mov     r0, r7
    b       .Lst_apply

.Losd_no_hit:
    /* B58: no subject in the box (or a4 off): count 0 in both copies, the stock value in wide modes,
     * so hook_af_calc never shows a stale box. */
    movs    r0, #0
    mov.w   r1, #NO_ID              /* B59: forget the chosen subject */
    ldr     r5, =LV_OVERLAY_SRC
    str.w   r0, [r5, #0x340]
    str.w   r1, [r5, #PREF_ID_OFF]
    ldr     r5, =LV_OVERLAY_COPY
    str.w   r0, [r5, #0x340]
    str.w   r1, [r5, #PREF_ID_OFF]
    add     sp, #20
    pop     {r0, r1, r2, r3, r5, r6, r7, lr}

.Losd_done:
    /* r5 = 0xC1819D28 (loaded by 0x10365692 and preserved) */
    ldrb    r0, [r5, #2]
    cmp     r0, r4
    beq     3f
    cmp     r0, #7
    beq     3f
    ldr     pc, =OSD_RESUME_CMP4    /* 0x1036569E: cmp r4, #8 */
3:  ldr     pc, =OSD_RESUME_EQ      /* 0x103656AC: strb r4, [r5, #2] */

/* --------------------------------------------------------------------------
 * Hook 4 (B58, B59): entry of the per-display LiveView AF frame calculation 0x103647FE(out, overlay, display).
 *   Site 0x103647FE..0x10364807 (10 B): ldr.w pc, [pc, #4]; nop; .word hook_af_calc|1.
 *   Displaced: push.w {r4-r10, lr}; sub sp, #0x60; mov.w r9, #0 (re-run by calc_orig, which resumes at 0x10364808).
 *
 *   The calculation fills, by out+4 (kind, from draw_mode): kinds 1..4 the area rect out+0..+9 (x, y at +0/+2,
 *   w, h at +6/+8), kinds 5..7 the subject list out+0x10 + 10*i (x, y, w, h; count out+0x1B4). The draw-list
 *   builder 0x10470998 shows kind 6 as outlined subject boxes (shape 3) for every list entry, in the colour of
 *   out+0xA (computed from draw_mode, so red / green focus like the wide box).
 *   B58 used kind 2 (dynamic area: area + extra boxes, shape 6): the camera drew the extra box as a filled
 *   block (dynamic-area surrounding points). B59 uses the kind 6 list with two entries instead.
 *
 *   Wide L/S (kind 4/3) with a subject from hook 3 (overlay +0x340 == 1, rect +0xB8..+0xBF non-zero), not in
 *   the zoom path (out+0x1D0 != 1):
 *     1. kind 6 -> run the stock calculation -> subject rect in display units at out+0x10 (entry 0);
 *     2. kind 4/3 -> run it again -> the red wide box at out+0..+9;
 *     3. entry 0 restored, entry 1 = the wide box, count 2, kind 6.
 *   Anything else: the stock calculation unchanged.
 * -------------------------------------------------------------------------- */
    .equ CALC_RESUME,             0x10364809

    .balign 4
    .thumb_func
calc_orig:
    push.w  {r4, r5, r6, r7, r8, r9, r10, lr}
    sub     sp, #0x60
    mov.w   r9, #0
    ldr     pc, =CALC_RESUME

    .balign 4
    .global hook_af_calc
    .thumb_func
hook_af_calc:
    ldrb    r3, [r0, #4]            /* kind */
    cmp     r3, #3
    blo     calc_orig
    cmp     r3, #4
    bhi     calc_orig
    ldrb.w  r3, [r0, #0x1D0]        /* zoom path draws only the area */
    cmp     r3, #1
    beq     calc_orig
    ldr.w   r3, [r1, #0x340]        /* subject count from hook 3 */
    cmp     r3, #1
    bne     calc_orig
    ldr.w   r3, [r1, #0xB8]
    ldr.w   r12, [r1, #0xBC]
    orrs    r3, r3, r12
    beq     calc_orig

    push    {r4, r5, r6, r7, lr}
    sub     sp, #12
    mov     r4, r0
    mov     r5, r1
    mov     r6, r2
    ldrb    r7, [r4, #4]            /* original kind 3/4 */

    movs    r3, #6
    strb    r3, [r4, #4]
    mov     r0, r4
    mov     r1, r5
    mov     r2, r6
    bl      calc_orig               /* subject rect -> out+0x10..+0x19 */
    ldr     r0, [r4, #0x10]
    ldr     r1, [r4, #0x14]
    ldrh    r2, [r4, #0x18]
    str     r0, [sp]
    str     r1, [sp, #4]
    str     r2, [sp, #8]

    strb    r7, [r4, #4]
    mov     r0, r4
    mov     r1, r5
    mov     r2, r6
    bl      calc_orig               /* red wide box -> out+0..+9 */

    ldr     r0, [sp]
    ldr     r1, [sp, #4]
    ldr     r2, [sp, #8]
    str     r0, [r4, #0x10]         /* entry 0: subject */
    str     r1, [r4, #0x14]
    strh    r2, [r4, #0x18]
    ldrh    r0, [r4, #0]            /* entry 1: wide box (x, y, w, h) */
    strh    r0, [r4, #0x1A]
    ldrh    r0, [r4, #2]
    strh    r0, [r4, #0x1C]
    ldrh    r0, [r4, #6]
    strh    r0, [r4, #0x1E]
    ldrh    r0, [r4, #8]
    strh    r0, [r4, #0x20]
    movs    r0, #0
    strh    r0, [r4, #0x22]
    /* B62: AF-S in focus (OSD+1 focus mode 1 = AF-S, OSD+8 style row 3 = in focus, see 0x10364A40):
     * show only the subject box; otherwise (AF-C, not in focus, ...) subject + wide box. */
    movs    r0, #2
    ldr     r1, =OSD_STATE_STRUCT
    ldrb    r2, [r1, #1]
    cmp     r2, #1
    bne     4f
    ldrb    r2, [r1, #8]
    cmp     r2, #3
    bne     4f
    movs    r0, #1
4:  str.w   r0, [r4, #0x1B4]        /* two boxes, or the subject alone */
    movs    r0, #6
    strb    r0, [r4, #4]            /* subject-box list (outlined boxes) */
    add     sp, #12
    pop     {r4, r5, r6, r7, pc}

/* --------------------------------------------------------------------------
 * Hook 5 (B61): colour of the subject box. Site 0x103B42BC (4-byte aligned, 8 B), right after the draw-list
 * builder 0x10470998 returned (r0 = box count) inside 0x103B423C(ctx r4, display sl, ..., out r5).
 *   Displaced: ldr r2, [r7, #0x1c]; mov r9, r0; mov r1, r5; mov r0, r10 -> resume 0x103B42C4.
 *
 *   The builder colours every list entry from out+0xA, the code 0x10364A40 looked up for the current
 *   draw_mode (4/3 -> wide box: red, green when focused). Native face boxes use the draw_mode 6 column of the
 *   same RAM table 0xC1819DB4 (= OSD 0xC1819D28 + 0x8C; u16 per draw_mode, 9 per state row; state = OSD+8):
 *   yellow, green when focused. For the B59 pair (kind 6, >= 1 entry - B62: alone in AF-S focus - while draw_mode is 4/3 - only hook 4
 *   makes that combination) entry 0 = the subject gets the draw_mode 6 colour:
 *     code = low byte of table[state][6]; code 0..5 -> palette index 3, 1, 2, 6, 7, 8 (builder 0x10470A16);
 *     colour = byte [ctx + 0x400 + index] (0x104B53D6); list entry 0 (fp = ctx + 0x40C, 12 B each) +8.
 *   Entry 1 (the wide box) keeps the wide-mode colour.
 * -------------------------------------------------------------------------- */
    .equ COLOR_RESUME,            0x103B42C5
    .equ OSD_STYLE_TABLE_OFF,     0x8C
    .equ MAX_OSD_STATE,           0x11        /* 18 state rows (emulator dump of the stock table) */

    .balign 4
    .global hook_box_color
    .thumb_func
hook_box_color:
    cmp     r0, #1                  /* subject (+ wide box); B62: the subject alone in AF-S focus */
    blo     .Lc_done
    ldrb    r3, [r5, #4]
    cmp     r3, #6
    bne     .Lc_done
    ldr     r3, =OSD_STATE_STRUCT
    ldrb    r12, [r3, #2]           /* draw_mode */
    cmp     r12, #4
    beq     1f
    cmp     r12, #3
    bne     .Lc_done
1:  ldrb    r12, [r3, #8]           /* focus/display state row */
    cmp     r12, #MAX_OSD_STATE
    bhi     .Lc_done
    add     r12, r12, r12, lsl #3   /* row * 9 entries */
    add     r3, r3, r12, lsl #1     /* * 2 bytes */
    ldrb    r12, [r3, #(OSD_STYLE_TABLE_OFF + 6 * 2)]   /* code of draw_mode 6 (face box) */
    cmp     r12, #5
    bhi     .Lc_done
    adr     r3, .Lc_palette_index
    ldrb    r12, [r3, r12]
    add     r12, r12, r4
    ldrb    r12, [r12, #0x400]      /* palette colour, as 0x104B53D6 */
    strb    r12, [r11, #8]          /* list entry 0 = subject */
.Lc_done:
    ldr     r2, [r7, #0x1c]
    mov     r9, r0
    mov     r1, r5
    mov     r0, r10
    ldr     pc, =COLOR_RESUME
    .balign 4
.Lc_palette_index:
    .byte   3, 1, 2, 6, 7, 8, 0, 0

/* --------------------------------------------------------------------------
 * Hook 6 (B65): 0x10365498, the AF-overlay publish entry (only caller 0x1044B48A, r1 = producer's record).
 *   Stock: memcpy(0xC1FA080C, r1, 0x45C); then the per-frame display 0x10365022(1).
 *   B64 on the camera (PTP 2026-12-02): the detector table held the face in every sample (id 22, +-1 cell),
 *   yet the shown box followed every 1-cell move. This memcpy replaces the whole source overlay, +0x344 and
 *   +0x348 included, with the producer's values before hook 3 runs, so hook 3 never saw last frame's box or
 *   id: the B59 id preference, the B63 dead band and the B64 hold all started from nothing every frame.
 *   (PTP only ever read our values, written after the copy.)
 *   Now: keep +0x344/+0x348 in registers across the copy; when the overlay was and still is Wide-L/S (+0x44
 *   3 or 4), put them back. Entering a wide mode from another mode: +0x348 = NO_ID (no previous box).
 *   Other modes: the copy is left exactly as the producer sent it.
 *   Whole function replaced (8 B jump at the 4-byte aligned entry; nothing branches into it).
 * -------------------------------------------------------------------------- */
    .equ MEMCPY_ARM,              0x1019A0A8  /* ARM state: blx with bit 0 clear */
    .equ OSD_FRAME_FN,            0x10365023  /* 0x10365022(r0 = 1: draw from the source overlay) */
    .equ OVERLAY_SIZE,            0x45C

    .balign 4
    .global hook_publish
    .thumb_func
hook_publish:
    push    {r4, r5, r6, r7, r8, lr}
    ldr     r6, =LV_OVERLAY_SRC
    ldrb.w  r7, [r6, #0x44]         /* area mode before the copy */
    ldr.w   r4, [r6, #0x344]        /* shown box (hook 3) */
    ldr.w   r5, [r6, #PREF_ID_OFF]  /* shown id + hold count */
    mov     r0, r6
    movw    r2, #OVERLAY_SIZE
    ldr     r12, =MEMCPY_ARM
    blx     r12                     /* memcpy(src overlay, r1, 0x45C) */
    ldrb.w  r0, [r6, #0x44]         /* area mode now */
    cmp     r0, #4
    beq     1f
    cmp     r0, #3
    bne     3f                      /* not wide: as sent */
1:  cmp     r7, #4
    beq     2f
    cmp     r7, #3
    beq     2f
    mov.w   r0, #NO_ID              /* just entered a wide mode: nothing shown yet */
    str.w   r0, [r6, #PREF_ID_OFF]
    b       3f
2:  str.w   r4, [r6, #0x344]
    str.w   r5, [r6, #PREF_ID_OFF]
3:  pop     {r4, r5, r6, r7, r8, lr}
    movs    r0, #1
    ldr     pc, =OSD_FRAME_FN
