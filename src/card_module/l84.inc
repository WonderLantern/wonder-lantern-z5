/* C84. The resident table and scratch are module allocations. A worker only sees
 * its own copies. The JPEG task is the sole writer to the original planes. */
#define L64_JOB(s) ((l64_job *)(((s)->lut_names + LUT_SLOTS * LUT_NAME_SLOT + 31u) & ~31u))
#define L64_SLEEP(n) ((void (*)(u32))0x100363A8u)(n)
#define L84_BUSY(j) (__atomic_load_n(&(j)->gate,__ATOMIC_ACQUIRE)==2u)
typedef struct {
    u32 gate, installed, owner, mode, strength, width, rows, core;
    u32 *table;
    u32 loadms, count, misses, fits[560];
    u32 scratch[9][3008];
    grain89_t worker89; u32 y89;
    u32 nu, cap, raw;   /* C113: non-uniform table, buffer size, allocation */
    /* D9: per-slot 2240 B live-view fit cache + deferred background full-table commit */
    u32 fit_cached_mask;
    u32 fit_cache[LUT_SLOTS][560];
    volatile u32 defer_pending, defer_seq, defer_ms, defer_mode, defer_str;
} l64_job;

#include "nu113.inc"
#include "tile125.inc"

IMG_FN static u32 l84_check_marker(u32 length, const u32 marker[4], u32 *bytes_out, u32 *nu_out)
{
    if (length==0x410000u && marker[0]==0x4134385au && marker[1]==1u) { *bytes_out=0x400000u; *nu_out=0u; return 1u; }
    if (marker[0]==NU_MAGIC && marker[1]==1u && marker[2] && marker[2]<=NU_MAXROWS && !(marker[2]&63u) &&
        !marker[3] && length==0x10000u+NU_DIR*4u+marker[2]*1024u) { *bytes_out=NU_DIR*4u+marker[2]*1024u; *nu_out=1u; return 1u; }
    if (marker[0]==NU_MAGIC && marker[1]==2u && marker[2] && marker[2]<=NU_MAXROWS && !(marker[2]&1023u) &&
        !marker[3] && length==0x10000u+NU_DIR*4u+marker[2]*1088u) { *bytes_out=NU_DIR*4u+marker[2]*1088u; *nu_out=2u; return 1u; }
    return 0u;
}

/* D9: cache the 2240 B live-view fits block for slot `mode` from an already-open L84/Z8NU file. */
IMG_FN static void l84_cache_fits(custom_disp_state *s, u32 *file, u32 mode, u32 length)
{
    if (!s || !s->lut_names || !mode || mode > LUT_SLOTS || length < 0x410000u) return;
    l64_job *j = L64_JOB(s);
    u32 bit = 1u << mode;
    if (j->fit_cached_mask & bit) return;
    u32 marker[4], bytes = 0u, nu = 0u;
    if (FW(readat_fn, FW_READAT)(file, (u8 *)marker, 65520u, 16u) != 1) return;
    if (!l84_check_marker(length, marker, &bytes, &nu)) return;
    u8 *dst = (u8 *)j->fit_cache[mode - 1u];
    for (u32 i = 0u; i < 4u; ++i)
        if (FW(readat_fn, FW_READAT)(file, dst + i * 560u, 40960u + i * 560u, 560u) != 1) return;
    __asm__ volatile ("dsb sy" ::: "memory");
    j->fit_cached_mask |= bit;
}

IMG_FN static void l84_prepare_for(custom_disp_state *s, u32 *file, u32 length, u32 want_mode)
{
    if (!s->lut_names || !want_mode || want_mode > LUT_SLOTS) return;
    l64_job *j=L64_JOB(s);
    if (__atomic_exchange_n(&j->owner,1u,__ATOMIC_ACQUIRE)) return;
    u32 now=*(volatile u32 *)CM_MS_CLOCK, marker[4];
    if (L84_BUSY(j)) goto out;
    if (length<0x410000u) { j->mode=0u; goto out; }
    if (j->mode==want_mode) goto out;
    j->mode=0u;
    if (FW(readat_fn,FW_READAT)(file,(u8 *)marker,65520u,16u)!=1) goto out;
    /* C113: 'Z84A' 4 MiB uniform, or 'Z8NU' directory + rows (rows a multiple of 64, exact length). */
    u32 bytes, nu;
    if (!l84_check_marker(length, marker, &bytes, &nu)) goto out;
    if (j->cap<bytes) {
        if (j->raw) { FW(free_fn,FW_FREE)((void *)j->raw); j->raw=0u; j->cap=0u; }
        j->table=0;
        u32 ptr=(u32)FW(alloc_fn,FW_ALLOC)(bytes+64u,0);
        if (!ptr) goto out;
        j->raw=ptr; j->cap=bytes; j->table=(u32 *)((ptr+63u)&~63u);
    }
    for (u32 i=0;i<4u;i++)
        if (FW(readat_fn,FW_READAT)(file,(u8 *)j->fits+i*560u,40960u+i*560u,560u)!=1) goto out;
    if (!(j->fit_cached_mask & (1u << want_mode))) {
        u32 *dst = j->fit_cache[want_mode - 1u];
        for (u32 i = 0u; i < 560u; ++i) dst[i] = j->fits[i];
        __asm__ volatile ("dsb sy" ::: "memory");
        j->fit_cached_mask |= (1u << want_mode);
    }
    u32 pos=0;
    if (((u32 (*)(u32 *,u32,u32,u32 *))0x1033A9AFu)(file,65536u,0u,&pos)!=1u || pos!=65536u) goto out;
    for (u32 n=0;n<bytes;n+=65536u) {
        u32 got=0u,start=(u32)j->table+n;
        for (u32 p=start;p<start+65536u;p+=32u)
            __asm__ volatile ("mcr p15, 0, %0, c7, c14, 1"::"r"(p):"memory");
        __asm__ volatile ("dsb sy":::"memory");
        if (((u32 (*)(u32 *,u32,u32,u32 *))0x1033A9A1u)(file,start,65536u,&got)!=FS_OPEN_OK || got!=65536u) goto out;
    }
    if (nu && !nu_check125(j->table,(bytes>>2)-NU_DIR)) goto out;
    j->nu=nu;
    j->mode=want_mode;
    j->count++;
    j->loadms=*(volatile u32 *)CM_MS_CLOCK-now;
out:
    __atomic_store_n(&j->owner,0u,__ATOMIC_RELEASE);
}

IMG_FN static void l84_prepare(custom_disp_state *s,u32 *file,u32 length)
{
    l84_prepare_for(s, file, length, s->lut_mode);
}

IMG_FN static void l84_row(u16 *Y,u16 *C,const u32 *t,u32 pairs,u32 strength)
{
    if (!strength) {
        /* Both rows are 32-bit aligned scratch. Saturating byte addition
         * implements min(63,(chroma+2)>>2) for two 4:2:2 pairs. */
        u32 i=0;
        for (;i+1u<pairs;i+=2u) {
            u32 y=*(u32 *)(Y+i), c=*(u32 *)(C+i), q;
            __asm__("uqadd8 %0,%1,%2":"=r"(q):"r"(c),"r"(0x02020202u));
            u32 lo=((q&0xfcu)<<6)|((q&0xfc00u)<<4);
            u32 hi=((q&0xfc0000u)>>10)|((q&0xfc000000u)>>12);
            u32 a=t[lo|(y&255u)],b=t[lo|((y>>8)&255u)];
            u32 d=t[hi|((y>>16)&255u)],e=t[hi|(y>>24)];
            u32 ab=((a|b)>>8)-(((a^b)&0xfefe00u)>>9);
            u32 de=((d|e)>>8)-(((d^e)&0xfefe00u)>>9);
            *(u32 *)(Y+i)=(a&255u)|((b&255u)<<8)|((d&255u)<<16)|(e<<24);
            *(u32 *)(C+i)=(ab&65535u)|(de<<16);
        }
        if (i<pairs) {
            u32 y=Y[i],c=C[i],q;
            __asm__("uqadd8 %0,%1,%2":"=r"(q):"r"(c),"r"(0x0202u));
            u32 idx=((q&0xfcu)<<6)|((q&0xfc00u)<<4);
            u32 a=t[idx|(y&255u)],b=t[idx|(y>>8)];
            C[i]=(u16)(((a|b)>>8)-(((a^b)&0xfefe00u)>>9));
            Y[i]=(u16)((a&255u)|(b<<8));
        }

        return;
    }
    for (u32 i=0;i<pairs;i++) {
        u32 y=Y[i],c=C[i];
        u32 u=(c&255u)+2u,v=(c>>8)+2u;
        u32 idx=((u>255u?63u:u>>2)<<8)|((v>255u?63u:v>>2)<<14);
        u32 a=t[idx|(y&255u)],b=t[idx|(y>>8)];
        u32 uv=(((a>>8)&255u)+((b>>8)&255u)+1u)>>1;
        uv|=((((a>>16)&255u)+((b>>16)&255u)+1u)>>1)<<8;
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

/* 0 idle, 1 offered, 2 in private scratch, 3 finished. No live image pointer
 * or soft-focus grid is accessible to the helper, even if it resumes late. */
IMG_FN static void l64_worker(u32 unused)
{
    (void)unused;
    u32 warm=0;
    for (;;) {
        cm_t *c=cm_get();
        custom_disp_state *s=c?(custom_disp_state *)c->custom_state:0;
        if (s && s->lut_names) {
            l64_job *j=L64_JOB(s);
            u32 expected=1u;
            if (__atomic_compare_exchange_n(&j->gate,&expected,2u,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)) {
                u32 core;
                __asm__ volatile ("mrc p15, 0, %0, c0, c0, 5":"=r"(core));
                j->core=1u<<(core&1u);
                l125_tiles(j->nu,(u16 *)j->scratch[0],(u16 *)(j->scratch[0]+1504u),sizeof(j->scratch[0]),
                           j->rows,j->table,j->width>>1,j->strength);
                if (j->worker89.data)
                    for (u32 k=0;k<j->rows;k++) grain89_row(j->scratch[k],&j->worker89,j->y89+k,j->width>>2);
                __atomic_store_n(&j->gate,3u,__ATOMIC_RELEASE);
                warm=20u;
            }
        }
        if (warm) { warm--; L64_SLEEP(1u); } else L64_SLEEP(10u);
    }
}

#include "alias112.inc"
IMG_FN static u32 l64_main(cm_t *c,custom_disp_state *s,soft_ctx *mist,u32 yb,u32 cb,u32 pitch,u32 w,u32 h,const grain89_t *g89)
{
    if (!s->lut_names || !s->lut_mode || s->lut_str>3u || w>6016u) return 0u;
    l64_job *j=L64_JOB(s);
    if (__atomic_exchange_n(&j->owner,1u,__ATOMIC_ACQUIRE)) return 0u;
    volatile u32 *log=(volatile u32 *)(c->dg_buf+LUT_LOG+32u);
    log[0]=0x4139385au; log[1]=j->mode; log[2]=j->count; log[3]=j->loadms;
    log[4]=log[5]=log[6]=log[7]=0u;
    if (!j->table || j->mode!=s->lut_mode) {
        __atomic_store_n(&j->owner,0u,__ATOMIC_RELEASE);
        return 0u;
    }
    u32 t=*(volatile u32 *)CM_MS_CLOCK,words=(w+3u)>>2,str=s->lut_str;
    /* C112: cached alias of both planes for the whole pass, or the stock addresses. */
    a112_span sy, sc;
    u32 span=pitch*h, ya=a112_map(&sy,yb,span), ca=ya ? a112_map(&sc,cb,span) : 0u, al=0u;
    if (ya && ca) { yb=ya; cb=ca; al=1u; } else if (ya) a112_done(&sy,ya,span);
    u32 inplace=al && !mist && !(g89 && g89->data);   /* C125 */
    u32 helper=j->installed && !L84_BUSY(j), helped=0u,mask=0u,wcore=0u;
    u32 pending=h,offers=0u,row=0u,next_yield=128u;
    while (row<h || pending<h) {
        u32 retry=0u;
        if (pending<h) {
            if (row==h) {
                u32 expected=1u;
                __atomic_compare_exchange_n(&j->gate,&expected,0u,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
            }
            u32 gate=__atomic_load_n(&j->gate,__ATOMIC_ACQUIRE);
            if (gate==3u) {
                for (u32 i=0;i<8u;i++) {
                    f7_copyout((volatile u32 *)(yb+(pending+i)*pitch),j->scratch[i],words);
                    f7_copyout((volatile u32 *)(cb+(pending+i)*pitch),j->scratch[i]+1504u,words);
                }
                helped+=8u; wcore|=j->core;
                __atomic_store_n(&j->gate,0u,__ATOMIC_RELEASE);
                pending=h;
            } else if (row==h) {
                /* Only the helper's private copy can still change. */
                if (gate==2u) j->misses++;
                row=pending;
                /* Reuse the main loop for the last outstanding stripe. */
                pending=h; helper=0u;
                retry=1u;
            }
        }
        if (row==h) break;
        if (helper && pending==h && row+16u<=h) {
            pending=row;
            for (u32 i=0;i<8u;i++) {
                u32 *p=j->scratch[i];
                f7_copyin(p,(const volatile u32 *)(yb+(row+i)*pitch),words);
                if (mist) soft_line(mist,(u8 *)p,w,row+i);
                f7_copyin(p+1504u,(const volatile u32 *)(cb+(row+i)*pitch),words);
            }
            j->strength=str; j->width=w; j->rows=8u;
            j->y89=row; j->worker89.data=g89 ? g89->data : 0;
            if (j->worker89.data) { j->worker89.level=g89->level; j->worker89.seed=g89->seed; }
            __atomic_store_n(&j->gate,1u,__ATOMIC_RELEASE);
            offers++; row+=8u;
        }
        u32 core;
        __asm__ volatile ("mrc p15, 0, %0, c0, c0, 5":"=r"(core));
        mask|=1u<<(core&1u);
        u32 stop=row+((retry || !helper) ? 8u : (inplace ? 4u : 2u)); if (stop>h) stop=h;
        if (inplace) {
            l125_tiles(j->nu,(u16 *)(yb+row*pitch),(u16 *)(cb+row*pitch),pitch,stop-row,j->table,w>>1,str);
            row=stop;
        } else
        for (;row<stop;row++) {
            u32 *p=j->scratch[8];
            volatile u32 *a=(volatile u32 *)(yb+row*pitch),*b=(volatile u32 *)(cb+row*pitch);
            f7_copyin(p,a,words);
            if (mist) soft_line(mist,(u8 *)p,w,row);
            f7_copyin(p+1504u,b,words);
            l113_row(j->nu,(u16 *)p,(u16 *)(p+1504u),j->table,w>>1,str);
            if (g89 && g89->data) grain89_row(p,g89,row,w>>2);
            f7_copyout(a,p,words); f7_copyout(b,p+1504u,words);
        }
        if (retry) break;
        if (row>=next_yield && row<h) { next_yield+=128u; L64_SLEEP(1u); }
    }

    if (al) { a112_done(&sy,yb,span); a112_done(&sc,cb,span); }
    log[4]=*(volatile u32 *)CM_MS_CLOCK-t; log[5]=h-helped;log[6]=helped;
    log[7]=mask|(wcore<<8)|(al<<12)|(inplace<<13)|(j->installed<<16)|(j->misses<<17);
    /* 0x1BD00..0x1BDA3, beyond POP maps and below LVPV. */
    volatile u32 *ring=(volatile u32 *)(c->dg_buf+0x1BD00u);
    u32 seq=ring[40];
    volatile u32 *rec=ring+5u*(seq & 7u);
    rec[0]=log[-7]; rec[1]=log[4]; rec[2]=helped; rec[3]=log[7]; rec[4]=offers; ring[40]=seq+1u;
    __atomic_store_n(&j->owner,0u,__ATOMIC_RELEASE);
    return 1u;
}


/* Other JPEG sizes use the resident table too. Only the owner touches
 * scratch[8], even when a previous helper still owns scratch[0..7]. */
IMG_FN static u32 small86(custom_disp_state *s,soft_ctx *mist,u32 yb,u32 cb,u32 pitch,u32 w,u32 h)
{
    if (!s->lut_names || !s->lut_mode || s->lut_str>3u || w>6016u) return 0u;
    l64_job *j=L64_JOB(s);
    if (__atomic_exchange_n(&j->owner,1u,__ATOMIC_ACQUIRE)) return 0u;
    u32 ok=j->table && j->mode==s->lut_mode, str=s->lut_str;
    if (ok) {
        u32 *p=j->scratch[8], words=(w+3u)>>2;
        for (u32 row=0;row<h;row++) {
            volatile u32 *a=(volatile u32 *)(yb+row*pitch),*b=(volatile u32 *)(cb+row*pitch);
            f7_copyin(p,a,words);
            if (mist) soft_line(mist,(u8 *)p,w,row);
            f7_copyin(p+1504u,b,words);
            l113_row(j->nu,(u16 *)p,(u16 *)(p+1504u),j->table,w>>1,str);
            f7_copyout(a,p,words); f7_copyout(b,p+1504u,words);
        }
    }
    __atomic_store_n(&j->owner,0u,__ATOMIC_RELEASE);
    return ok;
}
