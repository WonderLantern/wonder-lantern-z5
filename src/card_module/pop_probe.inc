/* B92 readout (user 2026-12-05 "先做读数版"): what is on screen while the LUT grades the main image, before drawing
 * a "LUT 处理中" box into the display overlay from the encode task. Read only: display controller registers
 * (0x20144000, offsets from the B24 camera record), a few GUI globals, and sampled pixels of the overlay alpha
 * plane and the displayed video Y plane. Nothing is written outside the DIAG buffer.
 *
 * DIAG 0x1A900 'POP1' (free gap between the LUT log 0x1A000-0x1A840 and F2 0x1C000):
 *   header 64 B: [0] magic [1] shots [2] last slot
 *   0x1A940 + slot * 416, four shots (slot = shot & 3): 8-word shot header, then 12 x 8-word snapshots
 *     shot header: [0] shot [1] key [2] overlay size 0x2204 [3] color/alpha strides 0x2500 | 0x2540 << 16
 *                  [4] video size 0x204 [5] video stride 0x240 [6] overlay banks 0x2440 [7] 0x2444
 *     snapshot (0 before, 1-10 every ~H/10 rows, 11 after): [0] ms [1] rows | Y sum of 48 centre-row samples << 16
 *       [2] mode 0x1100 [3] overlay bank select 0x2214 [4] overlay alpha 0x24C0 [5] video bank select 0x260
 *       [6] displayed video Y (0x210 + 4 * bank) [7] alpha non-zero samples (of 48 x 32) | HBASE dirty << 16 |
 *       primary display << 24; page-check failure sets [7] = 0xFFFFFFFF
 *   0x1B000: alpha plane 48 x 32 samples, 0x1B600: displayed video Y 48 x 32 samples (last shot, middle snapshot)
 * camera_verified: false.
 */
#define POP_OFF      0x1A900u
#define POP_SHOT_SZ  416u
#define POP_MAP_A    0x1B000u
#define POP_MAP_Y    0x1B600u
#define POP_DISP     0x20144000u
#define POP_R(off)   (*(volatile const u32 *)(POP_DISP + (off)))

IMG_FN static volatile u32 *pop_shot(cm_t *c, u32 slot)
{
    return (volatile u32 *)(c->dg_buf + POP_OFF + 0x40u + (slot & 3u) * POP_SHOT_SZ);
}

/* 48 x 32 samples of a byte plane (alpha, or video Y): step = W/48 (W * 1366 >> 16), H/32. */
IMG_FN static u32 pop_grid(u32 base, u32 stride, u32 w, u32 h, u8 *out, u32 *sum_row)
{
    u32 sx = (w * 1366u) >> 16, sy = h >> 5, nz = 0u;
    if (!base || !stride || stride > 4096u || w > 2048u || h > 2048u || sx * 47u >= w || sy * 31u >= h ||
        !a42_short_mmu() || !f7_pages_ok(base, base + (h - 1u) * stride + w)) return 0xFFFFFFFFu;
    for (u32 j = 0; j < 32u; ++j) {
        const volatile u8 *row = (const volatile u8 *)(base + j * sy * stride);
        for (u32 i = 0; i < 48u; ++i) {
            u32 v = row[i * sx];
            if (out) out[j * 48u + i] = (u8)v;
            if (v) ++nz;
            if (sum_row && j == 16u) *sum_row += v;
        }
    }
    return nz;
}

IMG_FN static void pop_snap(cm_t *c, u32 idx, u32 rows, u32 map)
{
    volatile u32 *h = (volatile u32 *)(c->dg_buf + POP_OFF);
    volatile u32 *e = pop_shot(c, h[2]) + 8u + idx * 8u;
    u32 osize = POP_R(0x2204), astride = POP_R(0x2540), alpha = POP_R(0x24C0);
    u32 vsize = POP_R(0x204), vstride = POP_R(0x240), vbank = POP_R(0x260);
    u32 vy = POP_R(0x210u + 4u * ((vbank >> 8) & 3u)), ysum = 0u;
    u32 nz = pop_grid(alpha, astride, osize & 0xFFFFu, (osize >> 16) & 0x3FFFu,
                      map ? (u8 *)(c->dg_buf + POP_MAP_A) : 0, 0);
    u32 ny = pop_grid(vy, vstride, vsize & 0xFFFFu, (vsize >> 16) & 0x3FFFu,
                      map ? (u8 *)(c->dg_buf + POP_MAP_Y) : 0, &ysum);
    e[0] = *(volatile u32 *)CM_MS_CLOCK;
    e[1] = (rows & 0xFFFFu) | (ysum & 0xFFFFu) << 16;
    e[2] = POP_R(0x1100); e[3] = POP_R(0x2214); e[4] = alpha; e[5] = vbank; e[6] = vy;
    e[7] = (nz == 0xFFFFFFFFu || ny == 0xFFFFFFFFu) ? 0xFFFFFFFFu :
           (nz & 0xFFFFu) | (u32)*(volatile const u8 *)0xC18260E4u << 16 |
           (*(volatile const u32 *)0xC181AD60u & 0xFFu) << 24;
}

IMG_FN static void pop_begin(cm_t *c, u32 key)
{
    volatile u32 *h = (volatile u32 *)(c->dg_buf + POP_OFF);
    if (h[0] != 0x31504F50u) { for (u32 i = 0; i < 16u; ++i) h[i] = 0u; h[0] = 0x31504F50u; }
    u32 shot = h[1] + 1u;
    h[1] = shot; h[2] = shot & 3u;
    volatile u32 *s = pop_shot(c, h[2]);
    for (u32 i = 0; i < POP_SHOT_SZ / 4u; ++i) s[i] = 0u;
    s[0] = shot; s[1] = key; s[2] = POP_R(0x2204); s[3] = (POP_R(0x2500) & 0xFFFFu) | POP_R(0x2540) << 16;
    s[4] = POP_R(0x204); s[5] = POP_R(0x240); s[6] = POP_R(0x2440); s[7] = POP_R(0x2444);
    pop_snap(c, 0u, 0u, 0u);
}
