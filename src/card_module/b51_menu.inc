#include "stamp_settings.inc"

enum { B51_PORTRAIT, B51_DISPLAY, B51_FILM, B51_DATE, B51_FORMAT, B51_COLOR };
enum { B51_ENABLE = 4, B51_FMT_ROW, B51_CLR_ROW, B51_GLOW, B51_FIRST_FORMAT, B51_FIRST_COLOR = 13 };
#define B51_FIRST_SLOT 287u
#define B51_CHOICE_SLOT 295u
#define B51_FIRST_ID   0x2FA0u
#define B51_OPEN_NEW   0x101u  /* proven create-new flag; does not truncate an existing file */

IMG_FN static u32 b51_read_stamp(const char *path)
{
    u32 file[16], length = 0u, value = 0u;
    u8 data[6];
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, path);
    if ((u32)FW(open_fn, FW_OPEN)(file, 0u, 0u) != FS_OPEN_OK) return 0u;
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 &&
        length >= 3u && length <= sizeof(data) &&
        FW(readat_fn, FW_READAT)(file, data, 0u, length) == 1)
        value = stamp_settings_decode(data, length);
    FW(close_fn, FW_CLOSE)(file);
    return value;
}

IMG_FN static u32 b51_save_stamp(const char *path, u32 value)
{
    u32 file[16], length = 0u, position = ~0u, written = 0u;
    u8 data[6];
    stamp_settings_encode(value, data);
    data[4] = '\r'; data[5] = '\n';
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, path);
    if ((u32)FW(open_fn, FW_OPEN)(file, FS_WRITE_EXISTING, 0u) != FS_OPEN_OK) {
        zero_words(file, 16u);
        FW(bind_fn, FW_BIND)(file, path);
        if ((u32)FW(open_fn, FW_OPEN)(file, B51_OPEN_NEW, 0u) != FS_OPEN_OK) return 0u;
    }
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 && length <= sizeof(data) &&
        FW(seek_fn, FW_SEEK)(file[2], 0u, 0u, &position) == 1 && !position)
        FW(write_fn, FW_WRITE)(file[2], data, sizeof(data), &written);
    FW(close_fn, FW_CLOSE)(file);
    return written == sizeof(data) && b51_read_stamp(path) == value;
}

#ifdef B82_HOLD
/* B82 "连拍保帧" switch: X:\SHUTTER\Z5HOLD.CFG holds "0\r\n" or "1\r\n"; missing or bad = off.
 * Text slot 299 is shared with the fifth date-format choice: only b51_open writes it, for the
 * display page or for the format page, and the two pages are never on screen together. */
#define B82_HOLD_ON   0x80u   /* in c->date_stamp_drive ('A'/'B' in bits 0..6) */
#define B82_HOLD_KEY  17u
#define B82_HOLD_SLOT (B51_CHOICE_SLOT + 4u)

IMG_FN static u32 b82_read_hold(const char *path)   /* 0 none/bad, 1 off, 2 on */
{
    u32 file[16], length = 0u, value = 0u;
    u8 data[3];
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, path);
    if ((u32)FW(open_fn, FW_OPEN)(file, 0u, 0u) != FS_OPEN_OK) return 0u;
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 &&
        length >= 1u && length <= sizeof(data) &&
        FW(readat_fn, FW_READAT)(file, data, 0u, length) == 1 &&
        (data[0] == '0' || data[0] == '1'))
        value = data[0] == '1' ? 2u : 1u;
    FW(close_fn, FW_CLOSE)(file);
    return value;
}

IMG_FN static u32 b82_save_hold(const char *path, u32 on)
{
    u32 file[16], length = 0u, position = ~0u, written = 0u;
    u8 data[3];
    data[0] = on ? '1' : '0'; data[1] = '\r'; data[2] = '\n';
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, path);
    if ((u32)FW(open_fn, FW_OPEN)(file, FS_WRITE_EXISTING, 0u) != FS_OPEN_OK) {
        zero_words(file, 16u);
        FW(bind_fn, FW_BIND)(file, path);
        if ((u32)FW(open_fn, FW_OPEN)(file, B51_OPEN_NEW, 0u) != FS_OPEN_OK) return 0u;
    }
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 && length <= sizeof(data) &&
        FW(seek_fn, FW_SEEK)(file[2], 0u, 0u, &position) == 1 && !position)
        FW(write_fn, FW_WRITE)(file[2], data, sizeof(data), &written);
    FW(close_fn, FW_CLOSE)(file);
    return written == sizeof(data) && b82_read_hold(path) == (on ? 2u : 1u);
}
#endif

#ifdef SKIN_F5
#if !defined(B82_HOLD) || !defined(SKIN_F2)
#error SKIN_F5 needs B82_HOLD (shared drive byte) and SKIN_F1/SKIN_F2 (face latch)
#endif
/* F5 "磨皮" level: X:\SHUTTER\Z5SKIN.CFG holds "0\r\n".."3\r\n"; missing or bad = off (0).
 * Bits 4-5 of c->date_stamp_drive; the drive letter is c->date_stamp_drive & F5_DRIVE_MASK. */
#define F5_LEVEL_SHIFT 4u
#define F5_LEVEL_BITS  0x30u
#define F5_DRIVE_MASK  0x4Fu
#define F5_KEY         18u                      /* 18 磨皮, 19..21 弱/中/强 */
#define F5_SLOT        (B51_CHOICE_SLOT + 3u)   /* 298 */

IMG_FN static u32 f5_read_skin(const char *path)   /* 0 none/bad, else level + 1 */
{
    u32 file[16], length = 0u, value = 0u;
    u8 data[3];
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, path);
    if ((u32)FW(open_fn, FW_OPEN)(file, 0u, 0u) != FS_OPEN_OK) return 0u;
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 &&
        length >= 1u && length <= sizeof(data) &&
        FW(readat_fn, FW_READAT)(file, data, 0u, length) == 1 &&
        data[0] >= '0' && data[0] <= '3')
        value = data[0] - '0' + 1u;
    FW(close_fn, FW_CLOSE)(file);
    return value;
}

IMG_FN static u32 f5_save_skin(const char *path, u32 level)
{
    u32 file[16], length = 0u, position = ~0u, written = 0u;
    u8 data[3];
    data[0] = (u8)('0' + level); data[1] = '\r'; data[2] = '\n';
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, path);
    if ((u32)FW(open_fn, FW_OPEN)(file, FS_WRITE_EXISTING, 0u) != FS_OPEN_OK) {
        zero_words(file, 16u);
        FW(bind_fn, FW_BIND)(file, path);
        if ((u32)FW(open_fn, FW_OPEN)(file, B51_OPEN_NEW, 0u) != FS_OPEN_OK) return 0u;
    }
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 && length <= sizeof(data) &&
        FW(seek_fn, FW_SEEK)(file[2], 0u, 0u, &position) == 1 && !position)
        FW(write_fn, FW_WRITE)(file[2], data, sizeof(data), &written);
    FW(close_fn, FW_CLOSE)(file);
    return written == sizeof(data) && f5_read_skin(path) == level + 1u;
}
#endif

#ifdef LUT3D
IMG_FN static void lut_labels(cm_t *c, custom_disp_state *s);
#endif
#ifdef SOFT_FOCUS
IMG_FN static void soft_labels(cm_t *c, custom_disp_state *s);
#endif
IMG_FN static void b51_label(cm_t *c, const custom_disp_state *s, u32 slot,
                            u32 key, u32 value, u32 show_error)
{
    u32 n = 0;
    if (c->hans) {
        u16 out[25];
        const u16 *p = s->b51_hz[key];
        while (*p) out[n++] = *p++;
        if (value) {
            out[n++] = 0xFF1Au;
            p = value == 1u ? c->hz_on : value == 2u ? c->hz_off : s->b51_hz[value - 3u];
            while (*p) out[n++] = *p++;
        }
        if (show_error) out[n++] = '!';
        out[n] = 0u;
        d7_menu_set(out, slot, HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
    } else {
        char out[51];
        const char *p = s->b51_en[key];
        while (*p) out[n++] = *p++;
        if (value) {
            out[n++] = ':'; out[n++] = ' ';
            p = value == 1u ? c->en_on : value == 2u ? c->en_off : s->b51_en[value - 3u];
            while (*p) out[n++] = *p++;
        }
        if (show_error) out[n++] = '!';
        out[n] = 0;
        d2_ascii_set(out, slot, 0u);
    }
}

IMG_FN static void b51_labels(cm_t *c)
{
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!s || !s->b51_hdr[B51_DATE]) return;
    for (u32 i = 0; i < 6u; ++i) a44_kind(c, s->b51_hdr[i]);
    const u32 switches[] = {c->vui_hdr, c->touch_hdr, c->zebra_hdr, c->focal_hdr, c->bat_hdr};
    for (u32 i = 0; i < sizeof(switches) / sizeof(*switches); ++i) a44_kind(c, switches[i]);
    if (c->hans) {
        d7_menu_set(c->hz_on, SLOT_Z_ON, HANS_STYLE);
        d7_menu_set(c->hz_off, SLOT_Z_OFF, HANS_STYLE);
    } else {
        d2_ascii_set(c->en_on, SLOT_Z_ON, 0u);
        d2_ascii_set(c->en_off, SLOT_Z_OFF, 0u);
    }
    for (u32 i = 0; i < 4u; ++i) b51_label(c, s, B51_FIRST_SLOT + i, i, 0u, 0u);
    u32 style = c->date_stamp_style;
    b51_label(c, s, B51_FIRST_SLOT + B51_ENABLE, B51_ENABLE, (style & STAMP_DISABLED) ? 2u : 1u,
              s->b51_save_error);
    b51_label(c, s, B51_FIRST_SLOT + B51_FMT_ROW, B51_FMT_ROW, 2u + B51_FIRST_FORMAT + (style & 7u), 0u);
    b51_label(c, s, B51_FIRST_SLOT + B51_CLR_ROW, B51_CLR_ROW, 3u + B51_FIRST_COLOR + ((style >> 3) & 3u), 0u);
    b51_label(c, s, B51_FIRST_SLOT + B51_GLOW, B51_GLOW, (style & 32u) ? 1u : 2u, 0u);
}

IMG_FN static void j3_label(custom_disp_state *s)
{
    u32 lang=UI_LANG_RESOURCE, i=lang==8?1:lang==9?2:lang==0?3:lang==11?4:0;
    u16 *src=s->j3_text[i][!!s->j3_on], buf[28];
    char en[28];
    u32 n=0;
    while(n<25 && src[n]) { buf[n]=src[n]; en[n]=(char)src[n]; n++; }
    if(s->j3_error){en[n]='!'; buf[n]=i==3 ? 0x00D7u : '!'; n++;}
    buf[n]=en[n]=0;
    if(i){
        FW(set_fn,UTF16_SET)(buf,B51_CHOICE_SLOT+2u,HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE=HANS_FONT;
    }else FW(set_fn,ASCII_SET)(en,B51_CHOICE_SLOT+2u,0u);
}

IMG_FN static void j13_label(j13_state *,u32,u32,u32,u32);
IMG_FN static void b51_open(cm_t *c, u32 page)
{
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!s || !s->b51_hdr[page]) { hub_open(c); return; }
    b51_labels(c);
    if (page >= B51_FORMAT) {
        u32 format = page == B51_FORMAT;
        for (u32 i = 0; i < (format ? 5u : 4u); ++i)
            b51_label(c, s, B51_CHOICE_SLOT + i, (format ? B51_FIRST_FORMAT : B51_FIRST_COLOR) + i, 0u, 0u);
    }
#ifdef B82_HOLD
    if (page == B51_DISPLAY)
        b51_label(c, s, B82_HOLD_SLOT, B82_HOLD_KEY, (c->date_stamp_drive & B82_HOLD_ON) ? 1u : 2u,
                  s->b82_hold_error);
#endif
#ifdef LUT3D
    if (page == B51_FILM) lut_labels(c, s);
#endif
#ifdef SOFT_FOCUS
    if (page == B51_FILM) soft_labels(c, s);
#endif
#ifdef SKIN_F5
    if (page == B51_FILM) {
        u32 level = (c->date_stamp_drive >> F5_LEVEL_SHIFT) & 3u;
        b51_label(c, s, F5_SLOT, F5_KEY, level ? 3u + F5_KEY + level : 2u, s->f5_skin_error);
    }
#endif
    u32 title = page == B51_FORMAT ? B51_FMT_ROW : page == B51_COLOR ? B51_CLR_ROW : page;
    b51_label(c, s, SLOT_TITLE_V, title, 0u, 0u);
    if(page==B51_DISPLAY){ d8_page(c,s->b51_hdr[page]); j3_label(s); if(s->j13)j13_label(s->j13,298u,0,~0u,0); }
    c->title_slot = SLOT_TITLE_V;
    ((volatile u32 *)PAGE0)[10] = s->b51_hdr[page];
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
}

IMG_FN static void b51_change_stamp(cm_t *c, u32 style)
{
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!s || !s->b51_hdr[B51_DATE]) return;
    s->b51_save_error = style != c->date_stamp_style && !b51_save_stamp(s->b51_stamp_path, style);
    if (!s->b51_save_error) c->date_stamp_style = (u8)style;
    b51_open(c, B51_DATE);
}

#define B51_ENTRY(name, page) \
    IMG_FN static u32 name(u32 a, u32 b, u32 d, u32 e) { \
        (void)a; (void)b; (void)d; (void)e; cm_t *c = cm_get(); \
        if (c) b51_open(c, page); \
        return 0u; \
    }
B51_ENTRY(b51_portrait, B51_PORTRAIT)
B51_ENTRY(b51_display, B51_DISPLAY)
B51_ENTRY(b51_film, B51_FILM)
B51_ENTRY(b51_date, B51_DATE)
B51_ENTRY(b51_format, B51_FORMAT)
B51_ENTRY(b51_color, B51_COLOR)
#undef B51_ENTRY
/* One pair per profile. Write and verify the older bank first. */
IMG_FN static u32 j13_sum(const j13_file *r)
{
    const u32 *a=(const u32 *)r;
    u32 v=2166136261u;
    for(u32 i=0;i<sizeof(*r)/4-1u;i++) v=(v^a[i])*16777619u;
    return v;
}
IMG_FN static u32 j13_ok(const j13_meta *m)
{
    return m->zoom<=1u && m->lo>=10u && m->hi<=9999u &&
        (m->zoom?m->lo<m->hi:m->lo==m->hi && m->wide==m->tele) &&
        m->wide>=5u && m->wide<=990u && m->tele>=5u && m->tele<=990u;
}
IMG_FN static u32 j13_valid(const j13_file *r,u32 index)
{
    if(r->magic!=0x314c354au || r->slot!=index || !r->seq || r->sum!=j13_sum(r))return 0;
    if(r->meta.lo && !j13_ok(&r->meta))return 0;
    for(u32 i=0;i<4u;i++){
        const j13_map *m=r->map+i;
        if(m->n>128u || (m->n && (!r->meta.lo || m->focal<r->meta.lo || m->focal>r->meta.hi)))return 0;
    }
    return 1;
}
/* J14: ten preallocated files. A bank has a 40-byte header, optional maps
 * starting at +256, and padding to the next 512-byte sector boundary. */
#define J14_BANK 8704u
#define J14_SIZE (2u*J14_BANK)
_Static_assert(sizeof(j13_file)==8260 && sizeof(j13_map)*4+256<=J14_BANK,"J14 layout");

IMG_FN static u32 j14_open(j13_state *s,u32 *file,u32 idx,u32 write)
{
    u32 len=0;
    s->path[14]=idx==9?'1':'0';
    s->path[14+1]=idx==9?'0':'1'+idx;
    zero_words(file,16u);
    FW(bind_fn,FW_BIND)(file,s->path);
    if((u32)FW(open_fn,FW_OPEN)(file,write?FS_WRITE_EXISTING:0u,0u)!=FS_OPEN_OK)return 44;
    if(FW(seek_fn,FW_SEEK)(file[2],0u,2u,&len)!=1 || len!=J14_SIZE){
        FW(close_fn,FW_CLOSE)(file);
        return 45;
    }
    return 0;
}

IMG_FN static u32 j14_put(u32 *file,u32 off,u32 *block,u32 size)
{
    u32 pos=~0u,written=0;
    if(FW(seek_fn,FW_SEEK)(file[2],off,0u,&pos)!=1 || pos!=off)return 45;
    FW(write_fn,FW_WRITE)(file[2],(u8 *)block,size,&written);
    return written==size?0u:46u;
}

IMG_FN static u32 j13_io(j13_state *s,u32 idx,u32 bank,u32 save)
{
    u32 file[16],block[64],base=bank*J14_BANK;
    u32 err=j14_open(s,file,idx,save);
    if(err){if(save)s->error=err;return 0;}
    j13_file *r=&s->tmp;
    u32 *words=(u32 *)r;
    u32 full=0;
    if(save){
        for(u32 i=0;i<4;i++)if(r->map[i].n)full=1;
    }else{
        err=47;
        if(FW(readat_fn,FW_READAT)(file,(u8 *)block,base,40u)!=1 ||
           block[0]!=0x314c354au || block[1]!=idx || block[9]>1u)goto done;
        zero_words(words,sizeof(*r)/4u);
        for(u32 i=0;i<8;i++)words[i]=block[i];
        r->sum=block[8];full=block[9];err=0;
    }
    if(full){
        u32 *maps=(u32 *)r->map;
        for(u32 off=0;off<sizeof(r->map);off+=sizeof(block)){
            u32 n=sizeof(r->map)-off;
            if(n>sizeof(block))n=sizeof(block);
            if(save){
                for(u32 i=0;i<n/4u;i++)block[i]=maps[off/4u+i];
                err=j14_put(file,base+256u+off,block,n);
                if(err)goto done;
            }else{
                if(FW(readat_fn,FW_READAT)(file,(u8 *)block,base+256u+off,n)!=1){err=47;goto done;}
                for(u32 i=0;i<n/4u;i++)maps[off/4u+i]=block[i];
            }
        }
    }
    if(save){
        for(u32 i=0;i<8;i++)block[i]=words[i];
        block[8]=r->sum;block[9]=full;
        err=j14_put(file,base,block,40u);
    }else if(!j13_valid(r,idx))err=47;
done:
    FW(close_fn,FW_CLOSE)(file);
    if(save)s->error=err?err:47;
    return !err;
}

/* Clear inactive bank first. Leave the current bank until last. */
IMG_FN static u32 j14_clear(j13_state *s)
{
    u32 file[16],block[64];
    u32 err=j14_open(s,file,s->index,1);
    if(err){s->error=err;return 0;}
    zero_words(block,64);
    for(u32 i=0;i<2u && !err;i++){
        u32 base=((s->saved.seq+i+1u)&1u)*J14_BANK;
        for(u32 off=0;off<J14_BANK && !err;off+=sizeof(block))
            err=j14_put(file,base+off,block,sizeof(block));
    }
    FW(close_fn,FW_CLOSE)(file);
    if(err){s->error=err;return 0;}
    s->error=47;
    if(j14_open(s,file,s->index,0))return 0;
    for(u32 off=0;off<J14_SIZE && !err;off+=sizeof(block)){
        if(FW(readat_fn,FW_READAT)(file,(u8 *)block,off,sizeof(block))!=1)err=47;
        for(u32 i=0;i<64;i++)if(block[i])err=47;
    }
    FW(close_fn,FW_CLOSE)(file);
    if(err)return 0;
    zero_words((u32 *)&s->saved,sizeof(s->saved)/4u);
    zero_words((u32 *)&s->tmp,sizeof(s->tmp)/4u);
    zero_words((u32 *)&s->list[s->index],sizeof(s->draft)/4u);
    zero_words((u32 *)&s->draft,sizeof(s->draft)/4u);
    s->error=0;
    return 1;
}

IMG_FN static void j13_copy(void *dst,const void *src,u32 n)
{
    for(u32 i=0;i<n/4u;i++)((u32 *)dst)[i]=((const u32 *)src)[i];
}
IMG_FN static void j13_load(j13_state *s,u32 idx)
{
    s->index=idx;
    zero_words((u32 *)&s->saved,sizeof(s->saved)/4u);
    for(u32 i=0;i<2u;i++)if(j13_io(s,idx,i,0) &&
       (!s->saved.seq || (int)(s->tmp.seq-s->saved.seq)>0))
        j13_copy(&s->saved,&s->tmp,sizeof(s->tmp));
    j13_copy(s->list+idx,&s->saved.meta,sizeof(s->draft));
    j13_copy(&s->draft,&s->saved.meta,sizeof(s->draft));
    if(!s->draft.lo){
        u32 f=*(volatile u32 *)0xc2028608u;
        s->draft.lo=s->draft.hi=f>=10u && f<=9999u?f:350u;
        s->draft.wide=s->draft.tele=40u;
    }
    s->channel=0;
}
IMG_FN static u32 j13_commit(j13_state *s,u32 op)
{
    j13_file *r=&s->tmp;
    if(op==2)return j14_clear(s);
    if(op==1 && !j13_ok(&s->draft))return 0;
    j13_copy(r,&s->saved,sizeof(*r));
    if(op==2 || (op==1 && (r->meta.lo!=s->draft.lo || r->meta.hi!=s->draft.hi ||
       r->meta.zoom!=s->draft.zoom)))zero_words((u32 *)r,sizeof(*r)/4u);
    if(op==1)j13_copy(&r->meta,&s->draft,sizeof(s->draft));
    if(op==3){
        u32 f=s->scan.focal;
        if(s->channel>=4u || f<10u || f>9999u)return 0;
        if(!r->meta.lo){r->meta.lo=r->meta.hi=f;r->meta.zoom=0;r->meta.wide=r->meta.tele=40u;}
        else if(f<r->meta.lo || f>r->meta.hi){
            if(f<r->meta.lo)r->meta.lo=f;else r->meta.hi=f;
            r->meta.zoom=1;
        }
        j13_copy(r->map+s->channel,&s->scan,sizeof(s->scan));
    }
    if(op==4){
        if(s->channel>=4u)return 0;
        zero_words((u32 *)(r->map+s->channel),sizeof(s->scan)/4u);
    }
    r->magic=0x314c354au;r->slot=s->index;r->seq=s->saved.seq+1;
    if(!r->seq)r->seq=2;
    r->sum=j13_sum(r);
    u32 seq=r->seq,sum=r->sum;
    if(!j13_io(s,s->index,seq&1u,1) || !j13_io(s,s->index,seq&1u,0) ||
       r->seq!=seq || r->sum!=sum)return 0;
    j13_copy(&s->saved,r,sizeof(*r));
    j13_copy(s->list+s->index,&r->meta,sizeof(s->draft));
    return 1;
}

/* J16: which profile belongs to which lens, and the tables the overlay reads.
 * The index lives in the unused part of bank 0 of the first profile file
 * (+64, 52 bytes). J15 ignores it. All-zero means no profile is in use. */
#define J16_MAGIC 0x4936314au
#define J16_NAME  0xc28e157cu
IMG_FN static u32 j16_name(void)
{
    volatile const u8 *p=(volatile const u8 *)J16_NAME;
    u32 v=2166136261u,i=0;
    if(!p[0] || p[0]==255u)return 0;
    while(i<64u && p[i]){v=(v^p[i])*16777619u;i++;}
    return v?v:1u;
}
IMG_FN static u32 j16_index(j13_state *s,j16_table *t,u32 save)
{
    u32 file[16],b[13],v=2166136261u;
    u32 err=j14_open(s,file,0,save);
    if(err){if(save)s->error=err;return 0;}
    if(save){
        b[0]=J16_MAGIC;b[11]=t->mask;
        for(u32 i=0;i<10u;i++)b[i+1u]=t->hash[i];
        for(u32 i=0;i<12u;i++)v=(v^b[i])*16777619u;
        b[12]=v;
        u32 any=0;
        for(u32 i=0;i<10u;i++)any|=t->hash[i];
        if(!any)zero_words(b,13);
        err=j14_put(file,64u,b,52u);
        u32 want[13];
        for(u32 i=0;i<13u;i++)want[i]=b[i];
        FW(close_fn,FW_CLOSE)(file);
        if(!err && !(err=j14_open(s,file,0,0))){
            if(FW(readat_fn,FW_READAT)(file,(u8 *)b,64u,52u)!=1)err=47;
            for(u32 i=0;i<13u;i++)if(b[i]!=want[i])err=47;
            FW(close_fn,FW_CLOSE)(file);
        }
        s->error=err;
        return !err;
    }
    u32 ok=FW(readat_fn,FW_READAT)(file,(u8 *)b,64u,52u)==1;
    FW(close_fn,FW_CLOSE)(file);
    for(u32 i=0;i<12u;i++)v=(v^b[i])*16777619u;
    if(!ok || b[0]!=J16_MAGIC || b[12]!=v || b[11]>1023u)return 0;
    for(u32 i=0;i<10u;i++)t->hash[i]=b[i+1u];
    t->mask=b[11];
    return 1;
}
/* One edge between neighbouring codes: middle of the two position ranges and
 * of the two codes. x is stored rising with the code. */
IMG_FN static u32 j16_edges(const j13_map *m,j16_set *o)
{
    u8 ord[128];
    u32 n=m->n,out=0;
    if(n<3u || n>128u)return 0;
    for(u32 i=0;i<n;i++){
        u32 k=i;
        while(k && m->bins[ord[k-1u]].q>m->bins[i].q){ord[k]=ord[k-1u];k--;}
        ord[k]=(u8)i;
    }
    const j13_bin *a=m->bins+ord[0],*b=m->bins+ord[n-1u];
    u32 neg=(int)b->lo+(int)b->hi<(int)a->lo+(int)a->hi;
    for(u32 i=0;i+1u<n;i+=n>64u?2u:1u){
        a=m->bins+ord[i];b=m->bins+ord[i+1u];
        int x=neg?-(((int)a->lo+(int)b->hi)>>1):((int)a->hi+(int)b->lo)>>1;
        if(b->q>65535u || b->q<=a->q || (out && x-o->e[out-1u].x<2))continue;
        o->e[out].x=x;
        o->e[out++].q=((a->q+b->q)>>1)|((b->q-a->q)<<16);
    }
    o->neg=neg;
    return out<2u?0u:out;
}
/* J17: one smooth curve through the calibrated edges, in dioptres (1/m, Q14).
 * Position is close to quadratic in dioptres on every lens measured so far.
 * The curve removes the jitter of single edges, runs on to the closest recorded
 * position and gives the far end enough points. Integer only, menu side only.
 * o->neg: bit 0 sign, bit 1 curve table, bits 8.. dead band in counts. */
typedef struct { int x[64],y[64],r[64]; u32 st[64]; int n,xc,h,mu,mv,my; long long b,c; } j17_fit;
IMG_FN static long long j17_div(long long a,long long b)
{
    u32 neg=(a<0)!=(b<0);
    unsigned long long p=a<0?-(unsigned long long)a:(unsigned long long)a,
                       d=b<0?-(unsigned long long)b:(unsigned long long)b,r=0;
    if(!d)return 0;
    for(u32 i=0;i<64u;i++){r=(r<<1)|(p>>63);p<<=1;if(r>=d){r-=d;p|=1u;}}
    return neg?-(long long)p:(long long)p;
}
/* Dioptres * 16384 for a distance code, 10240 <= q <= 44000. */
IMG_FN static int j17_dpt(u32 q)
{
    u32 a=20480u+3072u*16u-q,e=a/3072u,x=((a-e*3072u)<<14)/3072u,v=22u;
    v=158u+((v*x+8192u)>>14);
    v=909u+((v*x+8192u)>>14);
    v=3936u+((v*x+8192u)>>14);
    v=11357u+((v*x+8192u)>>14);
    v=16384u+((v*x+8192u)>>14);
    return e>=16u?(int)(v<<(e-16u)):(int)((v+(1u<<(15u-e)))>>(16u-e));
}
IMG_FN static u32 j17_code(int y)
{
    u32 lo=10240u,hi=44000u;
    while(lo<hi){u32 m=(lo+hi)>>1;if(j17_dpt(m)>y)lo=m+1u;else hi=m;}
    return lo;
}
IMG_FN static int j17_poly(const j17_fit *f,int x)
{
    int u=(int)j17_div((long long)(x-f->xc)*1024,f->h),v=(int)(((long long)u*u)>>10);
    return f->my+(int)((f->b*(u-f->mu)+f->c*(v-f->mv))>>12);
}
IMG_FN static u32 j17_solve(j17_fit *f)
{
    int n=f->n,su=0,sv=0,sy=0;
    long long uu=0,uv=0,vv=0,uy=0,vy=0;
    for(int i=0;i<n;i++){
        int u=(int)j17_div((long long)(f->x[i]-f->xc)*1024,f->h);
        su+=u;sv+=(u*u)>>10;sy+=f->y[i];
    }
    f->mu=(int)j17_div(su,n);f->mv=(int)j17_div(sv,n);f->my=(int)j17_div(sy,n);
    for(int i=0;i<n;i++){
        int u=(int)j17_div((long long)(f->x[i]-f->xc)*1024,f->h),v=((u*u)>>10)-f->mv,y=f->y[i]-f->my;
        u-=f->mu;
        uu+=u*u;uv+=u*v;vv+=v*v;uy+=(long long)u*y;vy+=(long long)v*y;
    }
    long long det=(uu*vv-uv*uv)>>12;
    if(det<=0)return 0;
    f->b=j17_div(uy*vv-vy*uv,det);
    f->c=j17_div(vy*uu-uy*uv,det);
    return 1;
}
/* Curve plus the smoothed remainder of the edges, held beyond both ends. */
IMG_FN static int j17_at(const j17_fit *f,int x)
{
    int n=f->n,i=0,r;
    while(i<n && f->x[i]<=x)i++;
    if(!i)r=f->r[0];
    else if(i==n)r=f->r[n-1];
    else r=f->r[i-1]+(int)j17_div((long long)(f->r[i]-f->r[i-1])*(x-f->x[i-1]),f->x[i]-f->x[i-1]);
    return j17_poly(f,x)+r;
}
IMG_FN static void j17_curve(const j13_map *m,j16_set *o,j17_fit *f)
{
    int n=0,prev=0,raw[64];
    if(o->n<8u)return;
    for(u32 i=0;i<o->n;i++){
        u32 q=o->e[i].q&65535u;
        if(q<11000u || q>34747u)continue;           /* 12 cm .. 25 m */
        f->x[n]=o->e[i].x;f->st[n]=o->e[i].q>>16;f->y[n++]=j17_dpt(q);
    }
    if(n<8)return;
    f->n=n;f->xc=(f->x[0]+f->x[n-1])/2;f->h=(f->x[n-1]-f->x[0])/2;
    if(f->h<32 || f->h>500000 || !j17_solve(f))return;
    long long sum=0;
    for(int i=0;i<n;i++){raw[i]=f->y[i]-j17_poly(f,f->x[i]);sum+=(long long)raw[i]*raw[i];}
    int k=0;
    for(int i=0;i<n;i++)if((long long)raw[i]*raw[i]*n<=9*sum){
        f->x[k]=f->x[i];f->y[k]=f->y[i];f->st[k++]=f->st[i];
    }
    if(k<8)return;
    f->n=n=k;
    if(!j17_solve(f))return;
    for(int i=0;i<n;i++)raw[i]=f->y[i]-j17_poly(f,f->x[i]);
    for(int i=0;i<n;i++){
        int s=0,c=0;
        for(int j=i-1;j<=i+1;j++)if(j>=0 && j<n){s+=raw[j];c++;}
        f->r[i]=(int)j17_div(s,c);
    }
    /* Recorded travel, in the stored direction. */
    int xn=f->x[0],xf=f->x[n-1];
    for(u32 i=0;i<m->n;i++){
        int a=(int)m->bins[i].lo,b=(int)m->bins[i].hi;
        if(o->neg){int t=-a;a=-b;b=t;}
        if(a<xn)xn=a;
        if(b>xf)xf=b;
    }
    if(xf-xn>500000)return;
    /* Never run on by more than a quarter of the calibrated travel. */
    if(xn<f->x[0]-f->h/2)xn=f->x[0]-f->h/2;
    /* The far end stops at 100 m. */
    if(j17_at(f,f->x[n-1])<=164)return;
    int lo=f->x[n-1],hi=xf;
    while(lo<hi){int t=(lo+hi+1)>>1;if(j17_at(f,t)>164)lo=t;else hi=t-1;}
    xf=lo;
    u32 out=0,first=j17_code(f->y[0])-f->st[0]/2u,last=0;
    int band=(xf-xn)>>11;
    for(int i=63;i>=0;i--){
        int x=xf-(int)j17_div((long long)(xf-xn)*i*i,3969),y=j17_at(f,x);
        if(out && x<=o->e[out-1u].x)continue;
        if(out && y>prev)y=prev;
        if(y>16384*9)return;
        prev=y;
        u32 q=j17_code(y),j=0,s;
        while(j+1u<(u32)n && f->x[j]<x)j++;
        s=f->st[j]+f->st[j]/2u;
        if(x<f->x[0] && first>q && first-q+128u>s)s=first-q+128u;
        if(x>f->x[n-1] || q>33000u)s=8192u;
        if(q<last)q=last;
        last=q;
        o->e[out].x=x;o->e[out++].q=q|(s<<16);
    }
    o->n=out;
    o->neg|=2u|((u32)(band<1?1:band)<<8);
}
IMG_FN static u32 j18_udiv(u32 a,u32 b){return (u32)j17_div(a,b);}
#define J18_FN IMG_FN
#define J18_W j18_weights
#define J18_DIV j18_udiv
#include "j18_blend.h"
#undef J18_FN
#undef J18_W
#undef J18_DIV
IMG_FN static void j18_build(j16_table *t,u32 p)
{
    j18_zoom *z=t->zoom+p;
    const j16_set *o[4];
    u32 n=0,q0=0,q1=65535u,band=0;
    z->n=0;
    for(u32 i=0;i<4u;i++){
        const j16_set *a=t->set+p*4u+i;
        if(a->n<8u || !(a->neg>>1&1u))continue;
        if(n && ((a->neg^o[0]->neg)&1u))return;
        u32 lo=a->e[0].q&65535u,hi=a->e[a->n-1u].q&65535u,k=n++;
        if(lo>q0)q0=lo;
        if(hi<q1)q1=hi;
        if(a->neg>>8>band)band=a->neg>>8;
        while(k && o[k-1u]->focal>a->focal){o[k]=o[k-1u];k--;}
        o[k]=a;
    }
    if(n<3u || q1<q0+4096u)return;
    u32 dq=j18_udiv(q1-q0,J18_POINTS-1u);
    for(u32 i=0;i<n;i++)z->focal[i]=o[i]->focal;
    for(u32 k=0;k<J18_POINTS;k++){
        u32 q=q0+k*dq,step=0;
        for(u32 i=0;i<n;i++){
            const j16_edge *e=o[i]->e;
            u32 b=1;
            while(b+1u<o[i]->n && (e[b].q&65535u)<q)b++;
            u32 qa=e[b-1u].q&65535u,qb=e[b].q&65535u;
            int x=e[b-1u].x;
            if(qb>qa && q>qa)x+=(int)j18_udiv((u32)(e[b].x-x)*(q-qa),qb-qa);
            if(x>200000 || x<-200000)return;
            z->x[i][k]=x;
            if(e[b].q>>16>step)step=e[b].q>>16;
            if(e[b-1u].q>>16>step)step=e[b-1u].q>>16;
        }
        step+=128u;
        z->step[k]=(u16)(step>65535u?65535u:step);
    }
    z->hash=t->hash[p];z->q0=q0;z->dq=dq;z->neg=o[0]->neg&1u;z->band=band;
    z->n=n;
    /* Bunched focal lengths blow the blend up. Refuse them as a whole. */
    for(u32 i=0;i+1u<n;i++){
        int w[4];u32 sum=0;
        j18_weights(z,(z->focal[i]+z->focal[i+1u])>>1,w);
        for(u32 j=0;j<n;j++)sum+=(u32)(w[j]<0?-w[j]:w[j]);
        if(sum>12288u){z->n=0;return;}
    }
}
/* Label for a focal length: 4 calibrated, 5 estimated, 6 not calibrated. */
IMG_FN static u32 j18_state(const j16_table *t,u32 p,u32 f)
{
    for(u32 i=0;i<4u;i++){
        const j16_set *o=t->set+p*4u+i;
        if(o->focal==f && o->n)return 4;
    }
    const j18_zoom *z=t->zoom+p;
    return z->n && f>z->focal[0] && f<z->focal[z->n-1u]?5u:6u;
}
/* Rebuild the four maps of one profile. s->saved must hold that profile. */
IMG_FN static void j16_publish(j13_state *s,j16_table *t,u32 idx)
{
    t->ver++;
    __asm__ volatile("dmb sy" ::: "memory");
    for(u32 k=0;k<10u;k++)for(u32 i=0;i<4u;i++){
        j16_set *o=t->set+k*4u+i;
        if(!(t->mask>>k&1u))o->n=0;
        else if(k==idx){
            o->n=0;o->hash=t->hash[k];o->focal=s->saved.map[i].focal;
            o->n=j16_edges(s->saved.map+i,o);
            j17_curve(s->saved.map+i,o,(j17_fit *)&s->tmp);
        }
    }
    for(u32 k=0;k<10u;k++){
        if(!(t->mask>>k&1u))t->zoom[k].n=0;
        else if(k==idx)j18_build(t,k);
    }
    __asm__ volatile("dmb sy" ::: "memory");
    t->ver++;
}
IMG_FN static u32 j16_bind(j13_state *s,j16_table *t,u32 on)
{
    u32 old[11],bit=1u<<s->index,h=j16_name();
    if(on && !h){s->error=55;return 0;}
    for(u32 i=0;i<10u;i++)old[i]=t->hash[i];
    old[10]=t->mask;
    if(on){
        for(u32 i=0;i<10u;i++)if(t->hash[i]==h){t->mask&=~(1u<<i);t->hash[i]=0;}
        t->hash[s->index]=h;t->mask|=bit;
    }else t->mask&=~bit;
    if(!j16_index(s,t,1)){
        for(u32 i=0;i<10u;i++)t->hash[i]=old[i];
        t->mask=old[10];
        return 0;
    }
    j16_publish(s,t,s->index);
    return 1;
}
IMG_FN static void j16_boot(j13_state *s,j16_table *t)
{
    if(!j16_index(s,t,0))return;
    for(u32 i=0;i<10u;i++)if(t->mask>>i&1u){
        j13_load(s,i);
        j16_publish(s,t,i);
    }
}

/* J18 menu. Everything starts from the mounted lens: no numbers to type, no
 * profile or map slot to pick. Pages: 0 home, 1 focal lengths, 2 saved lenses,
 * 3 one lens, 4 calibrating, 5 confirm delete (same two-row page as 3). */
#define J18_NAME 128u           /* lens name in bank 0 of each file, 64 bytes */
IMG_FN static void j13_add(u16 *b,u32 v)
{
    for(u32 i=0;i<30u;i++)if(!b[i]){b[i]=v;b[i+1]=0;break;}
}
IMG_FN static void j18_num(u16 *b,u32 v)
{
    u32 k=10000u,on=0;
    while(k){
        u32 d=0;
        while(v>=k){v-=k;d++;}
        if(d || on || k==1u){j13_add(b,'0'+d);on=1;}
        k/=10u;
    }
}
IMG_FN static void j18_mm(u16 *b,u32 v)
{
    u32 whole=(u32)(((unsigned long long)v*0xcccccccdu)>>35),t=v-whole*10u;
    j18_num(b,whole);
    if(t){j13_add(b,'.');j13_add(b,'0'+t);}
    j13_add(b,'m');j13_add(b,'m');
}
IMG_FN static void j18_text(j13_state *s,u16 *b,u32 key)
{
    u32 l=UI_LANG_RESOURCE,lang=l==8u || l==9u?1u:l==0u?2u:l==11u?3u:0u;
    const u16 *w=l==9u?s->hant[key]:s->text[lang][key];
    for(u32 i=0;i<24u && w[i];i++)j13_add(b,w[i]);
}
IMG_FN static void j18_put(u16 *buf,u32 slot)
{
    u32 l=UI_LANG_RESOURCE;
    if(l==8u || l==9u || l==0u || l==11u){
        FW(set_fn,UTF16_SET)(buf,slot,HANS_STYLE);
        *(volatile u8 *)RUNTIME_STYLE=HANS_FONT;
        title_kind(slot,3u);
    }else{
        title_kind(slot,2u);
        char tmp[32];u32 i=0;
        while(buf[i]){tmp[i]=(char)buf[i];i++;}
        tmp[i]=0;FW(set_fn,ASCII_SET)(tmp,slot,0u);
    }
}
/* Also used by the parent page for the entry row. */
IMG_FN static void j13_label(j13_state *s,u32 slot,u32 key,u32 val,u32 dec)
{
    u16 b[32];
    (void)dec;b[0]=0;
    j18_text(s,b,key);
    if(val!=~0u)j18_num(b,val);
    j18_put(b,slot);
}
IMG_FN static void j18_add_name(u16 *b,const char *n)
{
    for(u32 i=0;i<27u && n[i];i++)j13_add(b,(u32)(u8)n[i]);
}
/* A saved lens: its name, or the old hand-typed numbers when no name is stored. */
IMG_FN static void j18_lens(j13_state *s,u16 *b,u32 i)
{
    const j13_meta *m=&s->list[i];
    if(!m->lo){j18_text(s,b,20);return;}
    if(s->name[i][0]){j18_add_name(b,s->name[i]);return;}
    j18_mm(b,m->lo);
    if(m->zoom){j13_add(b,'-');j18_mm(b,m->hi);}
}
IMG_FN static u32 j18_find(const j16_table *t)
{
    u32 h=j16_name();
    if(t && h)for(u32 i=0;i<10u;i++)if(t->hash[i]==h)return i;
    return 10u;
}
IMG_FN static void j18_mounted(char *n)
{
    volatile const u8 *p=(volatile const u8 *)J16_NAME;
    u32 i=0;
    while(i<27u && p[i]>=32u && p[i]<127u){n[i]=(char)p[i];i++;}
    n[i]=0;
}
/* Name on the card: magic in the last word keeps old files apart. */
IMG_FN static void j18_name_read(j13_state *s,u32 i)
{
    u32 file[16],b[16];
    s->name[i][0]=0;
    if(j14_open(s,file,i,0))return;
    u32 ok=FW(readat_fn,FW_READAT)(file,(u8 *)b,J18_NAME,64u)==1;
    FW(close_fn,FW_CLOSE)(file);
    if(!ok || b[15]!=0x4e38314au)return;
    for(u32 k=0;k<27u;k++){
        u8 v=((u8 *)b)[k];
        s->name[i][k]=v>=32u && v<127u?(char)v:0;
        if(!s->name[i][k])break;
    }
    s->name[i][27]=0;
}
IMG_FN static void j18_name_write(j13_state *s,u32 i)
{
    u32 file[16],b[16];
    zero_words(b,16);
    j18_mounted((char *)b);
    b[15]=0x4e38314au;
    if(!((char *)b)[0] || j14_open(s,file,i,1))return;
    u32 err=j14_put(file,J18_NAME,b,64u);
    FW(close_fn,FW_CLOSE)(file);
    if(!err)j18_name_read(s,i);
}
IMG_FN static u32 j18_count(const j13_file *r)
{
    u32 n=0;
    for(u32 i=0;i<4u;i++)n+=r->map[i].n!=0;
    return n;
}
IMG_FN static void j13_show(cm_t *c,j13_state *s,j16_table *t,u32 view)
{
    u32 h=s->page[view==5u?3u:view],f=*(volatile u32 *)0xc2028608u;
    u16 b[32];
    s->view=view;
    a44_kind(c,h);
    b[0]=0;
    if(view==0){
        u32 p=j18_find(t),n=0,k=6;
        if(p<10u){if(s->index!=p || !s->saved.seq)j13_load(s,p);k=j18_state(t,p,f);}
        char name[28];
        j18_mounted(name);
        if(j16_name())j18_add_name(b,name);else j18_text(s,b,2);
        j18_put(b,272);
        b[0]=0;j18_text(s,b,3);j18_mm(b,f);j18_text(s,b,k);j18_put(b,273);
        j13_label(s,274,k==4u?8:7,~0u,0);
        j13_label(s,275,p<10u && t->mask>>p&1u?9:10,~0u,0);
        j13_label(s,276,11,p<10u?j18_count(&s->saved):0u,0);
        for(u32 i=0;i<10u;i++)n+=s->list[i].lo!=0;
        j13_label(s,277,12,n,0);
        b[0]=0;j18_text(s,b,0);
    }else if(view==1){
        for(u32 i=0;i<4u;i++){
            u16 r[32];r[0]=0;
            if(s->saved.map[i].n)j18_mm(r,s->saved.map[i].focal);else j18_text(s,r,20);
            j18_put(r,272+i);
        }
        j18_text(s,b,11);
    }else if(view==2){
        for(u32 i=0;i<10u;i++){u16 r[32];r[0]=0;j18_lens(s,r,i);j18_put(r,272+i);}
        j18_text(s,b,12);
    }else if(view==3){
        j13_label(s,272,15,~0u,0);
        j13_label(s,273,16,~0u,0);
        j18_lens(s,b,s->index);
    }else if(view==4){
        j13_label(s,272,17,s->scan.n,0);
        j13_label(s,273,18,~0u,0);
        j13_label(s,274,19,~0u,0);
        j18_text(s,b,34);j18_mm(b,s->scan.focal);
    }else{
        j13_label(s,272,13,~0u,0);
        j13_label(s,273,14,~0u,0);
        j18_text(s,b,21);
        if(s->op==4u)j18_mm(b,s->saved.map[s->channel].focal);else j18_lens(s,b,s->index);
    }
    if(s->error){b[0]=0;j18_text(s,b,s->error);s->error=0;}
    j18_put(b,SLOT_TITLE_V);
    c->title_slot=SLOT_TITLE_V;
    ((volatile u32 *)PAGE0)[10]=h;
    FW(page_fn,OPEN_PAGE)(2u,OWN_INDEX);
}
IMG_FN static void j18_start(custom_disp_state *cs,j13_state *s)
{
    u32 f=*(volatile u32 *)0xc2028608u;
    if(!j16_name() || f<10u || f>9999u)s->error=2;
    else if(*(volatile u8 *)0xc1819d29u!=0)s->error=25;
    else if(!cs->j3_on)s->error=26;
    else if(__atomic_exchange_n(&s->lock,1u,__ATOMIC_ACQUIRE))s->error=23;
    else{
        zero_words((u32 *)&s->scan,sizeof(s->scan)/4u);
        s->lastq=s->dir=s->overflow=0;
        s->scan.focal=f;s->scanned=j16_name();
        s->live=1;s->error=22;
        __atomic_store_n(&s->lock,0u,__ATOMIC_RELEASE);
    }
}
/* Finds the place for the finished sweep. The sweep stays until it is saved. */
IMG_FN static u32 j18_save(j13_state *s,j16_table *t)
{
    if(!t){s->error=52;return 0;}
    if(s->scanned!=j16_name()){s->live=0;s->error=32;return 1;}
    if(s->live!=1u){s->live=0;s->error=24;return 1;}
    if(__atomic_exchange_n(&s->lock,1u,__ATOMIC_ACQUIRE)){s->error=23;return 0;}
    u32 good=0;
    for(u32 i=0;i<s->scan.n;i++)good+=s->scan.bins[i].dirs==3u;
    u32 full=!s->overflow && s->scan.n>=9u && good>=3u;
    if(full)s->live=3;          /* freeze while saving */
    __atomic_store_n(&s->lock,0u,__ATOMIC_RELEASE);
    if(!full){s->error=23;return 0;}
    u32 p=j18_find(t),ch=4,ok=0;
    if(p>9u)for(p=0;p<10u && (s->list[p].lo || t->hash[p]);p++);
    if(p>9u)s->error=28;
    else{
        j13_load(s,p);
        for(u32 i=4;i--;)if(!s->saved.map[i].n)ch=i;
        for(u32 i=0;i<4u;i++)if(s->saved.map[i].n && s->saved.map[i].focal==s->scan.focal)ch=i;
        if(ch>3u)s->error=27;
        else{
            s->channel=ch;s->op=3;
            if(j13_commit(s,3)){
                s->error=0;
                if(j16_bind(s,t,1)){
                    j18_name_write(s,p);s->error=29;ok=1;
                }
            }else if(!s->error)s->error=33;
        }
    }
    s->live=ok?0u:1u;
    return ok;
}
IMG_FN static u32 j18_delete(j13_state *s,j16_table *t)
{
    u32 one=s->op==4u && j18_count(&s->saved)>1u;
    if(!j13_commit(s,one?4u:2u)){if(!s->error)s->error=33;return 0;}
    if(t){
        if(one)j16_publish(s,t,s->index);
        else{
            u32 h=t->hash[s->index];
            t->hash[s->index]=0;s->name[s->index][0]=0;
            if(!j16_bind(s,t,0)){t->hash[s->index]=h;return 0;}
        }
    }
    s->error=30;
    return 1;
}
IMG_FN static u32 j13_action(u32 row)
{
    cm_t *c=cm_get();
    if(!c || !c->custom_state)return 0;
    custom_disp_state *cs=(custom_disp_state *)c->custom_state;
    j13_state *s=cs->j13;
    j16_table *t=cs->j16;
    if(!s)return 0;
    u32 v=s->view;
    if(row==11u){
        if(!s->loaded){
            for(u32 i=0;i<10u;i++){j13_load(s,i);j18_name_read(s,i);}
            s->loaded=1;
        }
        u32 p=j18_find(t);
        if(p<10u && s->list[p].lo && !s->name[p][0])j18_name_write(s,p);
        v=s->live?4:0;
    }else if(row==10u){
        if(!v || v==4u){b51_open(c,B51_DISPLAY);return 0;}
        v=v==3u?2u:v==5u?(s->op==4u?1u:3u):0u;
    }else if(v==0){
        u32 p=j18_find(t);
        if(row==2u){j18_start(cs,s);if(s->live)v=4;}
        else if(row==3u){
            if(p>9u || !j18_count(&s->saved))s->error=31;
            else j16_bind(s,t,!(t->mask>>p&1u));
        }else if(row==4u){if(p>9u)s->error=31;else v=1;}
        else if(row==5u)v=2;
    }else if(v==1u){
        if(row<4u && s->saved.map[row].n){s->channel=row;s->op=4;v=5;}
    }else if(v==2u){
        if(row<10u && s->list[row].lo){j13_load(s,row);v=3;}
    }else if(v==3u){
        if(row==0){
            if(!t || !j16_name())s->error=2;
            else if(!j18_count(&s->saved))s->error=31;
            else if(j16_bind(s,t,1)){j18_name_write(s,s->index);s->error=29;v=0;}
        }else{s->op=2;v=5;}
    }else if(v==5u){
        if(row==0)v=s->op==4u?1u:3u;
        else{
            u32 list=s->op!=4u;
            if(j18_delete(s,t))v=list?2u:0u;
        }
    }else if(v==4u){
        if(row==0){if(j18_save(s,t))v=0;}
        else if(row==1u)s->error=22;
        else{s->live=0;v=0;}
    }
    j13_show(c,s,t,v);
    return 0;
}
IMG_FN static u32 j13_cb0(u32 a,u32 b,u32 d,u32 e){(void)a;(void)b;(void)d;(void)e;return j13_action(0u);}
IMG_FN static u32 j13_cb1(u32 a,u32 b,u32 d,u32 e){(void)a;(void)b;(void)d;(void)e;return j13_action(1u);}
IMG_FN static u32 j13_cb2(u32 a,u32 b,u32 d,u32 e){(void)a;(void)b;(void)d;(void)e;return j13_action(2u);}
IMG_FN static u32 j13_cb3(u32 a,u32 b,u32 d,u32 e){(void)a;(void)b;(void)d;(void)e;return j13_action(3u);}
IMG_FN static u32 j13_cb4(u32 a,u32 b,u32 d,u32 e){(void)a;(void)b;(void)d;(void)e;return j13_action(4u);}
IMG_FN static u32 j13_cb5(u32 a,u32 b,u32 d,u32 e){(void)a;(void)b;(void)d;(void)e;return j13_action(5u);}
IMG_FN static u32 j13_cb6(u32 a,u32 b,u32 d,u32 e){(void)a;(void)b;(void)d;(void)e;return j13_action(6u);}
IMG_FN static u32 j13_cb7(u32 a,u32 b,u32 d,u32 e){(void)a;(void)b;(void)d;(void)e;return j13_action(7u);}
IMG_FN static u32 j13_cb8(u32 a,u32 b,u32 d,u32 e){(void)a;(void)b;(void)d;(void)e;return j13_action(8u);}
IMG_FN static u32 j13_cb9(u32 a,u32 b,u32 d,u32 e){(void)a;(void)b;(void)d;(void)e;return j13_action(9u);}
IMG_FN static u32 j13_cb10(u32 a,u32 b,u32 d,u32 e){(void)a;(void)b;(void)d;(void)e;return j13_action(10u);}
IMG_FN static u32 j13_cb11(u32 a,u32 b,u32 d,u32 e){(void)a;(void)b;(void)d;(void)e;return j13_action(11u);}


IMG_FN static u32 b51_back_root(u32 a, u32 b, u32 d, u32 e)
{
    (void)a; (void)b; (void)d; (void)e; cm_t *c = cm_get();
    if (c) hub_open(c);
    return 0u;
}

#define B51_SETTING(name, expression) \
    IMG_FN static u32 name(u32 a, u32 b, u32 d, u32 e) { \
        (void)a; (void)b; (void)d; (void)e; cm_t *c = cm_get(); \
        if (c) b51_change_stamp(c, (expression)); \
        return 0u; \
    }
B51_SETTING(b51_toggle, c->date_stamp_style ^ STAMP_DISABLED)
B51_SETTING(b51_glow, c->date_stamp_style ^ 32u)
B51_SETTING(b51_format1, (c->date_stamp_style & ~7u) | 1u)
B51_SETTING(b51_format2, (c->date_stamp_style & ~7u) | 2u)
B51_SETTING(b51_format3, (c->date_stamp_style & ~7u) | 3u)
B51_SETTING(b51_format4, (c->date_stamp_style & ~7u) | 4u)
B51_SETTING(b51_format5, (c->date_stamp_style & ~7u) | 5u)
B51_SETTING(b51_color0, c->date_stamp_style & ~24u)
B51_SETTING(b51_color1, (c->date_stamp_style & ~24u) | 8u)
B51_SETTING(b51_color2, (c->date_stamp_style & ~24u) | 16u)
B51_SETTING(b51_color3, (c->date_stamp_style & ~24u) | 24u)
#undef B51_SETTING

#ifdef B82_HOLD
IMG_FN static u32 j3_toggle(u32 a,u32 b,u32 d,u32 e)
{
    (void)a; (void)b; (void)d; (void)e;
    cm_t *c=cm_get();
    if(!c || !c->custom_state) return 0;
    custom_disp_state *s=(custom_disp_state *)c->custom_state;
    s->j3_error=!b82_save_hold(s->j3_path,!s->j3_on);
    if(!s->j3_error) s->j3_on=!s->j3_on;
    b51_open(c,B51_DISPLAY);
    return 0;
}

IMG_FN static u32 b82_hold_toggle(u32 a, u32 b, u32 d, u32 e)
{
    (void)a; (void)b; (void)d; (void)e; cm_t *c = cm_get();
    if (!c) return 0u;
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!s || !s->b51_hdr[B51_DISPLAY]) return 0u;
    u32 on = !(c->date_stamp_drive & B82_HOLD_ON);
    s->b82_hold_error = !b82_save_hold(s->b82_hold_path, on);
    if (!s->b82_hold_error) c->date_stamp_drive ^= B82_HOLD_ON;
    b51_open(c, B51_DISPLAY);
    return 0u;
}
#endif

#ifdef SKIN_F5
IMG_FN static u32 f5_skin_cycle(u32 a, u32 b, u32 d, u32 e)
{
    (void)a; (void)b; (void)d; (void)e; cm_t *c = cm_get();
    if (!c) return 0u;
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!s || !s->b51_hdr[B51_FILM]) return 0u;
    u32 level = (((c->date_stamp_drive >> F5_LEVEL_SHIFT) & 3u) + 1u) & 3u;
    s->f5_skin_error = !f5_save_skin(s->f5_skin_path, level);
    if (!s->f5_skin_error)
        c->date_stamp_drive = (u8)((c->date_stamp_drive & ~F5_LEVEL_BITS) | (level << F5_LEVEL_SHIFT));
    b51_open(c, B51_FILM);
    return 0u;
}
#endif
