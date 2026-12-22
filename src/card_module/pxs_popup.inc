/* X14 (user 2026-12-09 "像我们 LUT 一样 ... 直接在取景页面上有一个进度条"): merge progress box on the live view.
 * Copy of research/lut/lut_popup.inc (B95) with the pp_ prefix, a "PXS" title and its own log (pxs_t.pop[32],
 * DIAG words 360..391 since X15, magic 'POPP'). Drawn from burst_task between merge strips, only while the live-view page
 * is shown; never over stock UI pixels (same alpha gate as the LUT box). camera_verified: false.
 */
#define PP_DISP     0x20144000u
#define PP_R(off)   (*(volatile const u32 *)(PP_DISP + (off)))
#define PP_BOX_A    0xD9u
#define PP_INK_A    0xFEu
#define PP_CLEAN_LINE(a) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory")
#define PP_DSB() __asm__ volatile ("dsb sy" ::: "memory")
#define PXS_PAGE_OBJ_ADDR  0xC1819F90u   /* current UI page object (bird_engine.c, camera_verified) */
#define PXS_APPLV_OBJ      0xC18216A0u   /* live-view shooting page */

IMG_FN static volatile u32 *pxs_pop_log(cm_t *c);

IMG_FN static u32 pxs_short_mmu(void)   /* = jpeg_a42.inc a42_short_mmu */
{
    u32 cpsr, sctlr, ttbcr;
    __asm__ volatile ("mrs %0, cpsr" : "=r"(cpsr));
    if ((cpsr & 31u) != 0x13u && (cpsr & 31u) != 0x1Fu) return 0u;
    __asm__ volatile ("mrc p15, 0, %0, c1, c0, 0" : "=r"(sctlr));
    __asm__ volatile ("mrc p15, 0, %0, c2, c0, 2" : "=r"(ttbcr));
    return (sctlr & 1u) && !(ttbcr & 0x80000000u);
}

IMG_FN static u32 pxs_translate(u32 va)   /* = jpeg_translation.inc jpeg_translate(va, 1) */
{
    u32 saved, cpsr, par;
    __asm__ volatile ("mrs %0, cpsr\ncpsid if" : "=r"(cpsr) :: "memory", "cc");
    __asm__ volatile ("mrc p15, 0, %0, c7, c4, 0" : "=r"(saved));
    __asm__ volatile ("mcr p15, 0, %0, c7, c8, 1" :: "r"(va) : "memory");
    __asm__ volatile ("isb\nmrc p15, 0, %0, c7, c4, 0" : "=r"(par) :: "memory");
    __asm__ volatile ("mcr p15, 0, %0, c7, c4, 0\nisb\nmsr cpsr_c, %1"
                      :: "r"(saved), "r"(cpsr) : "memory", "cc");
    return par;
}

IMG_FN static u32 pxs_pages_ok(u32 lo, u32 hi)   /* = f7_soften.inc f7_pages_ok */
{
    for (u32 i = lo & ~0xFFFu; i < hi; i += 0x1000u) {
        u32 par = pxs_translate(i);
        if ((par & 0x7Du) || ((par & 2u) ? ((par ^ i) & 0xFF000000u) : ((par ^ i) & 0xFFFFF000u))) return 0u;
    }
    return 1u;
}

typedef struct {
    u32 w, h, cs, as, s, rot, lw, lh, x0, y0, bw, bh;   /* physical size, strides, scale, rotation, logical box */
    u32 alpha, color;                                 /* planes being drawn */
    u32 gate;                                         /* alpha plane that decides "empty or ours" */
} pp_geom;

IMG_FN static volatile u32 *pp_log(cm_t *c)
{
    volatile u32 *h = pxs_pop_log(c);
    if (h[0] != 0x50504F50u) { for (u32 i = 0; i < 32u; ++i) h[i] = 0u; h[0] = 0x50504F50u; }
    return h;
}

/* Remember a plane address in log words [base .. base+3]. */
IMG_FN static void pp_remember(volatile u32 *h, u32 base, u32 addr)
{
    if (!addr || (addr & 3u)) return;
    for (u32 i = 0; i < 4u; ++i) if (h[base + i] == addr) return;
    for (u32 i = 0; i < 4u; ++i) if (!h[base + i]) { h[base + i] = addr; return; }
}

/* Geometry for the current overlay; 0 unless the LCD (720 x 480) or EVF (1280 x 960) layout. */
IMG_FN static u32 pp_geometry(cm_t *c, pp_geom *g)
{
    u32 size = PP_R(0x2204);
    g->w = size & 0xFFFFu; g->h = (size >> 16) & 0x3FFFu;
    g->cs = PP_R(0x2500) & 0xFFFFu; g->as = PP_R(0x2540) & 0xFFFFu;
    if (g->w == 720u && g->h == 480u) g->s = 1u;
    else if (g->w == 1280u && g->h == 960u) g->s = 2u;
    else return 0u;
    if (g->cs != 2u * g->w || g->as != g->w) return 0u;
    g->rot = 0u;
    if (g->s == 1u && c->vui && (c->vui_t_ori == 1u || c->vui_t_ori == 2u)) g->rot = c->vui_t_ori;
    g->lw = g->rot ? g->h : g->w; g->lh = g->rot ? g->w : g->h;
    g->bw = 240u * g->s; g->bh = 56u * g->s;
    g->x0 = ((g->lw - g->bw) >> 1) & ~3u; g->y0 = ((g->lh - g->bh) >> 1) & ~1u;
    g->alpha = g->color = g->gate = 0u;
    return 1u;
}

/* Physical bounding rectangle of the logical box. */
IMG_FN static void pp_phys(const pp_geom *g, u32 *px, u32 *py, u32 *pw, u32 *ph)
{
    if (g->rot == 2u) { *px = g->y0; *py = g->h - g->x0 - g->bw; *pw = g->bh; *ph = g->bw; }
    else if (g->rot == 1u) { *px = g->w - g->y0 - g->bh; *py = g->x0; *pw = g->bh; *ph = g->bw; }
    else { *px = g->x0; *py = g->y0; *pw = g->bw; *ph = g->bh; }
}

IMG_FN static u32 pp_plane_ok(const pp_geom *g, u32 plane, u32 stride)
{
    u32 px, py, pw, ph;
    pp_phys(g, &px, &py, &pw, &ph);
    u32 lo = plane + py * stride;
    return pxs_short_mmu() && pxs_pages_ok(lo, lo + ph * stride);
}

/* One logical pixel: luma y, pair chroma (cb, cr), alpha a; only over empty or own pixels of the gate plane. */
IMG_FN static void pp_px(const pp_geom *g, u32 lx, u32 ly, u32 yv, u32 cb, u32 cr, u32 a)
{
    u32 x = lx, y = ly;
    if (g->rot == 2u) { x = ly; y = g->h - 1u - lx; }
    else if (g->rot == 1u) { x = g->w - 1u - ly; y = lx; }
    u32 cur = *(volatile u8 *)(g->gate + y * g->as + x), mate = *(volatile u8 *)(g->gate + y * g->as + (x ^ 1u));
    if (cur && cur != PP_BOX_A && cur != PP_INK_A) return;
    if (mate && mate != PP_BOX_A && mate != PP_INK_A) return;   /* the pair shares chroma with stock UI */
    volatile u8 *cp = (volatile u8 *)(g->color + y * g->cs + (x & ~1u) * 2u);
    cp[x & 1u] = (u8)yv; cp[2] = (u8)cb; cp[3] = (u8)cr;
    *(volatile u8 *)(g->alpha + y * g->as + x) = (u8)a;
}

IMG_FN static void pp_rect(const pp_geom *g, u32 x, u32 y, u32 w, u32 h, u32 yv, u32 cb, u32 cr, u32 a)
{
    for (u32 j = 0; j < h; ++j)
        for (u32 i = 0; i < w; ++i) pp_px(g, x + i, y + j, yv, cb, cr, a);
}

/* 5 x 7 glyph columns for 'L', 'U', 'T' (bit r = row r from the top), packed immediates (no .rodata). */
IMG_FN static u32 pp_glyph(u32 k, u32 col)
{
    u32 lo = 0x0909097Fu, hi = 0x06u;                /* P */
    if (k == 1u) { lo = 0x14081463u; hi = 0x63u; }   /* X */
    if (k == 2u) { lo = 0x49494946u; hi = 0x31u; }   /* S */
    if (CM_RUSSIAN) {
        if (k == 0u) { lo = 0x4141413Eu; hi = 0x22u; }
        else if (k == 1u) { lo = 0x0101017Fu; hi = 0x7Fu; }
        else { lo = 0u; hi = 0u; }
    }
    return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi;
}

IMG_FN static void pp_box(const pp_geom *g)
{
    u32 s = g->s, x = g->x0, y = g->y0, ink = 0xEBu;
    pp_rect(g, x, y, g->bw, g->bh, 0x22u, 0x80u, 0x80u, PP_BOX_A);                    /* dark box */
    pp_rect(g, x, y, g->bw, 2u * s, ink, 0x80u, 0x80u, PP_INK_A);                     /* border */
    pp_rect(g, x, y + g->bh - 2u * s, g->bw, 2u * s, ink, 0x80u, 0x80u, PP_INK_A);
    pp_rect(g, x, y, 2u * s, g->bh, ink, 0x80u, 0x80u, PP_INK_A);
    pp_rect(g, x + g->bw - 2u * s, y, 2u * s, g->bh, ink, 0x80u, 0x80u, PP_INK_A);
    u32 px = 3u * s, tx = x + 12u * s, ty = y + ((g->bh - 7u * px) >> 1);           /* "PXS", 3x scaled */
    for (u32 k = 0; k < 3u; ++k)
        for (u32 col = 0; col < 5u; ++col) {
            u32 bits = pp_glyph(k, col);
            for (u32 r = 0; r < 7u; ++r)
                if ((bits >> r) & 1u)
                    pp_rect(g, tx + (k * 6u + col) * px, ty + r * px, px, px, ink, 0x80u, 0x80u, PP_INK_A);
        }
}

IMG_FN static void pp_bar(const pp_geom *g, u32 progress)
{
    u32 s = g->s, bx = g->x0 + 76u * s, by = g->y0 + 22u * s, bwid = 148u * s, bht = 12u * s;
    if (progress > 16u) progress = 16u;
    u32 fill = ((bwid >> 4) * progress) & ~1u;
    pp_rect(g, bx, by, fill, bht, 0xA1u, 0x2Cu, 0xA6u, PP_INK_A);                     /* amber */
    pp_rect(g, bx + fill, by, bwid - fill, bht, 0x50u, 0x80u, 0x80u, PP_INK_A);       /* track */
}

IMG_FN static void pp_clean_plane(const pp_geom *g, u32 plane, u32 stride, u32 bpp)
{
    u32 px, py, pw, ph;
    pp_phys(g, &px, &py, &pw, &ph);
    for (u32 j = 0; j < ph; ++j) {
        u32 a0 = plane + (py + j) * stride + px * bpp;
        for (u32 a = a0 & ~31u; a < a0 + pw * bpp; a += 32u) PP_CLEAN_LINE(a);
    }
}

/* Learn the planes the display alternates between: poll the registers (first paint of a shot: ~40 ms). */
IMG_FN static void pp_learn(volatile u32 *h, u32 poll_ms)
{
    u32 t0 = *(volatile u32 *)CM_MS_CLOCK;
    do {
        pp_remember(h, 12u, PP_R(0x2440u + 4u * ((PP_R(0x2214) >> 8) & 3u)));
        pp_remember(h, 8u, PP_R(0x24C0));
    } while (*(volatile u32 *)CM_MS_CLOCK - t0 < poll_ms);
}

/* Paint progress 0..16: the full box into every (alpha, colour) pair not drawn yet, then the bar everywhere. */
IMG_FN static void pp_paint(cm_t *c, u32 progress)
{
    volatile u32 *h = pp_log(c);
    pp_geom g;
    if (!pp_geometry(c, &g)) { h[3]++; return; }
    pp_learn(h, (h[8] | h[9] | h[10] | h[11]) ? 0u : 40u);
    u32 px, py, pw, ph;
    pp_phys(&g, &px, &py, &pw, &ph);
    h[4] = g.w | g.h << 16; h[5] = g.rot; h[16] = px | py << 16; h[17] = pw | ph << 16;
    u32 drawn = 0u;
    for (u32 ai = 0; ai < 4u; ++ai) {
        u32 alpha = h[8u + ai];
        if (!alpha) continue;
        if (!pp_plane_ok(&g, alpha, g.as)) { h[3]++; h[8u + ai] = 0u; continue; }
        g.gate = g.alpha = alpha;
        for (u32 ci = 0; ci < 4u; ++ci) {
            u32 color = h[12u + ci];
            if (!color) continue;
            if (!pp_plane_ok(&g, color, g.cs)) { h[3]++; h[12u + ci] = 0u; continue; }
            g.color = color;
            if (!((h[18] >> (ai * 4u + ci)) & 1u)) { pp_box(&g); h[18] |= 1u << (ai * 4u + ci); }
            pp_bar(&g, progress);
            pp_clean_plane(&g, color, g.cs, 2u);
            ++drawn;
        }
        pp_clean_plane(&g, alpha, g.as, 1u);
    }
    PP_DSB();
    if (drawn) { h[1]++; h[6] = progress; h[7] = *(volatile u32 *)CM_MS_CLOCK | 1u; }
}

/* Remove the box from every alpha plane it was drawn into: own alpha values back to 0. */
IMG_FN static void pp_clear(cm_t *c)
{
    volatile u32 *h = pp_log(c);
    u32 px = h[16] & 0xFFFFu, py = h[16] >> 16, pw = h[17] & 0xFFFFu, ph = h[17] >> 16, as = h[4] & 0xFFFFu;
    for (u32 i = 0; i < 4u; ++i) {
        u32 a = h[8u + i];
        h[8u + i] = 0u; h[12u + i] = 0u;
        if (!a || !pw || !ph || !as) continue;
        u32 lo = a + py * as;
        if (!pxs_short_mmu() || !pxs_pages_ok(lo, lo + ph * as)) { h[3]++; continue; }
        for (u32 j = 0; j < ph; ++j) {
            volatile u8 *row = (volatile u8 *)(lo + j * as + px);
            for (u32 k = 0; k < pw; ++k) if (row[k] == PP_BOX_A || row[k] == PP_INK_A) row[k] = 0u;
            for (u32 p = (u32)row & ~31u; p < (u32)row + pw; p += 32u) PP_CLEAN_LINE(p);
        }
    }
    PP_DSB();
    h[2]++; h[7] = 0u; h[18] = 0u;
}

IMG_FN static u32 pp_shown(cm_t *c)
{
    volatile u32 *h = pxs_pop_log(c);
    return h[0] == 0x50504F50u && h[7] != 0u;
}
