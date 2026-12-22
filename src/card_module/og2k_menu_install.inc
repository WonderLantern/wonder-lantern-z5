/* O2: install the ninth frame-size row (module code; see og2k_menu.inc). Returns 1 or >= 50.
 * Every table is checked against the C1.50 values first; on any mismatch nothing is changed.
 * Publish order as the other row inserts: tables complete, then callbacks, rows, maps, count last. */
#include "og15_png.inc"
#include "og32_text.inc"

/* D12: at module start, before the first allocation of ours: last boot's box, then a new one */
static void ogbx_boot(ogm_t *m)
{
    u32 best = 0u, bb = 0u, a, i;
    for (a = OGBX_LO; a < OGBX_HI; a += 0x1000u) {
        const volatile u32 *p = (const volatile u32 *)a;
        if (p[0] == OGBX_MAGIC && p[1] == ~OGBX_MAGIC && p[2] >= bb && p[2] < 0x01000000u) { best = a; bb = p[2]; }
    }
    ogbx_t *prev = 0;
    if (best) {
        prev = (ogbx_t *)z5_alloc(sizeof(ogbx_t), 0);
        if (prev) for (i = 0; i < sizeof(ogbx_t) / 4u; i++) ((u32 *)prev)[i] = ((const volatile u32 *)best)[i];
    }
    u8 *raw = (u8 *)z5_alloc(sizeof(ogbx_t) + 0x1000u, 0);
    if (!raw) { m->bx_stat = 0xE0u; return; }
    ogbx_t *b = (ogbx_t *)(((u32)raw + 0xFFFu) & ~0xFFFu);
    for (i = 0; i < sizeof(ogbx_t) / 4u; i++) ((volatile u32 *)b)[i] = 0u;
    b->boot = bb + 1u; b->build = 0x0D39u; b->made_ms = *(volatile u32 *)CM_MS_CLOCK;
    b->prev_boot = bb; b->prev_addr = best; b->prev_seq = prev ? prev->seq : 0u;
    b->nmagic = ~OGBX_MAGIC; b->magic = OGBX_MAGIC;
    for (a = (u32)b & ~31u; a < (u32)b + sizeof(ogbx_t); a += 32u)
        __asm__ volatile ("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
    __asm__ volatile ("dsb sy" ::: "memory");
    m->bx = (u32)b; m->bx_prev = (u32)prev;
    m->bx_stat = (best ? 1u : 0u) | (((u32)b < OGBX_LO || (u32)b + sizeof(ogbx_t) > OGBX_HI) ? 0x100u : 0u);
}
/* D13: the option's row in the movie shooting menu (above frame size) and its two-row page */
#define OG13_MV_HDR   0xC18739E0u
#define OG13_MV_ROWS  0x1143B268u
#define OG13_MV_MAPS  0x1145C6D8u
#define OG13_MV_N     28u
#define OG13_MV_AT    4u
static u32 og13_rows(cm_t *c, ogm_t *m, u32 hdr_at)
{
    volatile u32 *h = (volatile u32 *)OG13_MV_HDR;
    const u32 *th = (const u32 *)TEMPLATE_HDR, *rows = (const u32 *)OG13_MV_ROWS, *maps = (const u32 *)OG13_MV_MAPS;
    if (hdr_at != OG13_MV_HDR || h[3] != OG13_MV_ROWS || h[4] != OG13_MV_MAPS || h[5] != (0x80000u | OG13_MV_N) ||
        rows[OG13_MV_AT * 7u + 6u] != OGM_MV_ROW || ((const u32 *)LAYOUTS_2ROW)[28] != 7u || !c->title) return 0u;
    u32 *nr = (u32 *)z5_alloc((OG13_MV_N + 1u) * ROW_SIZE, 0);
    u32 *nm = (u32 *)z5_alloc((OG13_MV_N + 1u) * 4u, 0);
    u32 *pr = (u32 *)z5_alloc(7u * ROW_SIZE, 0);
    u32 *pm = (u32 *)z5_alloc(7u * 4u, 0);
    u32 *ph = (u32 *)z5_alloc(7u * 4u, 0);
    if (!nr || !nm || !pr || !pm || !ph) return 0u;
    copy_words(nr, rows, OG13_MV_AT * 7u);
    copy_words(nr + (OG13_MV_AT + 1u) * 7u, rows + OG13_MV_AT * 7u, (OG13_MV_N - OG13_MV_AT) * 7u);
    copy_words(nm, maps, OG13_MV_AT);
    copy_words(nm + OG13_MV_AT + 1u, maps + OG13_MV_AT, OG13_MV_N - OG13_MV_AT);
    u32 *e = nr + OG13_MV_AT * 7u;
    copy_words(e, (const u32 *)SETUP_ROWS + (STOCK_ROWS - 1u) * ROW_WORDS, ROW_WORDS);
    e[0] = OG13_SLOT_ENTRY; e[4] = ENTRY_FLAGS | F_UTF16; e[6] = OG13_ID_ENTRY;
    nm[OG13_MV_AT] = build_map(maps[OG13_MV_AT], img_addr(c, og13_entry_ok), STAY);
    for (u32 k = 0; k < 7u; k++) {
        copy_words(pr + k * ROW_WORDS, (const u32 *)GRID_ROWS, ROW_WORDS);
        pr[k * ROW_WORDS] = k < 2u ? OG13_SLOT_ROW + k : k == 2u ? OG29_SLOT_ROW : k == 3u ? OG30_SLOT_ROW : 272u + k - 4u;
        pr[k * ROW_WORDS + 4u] = PLAIN_ROW | F_UTF16;
        pr[k * ROW_WORDS + 6u] = k < 2u ? OG13_ID_ROW + k : OG29_ID_ROW + k - 2u;
        pm[k] = build_map(((const u32 *)PHOTO_DISP)[PHOTO_STOCK - 1u], k == 6u ? img_addr(c, og31_ok_vport) : k == 5u ? img_addr(c, og31_ok_upcnt) : k == 4u ? img_addr(c, og31_ok_rborder) : k == 3u ? img_addr(c, og30_row_ok) : k == 2u ? img_addr(c, og29_row_ok) : k ? img_addr(c, og13_on_ok) : img_addr(c, og13_off_ok), STAY);
    }
    if (!nm[OG13_MV_AT] || !pm[0] || !pm[1] || !pm[2] || !pm[3] || !pm[4] || !pm[5] || !pm[6]) return 0u;
    ph[0] = th[0]; ph[1] = LAYOUTS_2ROW + 0x70u;     /* the stock seven-row layout */ ph[2] = c->title;
    ph[3] = (u32)pr; ph[4] = (u32)pm; ph[5] = (7u << 16) | 7u; ph[6] = th[6];
    m->sub_hdr = (u32)ph;
    og13_entry_label(m);
    __asm__ volatile("dmb sy" ::: "memory");
    h[3] = (u32)nr; h[4] = (u32)nm;
    __asm__ volatile("dmb sy" ::: "memory");
    h[5] = 0x80000u | (OG13_MV_N + 1u);
    return 1u;
}

static u32 og_menu_install(cm_t *c)
{
    volatile u32 *page = (volatile u32 *)OGM_PAGE;
    volatile u32 *hdr = (volatile u32 *)OGM_HDR;
    const u32 *rows = (const u32 *)OGM_ROWS;
    const u32 *maps = (const u32 *)OGM_MAPS;
    const u32 *cb = (const u32 *)OGM_CB;
    static const u32 ok[OGM_N] = { 0x104C4163u, 0x104C4179u, 0x104C418Fu, 0x104C41A5u,
                                   0x104C41BBu, 0x104C41CFu, 0x104C41E5u, 0x104C41FBu };
    static const u16 ids[OGM_N] = { 0x1A80u, 0x1A81u, 0x1A82u, 0x18FAu, 0x18FBu, 0x18FCu, 0x18FDu, 0x18FEu };
    static const char en[] = "1920x1280; 24p OpenGate";
    _Static_assert(sizeof(en)<=OGM_EN_N,"OpenGate label");
    u32 wrap[OGM_N];
    u32 k, i, n;
    if (page[0] != OGM_PAGE_W0 || page[4] != OGM_CB || page[10] != OGM_HDR) return 50u;
    if (hdr[3] != OGM_ROWS || hdr[4] != OGM_MAPS || hdr[5] != OGM_COUNT) return 51u;
    if (cb[0] != OGM_CB_INIT) return 52u;
    for (k = 0; k < OGM_N; k++)
        if (rows[k * 7u + 6u] != ids[k] || rows[k * 7u + 4u] != 0x1001u) return 53u;
    wrap[0] = img_addr(c, ogm_s0); wrap[1] = img_addr(c, ogm_s1); wrap[2] = img_addr(c, ogm_s2);
    wrap[3] = img_addr(c, ogm_s3); wrap[4] = img_addr(c, ogm_s4); wrap[5] = img_addr(c, ogm_s5);
    wrap[6] = img_addr(c, ogm_s6); wrap[7] = img_addr(c, ogm_s7);
    ogm_t *m = (ogm_t *)z5_alloc(sizeof(ogm_t), 0);
    if (!m) return 54u;
    zero_words((u32 *)m, sizeof(ogm_t) / 4u);
    ogbx_boot(m);                                   /* D12 */
    m->cus[2] = CUSTOM_DEFAULT_FLAGS;
    m->txt = (u32)z5_alloc(sizeof(og32_txt), 0);
    if (!m->txt) return 59u;
    for (k = 0; k < sizeof(og32_txt) / 2u; k++) ((u16 *)m->txt)[k] = ((const u16 *)og32_txt)[k];
    for (k = 0; k <= OGM_N; k++) {
        const u32 *src = (const u32 *)maps[k < OGM_N ? k : OGM_FHD24];
        u32 h = 0u;
        for (n = 0; n < MAP_MAX && src[n * 4u] != EV_END; n++)
            if (src[n * 4u] == OGM_EV_OK) h = src[n * 4u + 1u];
        if (n >= MAP_MAX || h != ok[k < OGM_N ? k : OGM_FHD24]) return 55u;
        u32 *out = (u32 *)z5_alloc((n + 1u) * 16u, 0);
        if (!out) return 56u;
        copy_words(out, src, (n + 1u) * 4u);
        u32 to = k < OGM_N ? wrap[k] : img_addr(c, ogm_pick);
        u32 hits = 0u;
        for (i = 0; i < n; i++)
            if (out[i * 4u + 1u] == h) { out[i * 4u + 1u] = to; hits++; }
        if (hits != 3u) return 57u;                   /* 0x24A, 0x24F, 0x270 */
        m->maps[k] = (u32)out;
        if (k < OGM_N) m->stock_ok[k] = h;
    }
    copy_words(m->rows, rows, OGM_N * 7u);
    copy_words(m->rows + OGM_N * 7u, rows + OGM_FHD24 * 7u, 7u);
    m->rows[OGM_N * 7u] = OGM_SLOT;
    m->rows[OGM_N * 7u + 6u] = OGM_ID;
    for (i = 0; i < sizeof(en); i++) m->en[i] = en[i];
    copy_words(m->cb, cb, 5u);
    m->stock_init = cb[0];
    m->cb[0] = img_addr(c, ogm_init);
    m->magic = OGM_MAGIC;
    {   /* O8: icon PNG on the heap; the spare image-table entry after LUT thumbnails and i-menu pictures */
        u8 *png = (u8 *)z5_alloc(sizeof(og15_png), 0);
        u32 *tab = (u32 *)z5_alloc(2u * OG15_N * OG15_PICS * 4u, 0);
        _Static_assert(sizeof(og15_len) / 2u == OG15_N * OG15_PICS, "D15 pictures");
        m->icon_idx = LUT_IMG_COUNT + LUT_SLOTS + IMENU_PICS;
        m->icon_glob = LUT_IMG_GLOBAL + 0x28u;
        if (png && tab) {
            u32 at = 0u;
            for (u32 j = 0; j < sizeof(og15_png); ++j) png[j] = og15_png[j];
            for (u32 j = 0; j < OG15_N * OG15_PICS; ++j) {
                tab[2u * j] = (u32)png + at; tab[2u * j + 1u] = og15_len[j];
                at += (og15_len[j] + 3u) & ~3u;
            }
            m->pics = (u32)tab;
        }
    }
    {   /* D15: the family's rows; the stock key maps of 1080p 50p, 30p, 25p, 24p */
        u32 *r = (u32 *)z5_alloc(OG15_N * ROW_SIZE, 0), *mp = (u32 *)z5_alloc(OG15_N * 4u, 0);
        if (!r || !mp) return 59u;
        for (k = 0; k < OG15_N; k++) {
            copy_words(r + k * 7u, rows + (OGM_N - OG15_N + k) * 7u, 7u);
            r[k * 7u] = og15_slot(k);
            r[k * 7u + 6u] = OGM_ID + k;
            mp[k] = maps[OGM_N - OG15_N + k];
        }
        m->own_rows = (u32)r; m->own_maps = (u32)mp;
    }
    {   /* O29: wrap video i-menu tile 1 direct dial callback (0xC186F6D8 -> 0x113B07E4 +0x14) */
        volatile u32 *dslot = (volatile u32 *)0xC186F6D8u;
        const u32 *dsrc = (const u32 *)0x113B07E4u;
        if (*dslot == 0x113B07E4u && dsrc[0] == 0x3Fu && dsrc[5] == 0x104144DDu) {
            copy_words(m->dial_desc, dsrc, 8u);
            m->dial_stock = dsrc[5];
            m->dial_desc[5] = img_addr(c, ogm_dial_cb);
            __asm__ volatile("dmb sy" ::: "memory");
            *dslot = (u32)m->dial_desc;
        }
    }
    {   /* O6: size-chain readout table */
        u32 *t = (u32 *)z5_alloc((8u + 512u * 16u) * 4u, 0);
        if (t) { zero_words(t, 8u + 512u * 16u); t[4] = 512u; t[0] = 0x5236474Fu; }
        m->og6 = t;
    }
    ogm_label(m);
    m->status = 1u;
    __asm__ volatile("dmb sy" ::: "memory");
    page[4] = (u32)m->cb;
    if (hdr[1] != OG13_LAYOUT8 || *(const u32 *)OG13_LAYOUT1 != OG15_N) return 58u;
    ogm_load(m);                                      /* D13: the choice at module start; the task retries */
    og13_page(m);                                     /* one family in the frame-size page */
    {   /* O9: movie menu page 0xF8, callback 4 (value pass) wrapped; checked against C1.50 first */
        volatile u32 *mv = (volatile u32 *)(0xC18324DCu + 0xF8u * 0x2Cu);
        const u32 *mcb = (const u32 *)0x10762F00u;
        u32 *ncb = (u32 *)z5_alloc(20u, 0);
        if (ncb && mv[0] == 0x00F80002u && mv[4] == 0x10762F00u && mcb[4] == 0x104C5C59u) {
            copy_words(ncb, mcb, 5u);
            m->mv_stock = mcb[4];
            ncb[4] = img_addr(c, ogm_mv_values);
            if (mcb[0] == 0x104C5C11u && *(const u16 *)0x104C5C10u == 0x4770u && og13_rows(c, m, mv[10]))
                ncb[0] = img_addr(c, og13_mv_init);
            __asm__ volatile("dmb sy" ::: "memory");
            mv[4] = (u32)ncb;
        }
    }
    return 1u;
}
