/* D32: our own tab in the left menu bar, below My Menu. The page is number 0x500, outside the stock table: firmware hook
 * 0x10448BAA asks for it (kind 94). The rows are the entries that used to hang on the setup, photo and movie menus. */
#define OG32_PAGE   0x500u
#define OG32_BAR    0xC18718B0u             /* tab bar page: flags, geometry, elements, controls, events, rows, extra */
#define OG32_IMG    0x1700u                 /* first of our six pictures; the firmware's icon set 8 and strip 7 hold these numbers */
#define OG32_MAXR   16u
#define OG32_SLOT_VIDEO 298u
#define OG32_SLOT_BOOT  299u                /* 265 belongs to the photo aspect row */
typedef struct {
    u32 page[11], hdr[7], cb[5], title[16];
    u32 n, rows, src[OG32_MAXR];            /* our rows; where each was copied from (its text kind is kept there) */
    u32 geo, ctl, ev;                       /* tab bar tables with eight tabs */
    u32 on, last, fix;                      /* tab bar changed; menu was left on our tab; reset our page's cursor */
    u32 su_n, ph_n;                         /* rows really present behind the setup and photo menus */
    u32 photo_hdr, video_hdr, aspect_hdr, own, anim;               /* D33: pages; the page shown last was one of ours; animation */
    u32 vis_rows, vis_maps, src_rows;       /* photo shooting menu: what is shown, and the full table it is copied from */
    u32 lang, ph_at;                        /* language the texts were written in, + 1; address of the photo menu's rows */
} og32_t;

IMG_FN static og32_t *og32_get(void)
{
    ogm_t *m = ogm_get();
    return m ? (og32_t *)m->tab : 0;
}

IMG_FN static u32 og32_on(void) { og32_t *t = og32_get(); return t && t->on; }
IMG_FN static u32 og32_boot_slot(void) { return og32_get() ? OG32_SLOT_BOOT : 265u; }
/* row counts for the language change, which checks and re-labels the original rows */
IMG_FN static u32 og32_count(u32 photo, u32 all)
{
    og32_t *t = og32_get();
    return !t || !t->on ? all : (all & 0xFFFF0000u) | (photo ? t->ph_n : t->su_n);
}

IMG_FN static u32 og33_photo_rows(u32 v) { og32_t *t = og32_get(); return t && t->on ? t->src_rows : v; }
IMG_FN static u32 og33_aspect_hdr(void) { og32_t *t = og32_get(); return t && t->on ? t->aspect_hdr : 0u; }
IMG_FN static void og33_root_labels(cm_t *c);
IMG_FN static void d7_photo_parent_locale(cm_t *c, u32 kind);
IMG_FN static void og32_labels(cm_t *c)
{
    og32_t *t = og32_get();
    u16 b[25];
    u32 n = 0u, k, kind = (CM_HANS || CM_RUSSIAN || CM_JAPANESE) ? F_UTF16 : F_ASCII;
    if (!t) return;
    t->lang = UI_LANG_RESOURCE + 1u;
    c->hans = CM_HANS;
    d7_photo_parent_locale(c, kind);                                /* photo aspect, timed Bulb, Live Photo, pixel shift */
    hub_labels(c);
    (void)b; (void)n;
    for (k = 0u; k < t->n; k++) {
        volatile u32 *r = (volatile u32 *)(t->rows + k * ROW_SIZE);
        if (t->src[k] - t->ph_at < 40u * ROW_SIZE) r[4] = *(volatile u32 *)(t->src[k] + 16u);
        else r[4] = ENTRY_FLAGS | kind;
    }
    for (k = 0u; t->vis_rows && k < 3u; k++)
        *(volatile u32 *)(t->vis_rows + (PHOTO_STOCK + k) * ROW_SIZE + 16u) = *(volatile u32 *)(t->src_rows + (PHOTO_STOCK + (k ? k + 1u : 0u)) * ROW_SIZE + 16u);
    og33_root_labels(c);
    if (c->title) ((volatile u32 *)c->title)[1] = kind == F_UTF16 ? 3u : 2u;       /* Live Photo, pixel shift and video pages leave it at UTF-16 */
}

/* callback 0 of our page: texts, title */
IMG_FN static u32 og32_init(u32 page, u32 a1, u32 a2, u32 a3)
{
    cm_t *c = cm_get();
    u32 result = FW(fn4, PAGE_CB_INIT)(page, a1, a2, a3), w;
    if (c) og33_root_labels(c);
    w = FW(find_fn, WIDGET_FIND)(TITLE_WIDGET, *(volatile u32 *)(page + 0x0Cu));
    if (w) { FW(widget_fn, WIDGET_SLOT)(w, TITLE_SLOT); FW(widget_fn, WIDGET_SHOW)(w, 1u); }
    return result;
}

IMG_FN static u32 og32_open(u32 a, u32 b, u32 d, u32 e)
{
    cm_t *c = cm_get();
    (void)a; (void)b; (void)d; (void)e;
    if (!c || !og32_on()) return 0u;
    ensure_hook(c);
    cfg_ready(c);
    if (!c->len) c->err = load_clip(c);
    c->reload = 0u;
    og32_labels(c);
    FW(page_fn, OPEN_PAGE)(2u, OG32_PAGE);
    return 0u;
}

IMG_FN static u32 og32_hook(u32 kind, u32 *r)
{
    og32_t *t = og32_get();
    if (kind == 94u) {                                              /* page lookup: r0 = kind, r1 = number */
        r[0] = 0u;
        if (!t) return 0u;
        if (t->lang != UI_LANG_RESOURCE + 1u) { cm_t *c = cm_get(); if (c) og32_labels(c); }      /* before the rows are built */
        else if (FW(u32 (*)(void), 0x10451F3Eu)() != (u32)t->page) { cm_t *c = cm_get(); if (c) og33_root_labels(c); }
        if (t->fix && --t->fix == 0u) *(volatile u32 *)((u32)t->page + 0x18u) &= 0xFFFF0000u, *(volatile u16 *)((u32)t->page + 0x16u) = 0u;
        r[0] = (u32)t->page;
    } else if (kind == 95u) {                                       /* menu closes: r1 = tab; the firmware stores 4 for 7 */
        if (t) t->last = r[1] == 7u;
    } else if (t && t->on && t->last) { r[0] = 7u; t->fix = 2u; }   /* menu opens: r0 = stored tab */
    return 0u;
}

/* The tab appears only while the camera is on the shooting page: the bar is built anew at every press of MENU. */
IMG_FN static void og32_apply(void)
{
    og32_t *t = og32_get();
    volatile u32 *bar = (volatile u32 *)OG32_BAR, *su = (volatile u32 *)SETUP_HDR, *ph = (volatile u32 *)PHOTO_HDR;
    if (!t || t->on || *(volatile u8 *)VUI_APP != 3u || bar[5] != 0x70007u) return;
    t->su_n = su[5] & 0xFFFFu; t->ph_n = ph[5] & 0xFFFFu;
    bar[1] = t->geo; bar[3] = t->ctl; bar[4] = t->ev;
    __asm__ volatile("dmb sy" ::: "memory");
    bar[5] = 0x80008u;
    t->on = 1u;
    su[5] = SETUP_COUNT;                                            /* our rows there are on our own pages now */
    ph[5] = PHOTO_COUNT;
    __asm__ volatile("dmb sy" ::: "memory");
    ph[3] = t->vis_rows; ph[4] = t->vis_maps;                       /* timed Bulb, Live Photo, pixel shift stay */
    __asm__ volatile("dmb sy" ::: "memory");
    ph[5] = PHOTO_COUNT + 3u;
}
