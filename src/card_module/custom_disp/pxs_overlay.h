/* X20 (user 2026-12-09: the merge progress box still flashes in X19). X19 log: 211 checks, 210 box repaints - the
 * overlay planes at 0x20144000 are recomposed from the GUI surface on almost every frame during live view, so
 * anything written straight into the planes (the B95 LUT route) lasts one frame. This draws the box where native
 * UI is drawn: the custom DISP tail pass (overlay_render.h, after native controls, beside the 4:3 aspect mask),
 * on the mapped 32-bit premultiplied GUI surface, so it is part of every composed frame.
 *
 * State comes from the card module's pixel-shift block, found the same way the bird engine finds its block:
 * anchor 0xC18F8120 (check ~p at +4) -> cm = *(p + 0x0C) ('CMNU') -> bt = *(cm + 0xAAC) -> pxs_t = *(bt + 0x15C).
 * Read: state (+0x18, 6 = merging), merge_pct (+0x20). Owned surfaces / counters live at the end of pxs_t
 * (+0x650..), appended in X20; all offsets pinned by _Static_assert in main.c (build_c60_module.py).
 * Only transparent pixels (0) or our own colours are written (native UI stays on top, as the aspect mask);
 * pixels already right are skipped; changed rows are marked for the sparse publish. When the merge is over,
 * our colours in the box are set back to 0 on every surface that had the box. camera_verified: false. */
#define PXO_ANCHOR      0xC18F8120u
#define PXO_CM_MAGIC    0x554E4D43u
#define PXO_CM_BT       0xAACu
#define PXO_BT_PXS      0x16Cu   /* C118: 0x15C is Live Photo (firmware) */
#define PXO_STATE       0x18u
#define PXO_PCT         0x20u
#define PXO_OWNED       0x650u   /* u32[8] surfaces that carry the box */
#define PXO_PAINTS      0x670u
#define PXO_ERASES      0x674u
#define PXO_PIXELS      0x678u
#define PXO_PASSES      0x67Cu
#define PXO_BG          0xE0141414u   /* premultiplied ARGB: dark box */
#define PXO_INK         0xFFEBEBEBu   /* border + "PXS" */
#define PXO_FILL        0xFFF0A01Eu   /* amber bar */
#define PXO_TRACK       0xFF505050u   /* bar track */

Z5_IMAGE(custom_disp_image) static u32 pxo_ram(u32 p) { return !(p & 3u) && p >= 0xC1800000u && p < 0xC8700000u; }

Z5_IMAGE(custom_disp_image) static u32 pxo_block(void)
{
    u32 p = *(volatile const u32 *)PXO_ANCHOR;
    if (*(volatile const u32 *)(PXO_ANCHOR + 4u) != ~p || !pxo_ram(p)) return 0u;
    u32 cm = *(volatile const u32 *)(p + 0x0Cu);
    if (!pxo_ram(cm) || *(volatile const u32 *)cm != PXO_CM_MAGIC) return 0u;
    u32 bt = *(volatile const u32 *)(cm + PXO_CM_BT);
    if (!pxo_ram(bt)) return 0u;
    u32 px = *(volatile const u32 *)(bt + PXO_BT_PXS);
    return pxo_ram(px) ? px : 0u;
}

/* 1 while merging or while some surface still carries the box (needs erasing). */
Z5_IMAGE(custom_disp_image) static u32 pxs_box_wanted(void)
{
    u32 px = pxo_block();
    if (!px) return 0u;
    if (*(volatile const u32 *)(px + PXO_STATE) == 6u) return 1u;
    for (u32 i = 0u; i < 8u; i++) if (*(volatile const u32 *)(px + PXO_OWNED + 4u * i)) return 1u;
    return 0u;
}

/* "PXS" 5 x 7 glyph columns (bit r = row r from the top), packed immediates (no tables). */
Z5_IMAGE(custom_disp_image) static u32 pxo_glyph(u32 k, u32 col)
{
    u32 lo = 0x0909097Fu, hi = 0x06u;                /* P */
    if (k == 1u) { lo = 0x14081463u; hi = 0x63u; }   /* X */
    if (k == 2u) { lo = 0x49494946u; hi = 0x31u; }   /* S */
    return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi;
}

/* Colour of box pixel (bx, by) for progress 0..16 at scale s (box 240 s x 56 s). */
Z5_IMAGE(custom_disp_image) static u32 pxo_colour(u32 bx, u32 by, u32 s, u32 prog)
{
    u32 bw = 240u * s, bh = 56u * s, b2 = 2u * s;
    if (bx < b2 || by < b2 || bx >= bw - b2 || by >= bh - b2) return PXO_INK;
    u32 gx0 = 12u * s, gp = 3u * s, gy0 = (bh - 21u * s) >> 1;     /* "PXS", 3x scaled 5 x 7 glyphs */
    if (bx >= gx0 && by >= gy0 && by < gy0 + 7u * gp && bx < gx0 + 17u * gp) {
        u32 cx = bx - gx0, cy = by - gy0, cell = 0u, r = 0u;
        while (cx >= gp) { cx -= gp; cell++; }
        while (cy >= gp) { cy -= gp; r++; }
        u32 k = 0u;
        while (cell >= 6u) { cell -= 6u; k++; }
        if (cell < 5u && k < 3u && ((pxo_glyph(k, cell) >> r) & 1u)) return PXO_INK;
        return PXO_BG;
    }
    u32 x0 = 76u * s, y0 = 22u * s, w = 148u * s, h = 12u * s;
    if (bx >= x0 && bx < x0 + w && by >= y0 && by < y0 + h) {
        u32 fill = ((w >> 4) * prog) & ~1u;
        return bx - x0 < fill ? PXO_FILL : PXO_TRACK;
    }
    return PXO_BG;
}

Z5_IMAGE(custom_disp_image) static u32 pxo_ours(u32 v)
{
    return v == PXO_BG || v == PXO_INK || v == PXO_FILL || v == PXO_TRACK;
}

/* draw 1: paint the box (only over transparent or own pixels); draw 0: our colours in the box back to 0. */
Z5_IMAGE(custom_disp_image) __attribute__((optimize("no-if-conversion,no-if-conversion2")))
static u32 pxo_apply(u32 surface, u32 width, u32 height, u32 draw, u32 prog)
{
    u32 s = width >= 1280u ? 2u : 1u;
    u32 bw = 240u * s, bh = 56u * s;
    if (!surface || (surface & 3u) || width < bw + 8u || height < bh + 8u) return 0u;
    u32 left = ((width - bw) >> 1) & ~1u, top = (height - bh) >> 1, changed = 0u;
    volatile u32 *px = (volatile u32 *)surface;
    for (u32 y = 0u; y < bh; y++) {
        volatile u32 *row = px + (top + y) * width + left;
        u32 first = 0xffffu, last = 0u;
        for (u32 x = 0u; x < bw; x++) {
            u32 v = row[x];
            u32 want;
            if (draw) {
                if (v && !pxo_ours(v)) continue;      /* native UI stays on top */
                want = pxo_colour(x, y, s, prog);
            } else {
                if (!pxo_ours(v)) continue;
                want = 0u;
            }
            if (v == want) continue;
            row[x] = want;
            if (x < first) first = x;
            last = x;
            changed++;
        }
        if (first <= last) {
            level_sparse_mark(surface, (top + y) * width + left + first, width, height);
            level_sparse_mark(surface, (top + y) * width + left + last, width, height);
        }
    }
    return changed;
}

/* Tail pass: after the aspect mask, on the current mapped surface. */
Z5_IMAGE(custom_disp_image) static void pxs_box_paint(u32 surface, u32 width, u32 height)
{
    u32 px = pxo_block();
    if (!px) return;
    volatile u32 *owned = (volatile u32 *)(px + PXO_OWNED);
    (*(volatile u32 *)(px + PXO_PASSES))++;
    u32 slot = 8u, i;
    for (i = 0u; i < 8u; i++) if (owned[i] == surface) { slot = i; break; }
    if (*(volatile const u32 *)(px + PXO_STATE) == 6u) {
        u32 pct = *(volatile const u32 *)(px + PXO_PCT);
        if (pct > 100u) pct = 100u;
        u32 prog = (pct * 164u + 512u) >> 10;
        if (prog > 16u) prog = 16u;
        if (slot == 8u) {
            for (i = 0u; i < 8u; i++) if (!owned[i]) { owned[i] = surface; break; }
        }
        *(volatile u32 *)(px + PXO_PIXELS) += pxo_apply(surface, width, height, 1u, prog);
        (*(volatile u32 *)(px + PXO_PAINTS))++;
    } else if (slot != 8u) {
        *(volatile u32 *)(px + PXO_PIXELS) += pxo_apply(surface, width, height, 0u, 0u);
        owned[slot] = 0u;
        (*(volatile u32 *)(px + PXO_ERASES))++;
    }
}
