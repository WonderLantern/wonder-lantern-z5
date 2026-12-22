/* B109 soft focus (-DSOFT_FOCUS; user 2026-12-06 "开始这个项目吧" after the nextz5-fw port review). White mist
 * (blend with a blurred luma) and black mist (glow of the highlights only), weak / medium / strong. Luma only.
 * Math: soft_core.h (soft_model.py, bit for bit). Runs inside lut_site (research/lut/lut_site.inc, -DSOFT_FOCUS) on
 * the same planes (S1 main, S3/S4/S5 previews) and in the same row pass as the LUT: mist first (optically in front
 * of the lens), then the LUT, then grain and date stamp. Before the row pass one read pass over sampled rows (every
 * 4th row of the main image) builds the blur grid.
 * Setting X:\SHUTTER\Z5SOFT.CFG = state '0'..'6' (0 off, 1-3 white L/M/H, 4-6 black L/M/H), then the last white and
 * black level '0'..'2', then "\r\n" (B110; B109's one-character file still reads).
 * Menu: 图像效果 page row "柔光：…" (text slot 295, written whenever the page opens; the date-format and colour pages
 * rewrite it for themselves). B110 (user 2026-12-07): like 胶片颗粒 the row opens 关闭 / 白柔 / 黑柔 and a style opens
 * 弱 / 中 / 强; i-menu page-2 cell 0x54 with the stock two-row dial strip (imenu_ext.inc). camera_verified: false.
 */
#define SOFT_SLOT     295u
#define SOFT_ROW_ID   0x2FE5u
#define SOFT_GRID_MAX 76800u          /* u16 grid entries: 320 x 240 */
#define SOFT_SIDE_MAX 512u            /* gw, gh */
#define SOFT_W_MAX    6144u
#define SOFT_MEM (SOFT_GRID_MAX * 2u + SOFT_SIDE_MAX * 4u + SOFT_SIDE_MAX * 2u * 2u + SOFT_W_MAX * 4u + SOFT_W_MAX + 64u)

#define s32 s32_v
#define LUT_FN __attribute__((section(".z5img.cm"), noinline, used, \
                              optimize("O2", "no-tree-loop-distribute-patterns"))) static
#include "soft_core.h"
#undef LUT_FN
#undef s32

typedef struct {
    u16 *grid, *tmp, *rv;
    u32 *acc, *xt;
    u8 *row;
    u32 lb, passes, s, n, gw, gh, mode, k;
} soft_ctx;

IMG_FN static void soft_layout(u8 *m, soft_ctx *x)
{
    x->grid = (u16 *)m;
    x->acc = (u32 *)(m + SOFT_GRID_MAX * 2u);
    x->tmp = (u16 *)(x->acc + SOFT_SIDE_MAX);
    x->rv = x->tmp + SOFT_SIDE_MAX;
    x->xt = (u32 *)(x->rv + SOFT_SIDE_MAX);
    x->row = (u8 *)(((u32)(x->xt + SOFT_W_MAX) + 31u) & ~31u);
}

/* Strength per state (separate ifs: an if/else chain of constants can become a .rodata table). */
IMG_FN static u32 soft_k(u32 m)
{
    u32 k = 0u;
    if (m == 1u) k = 51u;
    if (m == 2u) k = 90u;
    if (m == 3u) k = 128u;
    if (m == 4u) k = 96u;
    if (m == 5u) k = 160u;
    if (m == 6u) k = 224u;
    return k;
}

IMG_FN static void soft_ensure(custom_disp_state *s)
{
    if (s->soft_mode && !s->soft_mem) {
        s->soft_mem = (u32)FW(alloc_fn, FW_ALLOC)(SOFT_MEM, 0);
        if (!s->soft_mem) { s->soft_error=1u; s->soft_mode=0u; }
    }
}

/* Builds the blur grid of the luma plane (yb, pitch, W x H). 1 = ready, 0 = this plane is skipped. */
IMG_FN static u32 soft_prepare(custom_disp_state *s, soft_ctx *x, u32 yb, u32 pitch, u32 W, u32 H, u32 yield)
{
    if (!s->soft_mode || !s->soft_mem || W > SOFT_W_MAX || !W || !H) return 0u;
    soft_layout((u8 *)s->soft_mem, x);
    soft_plan(W, &x->lb, &x->passes, &x->s, &x->n);
    u32 B = 1u << x->lb;
    x->gw = (W + B - 1u) >> x->lb;
    x->gh = (H + B - 1u) >> x->lb;
    if (x->gw > SOFT_SIDE_MAX || x->gh > SOFT_SIDE_MAX || x->gw * x->gh > SOFT_GRID_MAX) return 0u;
    x->mode = s->soft_mode <= 3u ? 1u : 2u;
    x->k = soft_k(s->soft_mode);
    u32 words = ((W + 3u) & ~3u) >> 2, rows = 0;
    for (u32 g = 0; g < x->gw; ++g) x->acc[g] = 0u;
    for (u32 gy = 0; gy < x->gh; ++gy) {
        for (u32 j = 0; j < x->n; ++j) {
            u32 y = (gy << x->lb) + (x->s >> 1) + j * x->s;
            if (y >= H) y = H - 1u;
            f7_copyin((u32 *)x->row, (const volatile u32 *)(yb + y * pitch), words);
            soft_acc(x->acc, x->row, W, x->lb, x->s, x->n, x->mode == 2u);
#ifdef LUT_YIELD
            if (yield && (++rows & 31u) == 0u) ((s32_v (*)(u32))0x100363A8u)(1u);
#endif
        }
        soft_cell(x->acc, x->grid + gy * x->gw, x->gw, x->n);
    }
    (void)rows; (void)yield;
    soft_blur(x->grid, x->gw, x->gh, x->passes, x->tmp);
    soft_xtab(x->xt, W, x->lb, x->gw);
    return 1u;
}

IMG_FN static void soft_line(soft_ctx *x, u8 *row, u32 W, u32 y)
{
    soft_rowv(x->grid, x->gw, x->gh, x->lb, y, x->rv);
    soft_row(row, W, x->rv, x->xt, x->gw, x->mode, x->k, x->lb);
}

/* B110 file: "MWB\r\n" = state 0-6, last white level 0-2, last black level 0-2 (B109 wrote "M\r\n": levels then
 * follow the state, else medium). Returns 0 when missing / bad, else 0x1000 | M | W << 4 | B << 8. */
IMG_FN static u32 soft_cfg_read(const char *path)
{
    u32 file[16], length = 0u, v = 0u;
    u8 d[6];
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, path);
    if ((u32)FW(open_fn, FW_OPEN)(file, 0u, 0u) != FS_OPEN_OK) return 0u;
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 && length >= 1u && length <= sizeof(d) &&
        FW(readat_fn, FW_READAT)(file, d, 0u, length) == 1 && d[0] >= '0' && d[0] <= '6') {
        u32 m = (u32)(d[0] - '0'), w = 1u, b = 1u;
        if (m >= 1u && m <= 3u) w = m - 1u;
        if (m >= 4u) b = m - 4u;
        if (length >= 3u && d[1] >= '0' && d[1] <= '2' && d[2] >= '0' && d[2] <= '2') {
            w = (u32)(d[1] - '0'); b = (u32)(d[2] - '0');
        }
        v = 0x1000u | m | w << 4 | b << 8;
    }
    FW(close_fn, FW_CLOSE)(file);
    return v;
}

IMG_FN static u32 soft_cfg_bits(const custom_disp_state *s)
{
    return 0x1000u | s->soft_mode | (u32)s->soft_lvl[1] << 4 | (u32)s->soft_lvl[2] << 8;
}

IMG_FN static u32 soft_cfg_save(custom_disp_state *s)
{
    u32 file[16], length = 0u, position = ~0u, written = 0u;
    u8 d[5];
    d[0] = (u8)('0' + s->soft_mode); d[1] = (u8)('0' + s->soft_lvl[1]); d[2] = (u8)('0' + s->soft_lvl[2]);
    d[3] = '\r'; d[4] = '\n';
    zero_words(file, 16u);
    FW(bind_fn, FW_BIND)(file, s->soft_cfg_path);
    if ((u32)FW(open_fn, FW_OPEN)(file, FS_WRITE_EXISTING, 0u) != FS_OPEN_OK) {
        zero_words(file, 16u);
        FW(bind_fn, FW_BIND)(file, s->soft_cfg_path);
        if ((u32)FW(open_fn, FW_OPEN)(file, B51_OPEN_NEW, 0u) != FS_OPEN_OK) return 0u;
    }
    /* a B109 file is 3 bytes: it is rewritten in place and grows to 5 */
    if (FW(seek_fn, FW_SEEK)(file[2], 0u, 2u, &length) == 1 && length <= sizeof(d) &&
        FW(seek_fn, FW_SEEK)(file[2], 0u, 0u, &position) == 1 && !position)
        FW(write_fn, FW_WRITE)(file[2], d, sizeof(d), &written);
    FW(close_fn, FW_CLOSE)(file);
    return written == sizeof(d) && soft_cfg_read(s->soft_cfg_path) == soft_cfg_bits(s);
}

IMG_FN static void soft_apply_cfg(custom_disp_state *s, u32 v)
{
    s->soft_mode = v ? (v & 7u) : 0u;
    if (s->soft_mode > 6u) s->soft_mode = 0u;
    s->soft_lvl[0] = 0u;
    s->soft_lvl[1] = (u8)(v ? (v >> 4) & 3u : 1u);
    s->soft_lvl[2] = (u8)(v ? (v >> 8) & 3u : 1u);
    if (s->soft_lvl[1] > 2u) s->soft_lvl[1] = 1u;
    if (s->soft_lvl[2] > 2u) s->soft_lvl[2] = 1u;
}

/* Style 0 off, 1 white, 2 black becomes active with that style's remembered level. */
IMG_FN static void soft_set_style(custom_disp_state *s, u32 st)
{
    s->soft_mode = st == 1u ? 1u + s->soft_lvl[1] : st == 2u ? 4u + s->soft_lvl[2] : 0u;
    soft_ensure(s);
}

IMG_FN static u32 soft_style(const custom_disp_state *s) { return !s->soft_mode ? 0u : s->soft_mode <= 3u ? 1u : 2u; }

/* Level lv (0-2) of the active style. */
IMG_FN static void soft_set_level(custom_disp_state *s, u32 lv)
{
    u32 st = soft_style(s);
    if (!st || lv > 2u) return;
    s->soft_lvl[st] = (u8)lv;
    s->soft_mode = (st == 1u ? 1u : 4u) + lv;
}

IMG_FN static void soft_style_text(u16 *hz, u32 *n, char *e, u32 *m, u32 st)
{
    if (!st) { hz_put(hz, n, 0x5173u); en_w(e, m, 0x0066664Fu); return; }          /* 关 / Off */
    hz_put(hz, n, st == 2u ? 0x9ED1u : 0x767Du); hz_put(hz, n, 0x67D4u);              /* 白柔 / 黑柔 */
    if (st == 2u) { en_w(e, m, 0x63616C42u); en_put(e, m, 'k'); }                     /* Black */
    else { en_w(e, m, 0x74696857u); en_put(e, m, 'e'); }
    if (CM_RUSSIAN || CM_JAPANESE) { en_w(e, m, 0x73694D20u); en_put(e, m, 't'); }                              /* White */
}

IMG_FN static void soft_level_text(u16 *hz, u32 *n, char *e, u32 *m, u32 lv)
{
    if (lv == 0u) { hz_put(hz, n, 0x5F31u); en_w(e, m, 0x00776F4Cu); }                /* 弱 Low */
    if (lv == 1u) { hz_put(hz, n, 0x4E2Du); en_w(e, m, 0x0064694Du); }                /* 中 Mid */
    if (lv == 2u) { hz_put(hz, n, 0x5F3Au); en_w(e, m, 0x68676948u); }                /* 强 High */
}

/* 图像效果 row (slot 295): "柔光：关" / "柔光：白柔 中" / "Soft focus: White Mid"; "!n" after an error. */
IMG_FN static void soft_labels(cm_t *c, custom_disp_state *s)
{
    u16 hz[16];
    char e[32];
    u32 n = 0, m = 0, st = soft_style(s);
    hz_put(hz, &n, 0x67D4u); hz_put(hz, &n, 0x5149u); hz_put(hz, &n, 0xFF1Au);
    en_w(e, &m, 0x74666F53u); en_w(e, &m, 0x636F6620u); en_w(e, &m, 0x203A7375u);   /* "Soft focus: " */
    soft_style_text(hz, &n, e, &m, st);
    if (st) {
        hz_put(hz, &n, ' '); en_put(e, &m, ' ');
        soft_level_text(hz, &n, e, &m, s->soft_lvl[st]);
    }
    if (s->soft_error) {
        hz_put(hz, &n, '!'); hz_put(hz, &n, '0' + (s->soft_error & 7u));
        en_put(e, &m, '!'); en_put(e, &m, '0' + (s->soft_error & 7u));
    }
    a44_set(c, hz, n, e, m, SOFT_SLOT);
}

/* B110 (user 2026-12-07): like 胶片颗粒, the row opens page 0 (关闭 / 白柔 / 黑柔); a style opens page 1 (弱 / 中 /
 * 强) of that style. Text slots 272-274 (rewritten by every page that borrows them), page-1 title 276. */
#define SOFT_PAGE_TITLE 276u
IMG_FN static void soft_page_labels(cm_t *c, custom_disp_state *s, u32 page)
{
    u16 hz[16];
    char e[24];
    u32 n, m;
    soft_labels(c, s);
    for (u32 i = 0; i < 3u; ++i) {
        n = 0; m = 0;
        if (page == 0u) {
            if (i == 0u) { hz_put(hz, &n, 0x5173u); hz_put(hz, &n, 0x95EDu); en_w(e, &m, 0x0066664Fu); }   /* 关闭 */
            else soft_style_text(hz, &n, e, &m, i);
        } else soft_level_text(hz, &n, e, &m, i);
        a44_set(c, hz, n, e, m, 272u + i);
    }
    n = 0; m = 0;
    u32 st = s->soft_pick == 2u ? 2u : 1u;
    soft_style_text(hz, &n, e, &m, st);
    if (soft_style(s) == st) {
        hz_put(hz, &n, 0xFF1Au); en_put(e, &m, ':'); en_put(e, &m, ' ');
        soft_level_text(hz, &n, e, &m, s->soft_lvl[st]);
    }
    a44_set(c, hz, n, e, m, SOFT_PAGE_TITLE);
    a44_kind(c, s->soft_hdr[0]);
    a44_kind(c, s->soft_hdr[1]);
    if (c->hans) *(volatile u8 *)RUNTIME_STYLE = HANS_FONT;
}

IMG_FN static u32 soft_open(u32 page)
{
    cm_t *c = cm_get();
    if (!c || !c->custom_state) return 0u;
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!s->soft_hdr[page]) return 0u;
    soft_page_labels(c, s, page);
    c->title_slot = page ? SOFT_PAGE_TITLE : SOFT_SLOT;
    ((volatile u32 *)PAGE0)[10] = s->soft_hdr[page];
    FW(page_fn, OPEN_PAGE)(2u, OWN_INDEX);
    return 0u;
}

IMG_FN static void soft_commit(custom_disp_state *s)
{
    if (!s->soft_mem && s->soft_error==1u) return;
    s->soft_error = soft_cfg_save(s) ? 0u : 6u;
}

#define SOFT_CB(name, body) \
    IMG_FN static u32 name(u32 a, u32 b, u32 d, u32 e) { \
        (void)a; (void)b; (void)d; (void)e; cm_t *c = cm_get(); \
        if (!c || !c->custom_state) return 0u; \
        custom_disp_state *s = (custom_disp_state *)c->custom_state; \
        body \
    }
SOFT_CB(soft_open_a, (void)s; return soft_open(0u);)
SOFT_CB(soft_open_b, (void)s; return soft_open(1u);)
SOFT_CB(soft_off, soft_set_style(s, 0u); soft_commit(s); return b51_film(0u, 0u, 0u, 0u);)
SOFT_CB(soft_white, s->soft_pick = 1u; soft_set_style(s, 1u); soft_commit(s); return soft_open(1u);)
SOFT_CB(soft_black, s->soft_pick = 2u; soft_set_style(s, 2u); soft_commit(s); return soft_open(1u);)
SOFT_CB(soft_lv0, soft_set_style(s, s->soft_pick == 2u ? 2u : 1u); soft_set_level(s, 0u); soft_commit(s); return b51_film(0u, 0u, 0u, 0u);)
SOFT_CB(soft_lv1, soft_set_style(s, s->soft_pick == 2u ? 2u : 1u); soft_set_level(s, 1u); soft_commit(s); return b51_film(0u, 0u, 0u, 0u);)
SOFT_CB(soft_lv2, soft_set_style(s, s->soft_pick == 2u ? 2u : 1u); soft_set_level(s, 2u); soft_commit(s); return b51_film(0u, 0u, 0u, 0u);)
#undef SOFT_CB
