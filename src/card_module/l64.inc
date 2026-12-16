/* C83, Z5 C1.50. One pool lease per main JPEG, never retained across UI changes. */
#define L64_SIZE (1u<<26)
#define L64_HEAD 65536u
#define L64_JOB(s) ((l64_job *)(((s)->lut_names + LUT_SLOTS * LUT_NAME_SLOT + 31u) & ~31u))
#define L64_SLEEP(n) ((void (*)(u32))0x100363A8u)(n)
typedef struct {
    u32 gate, next, rows, pitch, width, yb, cb, strength;
    u32 *table;
    soft_ctx *mist;
    u32 participation[2], cores[2], installed, owner;
    u32 scratch[2][3008];
    u16 rv[SOFT_SIDE_MAX];
} l64_job;

IMG_FN static void l64_row(u16 *Y, u16 *C, const u32 *t, u32 pairs, u32 strength)
{
    for (u32 i=0; i<pairs; ++i) {
        u32 y=Y[i], c=C[i], idx=c<<8;
        u32 a=t[idx | (y&255u)], b=t[idx | (y>>8)];
        u32 uv=(((a>>8)&0xffu)+((b>>8)&0xffu)+1u)>>1;
        uv |= ((((a>>16)&255u)+((b>>16)&255u)+1u)>>1)<<8;
        u32 yy=(a&255u)|((b&255u)<<8);
        if (strength) {
            u32 k=4u-strength;
            yy=(((yy&255u)*k+(y&255u)*strength+2u)>>2) |
               ((((yy>>8)*k+(y>>8)*strength+2u)>>2)<<8);
            uv=(((uv&255u)*k+(c&255u)*strength+2u)>>2) |
               ((((uv>>8)*k+(c>>8)*strength+2u)>>2)<<8);
        }
        Y[i]=(u16)yy; C[i]=(u16)uv;
    }
}

IMG_FN static void l64_lane(l64_job *j, u32 lane)
{
    u32 *y=j->scratch[lane], *c=y+1504u;
    u32 words=(j->width+3u)>>2, core;
    soft_ctx local;
    if (j->mist) {
        for (u32 i=0;i<sizeof(local)/4u;i++) ((volatile u32 *)&local)[i]=((u32 *)j->mist)[i];
        if (lane) local.rv=j->rv;
    }
    for (;;) {
        u32 first=__atomic_fetch_add(&j->next,8u,__ATOMIC_RELAXED);
        if (first>=j->rows) break;
        __asm__ volatile ("mrc p15, 0, %0, c0, c0, 5":"=r"(core));
        j->cores[lane] |= 1u<<(core&1u);
        for (u32 i=first;i<first+8u && i<j->rows;i++) {
            volatile u32 *p=(volatile u32 *)(j->yb+j->pitch*i), *q=(volatile u32 *)(j->cb+j->pitch*i);
            f7_copyin(y,p,words);
            if (j->mist) soft_line(&local,(u8 *)y,j->width,i);
            f7_copyin(c,q,words);
            l64_row((u16 *)y,(u16 *)c,j->table,j->width>>1,j->strength);
            f7_copyout(p,y,words);
            f7_copyout(q,c,words);
            j->participation[lane]++;
        }
        if ((j->participation[lane]&63u)==0u) L64_SLEEP(1u);
    }
    __asm__ volatile ("dsb sy" ::: "memory");
}

/* gate: 0 idle, 1 offered, 2 worker owns a reference. A late start can only
 * acquire the currently published job. Do not free buffers until the join. */
IMG_FN static void l64_worker(u32 unused)
{
    (void)unused;
    for (;;) {
        cm_t *c=cm_get();
        custom_disp_state *s=c?(custom_disp_state *)c->custom_state:0;
        if (s && s->lut_names) {
            l64_job *j=L64_JOB(s);
            u32 expected=1u;
            if (__atomic_compare_exchange_n(&j->gate,&expected,2u,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)) {
                l64_lane(j,1u);
                __atomic_store_n(&j->gate,0u,__ATOMIC_RELEASE);
            }
        }
        L64_SLEEP(20u);
    }
}

IMG_FN static void l64_run(l64_job *j)
{
    j->next=0u;
    j->participation[0]=j->participation[1]=j->cores[0]=j->cores[1]=0u;
    if (j->installed) __atomic_store_n(&j->gate,1u,__ATOMIC_RELEASE);
    l64_lane(j,0u);
    u32 offered=1u;
    if (!__atomic_compare_exchange_n(&j->gate,&offered,0u,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))
        while (__atomic_load_n(&j->gate,__ATOMIC_ACQUIRE)) L64_SLEEP(1u);
}

IMG_FN static u32 l64_read(cm_t *c, u32 mode, u32 *buf)
{
    u32 f[16], len=0, pos=0, id[4], ok=0;
    if (!lut_open_file(c,f,mode,&len)) return 0u;
    if (len==L64_HEAD+L64_SIZE && FW(readat_fn,FW_READAT)(f,(u8 *)id,L64_HEAD-16u,16u)==1 &&
        id[0]==0x3436355au && id[1]==1u && id[2] && id[2]<=100u &&
        ((u32 (*)(u32 *,u32,u32,u32 *))0x1033A9AFu)(f,L64_HEAD,0u,&pos)==1u && pos==L64_HEAD) {
        u32 chunk=1u<<18;
        for (;ok<L64_SIZE;ok+=chunk) {
            u32 got=0u, start=(u32)buf+ok;
            for (u32 a=start;a<start+chunk;a+=32u)
                __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1"::"r"(a):"memory");
            __asm__ volatile ("dsb sy":::"memory");
            if (((u32 (*)(u32 *,u32,u32,u32 *))0x1033A9A1u)(f,start,chunk,&got)!=FS_OPEN_OK || got!=chunk) break;
        }
    }
    FW(close_fn,FW_CLOSE)(f);
    return ok;
}

IMG_FN static u32 l64_main(cm_t *c,custom_disp_state *s,soft_ctx *mist,u32 yb,u32 cb,u32 pitch,u32 w,u32 h)
{
    if (!s->lut_names || s->lut_str>3u || s->lut_mode>16u || !s->lut_mode) return 0u;
    l64_job *j=L64_JOB(s);
    volatile u32 *log=(volatile u32 *)(c->dg_buf+LUT_LOG+32u);
    if (__atomic_exchange_n(&j->owner,1u,__ATOMIC_ACQUIRE)) return 0u;
    u32 done=0u, mode=s->lut_mode, start=*(volatile u32 *)CM_MS_CLOCK;
    log[0]=0x3436355au;
    for (u32 k=1;k<8;k++) log[k]=0;
    for (u32 i=0;i<80u;i++) {
        if (((u32 (*)(u32))0x100D42A7u)(i) ||
            !((u32 (*)(u32,u32))0x100D43F1u)(i,L64_SIZE)) continue;
        u32 *obj=((u32 *(*)(u32,u32,u32))0x100D42C7u)(0u,i,L64_SIZE);
        if (!obj) continue;
        log[1]=i+1u;
        u32 *info=(u32 *)obj[1];
        u32 a=info?info[0]:0u;
        u32 tried=0u;
        if (a>=0xC8700000u && a<=0xFA000000u && !(a&63u) && info[1]>=L64_SIZE &&
            (a+L64_SIZE<=yb || a>=cb+h*pitch) && f7_pages_ok(a,a+L64_SIZE)) {
            tried=1u;
            log[2]=l64_read(c,mode,(u32 *)a);
            u32 tick=*(volatile u32 *)CM_MS_CLOCK;
            log[3]=tick-start;
            if (log[2]==L64_SIZE && mode==s->lut_mode && s->lut_ready) {
                j->table=(u32 *)a; j->strength=s->lut_str; j->mist=mist;
                j->rows=h; j->pitch=pitch; j->width=w; j->yb=yb; j->cb=cb;
                l64_run(j);
                log[4]=*(volatile u32 *)CM_MS_CLOCK-tick;
                log[5]=j->participation[0]; log[6]=j->participation[1];
                log[7]=j->cores[0]|(j->cores[1]<<8)|(j->installed<<16);
                done=1u;
            }
        }
        ((u32 (*)(u32 *,u32))0x100D433Du)(obj,i);
        if (tried) break;
    }
    __atomic_store_n(&j->owner,0u,__ATOMIC_RELEASE);
    return done;
}
