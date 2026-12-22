/* D33: custom DISP has one set of pages for photos and one for movies. The live set is c->custom_flags / custom_control (the display
 * code reads them there); the other one waits in og33_mem()[2..3]. [0] = live set, [1] = the set the menu edits, [4] = to be saved. */
#define OG33_MOVIE 0x1000u                  /* custom_control: the live set is the movie one */
IMG_FN static u32 *og33_mem(void);
IMG_FN static void og33_store(void);
IMG_FN static u32 og33_live(void) { u32 *p = og33_mem(); return p ? p[0] : 0u; }
IMG_FN static u32 og33_edit(void) { u32 *p = og33_mem(); return p ? p[1] : 0u; }
IMG_FN static u32 *og33_set(cm_t *c, u32 video)
{
    u32 *p = og33_mem();
    return !p || p[0] == video ? &c->custom_flags : p + 2;
}
IMG_FN static void og33_swap(cm_t *c, u32 video)
{
    u32 *p = og33_mem(), f, k;
    custom_disp_state *s = (custom_disp_state *)c->custom_state;
    if (!p || p[0] == video) return;
    f = c->custom_flags; k = c->custom_control & CUSTOM_CONTROL_MASK;
    c->custom_control = 0u;                                        /* off while the two words change */
    c->custom_flags = p[2];
    __sync_synchronize();
    c->custom_control = (p[3] & CUSTOM_CONTROL_MASK) | (video ? OG33_MOVIE : 0u);
    p[2] = f; p[3] = k; p[0] = video;
    if (s) { s->flags_valid = 0u; s->route_pending = 0u; s->route_save = 0u; }
}
IMG_FN static void og33_save(cm_t *c, u32 video)
{
    u32 *p = og33_mem();
    if (!video || !p) { save_cfg(c); return; }
    p[4] = 1u;
    og33_store();
}
