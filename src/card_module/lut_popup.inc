/* LUT processing box (B94 user 2026-12-05 "做提示框吧"; B95 "进度条会闪烁，而且不能随着我们的竖拍调整方向").
 * A "LUT" box with a progress bar in the centre of the screen while the LUT grades a shot (S1 start .. S3), drawn
 * from the encode task straight into the display overlay planes of 0x20144000 (B24 / B92 records): colour plane =
 * pixel pairs Y0 Y1 Cb Cr (studio swing, the 0x30016 format of the Z30 overlay), alpha plane = one byte per pixel.
 *
 * B94 camera: the box flickered. Its log showed the colour plane register 0x2440 alternating between two buffers
 * (e98a7000 / e9c2b000) while we drew into one only, and every update repainted the whole box. B95 polls the
 * colour / alpha registers for ~40 ms to learn every buffer, draws the full box once per buffer and afterwards only
 * the bar. In the portrait UI (c->vui, orientation c->vui_t_ori 1 = grip up, 2 = grip down, LCD only) the box is
 * laid out on the 480 x 720 portrait screen and rotated like the portrait images (vui_image): grip down
 * X = ly, Y = 479 - lx; grip up X = 719 - ly, Y = lx.
 * Never covers stock UI: a pixel (and its pair's chroma) is drawn only where the displayed alpha is 0 or ours
 * (0xD9 box, 0xFE ink); the clear only zeroes pixels that still hold our alpha.
 * Log DIAG 0x1A900 'POPB' (32 words): [1] paints [2] clears [3] refusals [4] W | H << 16 [5] rotation [6] progress
 * drawn [7] ms of the last paint [8..11] alpha planes [12..15] colour planes [16] physical x0 | y0 << 16
 * [17] physical w | h << 16 [18] (alpha, colour) pairs fully drawn, bit per pair. camera_verified: false.
 */
#define PB_OFF      0x1A900u
#define PB_DISP     0x20144000u
#define PB_R(off)   (*(volatile const u32 *)(PB_DISP + (off)))
#define PB_BOX_A    0xD9u
#define PB_INK_A    0xFEu
#ifndef PB_CLEAN_LINE
#define PB_CLEAN_LINE(a) __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory")
#define PB_DSB() __asm__ volatile ("dsb sy" ::: "memory")
#endif

typedef struct {
    u32 w, h, cs, as, s, rot, lw, lh, x0, y0, bw, bh;   /* physical size, strides, scale, rotation, logical box */
    u32 alpha, color;                                 /* planes being drawn */
    u32 gate;                                         /* alpha plane that decides "empty or ours" */
} pb_geom;

IMG_FN static volatile u32 *pb_log(cm_t *c)
{
    volatile u32 *h = (volatile u32 *)(c->dg_buf + PB_OFF);
    if (h[0] != 0x42504F50u) { for (u32 i = 0; i < 32u; ++i) h[i] = 0u; h[0] = 0x42504F50u; }
    return h;
}

/* Remember a plane address in log words [base .. base+3]. */
IMG_FN static void pb_remember(volatile u32 *h, u32 base, u32 addr)
{
    if (!addr || (addr & 3u)) return;
    for (u32 i = 0; i < 4u; ++i) if (h[base + i] == addr) return;
    for (u32 i = 0; i < 4u; ++i) if (!h[base + i]) { h[base + i] = addr; return; }
}

/* Geometry for the current overlay; 0 unless the LCD (720 x 480) or EVF (1280 x 960) layout. */
IMG_FN static u32 pb_geometry(cm_t *c, pb_geom *g)
{
    u32 size = PB_R(0x2204);
    g->w = size & 0xFFFFu; g->h = (size >> 16) & 0x3FFFu;
    g->cs = PB_R(0x2500) & 0xFFFFu; g->as = PB_R(0x2540) & 0xFFFFu;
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
IMG_FN static void pb_phys(const pb_geom *g, u32 *px, u32 *py, u32 *pw, u32 *ph)
{
    if (g->rot == 2u) { *px = g->y0; *py = g->h - g->x0 - g->bw; *pw = g->bh; *ph = g->bw; }
    else if (g->rot == 1u) { *px = g->w - g->y0 - g->bh; *py = g->x0; *pw = g->bh; *ph = g->bw; }
    else { *px = g->x0; *py = g->y0; *pw = g->bw; *ph = g->bh; }
}

IMG_FN static u32 pb_plane_ok(const pb_geom *g, u32 plane, u32 stride)
{
    u32 px, py, pw, ph;
    pb_phys(g, &px, &py, &pw, &ph);
    u32 lo = plane + py * stride;
    return a42_short_mmu() && f7_pages_ok(lo, lo + ph * stride);
}

/* One logical pixel: luma y, pair chroma (cb, cr), alpha a; only over empty or own pixels of the gate plane. */
IMG_FN static void pb_px(const pb_geom *g, u32 lx, u32 ly, u32 yv, u32 cb, u32 cr, u32 a)
{
    u32 x = lx, y = ly;
    if (g->rot == 2u) { x = ly; y = g->h - 1u - lx; }
    else if (g->rot == 1u) { x = g->w - 1u - ly; y = lx; }
    u32 cur = *(volatile u8 *)(g->gate + y * g->as + x), mate = *(volatile u8 *)(g->gate + y * g->as + (x ^ 1u));
    if (cur && cur != PB_BOX_A && cur != PB_INK_A) return;
    if (mate && mate != PB_BOX_A && mate != PB_INK_A) return;   /* the pair shares chroma with stock UI */
    volatile u8 *cp = (volatile u8 *)(g->color + y * g->cs + (x & ~1u) * 2u);
    cp[x & 1u] = (u8)yv; cp[2] = (u8)cb; cp[3] = (u8)cr;
    *(volatile u8 *)(g->alpha + y * g->as + x) = (u8)a;
}

IMG_FN static void pb_rect(const pb_geom *g, u32 x, u32 y, u32 w, u32 h, u32 yv, u32 cb, u32 cr, u32 a)
{
    for (u32 j = 0; j < h; ++j)
        for (u32 i = 0; i < w; ++i) pb_px(g, x + i, y + j, yv, cb, cr, a);
}

/* 5 x 7 glyph columns for 'L', 'U', 'T' (bit r = row r from the top), packed immediates (no .rodata). */
IMG_FN static u32 pb_glyph(u32 k, u32 col)
{
    u32 lo = 0x4040407Fu, hi = 0x40u;                /* L */
    if (k == 1u) { lo = 0x4040403Fu; hi = 0x3Fu; }   /* U */
    if (k == 2u) { lo = 0x017F0101u; hi = 0x01u; }   /* T */
    return col < 4u ? (lo >> (8u * col)) & 0x7Fu : hi;
}

IMG_FN static void pb_box(const pb_geom *g)
{
    u32 s = g->s, x = g->x0, y = g->y0, ink = 0xEBu;
    pb_rect(g, x, y, g->bw, g->bh, 0x22u, 0x80u, 0x80u, PB_BOX_A);                    /* dark box */
    pb_rect(g, x, y, g->bw, 2u * s, ink, 0x80u, 0x80u, PB_INK_A);                     /* border */
    pb_rect(g, x, y + g->bh - 2u * s, g->bw, 2u * s, ink, 0x80u, 0x80u, PB_INK_A);
    pb_rect(g, x, y, 2u * s, g->bh, ink, 0x80u, 0x80u, PB_INK_A);
    pb_rect(g, x + g->bw - 2u * s, y, 2u * s, g->bh, ink, 0x80u, 0x80u, PB_INK_A);
    u32 px = 3u * s, tx = x + 12u * s, ty = y + ((g->bh - 7u * px) >> 1);           /* "LUT", 3x scaled */
    for (u32 k = 0; k < 3u; ++k)
        for (u32 col = 0; col < 5u; ++col) {
            u32 bits = pb_glyph(k, col);
            for (u32 r = 0; r < 7u; ++r)
                if ((bits >> r) & 1u)
                    pb_rect(g, tx + (k * 6u + col) * px, ty + r * px, px, px, ink, 0x80u, 0x80u, PB_INK_A);
        }
}

IMG_FN static void pb_bar(const pb_geom *g, u32 progress)
{
    u32 s = g->s, bx = g->x0 + 76u * s, by = g->y0 + 22u * s, bwid = 148u * s, bht = 12u * s;
    if (progress > 16u) progress = 16u;
    u32 fill = ((bwid >> 4) * progress) & ~1u;
    pb_rect(g, bx, by, fill, bht, 0xA1u, 0x2Cu, 0xA6u, PB_INK_A);                     /* amber */
    pb_rect(g, bx + fill, by, bwid - fill, bht, 0x50u, 0x80u, 0x80u, PB_INK_A);       /* track */
}

IMG_FN static void pb_clean_plane(const pb_geom *g, u32 plane, u32 stride, u32 bpp)
{
    u32 px, py, pw, ph;
    pb_phys(g, &px, &py, &pw, &ph);
    for (u32 j = 0; j < ph; ++j) {
        u32 a0 = plane + (py + j) * stride + px * bpp;
        for (u32 a = a0 & ~31u; a < a0 + pw * bpp; a += 32u) PB_CLEAN_LINE(a);
    }
}

/* Learn the planes the display alternates between: poll the registers (first paint of a shot: ~40 ms). */
IMG_FN static void pb_learn(volatile u32 *h, u32 poll_ms)
{
    u32 t0 = *(volatile u32 *)CM_MS_CLOCK;
    do {
        pb_remember(h, 12u, PB_R(0x2440u + 4u * ((PB_R(0x2214) >> 8) & 3u)));
        pb_remember(h, 8u, PB_R(0x24C0));
    } while (*(volatile u32 *)CM_MS_CLOCK - t0 < poll_ms);
}

/* Paint progress 0..16: the full box into every (alpha, colour) pair not drawn yet, then the bar everywhere. */
static void pb_clear(cm_t *c);
IMG_FN static void pb_paint(cm_t *c, u32 progress)
{
    volatile u32 *h = pb_log(c);
    pb_geom g;
    if (!pb_geometry(c, &g)) { h[3]++; return; }
    u32 prior=g.w;
    u32 selector=PB_R(0x2214), alpha=PB_R(0x24C0);
    u32 color=PB_R(0x2440u+4u*((selector>>8)&3u));
    if (!alpha || !color || ((alpha|color)&3u) ||
        !pb_plane_ok(&g,alpha,g.as) || !pb_plane_ok(&g,color,g.cs) ||
        alpha!=PB_R(0x24C0) || selector!=PB_R(0x2214) ||
        color!=PB_R(0x2440u+4u*((selector>>8)&3u)) ||
        !pb_geometry(c,&g) || prior!=g.w) { h[3]++; return; }
    u32 px,py,pw,ph;
    pb_phys(&g,&px,&py,&pw,&ph);
    u32 size=g.w|(g.h<<16);
    if (h[4]==size && h[5]!=g.rot) pb_clear(c);
    if (h[4]!=size || h[5]!=g.rot) {
        for (u32 k=8;k<16;k++) h[k]=0;
        h[18]=0;
    }
    h[4]=size; h[5]=g.rot; h[16]=px|(py<<16); h[17]=pw|(ph<<16);
    g.gate=g.alpha=alpha; g.color=color;
    pb_remember(h,8u,alpha);
    pb_box(&g); pb_bar(&g,progress);
    pb_clean_plane(&g,color,g.cs,2u); pb_clean_plane(&g,alpha,g.as,1u);
    u32 drawn=1u;
    PB_DSB();
    if (drawn) { h[1]++; h[6] = progress; h[7] = *(volatile u32 *)CM_MS_CLOCK | 1u; }
}

/* Remove the box from every alpha plane it was drawn into: own alpha values back to 0. */
IMG_FN static void pb_clear(cm_t *c)
{
    volatile u32 *h = pb_log(c);
    u32 px = h[16] & 0xFFFFu, py = h[16] >> 16, pw = h[17] & 0xFFFFu, ph = h[17] >> 16, as = h[4] & 0xFFFFu;
    for (u32 i = 0; i < 4u; ++i) {
        u32 a = h[8u + i];
        h[8u + i] = 0u; h[12u + i] = 0u;
        pb_geom current;
        if (!a || !pw || !ph || !as || !pb_geometry(c,&current) ||
            current.w!=as || px+pw>as || py+ph>current.h) continue;
        u32 lo = a + py * as;
        if (!a42_short_mmu() || !f7_pages_ok(lo, lo + ph * as)) { h[3]++; continue; }
        for (u32 j = 0; j < ph; ++j) {
            volatile u8 *row = (volatile u8 *)(lo + j * as + px);
            for (u32 k = 0; k < pw; ++k) if (row[k] == PB_BOX_A || row[k] == PB_INK_A) row[k] = 0u;
            for (u32 p = (u32)row & ~31u; p < (u32)row + pw; p += 32u) PB_CLEAN_LINE(p);
        }
    }
    PB_DSB();
    h[2]++; h[7] = 0u; h[18] = 0u;
}

IMG_FN static u32 pb_shown(cm_t *c)
{
    volatile u32 *h = (volatile u32 *)(c->dg_buf + PB_OFF);
    return h[0] == 0x42504F50u && h[7] != 0u;
}
