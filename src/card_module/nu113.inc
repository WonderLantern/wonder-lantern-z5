/* C113 non-uniform chroma table (idea: Z30 NU20 7bfa4284; partition and code our own, research/lut/nu8_eval.py).
 *
 * File LUT\<n>.L84, same 64 KiB header as the 4 MiB L84 (WL3 head, name, live-view fits at 40960 + 560 k) but the
 * marker at 65520 is 'Z8NU', version 1, row count R, 0. Then the directory: 65536 u32 word offsets (multiples of
 * 256, < 256 R) indexed by (Cr << 8) | Cb, which is the 4:2:2 chroma word C[i] as stored; then R rows of 256 u32
 * (Y | Cb << 8 | Cr << 16) per input Y. Partition P5: chroma span <= 55 one row per (Cb, Cr), <= 100 one per 2x2,
 * beyond one per 4x4: 7144 rows, padded to 7168 (a multiple of 64, so the table is whole 64 KiB card blocks:
 * 0x740000 bytes); photo-colour mean dE00 0.144 vs 0.888 for L84 (100 LUTs, offline).
 * Pair averaging and the strength blend are the same integer arithmetic as l84_row. camera_verified: false.
 */
#define NU_MAGIC   0x554E385Au      /* 'Z8NU' */
#define NU_DIR     65536u
#define NU_MAXROWS 8192u

IMG_FN static void l84_row(u16 *Y,u16 *C,const u32 *t,u32 pairs,u32 strength);

IMG_FN static void nu_row(u16 *Y,u16 *C,const u32 *t,u32 pairs,u32 strength)
{
    const u32 *rows=t+NU_DIR;
    if (!strength) {
        for (u32 i=0;i<pairs;i++) {
            u32 y=Y[i],c=C[i];
            const u32 *r=rows+t[c];
            u32 a=r[y&255u],b=r[y>>8];
            C[i]=(u16)(((a|b)>>8)-(((a^b)&0xfefe00u)>>9));
            Y[i]=(u16)((a&255u)|((b&255u)<<8));
        }
        return;
    }
    for (u32 i=0;i<pairs;i++) {
        u32 y=Y[i],c=C[i];
        const u32 *r=rows+t[c];
        u32 a=r[y&255u],b=r[y>>8];
        u32 uv=(((a>>8)&255u)+((b>>8)&255u)+1u)>>1;
        uv|=((((a>>16)&255u)+((b>>16)&255u)+1u)>>1)<<8;
        u32 yy=(a&255u)|((b&255u)<<8);
        u32 k=4u-strength;
        yy=(((yy&255u)*k+(y&255u)*strength+2u)>>2) |
           ((((yy>>8)*k+(y>>8)*strength+2u)>>2)<<8);
        uv=(((uv&255u)*k+(c&255u)*strength+2u)>>2) |
           ((((uv>>8)*k+(c>>8)*strength+2u)>>2)<<8);
        Y[i]=(u16)yy; C[i]=(u16)uv;
    }
}

IMG_FN static void l113_row(u32 nu,u16 *Y,u16 *C,const u32 *t,u32 pairs,u32 strength)
{
    if (nu) nu_row(Y,C,t,pairs,strength); else l84_row(Y,C,t,pairs,strength);
}

/* Directory sanity after a load: every entry a row start inside the table. */
IMG_FN static u32 nu_check(const u32 *t,u32 rows)
{
    u32 lim=rows<<8;
    for (u32 i=0;i<NU_DIR;i++) if ((t[i]&255u) || t[i]>=lim) return 0u;
    return 1u;
}
