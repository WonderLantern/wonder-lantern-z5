/* B101 actions reuse the B100 configuration and native menu rebuild. */
#include "imenu_portrait.h"

IMG_FN static u32 imenu_main_grid(void)
{
    const volatile u8 *state = (const volatile u8 *)0xC18287A4u;
    return *(const volatile u8 *)VUI_APP == 3u && *(const volatile u8 *)VUI_UI == 3u &&
           !state[0] && !state[1];
}

IMG_FN static void imenu_portrait_target(u32 ori, u32 key, u32 slot, u32 *r)
{
    cm_t *c = cm_get();
    custom_disp_state *s = c ? (custom_disp_state *)c->custom_state : 0;
    /* A B101 module on B100 keeps the original portrait wrap. */
    u32 enabled = s && s->imenu_path[0] && imenu_main_grid() &&
        *(const volatile u16 *)0x103CCE7Eu == 0xBF00u &&
        *(const volatile u32 *)0x103CCFA4u == 0xF000F8DFu;
    u32 move = imenu_portrait_move(ori,key,slot,s ? s->imenu_page : 0u,enabled);
    if (s) s->imenu_pending = 0u;
    if (move & IMENU_PORTRAIT_FLIP) {
        s->imenu_pending = (key << 16) | (slot << 12) | move;
        r[0] = slot;
    } else r[0] = move & 15u;
}

#include "imenu_badge_glyphs.inc"

/* B102 (camera, 2026-12-06: in landscape the badge was wiped and stayed away). The hooks run before each stock
 * call, so a stock clear or fill over the badge cuts it after it was drawn. Such a call now only marks the badge
 * dirty; it is drawn again at the next drawing call, which comes after that clear has run. A refresh once a
 * second covers anything that erases it without passing these hooks. Drawn only from drawing calls (GUI task),
 * never from the key or setter hooks. */
#define IMENU_BADGE_REFRESH_MS 1000u

IMG_FN static u32 imenu_badge_overlaps(u32 kind, const u32 *r, const s32_v *d)
{
    const s32_v *b;
    if (kind == VUI_K_FRAME) b = (const s32_v *)r;
    else if (kind == VUI_K_CLEAR || kind == VUI_K_RECT || kind == VUI_K_FILL) b = (const s32_v *)r[0];
    else return 0u;
    if (!b || b[2] <= 0 || b[3] <= 0) return 0u;
    return b[0] < d[0] + d[2] && d[0] < b[0] + b[2] && b[1] < d[1] + d[3] && d[1] < b[1] + b[3];
}

/* D13: the f1 grid (menu application, page 0x185 on top of the page stack) */
IMG_FN static u32 imenu_f1_grid(const custom_disp_state *s)
{
    if (*(const volatile u8 *)VUI_APP != 1u || !s->imenu_events) return 0u;
    const u32 page = ((u32 (*)(void))(0x10451F3Eu | 1u))();
    return page >= RAM_LO && page < RAM_HI && !(page & 3u) && *(const volatile u16 *)(page + 2u) == 0x185u;
}

IMG_FN static void imenu_badge_render(cm_t *c, u32 kind, const u32 *r)
{
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!s || !s->imenu_path[0] || *(const volatile u8 *)VUI_TARGET != VUI_TARGET_OSD) return;
    if (kind == VUI_K_KEY || kind == VUI_K_SETTER || kind > VUI_K_FILL) return;   /* drawing calls only */
    const u32 f1 = imenu_f1_grid(s), page = f1 ? s->imenu_f1_page : s->imenu_page;
    const u32 grip = c->vui_lk ? c->vui_lk & 255u : (c->vui ? FW(read_fn,VUI_ORI_GET)(0u) : 0u);
    const u32 ori = !f1 && c->vui && (grip == 1u || grip == 2u) ? grip : 0u;
    const s32_v x = 18, y = ori ? 681 : 441;
    const u32 stamp = 0x100u | (f1 << 9) | (ori << 4) | page;
    const u32 now = *(volatile u32 *)CM_MS_CLOCK;
    s32_v d[4];
    if ((s->imenu_badge & 0x200u) && !f1) s->imenu_badge = 0u;   /* the menu repaints the whole page on leaving f1 */
    if (!f1 && (!imenu_main_grid() || (s->imenu_badge && (s->imenu_badge & 0x30u) != (ori << 4)))) {
        if (s->imenu_badge) {
            const u32 old = (s->imenu_badge >> 4) & 3u;
            vui_prim(c, VUI_CLEAR_FN, old, x, old ? 681 : 441, 48, 26, 0u);
            s->imenu_badge = 0u;
        }
        if (!imenu_main_grid()) return;
    }
    if (kind != VUI_K_FRAME && !r[0]) return;
    vui_hist_rect(ori, x, y, 48, 26, d);
    if (imenu_badge_overlaps(kind, r, d)) { s->imenu_badge = 0u; return; }   /* redrawn after this call */
    if (s->imenu_badge == stamp && now - s->imenu_badge_ms < IMENU_BADGE_REFRESH_MS) return;
    s->imenu_badge_ms = now;
    vui_prim(c, VUI_RECT_FN, ori, x, y, 48, 26, 0x202020FFu);
    if (page) imenu_badge_2(c, ori, x, y);
    else imenu_badge_1(c, ori, x, y);
    s->imenu_badge = stamp;
}
