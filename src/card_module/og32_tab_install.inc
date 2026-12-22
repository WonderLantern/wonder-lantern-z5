/* D32: build our tab (og32_tab.inc). Without the matching firmware nothing changes and the old entries stay. */
#include "og33_png.inc"
#include "og33_font.inc"
static void b51_set_back(u32 hdr, u32 back);
#ifdef BOOT_ANIM_MENU
#define OG32_SETUP_EXTRA 4u
#else
#define OG32_SETUP_EXTRA 3u
#endif

static u32 og32_fw(void)
{
    return *(const u16 *)0x107544C6u == OG32_PAGE && *(const u32 *)0x1073D9B0u == OG32_IMG + 5u &&
           *(const u32 *)0x1073DA78u == OG32_IMG && *(const u32 *)0x10448BAAu != 0x46022807u;
}

static u32 og32_ok_fn(u32 map)
{
    for (u32 i = 0; i < MAP_MAX && ((const u32 *)map)[i * 4u] != EV_END; i++)
        if (((const u32 *)map)[i * 4u] == 0x24Fu) return ((const u32 *)map)[i * 4u + 1u];
    return 0u;
}

static u32 og32_add(og32_t *t, u32 row, u32 map, u32 slot)
{
    u32 *r = (u32 *)(t->rows + t->n * ROW_SIZE), *maps = (u32 *)t->hdr[4], fn = map ? og32_ok_fn(map) : 0u;
    if (!row || !fn || t->n >= OG32_MAXR) return 0u;
    copy_words(r, (const u32 *)row, ROW_WORDS);
    if (slot) r[0] = slot;
    maps[t->n] = build_map(((const u32 *)SETUP_DISP)[STOCK_ROWS - 1u], fn, STAY);
    if (!maps[t->n]) return 0u;
    t->src[t->n++] = row;
    return 1u;
}

/* a page of n rows on a stock layout; back = 0: the stock way back */
static u32 og33_page(cm_t *c, u32 rows, u32 maps, u32 n, u32 back)
{
    const u32 *th = (const u32 *)TEMPLATE_HDR, *layout = 0;
    u32 *h = (u32 *)z5_alloc(7u * 4u, 0), *mine = (u32 *)z5_alloc(n * 4u, 0), i, k;
    if (n == 2u) layout = (const u32 *)LAYOUTS_2ROW;
    else for (i = 0u; i < 8u; i++) if (((const u32 *)(th[1] + i * 0x10u))[0] == n) layout = (const u32 *)(th[1] + i * 0x10u);      /* the last one: evenly spaced */
    if (!h || !mine || !layout || layout[0] != n) return 0u;
    for (i = 0u; i < n; i++) {                                      /* maps of its own, for its own way back */
        const u32 *s = (const u32 *)((const u32 *)maps)[i];
        for (k = 0u; k < MAP_MAX && s[k * 4u] != EV_END; k++) { }
        u32 *d = k < MAP_MAX ? (u32 *)z5_alloc((k + 1u) * 16u, 0) : 0;
        if (!d) return 0u;
        copy_words(d, s, (k + 1u) * 4u);
        mine[i] = (u32)d;
    }
    h[0] = th[0]; h[1] = (u32)layout; h[2] = c->title; h[3] = rows; h[4] = (u32)mine; h[5] = (n << 16) | n; h[6] = th[6];
    if (back) b51_set_back((u32)h, back);
    return (u32)h;
}

/* 1 installed, 0 old firmware, others: refused, nothing changed */
static u32 og32_install(cm_t *c)
{
    ogm_t *m = ogm_get();
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    const u32 *th = (const u32 *)TEMPLATE_HDR, *bar = (const u32 *)OG32_BAR, *layout = 0, *g;
    const volatile u32 *su = (const volatile u32 *)SETUP_HDR, *ph = (const volatile u32 *)PHOTO_HDR, *mv = (const volatile u32 *)0xC18739E0u;
    u32 i, k, n;
    if (!og32_fw()) return 0u;
    if (!m || !c->hub_hdr || !s || !s->lut_imgtab || c->install != 1u) return 80u;
    if (bar[1] != 0x11547688u || bar[3] != 0x113B4358u || bar[4] != 0x113B9A58u || bar[5] != 0x70007u) return 81u;
    if ((su[5] & 0xFFFFu) != STOCK_ROWS + OG32_SETUP_EXTRA || (ph[5] & 0xFFFFu) != PHOTO_STOCK + 4u || mv[5] != (0x80000u | 29u)) return 82u;
    og32_t *t = (og32_t *)z5_alloc(sizeof(og32_t), 0);
    if (!t) return 83u;
    zero_words((u32 *)t, sizeof(og32_t) / 4u);
    t->rows = (u32)z5_alloc(OG32_MAXR * ROW_SIZE, 0);
    t->hdr[4] = (u32)z5_alloc(OG32_MAXR * 4u, 0);
    if (!t->rows || !t->hdr[4]) return 83u;
    /* rows: video, photo aspect, timed Bulb, Live Photo, pixel shift, image effects, portrait, display, custom DISP,
     * shutter sound, burst, start-up animation, test record */
    const u32 hub = c->hub_hdr;
    const u32 *hr = (const u32 *)hub;
    (void)mv;
    i = PHOTO_STOCK + 1u; n = og32_add(t, ph[3] + i * ROW_SIZE, ((const u32 *)ph[4])[i], 0u);
    for (k = 0u; k < 5u; k++) {
        i = k == 0u ? 3u : k == 1u ? 1u : k == 2u ? 2u : k == 3u ? 4u : 0u;
        n += og32_add(t, hr[3] + i * ROW_SIZE, ((const u32 *)hr[4])[i], 0u);
        if (k == 3u) ((u32 *)t->hdr[4])[t->n - 1u] = build_map(((const u32 *)SETUP_DISP)[STOCK_ROWS - 1u], img_addr(c, og33_disp_photo), STAY);
    }
    n += og32_add(t, su[3] + (STOCK_ROWS + 1u) * ROW_SIZE, ((const u32 *)su[4])[STOCK_ROWS + 1u], 0u);
#ifdef BOOT_ANIM_MENU
    n += og32_add(t, su[3] + (STOCK_ROWS + 3u) * ROW_SIZE, ((const u32 *)su[4])[STOCK_ROWS + 3u], OG32_SLOT_BOOT);
#endif
    n += og32_add(t, su[3] + (STOCK_ROWS + 2u) * ROW_SIZE, ((const u32 *)su[4])[STOCK_ROWS + 2u], 0u);
    if (n != 5u + OG32_SETUP_EXTRA) return 84u;
    layout = (const u32 *)su[1];                                    /* the setup menu's own eight-row layout */
    if ((u32)layout != 0x11547708u || layout[0] != 8u || su[2] != 0x11494758u) return 85u;
    copy_words(t->title, (const u32 *)th[2], EL_WORDS);             /* the title, no "back" sign: this is a top-level page */
    copy_words(t->title + 2, (const u32 *)su[2] + 2, 4u);           /* centred as the setup menu's */
    copy_words(t->title + EL_WORDS, (const u32 *)th[2] + 2u * EL_WORDS, EL_WORDS);
    t->hdr[0] = th[0]; t->hdr[1] = (u32)layout; t->hdr[2] = (u32)t->title;
    t->photo_hdr = og33_page(c, t->rows, t->hdr[4], t->n - 1u, img_addr(c, og33_root_ok));
    {   /* the top page: three rows and "save test record", the last one of the list above */
        u32 *rr = (u32 *)z5_alloc(4u * ROW_SIZE, 0), *rm = (u32 *)z5_alloc(4u * 4u, 0);
        if (!rr || !rm) return 83u;
        for (k = 0u; k < 3u; k++) {
            copy_words(rr + k * ROW_WORDS, (const u32 *)SETUP_ROWS + (STOCK_ROWS - 1u) * ROW_WORDS, ROW_WORDS);
            rr[k * ROW_WORDS] = k == 0u ? OG33_SLOT_PHOTO : k == 1u ? OG33_SLOT_VIDEO : OG33_SLOT_ANIM;
            rr[k * ROW_WORDS + 4u] = ENTRY_FLAGS | F_UTF16;
            rr[k * ROW_WORDS + 6u] = 0x2E70u + k;
            rm[k] = build_map(((const u32 *)SETUP_DISP)[STOCK_ROWS - 1u], k == 0u ? img_addr(c, og33_photo_ok) : k == 1u ? img_addr(c, og33_video_ok) : img_addr(c, og33_anim_ok), STAY);
            if (!rm[k]) return 83u;
        }
        copy_words(rr + 3u * ROW_WORDS, (const u32 *)(t->rows + (t->n - 1u) * ROW_SIZE), ROW_WORDS); rm[3] = ((const u32 *)t->hdr[4])[t->n - 1u];
        t->hdr[3] = (u32)rr; t->hdr[4] = (u32)rm;
    }
    t->hdr[5] = (8u << 16) | 4u; t->hdr[6] = ((const u32 *)SETUP_HDR)[6];
    {   /* video extras: the five switches of the old page and custom DISP; video aspect: 16:9 and 3:2 */
        const u32 *vh = (const u32 *)m->sub_hdr, first = ((const u32 *)((const u32 *)TEMPLATE_HDR)[4])[0];
        u32 *vr = (u32 *)z5_alloc(6u * ROW_SIZE, 0), *vm = (u32 *)z5_alloc(6u * 4u, 0);
        if (!vr || !vm || !vh || (vh[5] & 0xFFFFu) != 7u) return 83u;
        copy_words(vr, (const u32 *)vh[3] + 2u * ROW_WORDS, 5u * ROW_WORDS); copy_words(vm, (const u32 *)vh[4] + 2u, 5u);
        copy_words(vr + 5u * ROW_WORDS, vr, ROW_WORDS);
        vr[5u * ROW_WORDS] = 275u; vr[5u * ROW_WORDS + 6u] = 0x2F9Fu;
        vm[5] = build_map(((const u32 *)PHOTO_DISP)[PHOTO_STOCK - 1u], img_addr(c, og33_disp_video), STAY);
        (void)first;
        t->video_hdr = og33_page(c, (u32)vr, (u32)vm, 6u, img_addr(c, og33_root_ok));
        t->aspect_hdr = og33_page(c, vh[3], vh[4], 2u, 0u);
    }
    {   /* photo shooting menu without the photo aspect row */
        u32 *pr = (u32 *)z5_alloc((PHOTO_STOCK + 3u) * ROW_SIZE, 0), *pm = (u32 *)z5_alloc((PHOTO_STOCK + 3u) * 4u, 0);
        if (!pr || !pm) return 83u;
        copy_words(pr, (const u32 *)ph[3], (PHOTO_STOCK + 1u) * ROW_WORDS); copy_words(pr + (PHOTO_STOCK + 1u) * ROW_WORDS, (const u32 *)ph[3] + (PHOTO_STOCK + 2u) * ROW_WORDS, 2u * ROW_WORDS);
        copy_words(pm, (const u32 *)ph[4], PHOTO_STOCK + 1u); copy_words(pm + PHOTO_STOCK + 1u, (const u32 *)ph[4] + PHOTO_STOCK + 2u, 2u);
        t->vis_rows = (u32)pr; t->vis_maps = (u32)pm; t->src_rows = ph[3];
    }
    t->anim = (u32)z5_alloc(sizeof(og33_anim), 0);
    if (t->anim) {
        zero_words((u32 *)t->anim, sizeof(og33_anim) / 4u);
        for (k = 0u; k < 300u; k++) ((og33_anim *)t->anim)->font[k] = og33_font[k];
    }
    if (!t->photo_hdr || !t->video_hdr || !t->aspect_hdr || !t->hdr[4]) return 83u;
    copy_words(t->cb, (const u32 *)PAGE_CB, PAGE_CB_WORDS);
    t->cb[0] = img_addr(c, og32_init);
    t->page[0] = (OG32_PAGE << 16) | 2u; t->page[1] = PAGE_PARENT; t->page[4] = (u32)t->cb; t->page[10] = (u32)t->hdr;
    /* tab bar: eight 64 x 52 boxes, above the help sign at y 420 */
    g = (const u32 *)bar[1];
    u32 *geo = (u32 *)z5_alloc(4u * 4u + 3u * 64u, 0), *ctl = (u32 *)z5_alloc(8u * 28u, 0), *ev = (u32 *)z5_alloc(8u * 4u, 0);
    const u32 *src = (const u32 *)((const u32 *)bar[4])[4];
    for (n = 0u; n < 200u && src[n * 4u] != EV_END; n++) { }
    u32 *map = n < 200u ? (u32 *)z5_alloc((n + 1u) * 16u, 0) : 0;
    if (!geo || !ctl || !ev || !map || g[0] != 7u) return 86u;
    geo[0] = 8u; geo[1] = (u32)(geo + 4); geo[2] = (u32)(geo + 20); geo[3] = (u32)(geo + 36);
    for (i = 0u; i < 8u; i++) {
        geo[4u + 2u * i] = geo[36u + 2u * i] = (i * 52u) << 16;
        geo[5u + 2u * i] = geo[37u + 2u * i] = ((i + 1u) * 52u) << 16 | 64u;
        geo[20u + 2u * i] = geo[21u + 2u * i] = 0xFFFFFFFFu;
    }
    copy_words(ctl, (const u32 *)bar[3], 7u * 7u);
    copy_words(ctl + 49, ctl + 28, 7u);
    ctl[50] = ctl[51] = 0xFFFFu; ctl[54] = 8u; ctl[55] = 0x1496u;   /* icon set 8 */
    copy_words(ev, (const u32 *)bar[4], 7u);
    copy_words(map, src, (n + 1u) * 4u);
    for (i = k = 0u; i < n; i++)
        if (map[i * 4u + 3u] == 0x1CBu) { map[i * 4u + 1u] = img_addr(c, og32_open); map[i * 4u + 2u] = 0u; map[i * 4u + 3u] = STAY; k++; }
    if (k != 4u) return 87u;
    ev[7] = (u32)map;
    t->geo = (u32)geo; t->ctl = (u32)ctl; t->ev = (u32)ev;
    u8 *png = (u8 *)z5_alloc(sizeof(og32_png), 0);
    if (!png) return 88u;
    for (i = 0u; i < sizeof(og32_png); i++) png[i] = og32_png[i];
    for (i = k = 0u; i < 6u; i++) {
        volatile u32 *e = (volatile u32 *)s->lut_imgtab + (OG32_IMG + i) * 5u;
        e[1] = og32_len[i]; e[4] = (u32)png + k;
        k += (og32_len[i] + 3u) & ~3u;
    }
    __asm__ volatile ("dsb sy" ::: "memory");
    {   /* "back" from the first-level pages writes our texts before the page is drawn again; several of them use text slot 298 */
        const u32 home = img_addr(c, b51_back_root);
        b51_set_back(BTP(c)->a43_hdr, home);
        b51_set_back(c->custom_hdr, img_addr(c, og33_disp_back)); b51_set_back(c->burst_hdr, home); b51_set_back(c->own_hdr, home);
    }
    t->ph_at = ph[3];
    m->tab = (u32)t;
    og32_labels(c);
    og32_apply();
    return 1u;
}
