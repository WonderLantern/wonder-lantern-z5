/* D33: the recording border. The outermost 2 pixels are a solid line all the way round (no stock item draws there); inside it a
 * 6 px glow that fades out, but only on an edge that is free from corner to corner: in pieces it looks broken. An edge whose glow
 * the stock wipes somewhere goes without it for the rest of the clip. */
IMG_FN static void og31_block(u32 *map, s32_v t, s32_v x0, s32_v y0, s32_v x1, s32_v y1)
{
    u32 g;
    for (g = 0u; g < 4u; g++) {
        s32_v a, b, i;
        if (g == 0u ? y0 >= t : g == 1u ? y1 <= 480 - t : g == 2u ? x0 >= t : x1 <= 720 - t) continue;
        a = (g < 2u ? x0 : y0) >> 3; b = ((g < 2u ? x1 : y1) - 1) >> 3;
        if (a < 0) a = 0;
        if (b > (g < 2u ? 89 : 59)) b = g < 2u ? 89 : 59;
        for (i = a; i <= b; i++) map[g * 3u + ((u32)i >> 5)] |= 1u << ((u32)i & 31u);
    }
}

IMG_FN static void og31_line(cm_t *c, u32 fn)
{
    u32 col = fn == VUI_RECT_FN ? OG31_RED : 0u;
    vui_prim(c, fn, 0u, 0, 0, 720, 2, col);
    vui_prim(c, fn, 0u, 0, 478, 720, 2, col);
    vui_prim(c, fn, 0u, 0, 2, 2, 476, col);
    vui_prim(c, fn, 0u, 718, 2, 2, 476, col);
}

/* d = distance from the edge, 2 px deep, cells a .. a+n-1, shortened by cut at both ends */
IMG_FN static void og33_strip(cm_t *c, u32 fn, u32 g, s32_v a, s32_v n, s32_v d, s32_v deep, s32_v cut, u32 col)
{
    s32_v p = a * 8 + cut, l = n * 8 - 2 * cut;
    if (g < 2u) vui_prim(c, fn, 0u, p, g ? 480 - d - deep : d, l, deep, col);
    else vui_prim(c, fn, 0u, g == 2u ? d : 720 - d - deep, p, deep, l, col);
}

IMG_FN static void og33_glow(cm_t *c, u32 draw, const u32 *map)
{
    u32 g;
    for (g = 0u; g < 4u; g++) {
        s32_v i, from = -1, n = g < 2u ? 90 : 60;
        for (i = 0; i <= n; i++) {
            u32 on = i < n && (map[g * 3u + ((u32)i >> 5)] >> ((u32)i & 31u) & 1u);
            if (on && from < 0) from = i;
            if (!on && from >= 0) {
                if (draw) {
                    og33_strip(c, VUI_RECT_FN, g, from, i - from, 2, 2, 4, 0xF01010C0u);
                    og33_strip(c, VUI_RECT_FN, g, from, i - from, 4, 2, 10, 0xF0101080u);
                    og33_strip(c, VUI_RECT_FN, g, from, i - from, 6, 2, 16, 0xF0101040u);
                } else og33_strip(c, VUI_CLEAR_FN, g, from, i - from, 2, 6, 0, 0u);
                from = -1;
            }
        }
    }
}

/* the glow must leave cells an item has just moved into, without touching the item; q = n rectangles near the edge */
IMG_FN static void og31_trim(cm_t *c, const u32 *map, const signed short *q, u32 n)
{
    u32 g, i, s, t, k;
    for (g = 0u; g < 4u; g++) for (i = 0u; i < (g < 2u ? 90u : 60u); i++) {
        if (!(map[g * 3u + (i >> 5)] >> (i & 31u) & 1u)) continue;
        for (s = 2u; s < OG31_T; s += 2u) for (t = 0u; t < 8u; t += 2u) {
            s32_v a = (s32_v)(i * 8u + t), d = (s32_v)s, x, y;
            x = g < 2u ? a : g == 2u ? d : 718 - d;
            y = g >= 2u ? a : g == 0u ? d : 478 - d;
            for (k = 0u; k < n; k++)
                if (x < q[k * 4u + 2u] && q[k * 4u] < x + 2 && y < q[k * 4u + 3u] && q[k * 4u + 1u] < y + 2) break;
            if (k == n) vui_prim(c, VUI_CLEAR_FN, 0u, x, y, 2, 2, 0u);
        }
    }
}

/* a stock clear as it goes to the screen (after the layout): b = x, y from the bottom, w, h */
IMG_FN static void og33_hit(const s32_v *b)
{
    ogm_t *m = ogm_get();
    u32 i, new = 0u, hit[12];
    s32_v x0 = b[0], x1 = b[0] + b[2], y1 = 480 - b[1], y0 = y1 - b[3];
    if (!m || !m->rb_on || b[2] <= 0 || b[3] <= 0) return;
    if (x0 <= 0 && y0 <= 0 && x1 >= 720 && y1 >= 480) {            /* everything is gone: once more from the start */
        for (i = 0u; i < 24u; i++) m->rb_map[i] = 0u;
        m->rb_ms = m->rb_full = 0u;
        return;
    }
    if (x0 >= OG31_T && y0 >= OG31_T && x1 <= 720 - OG31_T && y1 <= 480 - OG31_T) return;
    for (i = 0u; i < 12u; i++) hit[i] = 0u;
    og31_block(hit, OG31_T, x0, y0, x1, y1);
    for (i = 0u; i < 12u; i++) { new |= hit[i] & m->rb_map[i]; m->rb_avoid[i] |= hit[i]; }
    if (x0 < 2 || y0 < 2 || x1 > 718 || y1 > 478) { m->rb_full = 0u; new = 1u; }
    if (new) m->rb_ms = 0u;
}

/* called with the shooting page's own clears; ori = portrait layout in use, or 0 */
IMG_FN static void og31_border(cm_t *c, const s32_v *b, u32 ui, u32 ori)
{
    ogm_t *m = ogm_get();
    u32 now = *(volatile u32 *)CM_MS_CLOCK, want, i, k, n = 0u, map[12], blk[12], gone[12], late[12], diff = 0u;
    signed short near[4u * OG31_NEAR];
    (void)b;
    if (!m || (!m->rborder && !m->rb_on)) return;
    want = m->rborder && ui == 0u && vui_video(c) && og31_rec();
    if (want == m->rb_on && (!want || (m->rb_ms && now - m->rb_ms < 400u))) return;
    if (want && !m->rb_on) for (i = 0u; i < 12u; i++) m->rb_avoid[i] = 0u;
    m->rb_ms = now ? now : 1u;
    for (i = 0u; i < 12u; i++) blk[i] = 0u;
    for (i = 0u; i < 64u; i++) {
        for (k = 0u; ; k++) {
            u32 e = og31_el(i, k);
            s32_v x0, y0, x1, y1;
            if (!e) break;
            if (*(volatile const u8 *)(e + 1u) != 1u) continue;                    /* not on the screen */
            const volatile signed short *q = (const volatile signed short *)(e + 0xAu);
            x0 = q[0]; y0 = q[1]; x1 = q[2]; y1 = q[3];
            if (x1 <= x0 || y1 <= y0 || x1 - x0 >= 600) continue;
            if (ori && (i != OG31_METER || (k >= 34u ? k - 36u : k - 2u) < 4u)) {   /* the meter bars are turned in the table already, L and R are not */
                s32_v px, py, o[4];
                if (vui_locate_lv(x0, y0, x1 - x0, y1 - y0, &px, &py)) {
                    vui_panel_rect(ori, px, py, x1 - x0, y1 - y0, o);
                    x0 = o[0]; x1 = o[0] + o[2]; y1 = 480 - o[1]; y0 = y1 - o[3];
                }
            }
            if (x0 >= OG31_T + 2 && y0 >= OG31_T + 2 && x1 <= 720 - OG31_T - 2 && y1 <= 480 - OG31_T - 2) continue;
            og31_block(blk, OG31_T + 2, x0 - 8, y0, x1 + 8, y1);                   /* 8 px of room along the edge */
            og31_block(blk, OG31_T + 2, x0, y0 - 8, x1, y1 + 8);
            if (n < OG31_NEAR) {
                near[n * 4u] = (signed short)x0; near[n * 4u + 1u] = (signed short)y0;
                near[n * 4u + 2u] = (signed short)x1; near[n * 4u + 3u] = (signed short)y1;
            }
            n++;
        }
    }
    for (i = 0u; i < 12u; i++) {
        u32 all = 0xFFFFFFFFu;
        if (i == 2u || i == 5u) all = 0x03FFFFFFu;                                 /* 90 cells */
        else if (i == 7u || i == 10u) all = 0x0FFFFFFFu;                           /* 60 cells */
        else if (i == 8u || i == 11u) all = 0u;
        map[i] = want ? ~(blk[i] | m->rb_avoid[i]) & all : 0u;
    }
    for (i = 0u; i < 4u; i++) {                                                    /* a glow in pieces looks broken: a whole edge or none */
        u32 *q = map + i * 3u;
        if (i < 2u ? q[0] != 0xFFFFFFFFu || q[1] != 0xFFFFFFFFu || q[2] != 0x03FFFFFFu : q[0] != 0xFFFFFFFFu || q[1] != 0x0FFFFFFFu) q[0] = q[1] = q[2] = 0u;
    }
    for (i = 0u; i < 12u; i++) {
        diff |= map[i] ^ m->rb_map[i];
        gone[i] = m->rb_map[i] & ~blk[i]; late[i] = m->rb_map[i] & blk[i];
    }
    if (diff) {                                                                    /* the glow is see-through: never over itself */
        og33_glow(c, 0u, gone);
        if (n <= OG31_NEAR) og31_trim(c, late, near, n);
        og33_glow(c, 1u, map);
    }
    if (!want) og31_line(c, VUI_CLEAR_FN);
    else if (diff || !m->rb_full || now - m->rb_full >= 2000u) { og31_line(c, VUI_RECT_FN); m->rb_full = now ? now : 1u; }
    for (i = 0u; i < 12u; i++) m->rb_map[i] = map[i];
    m->rb_on = want;
}
