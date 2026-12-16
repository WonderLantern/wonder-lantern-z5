/* C125 column tiles for the LUT pass (idea: Z30 7bfa4284 / e37d9d4 128-132 column tiles; code our own).
 *
 * n rows (row r at Y0 / C0 + r * stride bytes) are graded 64 pairs (128 pixels) at a time down all n rows, so the
 * table rows used by neighbouring pixels stay in the 32 KiB L1 (Z5 has no L2, B21). Every pair is still graded by
 * l113_row with the same arithmetic: the output is identical to grading row by row.
 * Offline L1 model (cachesim125.py, 4 camera JPEGs): NU table misses on the helper's 8 scratch rows -55 %
 * (with the 272-word row stride), main core in place on the cached alias -60 % to -65 % of all misses.
 * camera_verified: false.
 */
#define T125_PAIRS 64u

IMG_FN static void l125_tiles(u32 nu,u16 *Y0,u16 *C0,u32 stride,u32 n,const u32 *t,u32 pairs,u32 strength)
{
    for (u32 x=0;x<pairs;x+=T125_PAIRS) {
        u32 k=pairs-x;
        if (k>T125_PAIRS) k=T125_PAIRS;
        for (u32 r=0;r<n;r++)
            l113_row(nu,(u16 *)((u8 *)Y0+r*stride)+x,(u16 *)((u8 *)C0+r*stride)+x,t,k,strength);
    }
}

/* Directory sanity after a load, any row stride: every entry starts a 64-byte line and its 256 words lie inside
 * the table (words = rows * stride). Replaces the C113 check, which also required a 1 KiB row start. */
IMG_FN static u32 nu_check125(const u32 *t,u32 words)
{
    if (words<256u) return 0u;
    u32 lim=words-256u;
    for (u32 i=0;i<NU_DIR;i++) if ((t[i]&15u) || t[i]>lim) return 0u;
    return 1u;
}
