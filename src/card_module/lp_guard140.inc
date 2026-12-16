/* C140: Live Photo exit guards (offline audit of C139, 2026-12-17). Included twice by livephoto.inc
 * (before s89_poll, and with C140_CLOSE after it).
 *
 * Encoder. Stock worker 0x102CC460, close bit (4): with state 6 / 7 it cleans up and confirms; with state 0-5 it
 * confirms WITHOUT cleaning up. So a close sent before STOP is confirmed (0x420C0001, h[7]) lets the caller free
 * clocks and leave P3 while the codec may still write there. And 0x102BD93C waits for the confirmation for ever.
 * c140_close(): STOP not confirmed -> hold (below) and wait for it; then close; not confirmed
 * within 3 s -> hold as well.
 * Hold = st[1] FAULT + st[3] 0xE7: no new session, no EXIT_P3, callbacks and buffers stay, "ERR" stays up. A late
 * confirmation ends it. If none ever comes the camera has to be switched off; nothing is forced.
 *
 * P3 queue. st[28] = 1 while the closure runs in CaptureService. c140_recover(): a request that nobody answered for
 * 3 s, or a failed exit still in P3, is first made void (generation + 1, so a late message is dropped), then st[1] is
 * set from the real profile; OWNED without a session makes lp_s38d_p3_tick send EXIT_P3 again. camera_verified: false */
#ifndef C140_CLOSE
#define C140_HOLD       0xE7u
#define C140_CODEC      0xC18086E4u          /* +0 u8 state, +4 event object */
#define C140_CODEC_ACK  0xC1D7EA28u          /* flag object of the confirmations */

/* a clock value that is never 0 and never later than now */
IMG_FN __attribute__((noinline)) static u32 c140_mark(u32 now)
{
    return now ? now : 0xFFFFFFFFu;
}

IMG_FN __attribute__((noinline)) static u32 c140_wait_close(u32 ms)   /* 1 = confirmed (0x1019A1A6 / 0x1019A19E) */
{
    u32 ptn = 0u;
    u32 rc = ((u32 (*)(u32, u32, u32, u32 *, u32))0x10036504u)(*(const volatile u32 *)C140_CODEC_ACK, 4u, 1u, &ptn, ms);
    if (rc != 0u) return 0u;
    ((void (*)(u32, u32))0x1019A19Fu)(C140_CODEC_ACK, 4u);
    return 1u;
}

IMG_FN __attribute__((noinline)) static void c140_hold(lp_t *p, volatile u32 *ring, volatile u32 *st, u32 *held)
{
    if (!*held) {
        *held = 1u;
        ring[9] = 0u;
        st[29] += 1u;                        /* holds */
        st[3] = C140_HOLD;
        __asm__ volatile ("dsb sy" ::: "memory");
        st[1] = S38D_ST_FAULT;
    }
    p->toast_until = *(const volatile u32 *)CM_MS_CLOCK + 2000u;
    p->toast_mode = LP_POP_ERR;
}

IMG_FN __attribute__((noinline)) static void c140_recover(volatile u32 *st, u32 now)
{
    u32 cur = st[1], err = st[3], age = now - st[10];
    volatile u32 *h = (volatile u32 *)st[24];
    if (cur == S38D_ST_NONE) { st[31] = 0u; return; }
    if (!h || h[0] != 0x34355353u || (h[1] != 0u && h[1] != 4u && h[1] != 6u)) return;   /* a session is running */
    if (*(const volatile u8 *)0xC18A7D39u != 9u || *(const volatile u8 *)0xC23A9338u != 2u ||
        *(const volatile u8 *)0xC23A9339u != 0u) return;
    u32 prof = *(const volatile u8 *)0xC2665C0Cu;
    if (cur == S38D_ST_ENTERING || cur == S38D_ST_EXITING) {
        if (age <= 3000u) return;
    } else if (cur == S38D_ST_FAULT && prof == 3u && err >= 0xE3u && err <= 0xE5u) {
        if (age <= 1500u || st[31] >= 20u) return;
    } else return;
    if (st[28]) return;
    st[2] += 1u;                             /* void the old message ... */
    __asm__ volatile ("dsb sy" ::: "memory");
    if (st[28] || st[1] != cur) return;      /* ... unless it is just running or has just answered */
    u32 clean = prof == 2u && *(const volatile u8 *)0xC18A7D64u == 0u &&
                *(const volatile u32 *)(0xC2665ACCu + 0x2Eu * 4u) == 0u &&
                *(const volatile u32 *)(0xC2665ACCu + 0x34u * 4u) == 0u && *(const volatile u32 *)0xC18C6CE4u == 0u;
    st[10] = now;
    st[30] += 1u;                            /* recoveries */
    st[31] += 1u;
    if (clean) st[3] = 0u;
    __asm__ volatile ("dsb sy" ::: "memory");
    st[1] = clean ? S38D_ST_NONE : S38D_ST_OWNED;
}
#else      /* second include: needs s89_poll */
IMG_FN __attribute__((noinline)) static void c140_close(lp_t *p, volatile u32 *ring, volatile u32 *st, volatile u32 *h,
                                                        u32 *t_fire, u32 dcf0, u32 *s80)
{
    u32 held = 0u, n = 0u;
    while (!h[7]) {
        c140_hold(p, ring, st, &held);
        if (n < 200u) ((u32 (*)(void))(0x102BD944u | 1u))();      /* as the stop loop does */
        s54_drain_gop_and_ack(h, st);
        if (h[7]) break;
        ++n;
        lp_sleep(50u);
    }
    ((void (*)(u32, u32))0x101996E9u)(*(const volatile u32 *)(C140_CODEC + 4u), 4u);
    u32 t0 = *(const volatile u32 *)CM_MS_CLOCK;
    while (!c140_wait_close(100u)) {
        s89_poll(ring, t_fire, dcf0, s80, 0u);
        if (*(const volatile u32 *)CM_MS_CLOCK - t0 >= 3000u) c140_hold(p, ring, st, &held);
        lp_sleep(10u);
    }
    if (held) {
        st[3] = 0u;
        __asm__ volatile ("dsb sy" ::: "memory");
        st[1] = S38D_ST_OWNED;
    }
}
#endif
