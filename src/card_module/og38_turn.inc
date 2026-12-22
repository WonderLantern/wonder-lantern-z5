/* D38: the movie portrait layout follows the grip while recording (from D34). camera_verified: false.
 * Upright playback (D34 to D36) is out of this version. Its two firmware places, kinds 98 and 99, get no answer: the stock result
 * stands. */
IMG_FN static void og34_hook(u32 kind, u32 *r)
{
    ogm_t *m = ogm_get();
    (void)r;
    if (kind != 97u || !m || !m->redraw) return;
    m->redraw = 0u;                         /* the app task's own round: a page turned while recording is built again */
    if (og31_rec() && *(volatile u8 *)VUI_APP == 3u && *(volatile u8 *)VUI_UI == 0u) { m->redraws++; FW(read_fn, 0x1030D42Au)(0u); }
}

/* the grip the movie screen follows; while recording a new one counts after it has been held for 0.4 s */
IMG_FN static u32 og34_turn(ogm_t *m, u32 ori)
{
    u32 raw = ori == 1u || ori == 2u ? ori : 0u, ms = *(volatile u32 *)CM_MS_CLOCK;
    if (!og31_rec()) { m->tn_to = 0u; m->vp_ori = raw; return ori; }
    if (ori > 3u || raw == m->vp_ori) { m->tn_to = 0u; return m->vp_ori; }          /* pointing down: as it was */
    if (m->tn_to != raw + 1u) { m->tn_to = raw + 1u; m->tn_ms = ms; }
    else if (ms - m->tn_ms >= 400u) { m->tn_to = 0u; m->vp_ori = raw; }
    return m->vp_ori;
}
