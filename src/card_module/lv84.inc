/* C84: take the LUT grade once, composed onto stock TONE. No second RGB gamma pass. */
IMG_FN static u32 lv84_load(lv_t *l,custom_disp_state *s)
{
    if (!s->lut_names || s->lut_str>3u) return 0u;
    l64_job *j=L64_JOB(s);
    const s16 *f=0;
    if (s->lut_mode && s->lut_mode<=LUT_SLOTS && (j->fit_cached_mask & (1u << s->lut_mode))) {
        f=(const s16 *)j->fit_cache[s->lut_mode - 1u]+280u*s->lut_str;
    } else if (j->mode && j->mode==s->lut_mode) {
        f=(const s16 *)j->fits+280u*s->lut_str;
    } else {
        return 0u;
    }
    for (u32 i=0;i<9u;i++) if (f[i]<-2048 || f[i]>3072) return 0u;
    for (u32 i=10;i<205u;i++) if ((u16)f[i]>4096u) return 0u;
    for (u32 i=205;i<269u;i+=2u)
        if (f[i]<150 || f[i]>360 || f[i+1]<-80 || f[i+1]>80) return 0u;
    for (u32 i=269;i<274u;i++) if (f[i]<768 || f[i]>1280) return 0u;
    for (u32 i=0;i<274u;i++) l->fit84[i]=f[i];
    for (u32 i=0;i<65u;i++) {   /* LV1: TONE splits come out ~1.8x larger after the stock Y2C gain */
        s16 *c=l->fit84+10u+i;
        s32 mix=(306*c[0]+601*c[65]+117*c[130]+512)>>10;
        for (u32 k=0;k<3u;k++) c[65u*k]=(s16)(mix+(((c[65u*k]-mix)*569+512)>>10));
    }
    for (u32 i=0;i<9u;i++) l->AL[i]=f[i];
    for (u32 c=0;c<3u;c++) for (u32 i=0;i<17u;i++) l->UL[c*17u+i]=l->fit84[10u+c*65u+4u*i];
    return 1u;
}

IMG_FN static void lv84_tone(const u16 *in,const s16 *curve,u16 *out)
{
    u32 max=in[204],last=0;
    if (max<256u) { for (u32 i=0;i<206u;i++) out[i]=in[i]; return; }
    for (u32 i=0;i<205u;i++) {
        u32 x=lv_udiv((in[i]>max?max:in[i])<<16,max);
        u32 k=x>>10, f=x&1023u;
        u32 y=k>=64u ? (u32)curve[64] :
            (curve[k]*(1024u-f)+curve[k+1u]*f+512u)>>10;
        u32 val=(y*max+2048u)>>12;
        if (val>last) last=val;
        out[i]=(u16)last;
    }
    out[205]=in[205];
}

/* Work only on fresh native configuration tables. Stock writers restore them
 * on the next config when disabled. Never reuse a firmware pointer later. */
IMG_FN static void lv84_color(lv_t *l,u32 h,const u32 *p,lv_inst_t *ins)
{
    const s16 *f=l->fit84;
    const u32 *g=(const u32 *)p[0x78/4];
    if (g && !((u32)g&3u)) for (u32 bank=0;bank<2;bank++) {
        const u16 *src=(const u16 *)g[bank+2u];
        if (!src || ((u32)src&1u)) continue;
        for (u32 k=0;k<=256;k++) {
            u32 q=k<32?32:k>224?224:k;
            u32 a=q<64?0:q<128?1:q<192?2:3;
            u32 x=a==0?q-32:a==1?q-64:a==2?q-128:q-192;
            if (a==0 || a==3) x*=2;
            u32 gain=(f[269+a]*(64-x)+f[270+a]*x+32)>>6;
            u32 v=(gain*src[k]+512)>>10;
            ins->y84[k]=(u16)(v>16383?16383:v);
        }
        ins->y84[257]=src[257];
        ((void (*)(u32,u32,u32,const u16 *))0x10126433u)(h,bank,1u,ins->y84);
        l->ny84++;
    }
    const u32 *m=(const u32 *)p[0x68/4];
    if (!m || ((u32)m&3u)) return;
    for (u32 bank=0;bank<2;bank++) for (u32 col=0;col<2;col++) {
        u32 i=bank+col*2;
        const s16 *a=(const s16 *)m[i],*b=(const s16 *)m[i+4];
        if (!a || !b || (((u32)a|(u32)b)&1u)) continue;
        for (u32 k=0;k<32;k++) {
            /* LV1: hardware slot k = (Cr>=0)<<4 | (Cb>=0)<<3 | sub; fit entries are in hue order */
            u32 q=k>>3, s=(q==1u || q==2u) ? (k^7u) : k;
            u32 e=(s+(q<2u ? 16u : q==2u ? 24u : 8u))&31u;
            s32 x=f[205+2*e],y=f[206+2*e];
            ins->h84[0][k]=(s16)__ssat((a[k]*x+b[k]*y+128)>>8,12);
            ins->h84[1][k]=(s16)__ssat((b[k]*x-a[k]*y+128)>>8,12);
        }
        for (u32 k=0;k<2;k++) ((void (*)(u32,u32,const s16 *))0x101262E5u)(h,i+4*k,ins->h84[k]);
        l->nh84+=2u;
    }
}
