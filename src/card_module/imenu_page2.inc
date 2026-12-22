#ifdef IMENU_EXT
#define IMENU_CFG_V2 1u
#else
#define IMENU_CFG_V2 0u
#endif
/* Photo i-menu page 2. Stock project keys are never written by this module. */
#define IMENU_FIRST 40u
#ifdef IMENU_B101
#define IMENU_LAST 57u
#else
#define IMENU_LAST 55u
#endif
#define IMENU_LIST_ROWS 37u
#define IMENU_ROW_WORDS 60u
#define IMENU_LIST_HEADER 0xC1871FB8u
#define IMENU_STOCK_EVENTS 0x113F3814u
#define IMENU_STOCK_ROWS 0x113D4774u
#define IMENU_F1_CELL 0xC182DDD8u
#define IMENU_DIAG_OFF 0x1A850u
#define IMENU_MAGIC 0x4D49355Au

typedef struct {
    u32 magic, version;
    u16 codes[12];
    u32 check;
} imenu_record;

IMG_FN static u32 imenu_checksum(const imenu_record *record)
{
    u32 hash = record->magic ^ record->version;
    for (u32 i = 0; i < 12u; ++i) hash = (hash ^ record->codes[i]) * 16777619u;
    return hash;
}

IMG_FN static u32 imenu_valid_code(u32 code)
{
    const u32 *table = (const u32 *)0x10753828u;
    for (u32 i = 0; i < 37u; ++i)
        if (table[3u * i] == code) return 1u;
    return 0u;
}

IMG_FN static u32 imenu_read_at(cm_t *c, imenu_record *record, const char *path)
{
    u32 file[16], length = 0, result = 0;
    (void)c;
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, path);
    if ((u32)FW(open_fn, FW_OPEN)(file, 0u, 0u) != FS_OPEN_OK) return 0u;
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 && length == sizeof(*record))
        result = FW(readat_fn, FW_READAT)(file, record, 0u, length) == 1;
    FW(close_fn, FW_CLOSE)(file);
    if (!result || record->magic != IMENU_MAGIC || (record->version != 1u && (!IMENU_CFG_V2 || record->version != 2u)) ||
        record->check != imenu_checksum(record)) return 0u;
    for (u32 i = 0; i < 12u; ++i)
        if (!imenu_valid_code(record->codes[i]) &&
            !(IMENU_CFG_V2 && record->version == 2u && record->codes[i] >= 0x50u && record->codes[i] <= 0x4Fu + IMENU_EXT_N))
            return 0u;
    return 1u;
}


/* C116 (audit R05): A:\SHUTTER\Z5IMENU.BAK holds the same record. It is written first and the primary only after a
 * full backup write, so a short write always leaves one good copy; reads fall back to the backup. Older modules only
 * read the primary. */
IMG_FN static void imenu_bak_path(const custom_disp_state *s, char *out)
{
    u32 n = 0u;
    while (n < 23u && s->imenu_path[n]) { out[n] = s->imenu_path[n]; n++; }
    out[n] = 0;
    if (n >= 4u && out[n - 4u] == '.') { out[n - 3u] = 'B'; out[n - 2u] = 'A'; out[n - 1u] = 'K'; }
    else out[0] = 0;
}

IMG_FN static u32 imenu_read(cm_t *c, imenu_record *record)
{
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    char bak[24];
    if (!s) return 0u;
    if (imenu_read_at(c, record, s->imenu_path)) return 1u;
    imenu_bak_path(s, bak);
    return bak[0] && imenu_read_at(c, record, bak);
}

IMG_FN static u32 imenu_write_at(const char *path, imenu_record *record, u32 may_overwrite)
{
    u32 file[16], length = 0, position = ~0u, written = 0;
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, path);
    if ((u32)FW(open_fn, FW_OPEN)(file, FS_WRITE_EXISTING, 0u) != FS_OPEN_OK) {
        zero_words(file, 16u);
        FW(bind_fn, FW_BIND)(file, path);
        if ((u32)FW(open_fn, FW_OPEN)(file, B51_OPEN_NEW, 0u) != FS_OPEN_OK) return 0u;
    }
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 && length <= sizeof(*record) && (!length || may_overwrite) &&
        FW(seek_fn, FW_SEEK)(file[2], 0u, 0u, &position) == 1 && !position)
        FW(write_fn, FW_WRITE)(file[2], record, sizeof(*record), &written);
    FW(close_fn, FW_CLOSE)(file);
    return written == sizeof(*record);
}

IMG_FN static void imenu_adopt(custom_disp_state *s, const imenu_record *r)
{
    for (u32 i = 0; i < 12u; ++i) s->imenu_codes[i] = r->codes[i];
    s->imenu_cfg_read = 1u;
}

IMG_FN static u32 imenu_save(cm_t *c, u32 cell, u32 code)
{
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    imenu_record record, readback;
    if (s->imenu_cfg_read != 1u && imenu_read(c, &readback)) imenu_adopt(s, &readback);   /* C116: card first */
    record.magic = IMENU_MAGIC;
    record.version = IMENU_CFG_V2 ? 2u : 1u;
    for (u32 i = 0; i < 12u; ++i) record.codes[i] = s->imenu_codes[i];
    record.codes[cell] = (u16)code;
    record.check = imenu_checksum(&record);
    char bak[24];
    u32 ok;
    imenu_bak_path(s, bak);
    if (bak[0] && !imenu_write_at(bak, &record, s->imenu_cfg_read==1u)) return 0u;   /* C116: nothing changed yet */
    ok = imenu_write_at(s->imenu_path, &record, s->imenu_cfg_read==1u) &&
         imenu_read(c, &readback) && readback.check == record.check;
    for (u32 i = 0; ok && i < 12u; ++i)
        if (readback.codes[i] != record.codes[i]) ok = 0u;
    if (!ok) {   /* C116: RAM follows what the card now holds; if unreadable, re-read before the next save */
        if (imenu_read(c, &readback)) imenu_adopt(s, &readback);
        else s->imenu_cfg_read = 3u;
        return 0u;
    }
    s->imenu_cfg_read=1u; s->imenu_codes[cell] = (u16)code;
    return 1u;
}

IMG_FN static void imenu_diag(cm_t *c, u32 kind, u32 cell)
{
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    if (!c->dg_buf) return;
    volatile u32 *out = (volatile u32 *)(c->dg_buf + IMENU_DIAG_OFF);
    out[0] = IMENU_MAGIC;
    out[1] = s->imenu_flips;
    out[2] = kind;
    out[3] = cell;
    out[4] = s->imenu_cfg_read;
    out[5] = s->imenu_cfg_write;
    out[6] = s->imenu_page;
    out[7] = s->imenu_f1_page;
}

IMG_FN static void imenu_load(cm_t *c)
{
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    imenu_record record;
    if (s->imenu_cfg_read==1u) return;
    s->imenu_cfg_read = imenu_read(c, &record) ? 1u : 2u;
    if (s->imenu_cfg_read == 1u)
        for (u32 i = 0; i < 12u; ++i) s->imenu_codes[i] = record.codes[i];
#ifdef IMENU_EXT
    if (s->imenu_cfg_read == 1u && record.version == 1u) {   /* B103: the four cells go to 8-11 once */
        for (u32 i = 0; i < 4u; ++i) s->imenu_codes[8u + i] = (u16)(0x50u + i);
        imenu_save(c, 8u, 0x50u);
    }
#endif
    imenu_diag(c, 0u, 0u);
}

IMG_FN static u32 imenu_choose(u32 code)
{
    cm_t *c = cm_get();
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    const u32 cell = *(const volatile u16 *)IMENU_F1_CELL;
    if (!s || !s->imenu_f1_page || cell >= 12u ||
        (!imenu_valid_code(code) && !(IMENU_CFG_V2 && code >= 0x50u && code <= 0x4Fu + IMENU_EXT_N))) return 0u;
    if (s->imenu_cfg_read!=1u) imenu_load(c);
    s->imenu_cfg_write = imenu_save(c, cell, code) ? 1u : 2u;
    imenu_diag(c, 56u, cell);
    return s->imenu_cfg_write == 1u;
}

#include "imenu_choices.inc"
#ifdef IMENU_EXT
#include "imenu_ext.inc"
#endif

IMG_FN static u32 imenu_edge(u32 page, u32 up, u32 cell)
{
    return cell < 12u && (up ? (page && cell < 6u) : (!page && cell >= 6u));
}

#ifdef IMENU_B101
IMG_FN static u32 imenu_grid_flip(cm_t *c, custom_disp_state *s, u32 kind, u32 next)
{
    imenu_load(c);
    if (((int (*)(u32,u32))(0x104560A4u | 1u))(0x3B0Au, next) != 1) return 0u;
    s->imenu_page ^= 1u;
    s->imenu_flips++;
    imenu_diag(c, kind, next);
    ((void (*)(u32))(0x103CC242u | 1u))(0u);
    return 1u;
}
#endif

#ifdef IMENU_EXT
/* D13: before the f1 title (41) or the list mark (43) is looked up. r[5] is the page for kind 41 (stock
 * 0x1047D1BE); the stock then looks widget 0x811 up in page +0xC and stores the value with the widget's own kind. */
IMG_FN static void imenu_f1_read(custom_disp_state *s, u32 kind, const u32 *r)
{
    const u32 key = r[14];
    u32 ext = 0u;
    if (key < 0x1135u || key > 0x1140u || !s->imenu_ext_f1) return;
    if (s->imenu_f1_page && imenu_is_ext(s->imenu_codes[key - 0x1135u])) ext = 1u;
    if (s->imenu_f1_page && (ext || kind == 43u)) s->imenu_ext_f1_titled = 0u;   /* slots are shared: write again */
    if (kind != 41u || r[5] < RAM_LO || r[5] >= RAM_HI || (r[5] & 3u)) return;
    const u32 cont = *(const volatile u32 *)(r[5] + 0xCu);
    if (cont < RAM_LO || cont >= RAM_HI) return;
    volatile u32 *w = ((volatile u32 *(*)(u32, u32))(0x10446EB8u | 1u))(0x811u, cont);
    if ((u32)w < RAM_LO || (u32)w >= RAM_HI) return;
    if (ext && w[3] == 1u) w[3] = IMENU_TITLE_SLOT_KIND;
    else if (!ext && w[3] == IMENU_TITLE_SLOT_KIND) w[3] = 1u;
}
#endif

IMG_FN static u32 imenu_vui(cm_t *c, u32 kind, u32 *r)
{
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    if (!s || !s->imenu_path[0]) return kind;
#ifdef IMENU_EXT
    { u32 ext = imenu_ext_vui(c, s, kind, r); if (ext != IMENU_EXT_PASS) return ext; }
#endif
#ifdef IMENU_B101
    if (kind == 56u || kind == 57u) {
        u32 pending = s->imenu_pending;
        u32 key = kind == 56u ? 3u : 2u;
        s->imenu_pending = 0u;
        if ((pending >> 16) == key && imenu_main_grid() && r[14] == ((pending >> 12) & 15u) &&
            ((u32 (*)(void))(0x10410D5Eu | 1u))() == r[14] &&
            ((pending >> 9) & 1u) != s->imenu_page)
            imenu_grid_flip(c,s,kind,pending & 15u);
        return kind;
    }
#endif
#ifdef IMENU_EXT
    if (kind == 41u || kind == 43u) imenu_f1_read(s, kind, r);
#endif
    if (kind >= 40u && kind <= 43u) {
        const u32 key = r[14];
        if (key >= 0x1135u && key <= 0x1140u &&
            (kind == 40u ? s->imenu_page : s->imenu_f1_page))
        {
            u32 code=s->imenu_codes[key-0x1135u];
            /* D13: only the cell builder needs a carrier; f1 (41-43) shows our entry at once */
            if (imenu_is_ext(code) && (!s->imenu_ext_lists || !s->imenu_ext_f1 ||
                (kind == 40u && !s->imenu_ext_carrier[code-IMENU_EXT_FIRST]))) return kind;
            return 0x80000000u|code;
        }
    } else if (kind == 45u || kind == 46u) {
        const volatile u8 *state = (const volatile u8 *)0xC18287A4u;
        const u32 cell = r[14];
        if (*(const volatile u8 *)VUI_APP != 3u || *(const volatile u8 *)VUI_UI != 3u ||
            state[0] || state[1] || !imenu_edge(s->imenu_page, kind == 45u, cell) ||
            ((u32 (*)(void))(0x10410D5Eu | 1u))() != cell) return kind;
        const u32 ori = c->vui_lk ? (c->vui_lk & 255u) : FW(read_fn, VUI_ORI_GET)(0u);
        if (ori == 1u || ori == 2u) return kind;
#ifdef IMENU_B101
        imenu_grid_flip(c,s,kind,kind == 45u ? cell + 6u : cell - 6u);
#else
        imenu_load(c);
        const u32 next = kind == 45u ? cell + 6u : cell - 6u;
        if (((int (*)(u32,u32))(0x104560A4u | 1u))(0x3B0Au, next) != 1) return kind;
        s->imenu_page ^= 1u;
        s->imenu_flips++;
        imenu_diag(c, kind, next);
        ((void (*)(u32))(0x103CC242u | 1u))(0u);
#endif
    } else if (kind == 47u || kind == 48u) {
        volatile u32 *header = (volatile u32 *)IMENU_LIST_HEADER;
        u32 cell = *(const volatile u16 *)IMENU_F1_CELL;
        if (!s->imenu_events || !imenu_edge(s->imenu_f1_page, kind == 47u, cell) ||
            (header[4] != IMENU_STOCK_EVENTS && header[4] != s->imenu_events)) return kind;
        u32 page = ((u32 (*)(void))(0x10451F3Eu | 1u))();
        if (page < RAM_LO || page >= RAM_HI ||
            *(const volatile u16 *)(page + 2u) != 0x185u) return kind;
        imenu_load(c);
        s->imenu_f1_page ^= 1u;
        header[4] = s->imenu_f1_page ? s->imenu_events : IMENU_STOCK_EVENTS;
#ifdef IMENU_EXT
        if (s->imenu_ext_f1_rows) {
            if (s->imenu_f1_page) imenu_ext_f1_labels(c, s);
            header[3] = s->imenu_f1_page ? s->imenu_ext_f1_rows : 0x113C1788u;
            header[5] = s->imenu_f1_page ? 0x00070025u + IMENU_EXT_N : 0x00070025u;
        }
#endif
        __asm__ volatile ("dmb ish" ::: "memory");
        ((void (*)(u32))(0x1047D3F8u | 1u))(page);
        ((void (*)(u32, int, u32))(0x1047D236u | 1u))(IMENU_F1_CELL, kind == 47u ? 6 : -6, 0u);
        s->imenu_flips++;
        imenu_diag(c, kind, *(const volatile u16 *)IMENU_F1_CELL);
        return 1u;
    }
    return kind;
}
