/* A69 (2026-11-24): "照片画幅" in the photo shooting menu: off / 4:3. With the A68 firmware the geometry
 * configuration takes area 8's tables for FX photos once area 8's group-1 pointer of the RAM geometry pointer table
 * points into RAM. The 4:3 copies are switched in only while the choice is 4:3 AND the camera's actual image area
 * (setting 0x169E, RAM 0xC25043A4) is FX; in every other area (the stock 1:1 included) area 8 has the stock ROM
 * tables, so the stock 1:1 is unchanged. The module task calls a43_watch every 50 ms; a43_apply switches group 1
 * last when enabling and first when disabling. Each shot configures its geometry anew, so a change applies from the
 * next shot. The live view still shows the full FX frame (a mask is the next step).
 * Image code: immediates only, no const tables or string literals. camera_verified: false. */
#define A43_AREA_NOW   (*(volatile const u32 *)0xC25043A4u)   /* actual image area (0x169E), as A62's readout */
#define A43_SLOT_ENTRY 265u            /* photo shooting menu row "照片画幅：关 / 4:3" (free since A60's row is off) */
#define A43_SLOT_ROW   283u            /* 283 "关", 284 "4:3" */
#define A43_ID_ENTRY   0x2FC7u
#define A43_ID_ROW     0x2FC8u         /* 0x2FC8, 0x2FC9 is A44's: second row 0x2FCD */
#define A43_ID_ROW1    0x2FCDu
#define A43_ID_ROW2    0x2FCEu         /* A81: third row; B18 (-DB2_LVSZ): "5:4", fourth row "2.33:1" */
#ifdef B2_LVSZ
#define A43_ID_ROW3    0x2FCFu
#define A43_HAS_54     (*(volatile const u16 *)0x102092FAu == 0xB500u && *(volatile const u16 *)0x10143572u != 0xF896u)
#define A43_S54(copy)  (*(const volatile u32 *)((copy) + 0x1FCu))
#endif
/* A81: 2.33:1 needs the A81 firmware (parameter block; preview kind 2 changed to 2.33 sizes: 640 x 272 at the
 * kind-2 entry of the selector table 0x1167B7A4). On A78 or older a 2.33 choice stays off. */
#define A43_HAS_233    (*(volatile const u32 *)0x1167B7ACu == ((272u << 16) | 640u))
#define A43_PRM        0x200u          /* parameter block in the copy, read by the A81 firmware */

IMG_FN static u32 a43_want(cm_t *c)
{
    bt_t *t = BTP(c);
    return t && t->a43_status == 1u && t->a43_copy && t->a43_sel && A43_AREA_NOW == 0u &&
           (t->a43_sel != 2u || A43_HAS_233)
#ifdef B2_LVSZ
           && (t->a43_sel != 3u || (A43_HAS_54 && A43_S54(t->a43_copy)))
#endif
           ;
}

IMG_FN static u32 a43_is_on(void)
{
    u32 g1 = ((volatile u32 *)A43_PTRS)[1u * 9u + 8u];
    return g1 >= RAM_LO && g1 < RAM_HI;
}

#ifdef B2_LVSZ
/* B3: our 4:3 size of image size `size` (0 L, 1 M, 2 S) from the 4:3 stash's group 1 (the table the area size
 * selector 0x102092A6 reads), while 4:3 is chosen and prepared; 0 otherwise. Independent of the area-8 switch.
 * B15: also 2.33:1 (the 2.33 stash, L 6016 x 2576). */
IMG_FN static u32 a43_lv_pair(u32 size)
{
    cm_t *c = cm_get();
    bt_t *t = c ? BTP(c) : 0;
    const volatile u16 *s;
    if (!t || t->a43_status != 1u || !t->a43_copy || size > 2u) return 0u;
    if (t->a43_sel == 1u) {
        s = (const volatile u16 *)(t->a43_copy + A43_STASH43 + A43_GROUP_BYTES);
        if (s[0] != 5352u || s[1] != 4016u) return 0u;
    } else if (t->a43_sel == 2u && A43_HAS_233) {
        s = (const volatile u16 *)(t->a43_copy + A43_STASH233 + A43_GROUP_BYTES);
        if (s[0] != 6016u || s[1] != 2576u) return 0u;
    } else if (t->a43_sel == 3u && A43_HAS_54 && A43_S54(t->a43_copy)) {
        s = (const volatile u16 *)(A43_S54(t->a43_copy) + A43_GROUP_BYTES);
        if (s[0] != 5016u || s[1] != 4016u) return 0u;
    } else {
        return 0u;
    }
    return (u32)(s + 2u * size);
}

IMG_FN static u32 a43_lv_ratio(void)     /* B15/B18: 1 = 4:3, 2 = 2.33:1, 3 = 5:4 chosen and prepared, 0 = none */
{
    cm_t *c = cm_get();
    return a43_lv_pair(0u) && c && BTP(c) ? BTP(c)->a43_sel : 0u;
}

/* B18: stock Nikon 5:4 preview entries (idx 0..3: selector pairs at +0x2C0; idx 4: 0x116489E0 buffer base at +0x2E4). */
IMG_FN static u32 a43_pvw54(u32 idx)
{
    cm_t *c = cm_get();
    bt_t *t = c ? BTP(c) : 0;
    u32 s54 = t && t->a43_status == 1u && t->a43_copy ? A43_S54(t->a43_copy) : 0u;
    if (!s54 || !A43_HAS_54) return 0u;
    return idx < 4u ? s54 + 0x2C0u + 4u * idx : s54 + 0x2E4u;
}

/* B11: post a settings-bus notification for {0x169E: 0, 0x1624: 0} (FX) without altering any stored setting.
 * The live-view manager (0x1018D014) runs only when live view is active (GUI layer 0xC1D61388 == 1), so a43_watch
 * defers this until after exiting the menu (or after boot) until source window x0 (0xC2380326) matches. */
#define A43_LV_GUI_ON  (*(volatile const u16 *)0xC1D61388u)
#define A43_LV_SRC_X0  (*(volatile const u16 *)0xC2380326u)
/* B12 (B11 camera DIAG01): the black frame is the fit (0xC23802F4: x0, y0, x1, y1), not the source window, which
 * stays 0 even after an EVF switch draws the 4:3 frame (LCD (40, 0, 680, 480), EVF (72, 54, 1208, 906)). */
#define A43_LV_FIT     ((volatile const u16 *)0xC23802F4u)
/* B14 (B13 camera DIAG07): turning 4:3 off, the menu-exit refresh put the fit back to FX (0, 0, 720, 480) but the
 * source window stayed (332, 0, 5684, 4016) and B13, seeing the fit, stopped; the user then got a card warning. Done
 * only when both match: 4:3 = 4:3 fit and window x0 332; off = not a 4:3 fit and window x0 0. */
#define A43_LV_SRC_Y0  (*(volatile const u16 *)0xC2380328u)
IMG_FN static u32 a43_fit_is43(void);
IMG_FN static u32 a43_lv_matches(u32 sel)  /* B15: sel 0 off (3:2, window at 0, 0), 1 4:3, 2 2.33:1 (6016 x 2576) */
{
    u32 w, h;
    if (A43_LV_FIT[2] <= A43_LV_FIT[0] || A43_LV_FIT[3] <= A43_LV_FIT[1]) return 0u;
    w = (u32)A43_LV_FIT[2] - A43_LV_FIT[0];
    h = (u32)A43_LV_FIT[3] - A43_LV_FIT[1];
    if (sel == 1u) return a43_fit_is43() && A43_LV_SRC_X0 == 332u;
    if (sel == 2u) return w * 2576u + ((w * 2576u) >> 6) >= h * 6016u && w * 2576u <= h * 6016u + ((h * 6016u) >> 6) &&
                          A43_LV_SRC_X0 == 0u && A43_LV_SRC_Y0 != 0u;
    if (sel == 3u) return 4u * w + 16u >= 5u * h && 4u * w <= 5u * h + 16u &&
                          A43_LV_SRC_X0 == 500u && A43_LV_SRC_Y0 == 0u;
    return 2u * w + 8u >= 3u * h && 2u * w <= 3u * h + 8u && A43_LV_SRC_X0 == 0u && A43_LV_SRC_Y0 == 0u;
}
IMG_FN static u32 a43_fit_is43(void)
{
    u32 w, h;
    if (A43_LV_FIT[2] <= A43_LV_FIT[0] || A43_LV_FIT[3] <= A43_LV_FIT[1]) return 0u;
    w = (u32)A43_LV_FIT[2] - A43_LV_FIT[0];
    h = (u32)A43_LV_FIT[3] - A43_LV_FIT[1];
    return 3u * w + 8u >= 4u * h && 3u * w <= 4u * h + 8u;
}
typedef u32 (*a43_batch_alloc_fn)(u32);
typedef void (*a43_batch_add_fn)(u32, u32, u32);
typedef u32 (*a43_batch_post_fn)(u32);

IMG_FN static void a43_notify_fx(void)
{
    u32 batch = FW(a43_batch_alloc_fn, 0x1006622Au)(0u);     /* non-blocking: 0 if pool empty */
    if (!batch) return;
    FW(a43_batch_add_fn, 0x1006F926u)(batch, 0x169Eu, 0u);   /* photo image area = FX */
    FW(a43_batch_add_fn, 0x1006F926u)(batch, 0x1624u, 0u);   /* effective LV area = FX */
    FW(a43_batch_post_fn, 0x10208F5Cu)(batch);               /* enqueue & wake settings bus */
}
#endif

IMG_FN static void a43_apply(cm_t *c)
{
    bt_t *t = BTP(c);
    if (!t || t->a43_status != 1u || !t->a43_copy) return;
    volatile u32 *p = (volatile u32 *)A43_PTRS;
    u32 b = t->a43_copy;
    if (a43_want(c)) {
        u32 r = t->a43_sel, i;
        volatile u32 *pb = (volatile u32 *)(b + A43_PRM);
        if (t->a43_loaded != r || pb[0] != 0x50544152u) {
            if (a43_is_on()) {                         /* switch the firmware off before touching the tables */
                p[1u * 9u + 8u] = 0x1167B8F0u;
                __asm__ volatile ("dsb sy" ::: "memory");
            }
#ifdef B2_LVSZ
            if (r == 3u) {
                u32 s54 = A43_S54(b);
                const volatile u32 *src54 = (const volatile u32 *)s54;
                const volatile u32 *ps54 = (const volatile u32 *)(s54 + 0x0E0u);
                for (i = 0; i < A43_GROUPS * A43_GROUP_BYTES / 4u; i++) ((volatile u32 *)b)[i] = src54[i];
                for (i = 1u; i < A82_PRM_BYTES / 4u; i++) pb[i] = ps54[i];
                pb[6] = s54 + 0x140u;
            } else
#endif
            {
                const volatile u32 *src = (const volatile u32 *)(b + (r == 2u ? A43_STASH233 : A43_STASH43));
                for (i = 0; i < A43_GROUPS * A43_GROUP_BYTES / 4u; i++) ((volatile u32 *)b)[i] = src[i];
                /* A82: the whole block from the stash (offset 0, the crop in the trim row, kind | ratio, the Adobe
                 * crop text, the descriptor override); the text pointer is this copy's own */
                const volatile u32 *ps = (const volatile u32 *)(b + (r == 2u ? A43_PRM233 : A43_PRM43));
                for (i = 1u; i < A82_PRM_BYTES / 4u; i++) pb[i] = ps[i];
                pb[6] = b + (r == 2u ? A43_XMP233 : A43_XMP43);
            }
            __asm__ volatile ("dsb sy" ::: "memory");
            pb[0] = 0x50544152u;                       /* 'RATP' */
            t->a43_loaded = r;
        }
        p[0u * 9u + 8u] = b + 0u * A43_GROUP_BYTES;
        p[2u * 9u + 8u] = b + 2u * A43_GROUP_BYTES;
        p[3u * 9u + 8u] = b + 3u * A43_GROUP_BYTES;
        p[4u * 9u + 8u] = b + 4u * A43_GROUP_BYTES;
        p[5u * 9u + 8u] = b + 5u * A43_GROUP_BYTES;
        p[6u * 9u + 8u] = b + 6u * A43_GROUP_BYTES;
        __asm__ volatile ("dsb sy" ::: "memory");
        p[1u * 9u + 8u] = b + 1u * A43_GROUP_BYTES;    /* the firmware's switch: last */
    } else {
        p[1u * 9u + 8u] = 0x1167B8F0u;                  /* the firmware's switch: first */
        __asm__ volatile ("dsb sy" ::: "memory");
        p[0u * 9u + 8u] = 0x1167B884u;
        p[2u * 9u + 8u] = 0x1167B95Cu;
        p[3u * 9u + 8u] = 0x1167BA28u;
        p[4u * 9u + 8u] = 0x1167BB00u;
        p[5u * 9u + 8u] = 0x1167BB00u;
        p[6u * 9u + 8u] = 0x1167BBF0u;
    }
    __asm__ volatile ("dsb sy" ::: "memory");
}

IMG_FN static void a43_watch(cm_t *c)      /* module task, every 50 ms: follow the area and the choice */
{
    bt_t *t = BTP(c);
    if (!t || t->a43_status != 1u) return;
    if (a43_want(c) != a43_is_on()) a43_apply(c);
#ifdef B2_LVSZ
    /* B13 (B12 camera DIAG02-05: 0 injections): manager messages come only every 0.4-1 s, so B12's 0.45 s window
     * missed them. a43_lv_poke = ticks since live view returned (bits 0-15) | injections asked (bits 16-23). After
     * 2 settle ticks, while the fit does not match, ask for an injection (at most 3) and keep it pending until a
     * message takes it (aspect_fw.inc af_lvmsg, only while the manager is active) or 6 s (120 ticks) pass. */
    if (t->a43_lv_poke) {
        u32 ticks = t->a43_lv_poke & 0xFFFFu, asked = (t->a43_lv_poke >> 16) & 0xFFu;
        if (A43_AREA_NOW != 0u) {
            t->a43_lv_poke = 0u;
            t->a43_lv_inject = 0u;
        } else if (A43_LV_GUI_ON != 1u) {
            t->a43_lv_poke = 1u | asked << 16;          /* menu / playback: wait until live view returns; B17: a
                                                         * pending injection stays, for the menu-exit messages */
        } else if (a43_lv_matches(t->a43_sel)) {
            t->a43_lv_poke = 0u;                         /* the fit (black frame) and the window match the choice */
            t->a43_lv_inject = 0u;
        } else if (ticks >= 120u) {
            t->a43_lv_poke = 0u;                         /* give up */
            t->a43_lv_inject = 0u;
        } else {
            if (ticks >= 3u && !t->a43_lv_inject && asked < 3u) {
                t->a43_lv_inject = 1u;                   /* the next active manager message gets 0x1624 = FX */
                asked += 1u;
            }
            t->a43_lv_poke = (ticks + 1u) | asked << 16;
        }
    }
#endif
}

IMG_FN static void a43_row_kind(volatile u32 *r, u32 hans)
{
    if (r) r[4] = (r[4] & ~(F_ASCII | F_UTF16)) | ((hans || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII);
}

IMG_FN static void a43_hz_name(u16 *b, u32 *n)  /* 照片画幅 */
{
    hz_put(b, n, 0x7167u); hz_put(b, n, 0x7247u); hz_put(b, n, 0x753Bu); hz_put(b, n, 0x5E45u);
}

/* Entry row "照片画幅：关 / 4:3 / 2.33:1", page rows "关" / "4:3" / "2.33:1" with "*" before the current one. */
IMG_FN static void a43_hz_ratio(u16 *b, u32 *n, u32 r)
{
    if (r == 1u) { hz_put(b, n, '4'); hz_put(b, n, ':'); hz_put(b, n, '3'); }
    else if (r == 2u) { hz_put(b, n, '2'); hz_put(b, n, '.'); hz_put(b, n, '3'); hz_put(b, n, '3');
                        hz_put(b, n, ':'); hz_put(b, n, '1'); }
#ifdef B2_LVSZ
    else if (r == 3u) { hz_put(b, n, '5'); hz_put(b, n, ':'); hz_put(b, n, '4'); }
#endif
    else hz_put(b, n, 0x5173u);                        /* 关 */
}

IMG_FN static void a43_en_ratio(char *b, u32 *n, u32 r)
{
    if (r == 1u) en_w(b, n, 0x00333A34u);                         /* "4:3" */
    else if (r == 2u) { en_w(b, n, 0x33332E32u); en_w(b, n, 0x0000313Au); }   /* "2.33:1" */
#ifdef B2_LVSZ
    else if (r == 3u) en_w(b, n, 0x00343A35u);                    /* "5:4" */
#endif
    else en_w(b, n, 0x0066664Fu);                                 /* "Off" */
}

IMG_FN static void a43_entry_caption(u32 sel)
{
    u32 n=0;
    if (CM_HANS) {
        u16 b[16];
        a43_hz_name(b,&n); hz_put(b,&n,0xFF1Au); a43_hz_ratio(b,&n,sel);
        b[n]=0; d7_menu_set(b,A43_SLOT_ENTRY,HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE=HANS_FONT;
    } else {
        char b[28];
        en_w(b,&n,0x746F6850u); en_w(b,&n,0x7361206Fu); en_w(b,&n,0x74636570u); en_w(b,&n,0x0000203Au);
        a43_en_ratio(b,&n,sel);
        b[n]=0; d2_ascii_set(b,A43_SLOT_ENTRY,0u);
    }
}

IMG_FN static void a43_labels(cm_t *c)
{
    bt_t *t = BTP(c);
    u32 hans = c->hans, n, sel, r;
    if (!t || t->a43_status != 1u) return;
    sel = t->a43_sel;
    a43_row_kind((volatile u32 *)t->a43_entry_row, hans);
    a43_entry_caption(sel);
    if (t->a43_hdr) {
        const volatile u32 *h = (const volatile u32 *)t->a43_hdr;
        u32 *rows = (u32 *)h[3];
        for (r = 0; r < (h[5] & 0xFFFFu); r++) a43_row_kind((volatile u32 *)(rows + r * ROW_WORDS), hans);
    }
    if (hans) {
        u16 b[16];
#ifdef B2_LVSZ
        for (r = 0; r < 4u; r++) {
            u32 rv = r == 2u ? 3u : r == 3u ? 2u : r;
            n = 0; if (sel == rv) { hz_put(b, &n, '*'); hz_put(b, &n, ' '); }
            a43_hz_ratio(b, &n, rv);
            b[n] = 0; d7_menu_set(b, A43_SLOT_ROW + r, HANS_STYLE);
        }
#else
        for (r = 0; r < 3u; r++) {
            n = 0; if (sel == r) { hz_put(b, &n, '*'); hz_put(b, &n, ' '); }
            a43_hz_ratio(b, &n, r);
            b[n] = 0; d7_menu_set(b, A43_SLOT_ROW + r, HANS_STYLE);
        }
#endif
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char b[28];
#ifdef B2_LVSZ
        for (r = 0; r < 4u; r++) {
            u32 rv = r == 2u ? 3u : r == 3u ? 2u : r;
            n = 0; if (sel == rv) en_w(b, &n, 0x0000202Au);
            a43_en_ratio(b, &n, rv);
            b[n] = 0; d2_ascii_set(b, A43_SLOT_ROW + r, 0u);
        }
#else
        for (r = 0; r < 3u; r++) {
            n = 0; if (sel == r) en_w(b, &n, 0x0000202Au);
            a43_en_ratio(b, &n, r);
            b[n] = 0; d2_ascii_set(b, A43_SLOT_ROW + r, 0u);
        }
#endif
    }
}

IMG_FN static u32 a43_entry_ok(u32 a0, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    (void)a0; (void)a1; (void)a2; (void)a3;
    if (!c || !BTP(c) || !BTP(c)->a43_hdr) return 0;
    c->hans = CM_HANS;                         /* the photo menu does not pass through refresh_labels */
    a43_labels(c);
    if (c->title) ((volatile u32 *)c->title)[1] = (c->hans || CM_RUSSIAN || CM_JAPANESE) ? 3u : 2u;
    if (c->hans) {
        u16 b[8];
        u32 n = 0;
        a43_hz_name(b, &n); b[n] = 0;
        d7_menu_set(b, SLOT_TITLE_V, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char e[16];
        u32 n = 0;
        en_w(e, &n, 0x746F6850u); en_w(e, &n, 0x7361206Fu); en_w(e, &n, 0x74636570u);   /* "Photo aspect" */
        e[n] = 0;
        d2_ascii_set(e, SLOT_TITLE_V, 0u);
    }
    c->title_slot = SLOT_TITLE_V;
    ((volatile u32 *)PAGE0)[10] = BTP(c)->a43_hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
    return 0;
}

IMG_FN static u32 a43_pick(u32 sel)
{
    cm_t *c = cm_get();
    if (c && BTP(c) && BTP(c)->a43_status == 1u && cfg_ready(c) && sel <= A43_PROFILES) {
#ifdef B2_LVSZ
        u32 old_sel = BTP(c)->a43_sel;
#endif
        BTP(c)->a43_sel = sel;
        a43_apply(c);
#ifdef B2_LVSZ
        if (A43_AREA_NOW == 0u && (old_sel != sel || !a43_lv_matches(sel)))
        {
            BTP(c)->a43_lv_poke = 1u | 1u << 16;         /* B11: rebuild LV window/fit/pipeline on menu exit */
            BTP(c)->a43_lv_inject = 1u;                  /* B17 (B16 camera DIAG12): 2.33 -> off keeps the 720-wide
                                                          * frame, so no message follows the menu exit; inject into
                                                          * the menu-exit messages (manager already active then) */
        }
#endif
        save_cfg(c);
#ifdef IMENU_EXT
        if (!(c->custom_state && ((custom_disp_state *)c->custom_state)->imenu_ext_quiet))
#endif
        a43_entry_ok(0u, 0u, 0u, 0u);          /* show the page again with the new mark */
    }
    return 0;
}

IMG_FN static u32 a43_off_ok(u32 a0, u32 a1, u32 a2, u32 a3) { (void)a0; (void)a1; (void)a2; (void)a3; return a43_pick(0u); }
IMG_FN static u32 a43_43_ok(u32 a0, u32 a1, u32 a2, u32 a3) { (void)a0; (void)a1; (void)a2; (void)a3; return a43_pick(1u); }
IMG_FN static u32 a43_233_ok(u32 a0, u32 a1, u32 a2, u32 a3) { (void)a0; (void)a1; (void)a2; (void)a3; return a43_pick(2u); }
#ifdef B2_LVSZ
IMG_FN static u32 a43_54_ok(u32 a0, u32 a1, u32 a2, u32 a3) { (void)a0; (void)a1; (void)a2; (void)a3; return a43_pick(3u); }
#endif
