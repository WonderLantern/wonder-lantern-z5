/* Physical actions 2/3/4/5 are right/left/up/down on the Z5. */
#define IMENU_PORTRAIT_FLIP 0x100u
#define IMENU_PORTRAIT_PAGE 0x200u

IMG_FN static u32 imenu_portrait_move(u32 ori, u32 key, u32 slot, u32 page, u32 enabled)
{
    const s32_v sign = ori == 2u ? 1 : -1;
    s32_v row = (s32_v)(slot >> 2);
    s32_v col = (s32_v)(slot & 3u);
    if (key == 2u) row += sign;
    else if (key == 3u) row -= sign;
    else if (key == 4u) col += sign;
    else col -= sign;
    u32 flipped = enabled && (row < 0 || row >= 3);
    if (row < 0) row += 3;
    else if (row >= 3) row -= 3;
    return ((u32)row * 4u + ((u32)col & 3u)) |
           ((page ^ flipped) << 9) | (flipped << 8);
}
