/* C11: the level as level_paint would draw it (1/8 degree units); any change requests a repaint. */
Z5_IMAGE(custom_disp_image) static void c11_pose_watch(void)
{
    overlay_state *s = overlay_data();
    s32 v[3];
    Z5_LEVEL_POSE_READ(&v[0], &v[1], &v[2]);
    u32 changed = !s->lvl_ok;
    for (u32 i = 0; i < 3u; i++) {
        u32 u = level_angle(v[i]);
        if (u != s->lvl_units[i]) { s->lvl_units[i] = u; changed = 1u; }
    }
    if (changed) {
        s->lvl_ok = 1u;
        s->lvl_changed = 1u;
        s->level_moved = Z5_FULL_TICK;
    }
}

/* Shared 60 Hz request deadlines; output states have independent clocks. */
Z5_IMAGE(custom_disp_image) __attribute__((optimize("no-if-conversion,no-if-conversion2"))) static u32 overlay_refresh_due(void)
{
    overlay_state *s = overlay_data();
    u32 now = Z5_FULL_TICK;
    if (overlay_reason()) {
        s->level_armed = 0;
        return 0;
    }
    if (!s->level_armed) {
        s->level_next = now;
        s->level_fraction = 0;
        s->level_armed = 1;
        s->level_start = s->level_last = s->level_frames = s->level_gap = 0;
    }
    /* C11: the drawn level changed since the last request: repaint now. */
    if (s->lvl_changed) {
        s->lvl_changed = 0u;
        s->lvl_requests++;
        s->level_next = now + 150u;
        return 1;
    }
    if ((s32)(now - s->level_next) < 0) return 0;
    s->level_next = now + 150u;   /* C11: unchanged level, histogram cadence */
    s->level_slow_steps++;
    return 1;
}

Z5_IMAGE(custom_disp_image) __attribute__((optimize("no-if-conversion,no-if-conversion2"))) static u32 overlay_refresh_sleep(void)
{
    overlay_state *s = overlay_data();
    volatile u32 *m = disp_metadata();
    if (!m[4] || m[3] || m[20] || !s->active || overlay_reason()) {
        s->level_armed = 0;
        return 33u;
    }
    if (!s->level_armed) return 1u;
    s32 left = (s32)(s->level_next - Z5_FULL_TICK);
    return left <= 0 ? 1u : left > 17 ? 17u : (u32)left;
}

Z5_IMAGE(custom_disp_image) __attribute__((optimize("no-if-conversion,no-if-conversion2"))) static void overlay_refresh_completed(void)
{
    overlay_state *s = overlay_data();
    u32 now = Z5_FULL_TICK;
    if (!s->level_start) { s->level_start = s->level_last = now; return; }
    u32 gap = now - s->level_last;
    if (gap > s->level_gap) s->level_gap = gap;
    s->level_last = now;
    s->level_frames++;
    u32 span = now - s->level_start;
    if (span >= 1000u) {
        s->level_hz = level_div(s->level_frames * 1000u, span);
        s->level_gap_max = s->level_gap;
        s->level_start = now; s->level_frames = s->level_gap = 0;
    }
}
