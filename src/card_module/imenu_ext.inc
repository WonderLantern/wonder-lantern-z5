/* B103 (user 2026-12-06): our own features as photo i-menu page-2 cells, module only (the B100 firmware hooks 44,
 * 49-55 were pass-through until now). camera_verified: false.
 *
 * Extension codes live only in X:\SHUTTER\Z5IMENU.CFG (version 2). On page 2 the cell builder (kind 40) is given a
 * "carrier": a stock item that is on neither page, so the stock grid builds, focuses and draws a cell for it. The
 * carrier's title entry (scatter RAM 0xC1842424, {item index, kind, text, 0, 0}) is pointed at our text slot while
 * page 2 is built and given back when page 1 is built. The draw hook (kind 54: r4 = cell, r5 = cell object whose
 * +4/+8 the stock just set to the item's {value, 0, image, 0, 0} list and count) gets our list, in which every
 * value shows the current picture. OK (49) and the four dial actions (50-53) are taken over on those cells: the
 * value changes through the same code as the extension menu (without opening its pages), then the remembered cell
 * 0x3B0A is written and the grid rebuilt (Z30 lesson 3). f1 reads (41-43) pass our code on; the f1 lookup (44)
 * returns our {code, text, icon, extra} entry.
 *
 * Grain works like the stock ISO cell (user 2026-12-06): front dial (0x42/0x43) off / FUJI400 / HP5, rear dial
 * (0x40/0x41) the strength 1-6 of the current style; OK steps the style. The other cells step with OK and both
 * dials. Aspect skips choices the camera cannot take (2.33 / 5:4 support, image area not FX). */
#define IMENU_EXT_FIRST  0x50u
#define IMENU_EXT_COUNT  IMENU_EXT_N    /* 4; 5 with -DSOFT_FOCUS (B110) */
#define IMENU_EXT_ASPECT 0u
#define IMENU_EXT_LUT    1u
#define IMENU_EXT_GRAIN  2u
#define IMENU_EXT_SKIN   3u
#define IMENU_EXT_SOFT   4u              /* B110 (-DSOFT_FOCUS): soft focus, code 0x54 */
#define IMENU_EXT_CELL0  8u              /* default place: page 2, cells 8-11 */
#define IMENU_EXT_SLOT0  295u            /* title text slots, shared with the extension pages (rewritten on open) */
#define IMENU_EXT_VALUES 96u             /* room per value list: the carrier's own values, all showing our picture */
#define IMENU_ITEMS      0x10753828u     /* photo item table: 37 x {code, index, kind} */
#define IMENU_TITLES     0xC1842424u     /* 38 x 20 B {index, kind, text, 0, 0} */
#define IMENU_TITLE_SLOT_KIND 3u         /* title bound to a text slot (stock titles: 1 = string resource) */
#define IMENU_TITLE_STYLE  99u           /* stock 36px style with 2px black outline (0xC181FD00 + 99*16) */
#define IMENU_TITLE_RSTYLE (0xC2024C04u + 0xE10u + IMENU_TITLE_STYLE * 16u)
#define IMENU_F1_TABLE   0x10754B20u     /* f1 lookup table: 47 x {code, text, icon, extra} */
#define IMENU_OK_MAP     0x113B23E8u     /* photo item index -> OK substate (46 pairs) */
#define IMENU_SUB_MAP    0x113B2E6Cu     /* OK substate -> subpage kind (77 pairs) */
#define IMENU_DESC_TABLE 0xC186F5DCu     /* scatter RAM: subpage kind -> 32-byte descriptor pointer */
#define IMENU_STATE_BLK  0xC18287A4u     /* +0 state (2 = dial strip), +0x14/+0x18 title ids, +0x80/+0x84/+0x88 */
#define IMENU_STRIP_OBJ  0xC202B8B0u     /* stock dial strip object */
#define IMENU_STRIP_DATA 0xC202B090u     /* stock dial strip data struct */
#define IMENU_STRIP_TOP  0xC202B0ACu     /* stock 2-row strip top-row descriptor array (20 B each) */
#ifndef IMENU_EXT_PREF0                  /* carrier codes tried first, one per byte, low byte first, 0xFF = none */
#define IMENU_EXT_PREF0 0x19130F1Bu      /* dial-capable items with fixed picture lists (z5-imenu-map.md); */
#define IMENU_EXT_PREF1 0x0E012106u      /* these may also be on page 1 (page 1 gets its titles/descs back when built) */
#endif
#define IMENU_AVAIL_FLAGS 0xC202E7B8u    /* + cell * 8 + 0x198: 1 = cell dimmed (written by 0x10411F52) */
#define IMENU_CELL_INDEX  0xC202EA2Cu    /* u16 per cell: item index the grid holds */
#define IMENU_DRAW_TABLE 0x113ADA54u     /* photo cell pictures: 38 x {item index, value list, count} */
#define IMENU_GET        0x10456098u
#define IMENU_SET        0x104560A4u
#define IMENU_REBUILD    0x103CC242u
#define IMENU_CUR_CELL   0x10410D5Eu
#define IMENU_CELL_ITEM  0x10410E9Eu
#define IMENU_IMG_BASE   (LUT_IMG_COUNT + LUT_SLOTS)
#if defined(IMENU_LUT2) && !defined(SOFT_FOCUS)
#error "IMENU_LUT2 needs the B110 picture set (-DSOFT_FOCUS)"
#endif

IMG_FN static u32 a43_pick(u32 sel);
IMG_FN static void imenu_ext_strip_open(cm_t *c, custom_disp_state *s, u32 ext, u32 action);
IMG_FN static u32 imenu_ext_row_0(void) { return imenu_choose(0x50u); }
IMG_FN static u32 imenu_ext_row_1(void) { return imenu_choose(0x51u); }
IMG_FN static u32 imenu_ext_row_2(void) { return imenu_choose(0x52u); }
IMG_FN static u32 imenu_ext_row_3(void) { return imenu_choose(0x53u); }
#ifdef SOFT_FOCUS
IMG_FN static u32 imenu_ext_row_4(void) { return imenu_choose(0x54u); }
#endif

IMG_FN static void imenu_ext_f1_labels(cm_t *c, custom_disp_state *s)
{
    u16 hz[16];
    char e[20];
    u32 *rows = (u32 *)s->imenu_ext_f1_rows;
    for (u32 k = 0; k < IMENU_EXT_COUNT; ++k) {
        u32 n = 0u, m = 0u;
        if (k == IMENU_EXT_ASPECT) {
            hz_put(hz, &n, 0x7167u); hz_put(hz, &n, 0x7247u); hz_put(hz, &n, CM_HANT ? 0x756Bu : 0x753Bu); hz_put(hz, &n, 0x5E45u);
            en_w(e, &m, 0x746F6850u); en_w(e, &m, 0x7361206Fu); en_w(e, &m, 0x74636570u);
        } else if (k == IMENU_EXT_LUT) {
            hz_put(hz, &n, 'L'); hz_put(hz, &n, 'U'); hz_put(hz, &n, 'T');
            en_w(e, &m, 0x0054554Cu);
        } else if (k == IMENU_EXT_GRAIN) {
            hz_put(hz, &n, 0x80F6u); hz_put(hz, &n, 0x7247u); hz_put(hz, &n, 0x9897u); hz_put(hz, &n, 0x7C92u);
            en_w(e, &m, 0x6D6C6946u); en_w(e, &m, 0x61726720u); en_w(e, &m, 0x00006E69u);
#ifdef SOFT_FOCUS
        } else if (k == IMENU_EXT_SOFT) {
            hz_put(hz, &n, 0x67D4u); hz_put(hz, &n, 0x5149u);                                     /* 柔光 */
            en_w(e, &m, 0x74666F53u); en_w(e, &m, 0x636F6620u); en_w(e, &m, 0x00007375u);          /* Soft focus */
#endif
        } else {
            hz_put(hz, &n, 0x78E8u); hz_put(hz, &n, 0x76AEu);
            en_w(e, &m, 0x6E696B53u);
        }
        if (CM_JAPANESE) {
            n = 0u;
            if (k == 0u) { hz_put(hz, &n, 0x30A2u); hz_put(hz, &n, 0x30B9u); hz_put(hz, &n, 0x30DAu); hz_put(hz, &n, 0x30AFu); hz_put(hz, &n, 0x30C8u); }
            if (k == 1u) { hz_put(hz, &n, 0x004Cu); hz_put(hz, &n, 0x0055u); hz_put(hz, &n, 0x0054u); }
            if (k == 2u) { hz_put(hz, &n, 0x30B0u); hz_put(hz, &n, 0x30ECu); hz_put(hz, &n, 0x30A4u); hz_put(hz, &n, 0x30F3u); }
            if (k == 3u) { hz_put(hz, &n, 0x30B9u); hz_put(hz, &n, 0x30ADu); hz_put(hz, &n, 0x30F3u); }
            if (k == 4u) { hz_put(hz, &n, 0x30BDu); hz_put(hz, &n, 0x30D5u); hz_put(hz, &n, 0x30C8u); }
        } else if (CM_RUSSIAN) {
            n = 0u;
            if (k == 0u) { hz_put(hz, &n, 0x0424u); hz_put(hz, &n, 0x043Eu); hz_put(hz, &n, 0x0440u); hz_put(hz, &n, 0x043Cu); hz_put(hz, &n, 0x0430u); hz_put(hz, &n, 0x0442u); }
            if (k == 1u) { hz_put(hz, &n, 0x004Cu); hz_put(hz, &n, 0x0055u); hz_put(hz, &n, 0x0054u); }
            if (k == 2u) { hz_put(hz, &n, 0x0417u); hz_put(hz, &n, 0x0435u); hz_put(hz, &n, 0x0440u); hz_put(hz, &n, 0x043Du); hz_put(hz, &n, 0x043Eu); }
            if (k == 3u) { hz_put(hz, &n, 0x041Au); hz_put(hz, &n, 0x043Eu); hz_put(hz, &n, 0x0436u); hz_put(hz, &n, 0x0430u); }
            if (k == 4u) { hz_put(hz, &n, 0x0421u); hz_put(hz, &n, 0x043Eu); hz_put(hz, &n, 0x0444u); hz_put(hz, &n, 0x0442u); hz_put(hz, &n, 0x002Du); hz_put(hz, &n, 0x0444u); hz_put(hz, &n, 0x043Eu); hz_put(hz, &n, 0x043Au); hz_put(hz, &n, 0x0443u); hz_put(hz, &n, 0x0441u); }
        } else if (!CM_HANS) { n = 0u; for (u32 i = 0; i < m && i < 15u; ++i) hz[n++] = (u8)e[i]; }
        hz[n] = 0u;
        d7_menu_set(hz, IMENU_EXT_SLOT0 + k, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = CM_RUSSIAN ? 16u : HANS_FONT;
        if (rows)
            rows[(IMENU_LIST_ROWS + k) * 7u + 5u] =
                s->imenu_ext_pic + (CM_JAPANESE ? IMENU_PIC_F1_JP_0 : CM_RUSSIAN ? IMENU_PIC_F1_RU_0 : CM_HANT ? IMENU_PIC_F1_HANT_0 : CM_HANS ? IMENU_PIC_F1_ZH_0 : IMENU_PIC_F1_EN_0) + k;
    }
    s->imenu_ext_f1_titled = 1u;
}

IMG_FN static u32 imenu_is_ext(u32 code) { return code >= IMENU_EXT_FIRST && code < IMENU_EXT_FIRST + IMENU_EXT_COUNT; }

IMG_FN static u32 imenu_item_index(u32 code)      /* stock item index of a photo item code, 0xFF if none */
{
    const u32 *t = (const u32 *)IMENU_ITEMS;
    for (u32 i = 0; i < 37u; ++i) if (t[3u * i] == code) return t[3u * i + 1u];
    return 0xFFu;
}

/* A carrier must draw from a fixed value list (scatter RAM, 2+ values): items with one entry elsewhere draw their
 * picture themselves (index 3 kept its own picture, emulator B103). */
IMG_FN static u32 imenu_list_item(u32 index)
{
    const u32 *t = (const u32 *)IMENU_DRAW_TABLE;
    for (u32 i = 0; i < 38u; ++i)
        if (t[3u * i] == index) return t[3u * i + 2u] >= 2u && t[3u * i + 1u] >= 0xC1840000u && t[3u * i + 1u] < 0xC1870000u;
    return 0u;
}

IMG_FN static volatile u32 *imenu_title_entry(u32 index)
{
    volatile u32 *t = (volatile u32 *)IMENU_TITLES;
    for (u32 i = 0; i < 38u; ++i) if (t[5u * i] == index) return t + 5u * i;
    return 0;
}

/* ---- current values and their pictures ---- */
IMG_FN static u32 imenu_aspect_ok(cm_t *c, u32 sel)
{
    bt_t *t = BTP(c);
    if (!t || t->a43_status != 1u || !cfg_ready(c) || sel > A43_PROFILES) return 0u;
    if (sel == 2u) return A43_HAS_233;
    if (sel == 3u) return A43_HAS_54 && t->a43_copy && A43_S54(t->a43_copy);
    return 1u;
}

IMG_FN static u32 imenu_value(cm_t *c, custom_disp_state *s, u32 ext)
{
    if (ext == IMENU_EXT_ASPECT) return BTP(c) ? BTP(c)->a43_sel : 0u;
    if (ext == IMENU_EXT_LUT) return s->lut_mode;
    if (ext == IMENU_EXT_GRAIN) return A44_LOG(c)[A44_MODE];
#ifdef SOFT_FOCUS
    if (ext == IMENU_EXT_SOFT) return s->soft_mode;
#endif
    return (c->date_stamp_drive >> F5_LEVEL_SHIFT) & 3u;
}

IMG_FN static u32 imenu_picture(cm_t *c, custom_disp_state *s, u32 ext)
{
    const u32 v = imenu_value(c, s, ext), base = s->imenu_ext_pic;
    if (ext == IMENU_EXT_ASPECT)          /* sel 0 3:2, 1 4:3, 2 2.33, 3 5:4; pictures 3:2, 4:3, 5:4, 2.33 = Gray(sel) */
        return base + IMENU_PIC_ASP_32 + ((v & 3u) ^ ((v & 3u) >> 1));
    if (ext == IMENU_EXT_LUT) {
        if (!v || v > LUT_SLOTS) return base + (CM_JAPANESE ? IMENU_PIC_LUT_OFF_JP : CM_RUSSIAN ? IMENU_PIC_LUT_OFF_RU : CM_HANT ? IMENU_PIC_LUT_OFF_HANT : CM_HANS ? IMENU_PIC_LUT_OFF_HANS : IMENU_PIC_LUT_OFF);
        if (s->lut_thumbs & (1u << v)) return LUT_IMG_COUNT + v - 1u;
        return base + IMENU_PIC_LUT_1 + v - 1u;
    }
    if (ext == IMENU_EXT_GRAIN) {
        if (v != 1u && v != 2u) return base + (CM_JAPANESE ? IMENU_PIC_GR_OFF_JP : CM_RUSSIAN ? IMENU_PIC_GR_OFF_RU : CM_HANT ? IMENU_PIC_GR_OFF_HANT : CM_HANS ? IMENU_PIC_GR_OFF_HANS : IMENU_PIC_GR_OFF);
        return base + (v == 1u ? IMENU_PIC_GR_FUJI_1 : IMENU_PIC_GR_HP5_1) + a44_strength(s->gfx_lvl[v]) - 1u;
    }
#ifdef SOFT_FOCUS
    if (ext == IMENU_EXT_SOFT) {     /* OFF, white 1-3, black 1-3 = state 0-6 */
        if (v == 0u || v > 6u) {
            if (CM_HANT) return base + IMENU_PIC_SF_OFF_HANT;
            if (CM_HANS) return base + IMENU_PIC_SF_OFF_HANS;
        }
        return base + (CM_JAPANESE ? IMENU_PIC_SF_JP_OFF : CM_RUSSIAN ? IMENU_PIC_SF_RU_OFF : CM_HANS ? IMENU_PIC_SF_ZH_OFF : IMENU_PIC_SF_EN_OFF) + (v <= 6u ? v : 0u);
    }
#endif
    return base + (CM_JAPANESE ? IMENU_PIC_SK_JP_0 : CM_RUSSIAN ? IMENU_PIC_SK_RU_0 : CM_HANT ? IMENU_PIC_SK_HANT_0 : CM_HANS ? (v == 0u ? IMENU_PIC_SK_HANS_OFF : IMENU_PIC_SK_ZH_0) : IMENU_PIC_SK_EN_0) + v;
}

/* ---- titles (text slots 295-298) ---- */
IMG_FN static void imenu_put_num(u16 *hz, u32 *n, char *e, u32 *m, u32 v)
{
    if (v >= 10u) { hz_put(hz, n, '1'); en_put(e, m, '1'); v -= 10u; }
    hz_put(hz, n, '0' + v); en_put(e, m, '0' + v);
}

/* The i-menu title (kind 3) draws the slot with its style: style 99 matches stock 36px titles with a 2px black
 * outline (0x000000FF), and setting its runtime font byte to HANS_FONT shows both Chinese and ASCII without touching
 * HANS_STYLE (114) used by the extension menu pages. English goes in as UTF-16 too. */
/* B112 (user 2026-12-07 photo: after grain 关 in the strip, a half glyph stayed right of the title): a slot-bound
 * title erases only the width of its new text, so "胶片颗粒 HP5 强度3" -> "胶片颗粒 关" left the old tail on screen. While
 * the strip is open (state 2) each title is padded with spaces on both sides to the widest one drawn since it
 * opened (half-width units: ASCII 1, others 2), so the erase covers the old text. */
IMG_FN static void imenu_set_title(cm_t *c, u32 slot, u16 *hz, u32 n, const char *e, u32 m,u32 raw_name)
{
    u16 buf[72];
    if (!CM_JAPANESE && !CM_RUSSIAN && !CM_HANS) { n = 0; for (u32 i = 0; i < m && i < 31u; ++i) hz[n++] = (u8)e[i]; }
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    u32 w = 0;
    for (u32 i = 0; i < n; ++i) w += (CM_RUSSIAN || hz[i] < 0x80u) ? 1u : 2u;
    u16 *out = hz;
    if (s && *(volatile const u8 *)IMENU_STATE_BLK == 2u) {
        u32 tw = s->imenu_strip_tw;
        if (tw > w && tw - w <= 40u) {
            u32 pad=tw-w;
            if (slot==IMENU_EXT_SLOT0+IMENU_EXT_LUT && n+pad>24u) pad=24u-n;
            u32 left=pad>>1,k=0;
            for (u32 i = 0; i < left; ++i) buf[k++] = ' ';
            for (u32 i = 0; i < n; ++i) buf[k++] = hz[i];
            for (u32 i = left; i < pad; ++i) buf[k++] = ' ';
            out = buf; n = k;
        } else if (w > tw) s->imenu_strip_tw = w;
    }
    out[n] = 0;
    if (raw_name && CM_HANT) FW(set_fn,UTF16_SET)(out,slot,IMENU_TITLE_STYLE);
    else d7_menu_set(out,slot,IMENU_TITLE_STYLE);
    *(volatile u8 *)IMENU_TITLE_RSTYLE = CM_RUSSIAN ? 16u : HANS_FONT;
}

IMG_FN static void imenu_title_text(cm_t *c, custom_disp_state *s, u32 ext)
{
    u16 hz[32];
    char e[40];
    u32 n = 0, m = 0, v = imenu_value(c, s, ext), slot = IMENU_EXT_SLOT0 + ext;
    if (CM_JAPANESE) {
        if (ext == IMENU_EXT_LUT) {
            hz_put(hz, &n, 0x004Cu); hz_put(hz, &n, 0x0055u); hz_put(hz, &n, 0x0054u); hz_put(hz, &n, 0x003Au); hz_put(hz, &n, 0x0020u);
            if (!v || v > LUT_SLOTS) { hz_put(hz, &n, 0x30AAu); hz_put(hz, &n, 0x30D5u);}
            else {
                imenu_put_num(hz, &n, e, &m, v);
                if (s->lut_names && (s->lut_named & (1u << v))) {
                    const u8 *d = (const u8 *)s->lut_names + (v - 1u) * LUT_NAME_SLOT + 48u;
                    hz_put(hz, &n, ' ');
                    for (u32 i = 0; i < 24u && n < 19u && d[i]; ++i)
                        hz_put(hz, &n, d[i] >= 0x20u && d[i] < 0x7Fu ? d[i] : '?');
                }
#ifdef IMENU_LUT2
                u32 pct=0x25303031u;
                if (s->lut_str == 1u) pct=0x00253537u;
                if (s->lut_str == 2u) pct=0x00253035u;
                if (s->lut_str == 3u) pct=0x00253532u;
                hz_put(hz, &n, ' ');
                for (u32 w=pct; w&255u; w>>=8) hz_put(hz, &n, w&255u);
#endif
            }
        } else if (ext == IMENU_EXT_ASPECT) {
            hz_put(hz, &n, 0x30A2u); hz_put(hz, &n, 0x30B9u); hz_put(hz, &n, 0x30DAu); hz_put(hz, &n, 0x30AFu); hz_put(hz, &n, 0x30C8u); hz_put(hz, &n, 0x0020u);
            if (v == 2u) { hz_put(hz, &n, 0x0032u); hz_put(hz, &n, 0x002Eu); hz_put(hz, &n, 0x0033u); hz_put(hz, &n, 0x0033u);}
            else {
                hz_put(hz, &n, v == 1u ? '4' : v == 3u ? '5' : '3');
                hz_put(hz, &n, ':');
                hz_put(hz, &n, v == 1u ? '3' : v == 3u ? '4' : '2');
            }
        } else if (ext == IMENU_EXT_GRAIN) {
            hz_put(hz, &n, 0x30B0u); hz_put(hz, &n, 0x30ECu); hz_put(hz, &n, 0x30A4u); hz_put(hz, &n, 0x30F3u); hz_put(hz, &n, 0x0020u);
            if (v == 1u || v == 2u) {
                if (v == 1u) { hz_put(hz, &n, 0x0046u); hz_put(hz, &n, 0x0055u); hz_put(hz, &n, 0x004Au); hz_put(hz, &n, 0x0049u); hz_put(hz, &n, 0x0034u); hz_put(hz, &n, 0x0030u); hz_put(hz, &n, 0x0030u); hz_put(hz, &n, 0x0020u);} else { hz_put(hz, &n, 0x0048u); hz_put(hz, &n, 0x0050u); hz_put(hz, &n, 0x0035u); hz_put(hz, &n, 0x0020u);}
                imenu_put_num(hz, &n, e, &m, a44_strength(s->gfx_lvl[v]));
            } else { hz_put(hz, &n, 0x30AAu); hz_put(hz, &n, 0x30D5u);}
#ifdef SOFT_FOCUS
        } else if (ext == IMENU_EXT_SOFT) {
            hz_put(hz, &n, 0x30BDu); hz_put(hz, &n, 0x30D5u); hz_put(hz, &n, 0x30C8u); hz_put(hz, &n, 0x0020u);
            const u32 st = soft_style(s);
            if (st == 1u) { hz_put(hz, &n, 0x30DBu); hz_put(hz, &n, 0x30EFu); hz_put(hz, &n, 0x30A4u); hz_put(hz, &n, 0x30C8u); hz_put(hz, &n, 0x0020u);}
            else if (st == 2u) { hz_put(hz, &n, 0x30D6u); hz_put(hz, &n, 0x30E9u); hz_put(hz, &n, 0x30C3u); hz_put(hz, &n, 0x30AFu); hz_put(hz, &n, 0x0020u);}
            else { hz_put(hz, &n, 0x30AAu); hz_put(hz, &n, 0x30D5u);}
            if (st && st <= 2u) imenu_put_num(hz, &n, e, &m, s->soft_lvl[st]);
#endif
        } else {
            hz_put(hz, &n, 0x30B9u); hz_put(hz, &n, 0x30ADu); hz_put(hz, &n, 0x30F3u); hz_put(hz, &n, 0x0020u);
            if (v == 1u) { hz_put(hz, &n, 0x30EDu); hz_put(hz, &n, 0x30FCu);}
            else if (v == 2u) { hz_put(hz, &n, 0x30D5u); hz_put(hz, &n, 0x30C4u); hz_put(hz, &n, 0x30A6u);}
            else if (v == 3u) { hz_put(hz, &n, 0x30CFu); hz_put(hz, &n, 0x30A4u);}
            else { hz_put(hz, &n, 0x30AAu); hz_put(hz, &n, 0x30D5u);}
        }
        imenu_set_title(c, slot, hz, n, e, m,0u);
        return;
    }
    if (CM_RUSSIAN) {
        if (ext == IMENU_EXT_LUT) {
            hz_put(hz, &n, 0x004Cu); hz_put(hz, &n, 0x0055u); hz_put(hz, &n, 0x0054u); hz_put(hz, &n, 0x003Au); hz_put(hz, &n, 0x0020u);
            if (!v || v > LUT_SLOTS) { hz_put(hz, &n, 0x0412u); hz_put(hz, &n, 0x044Bu); hz_put(hz, &n, 0x043Au); hz_put(hz, &n, 0x043Bu); hz_put(hz, &n, 0x002Eu); }
            else {
                imenu_put_num(hz, &n, e, &m, v);
                if (s->lut_names && (s->lut_named & (1u << v))) {
                    const u8 *d = (const u8 *)s->lut_names + (v - 1u) * LUT_NAME_SLOT + 48u;
                    hz_put(hz, &n, ' ');
                    for (u32 i = 0; i < 24u && n < 19u && d[i]; ++i)
                        hz_put(hz, &n, d[i] >= 0x20u && d[i] < 0x7Fu ? d[i] : '?');
                }
#ifdef IMENU_LUT2
                u32 pct=0x25303031u;
                if (s->lut_str == 1u) pct=0x00253537u;
                if (s->lut_str == 2u) pct=0x00253035u;
                if (s->lut_str == 3u) pct=0x00253532u;
                hz_put(hz, &n, ' ');
                for (u32 w=pct; w&255u; w>>=8) hz_put(hz, &n, w&255u);
#endif
            }
        } else if (ext == IMENU_EXT_ASPECT) {
            hz_put(hz, &n, 0x0424u); hz_put(hz, &n, 0x043Eu); hz_put(hz, &n, 0x0440u); hz_put(hz, &n, 0x043Cu); hz_put(hz, &n, 0x0430u); hz_put(hz, &n, 0x0442u); hz_put(hz, &n, 0x0020u);
            if (v == 2u) { hz_put(hz, &n, 0x0032u); hz_put(hz, &n, 0x002Eu); hz_put(hz, &n, 0x0033u); hz_put(hz, &n, 0x0033u); }
            else {
                hz_put(hz, &n, v == 1u ? '4' : v == 3u ? '5' : '3');
                hz_put(hz, &n, ':');
                hz_put(hz, &n, v == 1u ? '3' : v == 3u ? '4' : '2');
            }
        } else if (ext == IMENU_EXT_GRAIN) {
            hz_put(hz, &n, 0x0417u); hz_put(hz, &n, 0x0435u); hz_put(hz, &n, 0x0440u); hz_put(hz, &n, 0x043Du); hz_put(hz, &n, 0x043Eu); hz_put(hz, &n, 0x0020u);
            if (v == 1u || v == 2u) {
                if (v == 1u) { hz_put(hz, &n, 0x0046u); hz_put(hz, &n, 0x0055u); hz_put(hz, &n, 0x004Au); hz_put(hz, &n, 0x0049u); hz_put(hz, &n, 0x0034u); hz_put(hz, &n, 0x0030u); hz_put(hz, &n, 0x0030u); hz_put(hz, &n, 0x0020u); } else { hz_put(hz, &n, 0x0048u); hz_put(hz, &n, 0x0050u); hz_put(hz, &n, 0x0035u); hz_put(hz, &n, 0x0020u); }
                imenu_put_num(hz, &n, e, &m, a44_strength(s->gfx_lvl[v]));
            } else { hz_put(hz, &n, 0x0412u); hz_put(hz, &n, 0x044Bu); hz_put(hz, &n, 0x043Au); hz_put(hz, &n, 0x043Bu); hz_put(hz, &n, 0x002Eu); }
#ifdef SOFT_FOCUS
        } else if (ext == IMENU_EXT_SOFT) {
            hz_put(hz, &n, 0x0421u); hz_put(hz, &n, 0x043Eu); hz_put(hz, &n, 0x0444u); hz_put(hz, &n, 0x0442u); hz_put(hz, &n, 0x002Du); hz_put(hz, &n, 0x0444u); hz_put(hz, &n, 0x043Eu); hz_put(hz, &n, 0x043Au); hz_put(hz, &n, 0x0443u); hz_put(hz, &n, 0x0441u); hz_put(hz, &n, 0x0020u);
            const u32 st = soft_style(s);
            if (st == 1u) { hz_put(hz, &n, 0x0411u); hz_put(hz, &n, 0x0435u); hz_put(hz, &n, 0x043Bu); hz_put(hz, &n, 0x0430u); hz_put(hz, &n, 0x044Fu); hz_put(hz, &n, 0x0020u); }
            else if (st == 2u) { hz_put(hz, &n, 0x0427u); hz_put(hz, &n, 0x0451u); hz_put(hz, &n, 0x0440u); hz_put(hz, &n, 0x043Du); hz_put(hz, &n, 0x0430u); hz_put(hz, &n, 0x044Fu); hz_put(hz, &n, 0x0020u); }
            else { hz_put(hz, &n, 0x0412u); hz_put(hz, &n, 0x044Bu); hz_put(hz, &n, 0x043Au); hz_put(hz, &n, 0x043Bu); hz_put(hz, &n, 0x002Eu); }
            if (st && st <= 2u) imenu_put_num(hz, &n, e, &m, s->soft_lvl[st]);
#endif
        } else {
            hz_put(hz, &n, 0x041Au); hz_put(hz, &n, 0x043Eu); hz_put(hz, &n, 0x0436u); hz_put(hz, &n, 0x0430u); hz_put(hz, &n, 0x0020u);
            if (v == 1u) { hz_put(hz, &n, 0x0421u); hz_put(hz, &n, 0x043Bu); hz_put(hz, &n, 0x0430u); hz_put(hz, &n, 0x0431u); hz_put(hz, &n, 0x043Eu); }
            else if (v == 2u) { hz_put(hz, &n, 0x0421u); hz_put(hz, &n, 0x0440u); hz_put(hz, &n, 0x0435u); hz_put(hz, &n, 0x0434u); hz_put(hz, &n, 0x043Du); hz_put(hz, &n, 0x0435u); }
            else if (v == 3u) { hz_put(hz, &n, 0x0421u); hz_put(hz, &n, 0x0438u); hz_put(hz, &n, 0x043Bu); hz_put(hz, &n, 0x044Cu); hz_put(hz, &n, 0x043Du); hz_put(hz, &n, 0x043Eu); }
            else { hz_put(hz, &n, 0x0412u); hz_put(hz, &n, 0x044Bu); hz_put(hz, &n, 0x043Au); hz_put(hz, &n, 0x043Bu); hz_put(hz, &n, 0x002Eu); }
        }
        imenu_set_title(c, slot, hz, n, e, m,0u);
        return;
    }
    if (ext == IMENU_EXT_LUT) {                                   /* as lut_item: LUT：n 名称 / LUT: n name */
        hz_put(hz, &n, 'L'); hz_put(hz, &n, 'U'); hz_put(hz, &n, 'T'); hz_put(hz, &n, 0xFF1Au);
        en_w(e, &m, 0x3A54554Cu); en_put(e, &m, ' ');
        if (!v || v > LUT_SLOTS) { hz_put(hz, &n, CM_HANT ? 0x95DCu : 0x5173u); en_w(e, &m, 0x0066664Fu); }      /* 关 / Off */
        else {
            imenu_put_num(hz, &n, e, &m, v);
            u32 bit = 1u << v;
            if (s->lut_names && (s->lut_named & bit)) {
                const u8 *d = (const u8 *)s->lut_names + (v - 1u) * LUT_NAME_SLOT;
                hz_put(hz, &n, ' '); en_put(e, &m, ' ');
u32 zh_len=0u,en_len=0u;
            while (zh_len<24u && (d[2u*zh_len] || d[2u*zh_len+1u])) ++zh_len;
            while (en_len<24u && d[48u+en_len]) ++en_len;
            if (n+zh_len>24u) n=0u;
            if (m+en_len>24u) m=0u;
                            for (u32 i = 0; i < 24u && n < 30u; ++i) {
                    u32 ch = d[2u * i] | (u32)d[2u * i + 1u] << 8;
                    if (!ch) break;
                    hz_put(hz, &n, ch);
                }
                for (u32 i = 0; i < 24u && m < 30u; ++i) {
                    u32 ch = d[48u + i];
                    if (!ch) break;
                    en_put(e, &m, ch >= 0x20u && ch < 0x7Fu ? ch : '?');
                }
            }
#ifdef IMENU_LUT2
            {                                                     /* B113: " 75%" (strength) */
                u32 pct = 0x25303031u;                            /* "100%" (separate ifs: no .rodata table) */
                if (s->lut_str == 1u) pct = 0x00253537u;
                if (s->lut_str == 2u) pct = 0x00253035u;
                if (s->lut_str == 3u) pct = 0x00253532u;
                u32 size=s->lut_str?4u:5u;
                if (n+size<=24u) {
                    hz_put(hz,&n,' ');
                    for (u32 w=pct;w&255u;w>>=8) hz_put(hz,&n,w&255u);
                }
                if (m+size<=24u) {
                    en_put(e,&m,' ');
                    for (u32 w=pct;w&255u;w>>=8) en_put(e,&m,w&255u);
                }
            }
#endif
        }
    } else if (ext == IMENU_EXT_ASPECT) {
        hz_put(hz, &n, 0x7167u); hz_put(hz, &n, 0x7247u); hz_put(hz, &n, CM_HANT ? 0x756Bu : 0x753Bu); hz_put(hz, &n, 0x5E45u);  /* 照片画幅 */
        en_w(e, &m, 0x746F6850u); en_w(e, &m, 0x7361206Fu); en_w(e, &m, 0x74636570u);                         /* Photo aspect */
        hz_put(hz, &n, ' '); en_put(e, &m, ' ');
        if (v == 2u) { hz_put(hz, &n, '2'); hz_put(hz, &n, '.'); hz_put(hz, &n, '3'); hz_put(hz, &n, '3');
                       en_w(e, &m, 0x33332E32u); }
        else {
            u32 a = '3', b = '2';
            if (v == 1u) { a = '4'; b = '3'; }
            if (v == 3u) { a = '5'; b = '4'; }
            hz_put(hz, &n, a); hz_put(hz, &n, ':'); hz_put(hz, &n, b);
            en_put(e, &m, a); en_put(e, &m, ':'); en_put(e, &m, b);
        }
    } else if (ext == IMENU_EXT_GRAIN) {
        hz_put(hz, &n, 0x80F6u); hz_put(hz, &n, 0x7247u); hz_put(hz, &n, 0x9897u); hz_put(hz, &n, 0x7C92u);  /* 胶片颗粒 */
        en_w(e, &m, 0x6D6C6946u); en_w(e, &m, 0x61726720u); en_w(e, &m, 0x00006E69u);                         /* Film grain */
        hz_put(hz, &n, ' '); en_put(e, &m, ' ');
        if (v == 1u || v == 2u) {
            if (v == 1u) { hz_put(hz, &n, 'F'); hz_put(hz, &n, 'U'); hz_put(hz, &n, 'J'); hz_put(hz, &n, 'I');
                           hz_put(hz, &n, '4'); hz_put(hz, &n, '0'); hz_put(hz, &n, '0');
                           en_w(e, &m, 0x494A5546u); en_put(e, &m, '4'); en_put(e, &m, '0'); en_put(e, &m, '0'); }
            else { hz_put(hz, &n, 'H'); hz_put(hz, &n, 'P'); hz_put(hz, &n, '5');
                   en_put(e, &m, 'H'); en_put(e, &m, 'P'); en_put(e, &m, '5'); }
            hz_put(hz, &n, ' '); hz_put(hz, &n, CM_HANT ? 0x5F37u : 0x5F3Au); hz_put(hz, &n, 0x5EA6u);                          /* 强度 */
            en_put(e, &m, ' ');
            imenu_put_num(hz, &n, e, &m, a44_strength(s->gfx_lvl[v]));
        } else { hz_put(hz, &n, CM_HANT ? 0x95DCu : 0x5173u); en_w(e, &m, 0x0066664Fu); }                                          /* 关 / Off */
#ifdef SOFT_FOCUS
    } else if (ext == IMENU_EXT_SOFT) {                           /* 柔光 白柔 中 / Soft focus White Mid */
        hz_put(hz, &n, 0x67D4u); hz_put(hz, &n, 0x5149u); hz_put(hz, &n, ' ');
        en_w(e, &m, 0x74666F53u); en_w(e, &m, 0x636F6620u); en_w(e, &m, 0x20207375u); m--;
        const u32 st = soft_style(s);
        soft_style_text(hz, &n, e, &m, st);
        if (CM_HANT && !st && n && hz[n-1]==0x5173u) hz[n-1]=0x95DCu;
        if (st) { hz_put(hz, &n, ' '); en_put(e, &m, ' '); soft_level_text(hz, &n, e, &m, s->soft_lvl[st]); }
#endif
    } else {
        hz_put(hz, &n, 0x78E8u); hz_put(hz, &n, 0x76AEu); hz_put(hz, &n, ' ');                                /* 磨皮 */
        en_w(e, &m, 0x6E696B53u); en_put(e, &m, ' ');                                                         /* Skin */
        if (v == 1u) { hz_put(hz, &n, 0x5F31u); en_w(e, &m, 0x00776F4Cu); }          /* 弱 Low */
        else if (v == 2u) { hz_put(hz, &n, 0x4E2Du); en_w(e, &m, 0x0064694Du); }     /* 中 Mid */
        else if (v == 3u) { hz_put(hz, &n, CM_HANT ? 0x5F37u : 0x5F3Au); en_w(e, &m, 0x68676948u); }    /* 强 High */
        else { hz_put(hz, &n, CM_HANT ? 0x95DCu : 0x5173u); en_w(e, &m, 0x0066664Fu); }                  /* 关 Off */
    }
    u32 raw_name=(ext==IMENU_EXT_LUT && v && v<=LUT_SLOTS &&
                  s->lut_names && (s->lut_named & (1u<<v)));
    imenu_set_title(c,slot,hz,n,e,m,raw_name);
}

/* ---- carriers ---- */
IMG_FN static u32 imenu_code_used(custom_disp_state *s, u32 code)
{
    for (u32 i = 0; i < 12u; ++i) {
        if (s->imenu_codes[i] == code) return 1u;
        if ((((u32 (*)(u32))(IMENU_GET | 1u))(0x1135u + i) & 0xFFFFu) == code) return 1u;
    }
    return 0u;
}

IMG_FN static u32 imenu_page2_used(custom_disp_state *s, u32 code)
{
    for (u32 i = 0; i < 12u; ++i) if (s->imenu_codes[i] == code) return 1u;
    return 0u;
}

IMG_FN static u32 imenu_item_subpage(u32 index)
{
    const u32 *ok = (const u32 *)IMENU_OK_MAP;
    u32 sub = 0xFFu;
    for (u32 i = 0; i < 46u; ++i) if (ok[2u * i] == index) { sub = ok[2u * i + 1u]; break; }
    if (sub == 0xFFu) return 0xFFu;
    const u32 *sp = (const u32 *)IMENU_SUB_MAP;
    for (u32 i = 0; i < 77u; ++i) if (sp[2u * i] == sub) return sp[2u * i + 1u];
    return 0xFFu;
}

IMG_FN static u32 imenu_can_dial_subpage(u32 sp)
{
    if (sp >= 0x47u) return 0u;
    if (sp == 0x07u || sp == 0x2Eu || sp == 0x31u || sp == 0x32u || sp == 0x36u ||
        sp == 0x3Bu || sp == 0x3Cu || sp == 0x3Du || sp == 0x3Eu) return 0u;
    return 1u;
}

IMG_FN static void imenu_titles_back(custom_disp_state *s)
{
    volatile u32 *dt = (volatile u32 *)IMENU_DESC_TABLE;
    for (u32 k = 0; k < IMENU_EXT_COUNT; ++k) {
        if (s->imenu_ext_lent & (1u << k)) {
            volatile u32 *t = imenu_title_entry(s->imenu_ext_index[k]);
            if (t) { t[1] = s->imenu_ext_title[2u * k]; t[2] = s->imenu_ext_title[2u * k + 1u]; }
            s->imenu_ext_lent &= ~(1u << k);
        }
        if (s->imenu_strip_subpage[k] < 0x4Du && s->imenu_strip_orig_desc[k]) {
            dt[s->imenu_strip_subpage[k]] = s->imenu_strip_orig_desc[k];
            s->imenu_strip_subpage[k] = 0xFFu;
            s->imenu_strip_orig_desc[k] = 0u;
        }
    }
}

/* Page 2 is being built (first cell): choose a carrier per extension code on the page and lend its title. */
IMG_FN static void imenu_ext_prepare(cm_t *c, custom_disp_state *s)
{
    const u32 *items = (const u32 *)IMENU_ITEMS;
    imenu_titles_back(s);
    s->imenu_ext_f1_titled = 0u;
    if (!s->imenu_ext_lut_scanned) { lut_scan_names(c, s); s->imenu_ext_lut_scanned = 1u; }
    /* pick grain's carrier first so it gets a proven dial-capable item (e.g. 0x1B) from PREF0/1 */
    for (u32 step = 0; step < IMENU_EXT_COUNT; ++step) {
        const u32 k = step == 0u ? IMENU_EXT_GRAIN : (step <= IMENU_EXT_GRAIN ? step - 1u : step);
        s->imenu_ext_carrier[k] = 0u;
    }
    for (u32 step = 0; step < IMENU_EXT_COUNT; ++step) {
        const u32 k = step == 0u ? IMENU_EXT_GRAIN : (step <= IMENU_EXT_GRAIN ? step - 1u : step);
        if (!imenu_code_used(s, IMENU_EXT_FIRST + k)) continue;
        for (u32 jj = 0; jj < 8u + 37u; ++jj) {       /* first the carriers seen working, then any other item */
            u32 code, index = 0xFFu;
            if (jj < 8u) {
                code = ((jj < 4u ? IMENU_EXT_PREF0 : IMENU_EXT_PREF1) >> (8u * (jj & 3u))) & 0xFFu;
                if (code == 0xFFu) continue;
                for (u32 q = 0; q < 37u; ++q) if (items[3u * q] == code) index = items[3u * q + 1u];
                if (index == 0xFFu) continue;
            } else { code = items[3u * (jj - 8u)]; index = items[3u * (jj - 8u) + 1u]; }
            /* 0x1A no picture object, 0x0C / 0x1E / 0x1D drew blank in the emulator, 0x09 own OK
             * handling (an OK on it hung a later dial, emulator), 0x15/0x16/0x18 header items */
            if (code == 0x1Au || code == 0x0Cu || code == 0x1Eu || code == 0x1Du || code == 0x09u ||
                code == 0x15u || code == 0x16u || code == 0x18u) continue;
            if (code < 64u && ((code < 32u ? s->imenu_ext_bad0 >> code : s->imenu_ext_bad1 >> (code - 32u)) & 1u)) continue;
            /* not the items the stock treats specially: code 0x23 (cell builder), indexes 0x19/0x28/0x29 (availability) */
            u32 dup = 0u;
            for (u32 q = 0; q < IMENU_EXT_COUNT; ++q) if (s->imenu_ext_carrier[q] == code) dup = 1u;
            if (dup || code == 0x23u || index == 0x19u || index == 0x28u || index == 0x29u ||
                (jj < 8u ? imenu_page2_used(s, code) : imenu_code_used(s, code))) continue;
            volatile u32 *t = imenu_title_entry(index);
            if (!t || !imenu_list_item(index)) continue;
            const u32 sp = imenu_item_subpage(index);
            if (!imenu_can_dial_subpage(sp)) continue;
            s->imenu_ext_carrier[k] = (u8)code;
            s->imenu_ext_index[k] = (u8)index;
            s->imenu_ext_title[2u * k] = t[1]; s->imenu_ext_title[2u * k + 1u] = t[2];
            imenu_title_text(c, s, k);
            t[1] = IMENU_TITLE_SLOT_KIND; t[2] = IMENU_EXT_SLOT0 + k;
            s->imenu_ext_lent |= 1u << k;
            if (s->imenu_strip_desc && sp < 0x4Du) {
                volatile u32 *dt = (volatile u32 *)IMENU_DESC_TABLE;
                u32 orig = dt[sp];
                if (orig) {
                    const u32 *src = (const u32 *)orig;
                    u32 *dst = (u32 *)s->imenu_strip_desc + 8u * k;
                    for (u32 i = 0; i < 8u; ++i) dst[i] = src[i];
                    dst[5] = s->imenu_strip_cbs[5];      /* dial_step: never writes the carrier's stock setting */
                    s->imenu_strip_orig_desc[k] = orig;
                    s->imenu_strip_subpage[k] = (u8)sp;
                    dt[sp] = (u32)dst;
                }
            }
            break;
        }
    }
}

/* Which extension is on a page-2 cell, checked against the item the stock grid holds there (so the video grid and a
 * page-1 grid never match). IMENU_EXT_COUNT if none. */
IMG_FN static u32 imenu_ext_at(custom_disp_state *s, u32 cell)
{
    if (!s->imenu_page || cell >= 12u) return IMENU_EXT_COUNT;
    u32 code = s->imenu_codes[cell];
    if (!imenu_is_ext(code)) return IMENU_EXT_COUNT;
    u32 k = code - IMENU_EXT_FIRST;
    if (!s->imenu_ext_carrier[k] ||
        (((u32 (*)(u32))(IMENU_CELL_ITEM | 1u))(cell) & 0xFFFFu) != s->imenu_ext_index[k]) return IMENU_EXT_COUNT;
    return k;
}

/* ---- changing a value (same code as the extension menu, without opening its pages) ---- */
IMG_FN static void imenu_ext_flush(cm_t *c, custom_disp_state *s)
{

    u32 d = s->imenu_ext_dirty, left = 0u;   /* C116 (audit N11): bit 0 grain + main settings, bit 1 soft focus */
    if (d & 1u) {
        u32 saved=c->saves;
        save_cfg(c);
        s->gfx_error = c->saves==saved || !gfx_save(s);
        if (s->gfx_error) left |= 1u;
    }
#ifdef SOFT_FOCUS
    if (d & 2u) {
        soft_commit(s);
        if (s->soft_error) left |= 2u;
    }
#endif
    s->imenu_ext_dirty = left;
}

IMG_FN static u32 imenu_ext_change(cm_t *c, custom_disp_state *s, u32 ext, u32 kind)
{
    const u32 rear = kind == 50u || kind == 51u, front = kind == 52u || kind == 53u;
    const s32_v dir = (kind == 50u || kind == 52u) ? -1 : 1;              /* OK (49) steps forward */
    if (ext == IMENU_EXT_ASPECT) {
        u32 sel = BTP(c) ? BTP(c)->a43_sel & 3u : 0u;                      /* display order 3:2, 4:3, 5:4, 2.33 */
        u32 pos = sel ^ (sel >> 1);                                          /* = 2-bit Gray code, its own inverse */
        for (u32 tries = 0; tries < 4u; ++tries) {
            pos = (pos + (dir > 0 ? 1u : 3u)) & 3u;
            u32 want = pos ^ (pos >> 1);
            if (imenu_aspect_ok(c, want)) {
                s->imenu_ext_quiet = 1u; a43_pick(want); s->imenu_ext_quiet = 0u;
                return 1u;
            }
        }
        return 0u;
    }
    if (ext == IMENU_EXT_LUT) {
        u32 mode = s->lut_mode;
        for (u32 tries = 0; tries <= LUT_SLOTS; ++tries) {
            mode = dir > 0 ? (mode >= LUT_SLOTS ? 0u : mode + 1u) : (mode ? mode - 1u : LUT_SLOTS);
            if (!mode || !(s->lut_missing & (1u << mode))) break;
        }
        if (mode == s->lut_mode) return 0u;
        lut_preview_d9(c,s,mode,s->lut_str);
        return 1u;
    }
    if (ext == IMENU_EXT_GRAIN) {
        u32 st = A44_LOG(c)[A44_MODE];
        if (rear) {                                                         /* strength of the current style */
            if (st != 1u && st != 2u) return 0u;
            u32 lv = a44_strength(s->gfx_lvl[st]);
            if ((dir < 0 && lv <= 1u) || (dir > 0 && lv >= A44_STRENGTHS)) return 0u;
            lv = dir > 0 ? lv + 1u : lv - 1u;
            s->gfx_lvl[st] = (u8)lv;
            A44_LOG(c)[A44_LEVEL] = lv;
        } else {
            st = dir > 0 ? (st >= 2u ? 0u : st + 1u) : (st ? st - 1u : 2u);     /* off, FUJI400, HP5 */
            gfx_activate(c, s, st);
        }
        (void)front;
        /* dial clicks change the setting in memory only; the two card writes follow on OK or when page 1 is built
         * (a write per click hung the emulator after a few presses) */
        a44_label(c);
        s->imenu_ext_dirty |= 1u;
        if (kind == 49u) imenu_ext_flush(c, s);
        return 1u;
    }
#ifdef SOFT_FOCUS
    if (ext == IMENU_EXT_SOFT) {                                            /* like grain: rear = level, else style */
        u32 st = soft_style(s);
        if (rear) {
            if (!st) return 0u;
            u32 lv = s->soft_lvl[st];
            if ((dir < 0 && !lv) || (dir > 0 && lv >= 2u)) return 0u;
            soft_set_level(s, dir > 0 ? lv + 1u : lv - 1u);
        } else {
            st = dir > 0 ? (st >= 2u ? 0u : st + 1u) : (st ? st - 1u : 2u);   /* off, white, black */
            soft_set_style(s, st);
        }
        s->imenu_ext_dirty |= 2u;
        if (kind == 49u) imenu_ext_flush(c, s);
        return 1u;
    }
#endif
    {
        u32 level = (c->date_stamp_drive >> F5_LEVEL_SHIFT) & 3u;
        level = dir > 0 ? (level + 1u) & 3u : (level + 3u) & 3u;
        s->f5_skin_error = !f5_save_skin(s->f5_skin_path, level);
        if (s->f5_skin_error) return 0u;
        c->date_stamp_drive = (u8)((c->date_stamp_drive & ~F5_LEVEL_BITS) | (level << F5_LEVEL_SHIFT));
        return 1u;
    }
}

/* Our list: the carrier's own values (the stock list the hook finds in the cell object), each with our picture. */
IMG_FN static u32 imenu_ext_list(cm_t *c, custom_disp_state *s, u32 ext, const u32 *stock, u32 count)
{
    volatile u32 *l = (volatile u32 *)s->imenu_ext_lists + ext * IMENU_EXT_VALUES * 5u;
    const u32 pic = imenu_picture(c, s, ext);
    const u32 a = (u32)stock;
    if (!count || !((a >= RAM_LO && a < RAM_HI) || (a >= 0x10020000u && a < 0x12200000u)) || (a & 3u)) return 0u;
    if (count > IMENU_EXT_VALUES) count = IMENU_EXT_VALUES;
    /* the carrier's values first, then 0..95 again: the cell finds an entry whatever the carrier's value is */
    for (u32 v = 0; v < IMENU_EXT_VALUES; ++v) {
        l[5u * v] = v < count ? stock[5u * v] : v - count;
        l[5u * v + 1u] = 0u; l[5u * v + 2u] = pic; l[5u * v + 3u] = 0u; l[5u * v + 4u] = 0u;
    }
    return IMENU_EXT_VALUES;
}

/* Returns IMENU_EXT_PASS when the B100/B101 code should handle the call. */
#define IMENU_EXT_PASS 0xFFFFFFFFu
IMG_FN static u32 imenu_ext_vui(cm_t *c, custom_disp_state *s, u32 kind, u32 *r)
{
    if (!s->imenu_ext_lists) return IMENU_EXT_PASS;
    if (kind == 40u) {                                    /* cell builder: r[14] = key, r[0] = stock code */
        const u32 key = r[14];
        if (key < 0x1135u || key > 0x1140u) return IMENU_EXT_PASS;
        if (key == 0x1135u) {
            if (s->imenu_page) imenu_ext_prepare(c, s);
            else { imenu_titles_back(s); if (s->imenu_ext_dirty) imenu_ext_flush(c, s); }
        }
        if (!s->imenu_page) return IMENU_EXT_PASS;
        const u32 code = s->imenu_codes[key - 0x1135u];
        if (!imenu_is_ext(code)) return IMENU_EXT_PASS;
        const u32 carrier = s->imenu_ext_carrier[code - IMENU_EXT_FIRST];
        if (!carrier) return IMENU_EXT_PASS;              /* no free carrier: the stock code stays (reported) */
        return 0x80000000u | carrier;
    }
    if (kind == 44u) {                                    /* f1 lookup: r[14] = code, r[0] = stock result */
        if (s->imenu_f1_page && s->imenu_ext_f1_rows && !s->imenu_ext_f1_titled) imenu_ext_f1_labels(c, s);
        const u32 code = r[14] & 0xFFFFu;
        if (!imenu_is_ext(code) || !s->imenu_ext_f1) return IMENU_EXT_PASS;
        volatile u32 *e = (volatile u32 *)s->imenu_ext_f1 + 4u * (code - IMENU_EXT_FIRST);
        e[2] = s->imenu_ext_pic + (CM_JAPANESE ? IMENU_PIC_F1_JP_0 : CM_RUSSIAN ? IMENU_PIC_F1_RU_0 : CM_HANT ? IMENU_PIC_F1_HANT_0 : CM_HANS ? IMENU_PIC_F1_ZH_0 : IMENU_PIC_F1_EN_0) + (code - IMENU_EXT_FIRST);
        return (u32)e;
    }
    if (kind == 49u || (kind >= 50u && kind <= 53u)) {   /* OK, dials: take over on our cells */
        if (vui_video(c) || !imenu_main_grid()) return IMENU_EXT_PASS;
        const u32 cell = ((u32 (*)(void))(IMENU_CUR_CELL | 1u))();
        const u32 ext = imenu_ext_at(s, cell);
        if (ext >= IMENU_EXT_COUNT) return IMENU_EXT_PASS;
        /* B111 (user 2026-12-07): the aspect cell changes directly again, as in B103-B105. Its strip callback only
         * set the value quietly; without the grid rebuild below live view did not refit until OK or a half-press. */
        if (kind >= 50u && kind <= 53u && s->imenu_strip_strs && ext != IMENU_EXT_ASPECT) {
            imenu_ext_strip_open(c, s, ext, 0x40u + (kind - 50u));
            return 1u;
        }
        if (kind == 49u && s->imenu_ext_dirty) imenu_ext_flush(c, s);
        if (imenu_ext_change(c, s, ext, kind)) {
            imenu_title_text(c, s, ext);
            s->imenu_ext_changes++;
            imenu_diag(c, kind, cell);
            if (((int (*)(u32, u32))(IMENU_SET | 1u))(0x3B0Au, cell) == 1)
                ((void (*)(u32))(IMENU_REBUILD | 1u))(0u);
        }
        return 1u;                                        /* handled, even when the value could not change */
    }
    if (kind == 55u) {                                    /* availability: r[14] = cell, r[0] = stock (1 = dimmed) */
        const u32 cell = r[14];
        if (!s->imenu_page || cell >= 12u || vui_video(c)) return IMENU_EXT_PASS;
        volatile u32 *flag = (volatile u32 *)(IMENU_AVAIL_FLAGS + cell * 8u + 0x198u);
        const u32 code = s->imenu_codes[cell];
        if (imenu_is_ext(code) && s->imenu_ext_carrier[code - IMENU_EXT_FIRST] &&
            *(volatile u16 *)(IMENU_CELL_INDEX + 2u * cell) == s->imenu_ext_index[code - IMENU_EXT_FIRST])
            *flag = 0u;                                   /* our cells are always usable */
        return IMENU_EXT_PASS;
    }
    if (kind == 54u) {                                    /* draw: r[4] = cell, r[5] = cell object, r[6] row, r[11] grid */
        u32 *obj = (u32 *)r[5];
        if (obj && (u32)obj >= RAM_LO && (u32)obj < RAM_HI &&
            obj[1] == 0xC1864820u && obj[2] == 13u &&
            FW(u32 (*)(u32), 0x10456098u)(0x168Cu) == 1u) {
            u32 sh = ogm_video_tile_shadow();
            return sh ? sh : IMENU_EXT_PASS;
        }
        const u32 ext = imenu_ext_at(s, r[4]);
        if (ext >= IMENU_EXT_COUNT) return IMENU_EXT_PASS;
        const u32 n = obj ? imenu_ext_list(c, s, ext, (const u32 *)obj[1], obj[2]) : 0u;
        if (!n) {                                         /* a carrier without a picture object: not again */
            const u32 code = s->imenu_ext_carrier[ext];
            if (code < 32u) s->imenu_ext_bad0 |= 1u << code; else if (code < 64u) s->imenu_ext_bad1 |= 1u << (code - 32u);
            return IMENU_EXT_PASS;
        }
        obj[2] = n;
        return s->imenu_ext_lists + ext * IMENU_EXT_VALUES * 20u;
    }
    return IMENU_EXT_PASS;
}

/* ---- B105/B106: all 4 custom cells through the stock dial strip (state 2: type 3 for grain, type 4 for others) ---- */
IMG_FN static void imenu_strip_title(cm_t *c, custom_disp_state *s, u32 ext)
{
    imenu_title_text(c, s, ext);
    const u32 slot = IMENU_EXT_SLOT0 + ext;
    const volatile u32 *st = (const volatile u32 *)IMENU_STATE_BLK;
    const u32 mode = ((u32 (*)(void))(0x1045509Eu | 1u))();
    ((void (*)(u32))(0x103CC9F8u | 1u))(0u);
    for (u32 pass = 0; pass < 2u; ++pass) {
        const u32 disp = pass ? 2u : 0u;
        const u32 wid = st[pass ? 6u : 5u];               /* +0x14 landscape, +0x18 portrait */
        ((void (*)(u32))(0x1038E484u | 1u))(disp);
        const u32 cont = ((u32 (*)(void))(0x1038E478u | 1u))();
        if (!cont) continue;
        volatile u32 *w = ((volatile u32 *(*)(u32, u32))(0x10446EB8u | 1u))(wid, cont);
        if (!w) continue;
        w[0x0Cu / 4u] = IMENU_TITLE_SLOT_KIND;
        w[0x28u / 4u] = 1u;
        w[0x3Cu / 4u] = 0u;
        w[0x40u / 4u] = pass ? 0x2F4u : 0x2EDu;
        w[0x44u / 4u] = 1u;
        ((void (*)(volatile u32 *, u32))(0x1044736Eu | 1u))(w, slot);
        /* match stock 0x103CDB4A: only repaint the active orientation's container */
        if (pass == 0u ? (mode == 1u || ((u32 (*)(void))(0x103CC7C2u | 1u))() != 0u) : (mode == 4u))
            ((void (*)(u32, u32))(0x10446EC0u | 1u))(cont, 0x104467A5u);
    }
    if (mode == 1u) ((void (*)(u32))(0x1038E484u | 1u))(0u);
}

IMG_FN static u32 imenu_grain_dial_step(u32 subpage, u32 action, u32 wrap_bot, u32 wrap_top, u32 *steps_out)
{
    (void)subpage; (void)wrap_bot; (void)wrap_top;
    cm_t *c = cm_get();
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    if (!s || !steps_out) return 0u;
    if (s->imenu_strip_ext == IMENU_EXT_GRAIN) {
        if (action == 0x42u || action == 0x43u) { *steps_out = 1u; return 1u; }
        if (action == 0x40u || action == 0x41u) {
            u32 st = A44_LOG(c)[A44_MODE];
            if (st != 1u && st != 2u) { *steps_out = 0u; return 0u; }
            *steps_out = 1u;
            return 1u;
        }
        *steps_out = 0u;
        return 0u;
    }
#ifdef SOFT_FOCUS
    if (s->imenu_strip_ext == IMENU_EXT_SOFT) {
        if (action == 0x42u || action == 0x43u) { *steps_out = 1u; return 1u; }
        if ((action == 0x40u || action == 0x41u) && soft_style(s)) { *steps_out = 1u; return 1u; }
        *steps_out = 0u;
        return 0u;
    }
#endif
#ifdef IMENU_LUT2
    if (s->imenu_strip_ext == IMENU_EXT_LUT) {          /* B113: front = strength (only while a LUT is on), rear = style */
        if ((action == 0x42u || action == 0x43u) && s->lut_mode) { *steps_out = 1u; return 1u; }
        if ((action == 0x40u || action == 0x41u) && s->imenu_strip_cnt >= 2u) { *steps_out = 1u; return 1u; }
        *steps_out = 0u;
        return 0u;
    }
#endif
    if (action >= 0x40u && action <= 0x43u && s->imenu_strip_cnt >= 2u) { *steps_out = 1u; return 1u; }
    *steps_out = 0u;
    return 0u;
}

IMG_FN static void imenu_ext_sync_cell(cm_t *c, custom_disp_state *s, u32 ext)
{
    const u32 pic = imenu_picture(c, s, ext);
    volatile u32 *l = (volatile u32 *)s->imenu_ext_lists + ext * IMENU_EXT_VALUES * 5u;
    for (u32 v = 0; v < IMENU_EXT_VALUES; ++v) l[5u * v + 2u] = pic;
}

IMG_FN static void imenu_grain_cb0(u32 bot_idx, u32 top_idx)
{
    (void)top_idx;
    cm_t *c = cm_get();
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    if (!s) return;
    const u32 ext = s->imenu_strip_ext;
    if (ext == IMENU_EXT_GRAIN) {
        const u32 st = A44_LOG(c)[A44_MODE];
        if (st != 1u && st != 2u) return;
        const u32 lv = bot_idx < A44_STRENGTHS ? bot_idx + 1u : A44_STRENGTHS;
        s->gfx_lvl[st] = (u8)lv;
        A44_LOG(c)[A44_LEVEL] = lv;
        a44_label(c);
        s->imenu_ext_dirty |= 1u;
#ifdef SOFT_FOCUS
    } else if (ext == IMENU_EXT_SOFT) {
        if (!soft_style(s)) return;
        soft_set_level(s, bot_idx < 3u ? bot_idx : 2u);
        s->imenu_ext_dirty |= 2u;
#endif
    } else if (ext == IMENU_EXT_ASPECT) {
        if (bot_idx >= s->imenu_strip_cnt) return;
        const u32 want = s->imenu_strip_vals[bot_idx];
        if (imenu_aspect_ok(c, want)) {
            s->imenu_ext_quiet = 1u; a43_pick(want); s->imenu_ext_quiet = 0u;
        }
    } else if (ext == IMENU_EXT_LUT) {
        if (bot_idx >= s->imenu_strip_cnt) return;
        const u32 mode = s->imenu_strip_vals[bot_idx];
        if (mode != s->lut_mode) {
            lut_preview_d9(c,s,mode,s->lut_str);
#ifdef IMENU_LUT2
            ((void (*)(void))(0x1038D57Au | 1u))();       /* B113: top row (strength) dims while OFF */
#endif
        }
    } else if (ext == IMENU_EXT_SKIN) {
        const u32 lv = bot_idx & 3u;
        s->f5_skin_error = !f5_save_skin(s->f5_skin_path, lv);
        if (!s->f5_skin_error)
            c->date_stamp_drive = (u8)((c->date_stamp_drive & ~F5_LEVEL_BITS) | (lv << F5_LEVEL_SHIFT));
    } else {
        return;
    }
    s->imenu_ext_changes++;
    imenu_ext_sync_cell(c, s, ext);
    imenu_strip_title(c, s, ext);
}

IMG_FN static void imenu_grain_cb1(u32 bot_idx, u32 top_idx)
{
    (void)bot_idx;
    cm_t *c = cm_get();
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    if (!s) return;
#ifdef IMENU_LUT2
    if (s->imenu_strip_ext == IMENU_EXT_LUT) {          /* B113: front dial = strength 100 / 75 / 50 / 25 % */
        const u32 str = top_idx <= 3u ? top_idx : 0u;
        volatile u32 *ld = (volatile u32 *)(s->imenu_strip_strs+80u);
        for (u32 i = 0; i < s->imenu_strip_cnt; ++i) ld[5u * i + 2u] = str;
        if (str != s->lut_str) {
            lut_preview_d9(c,s,s->lut_mode,str);
        }
        s->imenu_ext_changes++;
        imenu_ext_sync_cell(c, s, IMENU_EXT_LUT);
        imenu_strip_title(c, s, IMENU_EXT_LUT);
        return;
    }
#endif
    const u32 st = top_idx <= 2u ? top_idx : 0u;
#ifdef SOFT_FOCUS
    if (s->imenu_strip_ext == IMENU_EXT_SOFT) {
        soft_set_style(s, st);
        volatile u32 *sd = (volatile u32 *)IMENU_STRIP_TOP;
        for (u32 i = 0; i < 3u; ++i) sd[5u * i + 2u] = st;
        if (st) *(volatile u32 *)(IMENU_STRIP_DATA + 8u) = s->soft_lvl[st];
        ((void (*)(void))(0x1038D57Au | 1u))();
        s->imenu_ext_dirty |= 2u;
        s->imenu_ext_changes++;
        imenu_ext_sync_cell(c, s, IMENU_EXT_SOFT);
        imenu_strip_title(c, s, IMENU_EXT_SOFT);
        return;
    }
#endif
    gfx_activate(c, s, st);
    a44_label(c);
    volatile u32 *td = (volatile u32 *)IMENU_STRIP_TOP;
    for (u32 i = 0; i < A44_STRENGTHS; ++i) td[5u * i + 2u] = st;
    if (st == 1u || st == 2u)
        *(volatile u32 *)(IMENU_STRIP_DATA + 8u) = a44_strength(s->gfx_lvl[st]) - 1u;
    ((void (*)(void))(0x1038D57Au | 1u))();               /* refresh bottom row highlight / dim state */
    s->imenu_ext_dirty |= 1u;
    s->imenu_ext_changes++;
    imenu_ext_sync_cell(c, s, IMENU_EXT_GRAIN);
    imenu_strip_title(c, s, IMENU_EXT_GRAIN);
}

IMG_FN static void imenu_grain_cb2(u32 bot_idx)
{
    volatile u32 *td = (volatile u32 *)IMENU_STRIP_TOP;
    u32 cur;
    u32 cnt = A44_STRENGTHS;
#ifdef SOFT_FOCUS
    {
        cm_t *c = cm_get();
        custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
        if (s && s->imenu_strip_ext == IMENU_EXT_SOFT) cnt = 3u;
#ifdef IMENU_LUT2
        if (s && s->imenu_strip_ext == IMENU_EXT_LUT) { cnt=s->imenu_strip_cnt; td=(volatile u32 *)(s->imenu_strip_strs+80u); }
#endif
    }
#endif
    if (bot_idx>=cnt) return;
    cur=td[5u*bot_idx+2u];
    for (u32 i = 0; i < cnt; ++i) td[5u * i + 2u] = cur;
}

IMG_FN static u32 imenu_grain_cb3(u32 bot_idx)
{
    (void)bot_idx;
    cm_t *c = cm_get();
    if (!c) return 1u;
#ifdef SOFT_FOCUS
    {
        custom_disp_state *s = (custom_disp_state *)c->custom_state;
        if (s && s->imenu_strip_ext == IMENU_EXT_SOFT) return soft_style(s) ? 0u : 1u;
#ifdef IMENU_LUT2
        if (s && s->imenu_strip_ext == IMENU_EXT_LUT) return 0u;
#endif
    }
#endif
    const u32 st = A44_LOG(c)[A44_MODE];
    return (st == 1u || st == 2u) ? 0u : 1u;             /* 1 = dimmed when grain is OFF */
}

IMG_FN static u32 imenu_grain_cb4(void)
{
#ifdef IMENU_LUT2
    cm_t *c = cm_get();
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    if (s && s->imenu_strip_ext == IMENU_EXT_LUT) return s->lut_mode ? 0u : 1u;   /* strength dims while OFF */
#endif
    return 0u;                                            /* top row (OFF / FUJI400 / HP5) always available */
}

IMG_FN static void imenu_ext_strip_open(cm_t *c, custom_disp_state *s, u32 ext, u32 action)
{
    s->imenu_strip_ext = ext;
    s->imenu_strip_tw = 0u;                                 /* B112: title width since this strip opened */
    u16 *ids = (u16 *)(s->imenu_strip_strs + 36u);
    u32 cnt = 0u, cur = 0u;
    if (ext == IMENU_EXT_ASPECT) {
        const u32 cur_sel = BTP(c) ? (BTP(c)->a43_sel & 3u) : 0u;
        for (u32 pos = 0; pos < 4u; ++pos) {
            const u32 sel = pos ^ (pos >> 1);             /* display order: 3:2, 4:3, 5:4, 2.33 */
            if (!imenu_aspect_ok(c, sel)) continue;
            if (sel == cur_sel) cur = cnt;
            s->imenu_strip_vals[cnt] = (u8)sel;
            ids[cnt] = (u16)(s->imenu_ext_pic + IMENU_PIC_ASP_32 + pos);
            cnt++;
        }
        if (!cnt) {                                       /* fallback when cfg not ready: show 3:2 */
            s->imenu_strip_vals[0] = (u8)cur_sel;
            ids[0] = (u16)imenu_picture(c, s, IMENU_EXT_ASPECT);
            cnt = 1u; cur = 0u;
        }
    } else if (ext == IMENU_EXT_LUT) {
        const u32 cur_mode = s->lut_mode;
        for (u32 m = 0; m <= LUT_SLOTS; ++m) {
            if (m && (s->lut_missing & (1u << m))) continue;
            if (m == cur_mode) cur = cnt;
            s->imenu_strip_vals[cnt] = (u8)m;
            ids[cnt] = (u16)(s->imenu_ext_pic + (m ? IMENU_PIC_LUT_1 + m - 1u : (CM_JAPANESE ? IMENU_PIC_LUT_OFF_JP : CM_RUSSIAN ? IMENU_PIC_LUT_OFF_RU : CM_HANT ? IMENU_PIC_LUT_OFF_HANT : CM_HANS ? IMENU_PIC_LUT_OFF_HANS : IMENU_PIC_LUT_OFF)));
            cnt++;
        }
    } else if (ext == IMENU_EXT_SKIN) {
        cur = (c->date_stamp_drive >> F5_LEVEL_SHIFT) & 3u;
        cnt = 4u;
        for (u32 lv = 0; lv < 4u; ++lv) {
            s->imenu_strip_vals[lv] = (u8)lv;
            ids[lv] = (u16)(s->imenu_ext_pic + (CM_JAPANESE ? IMENU_PIC_SK_JP_0 : CM_RUSSIAN ? IMENU_PIC_SK_RU_0 : CM_HANT ? IMENU_PIC_SK_HANT_0 : CM_HANS ? (lv == 0u ? IMENU_PIC_SK_HANS_OFF : IMENU_PIC_SK_ZH_0) : IMENU_PIC_SK_EN_0) + lv);
        }
    }
    s->imenu_strip_cnt = cnt;

    ((void (*)(void))(0x103CB2A0u | 1u))();               /* exit state 0 (saves remembered cell) */
    *(volatile u8 *)IMENU_STATE_BLK = 2u;                 /* enter state 2 */
    ((void (*)(u32))(0x10471C76u | 1u))(0x5Fu);
    ((void (*)(u32, u32))(0x102F0C26u | 1u))(0u, 0x100u);
    ((void (*)(u32))(0x104171DEu | 1u))(0u);
    ((void (*)(void))(0x103CB7FEu | 1u))();
    ((void (*)(u32))(0x104171DEu | 1u))(1u);
    ((void (*)(void))(0x103CB7FEu | 1u))();
    ((void (*)(u32))(0x104171DEu | 1u))(0u);
    ((void (*)(void))(0x103D1F48u | 1u))();

    if (ext == IMENU_EXT_GRAIN) {
        const u32 st_raw = A44_LOG(c)[A44_MODE];
        const u32 st = st_raw <= 2u ? st_raw : 0u;
        const u32 bot = (st == 1u || st == 2u) ? a44_strength(s->gfx_lvl[st]) - 1u : 0u;
        *(volatile u32 *)(IMENU_STATE_BLK + 0x80u) = bot;
        *(volatile u32 *)(IMENU_STATE_BLK + 0x84u) = 0u;  /* bottom row clamp (1..6) */
        *(volatile u32 *)(IMENU_STATE_BLK + 0x88u) = 1u;  /* top row wrap (OFF / FUJI400 / HP5) */
        ids[0] = (u16)(s->imenu_ext_pic + (CM_JAPANESE ? IMENU_PIC_ST_OFF_JP : CM_RUSSIAN ? IMENU_PIC_ST_OFF_RU : CM_HANT ? IMENU_PIC_ST_OFF_HANT : CM_HANS ? IMENU_PIC_ST_OFF_ZH : IMENU_PIC_ST_OFF_EN));
        ids[1] = (u16)(s->imenu_ext_pic + IMENU_PIC_ST_FUJI);
        ids[2] = (u16)(s->imenu_ext_pic + IMENU_PIC_ST_HP5);
        ((void (*)(u32))(0x103CD8D8u | 1u))(3u);          /* type 3 = 2-row strip (same as ISO) */
        ((void (*)(u32, u32, u32, u32, u32))(0x103D2040u | 1u))(
            s->imenu_strip_cbs[0], s->imenu_strip_cbs[1], s->imenu_strip_cbs[2],
            s->imenu_strip_cbs[3], s->imenu_strip_cbs[4]);
        ((void (*)(u32, u32, u32, u32, u32))(0x103CD952u | 1u))(
            A44_STRENGTHS, 3u, s->imenu_strip_strs, IMENU_STRIP_TOP, 0u);
        volatile u32 *td = (volatile u32 *)IMENU_STRIP_TOP;
        for (u32 i = 0; i < A44_STRENGTHS; ++i) {
            td[5u * i + 0u] = 3u;
            *(volatile u8 *)(td + 5u * i + 1u) = 1u;      /* top kind 1 = u16 image IDs */
            td[5u * i + 2u] = st;
            td[5u * i + 3u] = 1u;
            td[5u * i + 4u] = (u32)ids;
        }
#ifdef IMENU_LUT2
    } else if (ext == IMENU_EXT_LUT) {                   /* B113: top strength (front, clamped), bottom style (rear) */
        u16 *tids = (u16 *)(s->imenu_strip_strs + 72u);
        tids[0] = (u16)(s->imenu_ext_pic + IMENU_PIC_ST_LS_100);
        tids[1] = (u16)(s->imenu_ext_pic + IMENU_PIC_ST_LS_75);
        tids[2] = (u16)(s->imenu_ext_pic + IMENU_PIC_ST_LS_50);
        tids[3] = (u16)(s->imenu_ext_pic + IMENU_PIC_ST_LS_25);
        const u32 str = s->lut_str <= 3u ? s->lut_str : 0u;
        *(volatile u32 *)(IMENU_STATE_BLK + 0x80u) = cur;
        *(volatile u32 *)(IMENU_STATE_BLK + 0x84u) = 1u;  /* bottom (styles) wraps, as the old one-row strip */
        *(volatile u32 *)(IMENU_STATE_BLK + 0x88u) = 0u;  /* top (strength) clamps */
        ((void (*)(u32))(0x103CD8D8u | 1u))(3u);
        ((void (*)(u32, u32, u32, u32, u32))(0x103D2040u | 1u))(
            s->imenu_strip_cbs[0], s->imenu_strip_cbs[1], s->imenu_strip_cbs[2],
            s->imenu_strip_cbs[3], s->imenu_strip_cbs[4]);
        ((void (*)(u32, u32, u32, u32, u32))(0x103CD952u | 1u))(cnt, 1u, (u32)ids, s->imenu_strip_strs+80u, 0u);
        volatile u32 *ld = (volatile u32 *)(s->imenu_strip_strs+80u);
        for (u32 i = 0; i < cnt; ++i) {
            ld[5u * i + 0u] = 4u;
            *(volatile u8 *)(ld + 5u * i + 1u) = 1u;      /* top kind 1 = u16 image IDs */
            ld[5u * i + 2u] = str;
            ld[5u * i + 3u] = 0u;
            ld[5u * i + 4u] = (u32)tids;
        }
#endif
#ifdef SOFT_FOCUS
    } else if (ext == IMENU_EXT_SOFT) {                  /* as grain: top 关 / 白柔 / 黑柔, bottom levels 1-3 */
        const u32 st = soft_style(s);
        *(volatile u32 *)(IMENU_STATE_BLK + 0x80u) = st ? s->soft_lvl[st] : 1u;
        *(volatile u32 *)(IMENU_STATE_BLK + 0x84u) = 0u;
        *(volatile u32 *)(IMENU_STATE_BLK + 0x88u) = 1u;
        ids[0] = (u16)(s->imenu_ext_pic + (CM_JAPANESE ? IMENU_PIC_ST_OFF_JP : CM_RUSSIAN ? IMENU_PIC_ST_OFF_RU : CM_HANT ? IMENU_PIC_ST_OFF_HANT : CM_HANS ? IMENU_PIC_ST_OFF_ZH : IMENU_PIC_ST_OFF_EN));
        ids[1] = (u16)(s->imenu_ext_pic + (CM_JAPANESE ? IMENU_PIC_ST_SF_W_JP : CM_RUSSIAN ? IMENU_PIC_ST_SF_W_RU : CM_HANS ? IMENU_PIC_ST_SF_W_ZH : IMENU_PIC_ST_SF_W_EN));
        ids[2] = (u16)(s->imenu_ext_pic + (CM_JAPANESE ? IMENU_PIC_ST_SF_B_JP : CM_RUSSIAN ? IMENU_PIC_ST_SF_B_RU : CM_HANS ? IMENU_PIC_ST_SF_B_ZH : IMENU_PIC_ST_SF_B_EN));
        ((void (*)(u32))(0x103CD8D8u | 1u))(3u);
        ((void (*)(u32, u32, u32, u32, u32))(0x103D2040u | 1u))(
            s->imenu_strip_cbs[0], s->imenu_strip_cbs[1], s->imenu_strip_cbs[2],
            s->imenu_strip_cbs[3], s->imenu_strip_cbs[4]);
        ((void (*)(u32, u32, u32, u32, u32))(0x103CD952u | 1u))(3u, 3u, s->imenu_strip_strs, IMENU_STRIP_TOP, 0u);
        volatile u32 *td = (volatile u32 *)IMENU_STRIP_TOP;
        for (u32 i = 0; i < 3u; ++i) {
            td[5u * i + 0u] = 3u;
            *(volatile u8 *)(td + 5u * i + 1u) = 1u;
            td[5u * i + 2u] = st;
            td[5u * i + 3u] = 1u;
            td[5u * i + 4u] = (u32)ids;
        }
#endif
    } else {
        *(volatile u32 *)(IMENU_STATE_BLK + 0x80u) = cur;
        *(volatile u32 *)(IMENU_STATE_BLK + 0x84u) = 1u;  /* 1-row wrap (same as Picture Control / 0x1B) */
        *(volatile u32 *)(IMENU_STATE_BLK + 0x88u) = 0u;
        ((void (*)(u32))(0x103CD8D8u | 1u))(4u);          /* type 4 = 1-row strip (same as Picture Control) */
        ((void (*)(u32, u32, u32, u32, u32))(0x103D2040u | 1u))(
            s->imenu_strip_cbs[0], 0u, 0u, 0u, 0u);
        ((void (*)(u32, u32, u32, u32))(0x103CD934u | 1u))(cnt, (u32)ids, 0u, 0u);
    }
    ((void (*)(u32))(0x1038DB36u | 1u))(IMENU_STRIP_OBJ);

    /* create stock state-2 title widgets, then bind both orientations to our UTF-16 slot */
    ((void (*)(u32))(0x1038E484u | 1u))(0u);
    ((void (*)(u32))(0x103CDA32u | 1u))(0u);
    ((void (*)(u32))(0x1038E484u | 1u))(2u);
    ((void (*)(u32))(0x103CDA32u | 1u))(0u);
    imenu_strip_title(c, s, ext);

    ((void (*)(u32))(0x103CD9A8u | 1u))(action);          /* handle the opening dial click */
    ((void (*)(u32))(0x104171DEu | 1u))(0u);
}
