/* D33: our tab holds two entries, video extras and photo extras (og32_tab.inc keeps the tab itself). Timed Bulb, Live Photo and
 * pixel shift are back in the photo shooting menu, 16:9 / 3:2 is in the movie shooting menu. */
#define OG33_SLOT_VIDEO 262u                /* two rows of the timed Bulb page, which writes its texts whenever it opens */
#define OG33_SLOT_PHOTO 263u
#define OG33_SLOT_ANIM  261u

IMG_FN static void og33_text(u32 key, u32 slot)
{
    u16 b[25];
    u32 n = 0u;
    og32_say(ogm_get(), b, &n, key); og13_set(b, n, slot);
}

/* the texts of our own top page; also before the engine builds it */
IMG_FN static void og33_root_labels(cm_t *c)
{
    og32_t *t = og32_get();
    ogm_t *m = ogm_get();
    if (!t || !m) return;
    (void)c;
    og33_text(13u, TITLE_SLOT);                                     /* the project's name, the same in every language */
    og33_text(10u, OG33_SLOT_PHOTO); og33_text(0u, OG33_SLOT_VIDEO); og32_switch(m, 12u, !m->anim_off, OG33_SLOT_ANIM);
    t->title[1] = 3u;
    ((volatile u32 *)t->hdr[3])[3u * ROW_WORDS + 4u] = ((volatile u32 *)t->rows)[(t->n - 1u) * ROW_WORDS + 4u];      /* D39: its text kind follows the language */
}

IMG_FN static void og33_show(cm_t *c, u32 hdr, u32 key)
{
    og33_text(key, SLOT_TITLE_V);
    if (c->title) ((volatile u32 *)c->title)[1] = 3u;               /* our texts are UTF-16 in every language */
    c->title_slot = SLOT_TITLE_V;
    ((volatile u32 *)PAGE0)[10] = hdr;
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
}

IMG_FN static void og33_photo_open(cm_t *c)
{
    og32_t *t = og32_get();
    if (!t) return;
    og32_labels(c);
    og33_show(c, t->photo_hdr, 10u);
}
IMG_FN static u32 og33_photo_ok(u32 a, u32 b, u32 d, u32 e)
{
    cm_t *c = cm_get();
    (void)a; (void)b; (void)d; (void)e;
    if (c) { ensure_hook(c); cfg_ready(c); if (!c->len) c->err = load_clip(c); c->reload = 0u; og33_photo_open(c); }
    return 0u;
}

IMG_FN static u32 og33_video_ok(u32 a, u32 b, u32 d, u32 e)
{
    cm_t *c = cm_get();
    ogm_t *m = ogm_get();
    og32_t *t = og32_get();
    (void)a; (void)b; (void)d; (void)e;
    if (!c || !m || !t || !t->video_hdr || og31_rec()) return 0u;
    if (!(m->rsv0 & 1u)) ogm_load(m);
    og29_label(m); og30_label(m); og31_l_rborder(m); og31_l_upcnt(m); og31_l_vport(m);
    og33_text(11u, 275u);
    og33_show(c, t->video_hdr, 0u);
    return 0u;
}

IMG_FN static u32 og33_root_ok(u32 a, u32 b, u32 d, u32 e)          /* "back" to our top page */
{
    cm_t *c = cm_get();
    (void)a; (void)b; (void)d; (void)e;
    if (c) { og33_root_labels(c); FW(page_fn, OPEN_PAGE)(2u, OG32_PAGE); }
    return 0u;
}

IMG_FN static u32 og33_anim_ok(u32 a, u32 b, u32 d, u32 e)
{
    ogm_t *m = ogm_get();
    cm_t *c = cm_get();
    (void)a; (void)b; (void)d; (void)e;
    if (!m || !c || og31_rec()) return 0u;
    if (!(m->rsv0 & 1u)) ogm_load(m);
    m->anim_off = !m->anim_off;
    ogm_store(m, m->sel);
    return og33_root_ok(0u, 0u, 0u, 0u);
}

/* one set of custom DISP pages for both modes; og33_mem()[1] says which one is being edited */
IMG_FN static u32 og33_disp(u32 video)
{
    u32 *p = og33_mem();
    if (p) p[1] = video;
    return custom_entry_ok(0u, 0u, 0u, 0u);                         /* the title: see custom_entry_ok */
}
IMG_FN static u32 og33_disp_photo(u32 a, u32 b, u32 d, u32 e) { (void)a; (void)b; (void)d; (void)e; return og33_disp(0u); }
IMG_FN static u32 og33_disp_video(u32 a, u32 b, u32 d, u32 e) { (void)a; (void)b; (void)d; (void)e; return og33_disp(1u); }
IMG_FN static u32 og33_disp_back(u32 a, u32 b, u32 d, u32 e)
{
    cm_t *c = cm_get();
    u32 *p = og33_mem();
    (void)a; (void)b; (void)d; (void)e;
    if (p && p[1]) return og33_video_ok(0u, 0u, 0u, 0u);
    if (c) hub_open(c);
    return 0u;
}

/* In the menus, with every draw: a new language, and the movie menu's row whose text slot the timed Bulb page also uses. */
IMG_FN static void og33_menu_watch(cm_t *c)
{
    og32_t *t = og32_get();
    ogm_t *m = ogm_get();
    u32 own;
    if (!t || !t->on || !m || *(volatile u8 *)VUI_APP != 1u) return;
    own = FW(u32 (*)(void), 0x10451F3Eu)() == PAGE0;
    if (own) { t->own = 1u; return; }
    if (t->lang != UI_LANG_RESOURCE + 1u) { og32_labels(c); t->own = 1u; }
    if (t->own) { t->own = 0u; og13_entry_label(m); og33_root_labels(c); }
}

IMG_FN static void og33_disp_title(void) { if (og33_edit()) og33_text(11u, SLOT_TITLE_V); }
