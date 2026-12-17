/* The B47 JPEG gate supplies r4 = capture context and r7 = saved LR. */
#include "date_stamp_pixels.inc"

IMG_FN static u32 stamp_uncached(u32 start, u32 end)
{
    for (u32 va = start & ~0xFFFu; va < end; va += 0x1000u) {
        u32 par = jpeg_translate(va, 1u);
        /* Same writable, uncached, identity-mapped requirement as JPEG grain. */
        if ((par & 0x7Du) || ((par ^ va) & ((par & 2u) ? 0xFF000000u : 0xFFFFF000u)))
            return 0u;
    }
    return 1u;
}

IMG_FN static void stamp_capture(u32 style, const volatile u8 *desc, u32 call, u32 info)
{
    if (!style || info < RAM_LO || info > RAM_HI - 0x2623u || (info & 3u)) return;
    u32 quality = *(const volatile u32 *)A42_JPEG_KIND;
    if (quality != 3u && quality != 0u) return;

    u32 ys = desc[2] | (u32)desc[3] << 8, cs = desc[4] | (u32)desc[5] << 8;
    u32 w = desc[10] | (u32)desc[11] << 8, h = desc[12] | (u32)desc[13] << 8;
    u32 y = ((const volatile u32 *)desc)[5], c = ((const volatile u32 *)desc)[6], limit;
    if (desc[0] != 1u || !w || !h || ((y | c | ys | cs) & 3u) || (w & 1u) ||
        ys < w || cs != ys || h > 4016u)
        return;
    if (call == A42_S1) {
        if (w < 1600u || w > 6016u || h < 640u || !jpeg_main_pitch_ok(w, ys) ||
            (y != 0xF4C7D000u && y != 0xF7AD8800u && y != 0xFA934000u && y != 0xB0CB0000u /* S101: Live Photo still in P3 */))
            return;
        limit = y == 0xFA934000u ? 0xFD78F800u : y + 0x02E5B800u;
    } else {
        if (y < 0xCE000000u || y >= 0xD0000000u ||
            (call != A42_S3 && call != A42_S4 && call != A42_S5) ||
            w < 64u || w > 1920u || h < 48u || h > 1080u || ys > 1984u)
            return;
        limit = 0xD0000000u;
    }
    u32 span = ys * (h - 1u) + w;
    if (c < y + span || c >= limit || span > limit - c) return;

    const volatile u8 *shot = (const volatile u8 *)info;
    u32 date = *(const volatile u32 *)(shot + 0x261Cu);
    u32 time = shot[0x2620u] | (u32)shot[0x2621u] << 8 | (u32)shot[0x2622u] << 16;
    stamp_layout_t layout;
    if (!stamp_layout(&layout, w, h, date, time, shot[0x260Du], style) || !a42_short_mmu())
        return;
    if (y == 0xB0CB0000u && (!s101_pages_ok(y, y + span) || !s101_pages_ok(c, c + span))) return;   /* S101 */
    stamp_rect_t bounds;
    stamp_raw_rect(&bounds, &layout, layout.left - (int)layout.scale,
                   layout.left + (int)(14u * layout.count * layout.scale));
    u32 first = (u32)bounds.y0 * ys + (u32)bounds.x0;
    u32 end = ((u32)bounds.y1 - 1u) * ys + (u32)bounds.x1;
    if (!stamp_uncached(y + first, y + end) || !stamp_uncached(c + first, c + end))
        return;
    stamp_render((volatile u8 *)y, (volatile u8 *)c, ys, cs, &layout);
}
