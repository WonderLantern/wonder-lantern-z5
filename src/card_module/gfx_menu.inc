/* 图像效果 > 胶片颗粒, three levels (user 2026-12-05):
 *   page A: 关闭 / 开启           -> 关闭 turns grain off and returns to 图像效果
 *   page B: FUJI400 / HP5         -> choosing a style turns grain on with that style's own settings
 *   page C: 强度：n / NEF写入：开关  -> strength opens the stock 1-6 page; both are kept per style
 * The grain code still reads the active values (A44_MODE, A44_LEVEL, A47_LIGHTROOM), saved in MENU.DAT as
 * before; X:\SHUTTER\Z5GRAIN.CFG keeps the last style and each style's strength and NEF write:
 *   "S L1 N1 L2 N2" as five digits + "\r\n" (S 1-2, L 1-6, N 0-1). Missing or bad: both styles start from the
 *   active values. Text slots: 271 entry/title, 272 关闭, 273 开启, 274 FUJI400, 295 HP5 (shared with the first
 *   date-format choice: only b51_open writes it for the format page), 275 strength, 282 NEF write. */
#if !defined(B51_GROUP_MENU) || !defined(JPEG_A44) || !defined(LIGHTROOM_GRAIN)
#error IMAGE_FX_MENU needs B51_GROUP_MENU, JPEG_A44 and LIGHTROOM_GRAIN
#endif
#define GFX_HP5_SLOT (B51_CHOICE_SLOT + 0u)   /* 295 */
#define GFX_FILE_LEN 7u

IMG_FN static u32 gfx_read(const char *path, u8 *v)   /* 1 when the file holds five valid digits */
{
    u32 file[16], length = 0u, ok = 0u;
    u8 d[GFX_FILE_LEN];
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, path);
    if ((u32)FW(open_fn, FW_OPEN)(file, 0u, 0u) != FS_OPEN_OK) return 0u;
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 && length >= 5u && length <= sizeof(d) &&
        FW(readat_fn, FW_READAT)(file, d, 0u, length) == 1) {
        ok = d[0] >= '1' && d[0] <= '2';
        for (u32 i = 1; i < 5u; ++i) {
            u32 lim = (i & 1u) ? '6' : '1', lo = (i & 1u) ? '1' : '0';
            if (d[i] < lo || d[i] > lim) ok = 0u;
        }
        if (ok) for (u32 i = 0; i < 5u; ++i) v[i] = (u8)(d[i] - '0');
    }
    FW(close_fn, FW_CLOSE)(file);
    return ok;
}

IMG_FN static u32 gfx_save(custom_disp_state *s)
{
    u32 file[16], length = 0u, position = ~0u, written = 0u;
    u8 d[GFX_FILE_LEN], back[5];
    d[0] = (u8)('0' + s->gfx_last);
    d[1] = (u8)('0' + s->gfx_lvl[1]); d[2] = (u8)('0' + s->gfx_nef[1]);
    d[3] = (u8)('0' + s->gfx_lvl[2]); d[4] = (u8)('0' + s->gfx_nef[2]);
    d[5] = '\r'; d[6] = '\n';
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, s->gfx_path);
    if ((u32)FW(open_fn, FW_OPEN)(file, FS_WRITE_EXISTING, 0u) != FS_OPEN_OK) {
        zero_words(file, 16u);
        FW(bind_fn, FW_BIND)(file, s->gfx_path);
        if ((u32)FW(open_fn, FW_OPEN)(file, B51_OPEN_NEW, 0u) != FS_OPEN_OK) return 0u;
    }
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 && length <= sizeof(d) &&
        FW(seek_fn, FW_SEEK)(file[2], 0u, 0u, &position) == 1 && !position)
        FW(write_fn, FW_WRITE)(file[2], d, sizeof(d), &written);
    FW(close_fn, FW_CLOSE)(file);
    if (written != sizeof(d) || !gfx_read(s->gfx_path, back)) return 0u;
    for (u32 i = 0; i < 5u; ++i) if (back[i] != d[i] - '0') return 0u;
    return 1u;
}

/* Style s (1 FUJI400, 2 HP5) becomes active with its own strength and NEF write. */
IMG_FN static void gfx_activate(cm_t *c, custom_disp_state *s, u32 style)
{
    A44_LOG(c)[A44_MODE] = style;
    if (style) {
        s->gfx_last = (u8)style;
        A44_LOG(c)[A44_LEVEL] = a44_strength(s->gfx_lvl[style]);
        A44_LOG(c)[A47_LIGHTROOM] = s->gfx_nef[style] ? 1u : 0u;
    }
}

IMG_FN static void gfx_commit(cm_t *c, custom_disp_state *s)
{
    a44_label(c);
    u32 saved=c->saves;
    save_cfg(c);
    s->gfx_error = c->saves==saved || !gfx_save(s);
}

IMG_FN static void gfx_text(cm_t *c, u32 slot, u32 h0, u32 h1, u32 en, u32 err)
{
    u16 hz[8];
    char e[12];
    u32 n = 0, m = 0;
    hz_put(hz, &n, h0);
    if (h1) hz_put(hz, &n, h1);
    en_w(e, &m, en);
    if (err) { hz_put(hz, &n, '!'); en_put(e, &m, '!'); }
    a44_set(c, hz, n, e, m, slot);
}

IMG_FN static void gfx_labels(cm_t *c, custom_disp_state *s)
{
    a44_label(c);   /* 271 entry, 275 strength, 282 NEF write of the active style; rewrites 272-274 */
    gfx_text(c, 272u, 0x5173u, 0x95EDu, 0x0066664Fu, 0u);                    /* 关闭 / Off */
    gfx_text(c, 273u, 0x5F00u, 0x542Fu, 0x00006E4Fu, s->gfx_error);          /* 开启 / On */
    u16 hz[8];
    char e[12];
    u32 n = 0, m = 0;
    hz_put(hz, &n, 'F'); hz_put(hz, &n, 'U'); hz_put(hz, &n, 'J'); hz_put(hz, &n, 'I');
    hz_put(hz, &n, '4'); hz_put(hz, &n, '0'); hz_put(hz, &n, '0');
    en_w(e, &m, 0x494A5546u); en_w(e, &m, 0x00303034u);
    a44_set(c, hz, n, e, m, 274u);
    n = 0; m = 0;
    hz_put(hz, &n, 'H'); hz_put(hz, &n, 'P'); hz_put(hz, &n, '5'); en_w(e, &m, 0x00355048u);
    a44_set(c, hz, n, e, m, GFX_HP5_SLOT);
    for (u32 i = 0; i < 3u; ++i) a44_kind(c, s->gfx_hdr[i]);
    if (c->hans) *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
}

IMG_FN static u32 gfx_open(u32 page)
{
    cm_t *c = cm_get();
    if (!c || !c->dg_buf) return 0u;
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!s || !s->gfx_hdr[page]) return 0u;
    gfx_labels(c, s);
    c->title_slot = page == 2u ? (A44_LOG(c)[A44_MODE] == 2u ? GFX_HP5_SLOT : 274u) : A44_ENTRY_SLOT;
    ((volatile u32 *)PAGE0)[10] = s->gfx_hdr[page];
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
    return 0u;
}

#define GFX_CB(name, body) \
    IMG_FN static u32 name(u32 a, u32 b, u32 d, u32 e) { \
        (void)a; (void)b; (void)d; (void)e; cm_t *c = cm_get(); \
        if (!c || !c->dg_buf || !c->custom_state) return 0u; \
        custom_disp_state *s = (custom_disp_state *)c->custom_state; (void)s; \
        body \
    }
GFX_CB(gfx_open_a, return gfx_open(0u);)
GFX_CB(gfx_open_b, return gfx_open(1u);)
GFX_CB(gfx_open_c, return gfx_open(2u);)
GFX_CB(gfx_off, gfx_activate(c, s, 0u); gfx_commit(c, s); return b51_film(0u, 0u, 0u, 0u);)
GFX_CB(gfx_on, gfx_activate(c, s, s->gfx_last == 2u ? 2u : 1u); gfx_commit(c, s); return gfx_open(1u);)
GFX_CB(gfx_fuji, gfx_activate(c, s, 1u); gfx_commit(c, s); return gfx_open(2u);)
GFX_CB(gfx_hp5, gfx_activate(c, s, 2u); gfx_commit(c, s); return gfx_open(2u);)
GFX_CB(gfx_level, return a44_level_entry(0u, 0u, 0u, 0u);)
GFX_CB(gfx_nef,
    u32 st = A44_LOG(c)[A44_MODE];
    if (st != 1u && st != 2u) return gfx_open(1u);
    s->gfx_nef[st] = (u8)!s->gfx_nef[st];
    A44_LOG(c)[A47_LIGHTROOM] = s->gfx_nef[st];
    gfx_commit(c, s);
    return gfx_open(2u);)
#undef GFX_CB

/* The stock strength page (a44_choose_level) stored A44_LEVEL and saved MENU.DAT: keep it for the style. */
IMG_FN static u32 gfx_level_done(cm_t *c)
{
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    u32 st = A44_LOG(c)[A44_MODE];
    if (!s) return 0u;
    if (st == 1u || st == 2u) {
        s->gfx_lvl[st] = (u8)a44_strength(A44_LOG(c)[A44_LEVEL]);
        s->gfx_error = !gfx_save(s);
    }
    return gfx_open(2u);
}
