/* Accept only the existing packed layout or bounded aligned row padding. */
static inline __attribute__((always_inline)) int size91(u32 w,u32 h) {
    return (w>=3008u && w<=6016u && h>=2008u && h<=4016u) ||
        (h==2000u && (w==2664u || w==2496u)) || (w==4512u && h==1936u) ||
        (w==3008u && h==1288u);
}
static inline __attribute__((always_inline)) u32 jpeg_main_pitch_ok(u32 width, u32 pitch)
{
    return pitch == width || (pitch > width && !(pitch & 31u) && pitch - width < 128u);
}
