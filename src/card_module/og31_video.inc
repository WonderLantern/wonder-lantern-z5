/* D31: movie-mode screen: red border while recording, elapsed time, portrait layout. Included by vui_card.inc before vui_hook. */
#define OG31_ITEMS   0x10748504u            /* 64 pointers: live-view info items; +0x28 elements, +0x2C -> 48 bytes each */
#define OG31_REC_MS  0xC1F78C10u            /* recorder: milliseconds written so far (stock reader 0x102AD71C) */
#define OG31_DATA    0xAF7DC02Cu            /* .data in RAM minus its copy in MAIN */
#define OG31_METER   0x19u
#define OG31_RED     0xF01010FFu
#define OG31_T       8                      /* border thickness and cell size */
#define OG31_NEAR    64u                    /* visible elements within the border's reach */

IMG_FN static u32 og31_rec(void) { return ((u32 (*)(void))(LP_FN_IS_REC | 1u))() != 0u; }

/* the movie portrait layout is wanted (switch on, lever at movie) */
IMG_FN static u32 og31_port(cm_t *c)
{
    ogm_t *m = ogm_get();
    return m && m->vport && vui_video(c);
}

/* element k of info item i: address of its 48-byte record, 0 = none */
IMG_FN static u32 og31_el(u32 i, u32 k)
{
    u32 d = ((const u32 *)OG31_ITEMS)[i], e;
    if (d < RAM_LO || d >= RAM_HI - 0x30u || (d & 3u) || k >= *(volatile const u8 *)(d + 0x28u)) return 0u;
    e = *(volatile const u32 *)(d + 0x2Cu);
    if (e < RAM_LO || e >= RAM_HI - 0x2000u) return 0u;
    return e + 48u * k;
}

/* kind 93: r[7] = seconds left, about to be written as "29m59s" on the screen or in the viewfinder */
IMG_FN static void og31_time(u32 *r)
{
    ogm_t *m = ogm_get();
    u32 left = r[7], done, v;
    if (!m) return;
    if (!m->upcnt || !og31_rec()) { m->up_rec = 0u; return; }
    done = vui_udiv(*(volatile u32 *)OG31_REC_MS, 1000u);
    if (!m->up_rec) { m->up_rec = 1u; m->up_base = left; r[7] = 0u; return; }      /* first second: the counter may still be the last clip's */
    v = m->up_base - left;                                                         /* steps exactly with the stock countdown */
    if (v > done + 1u || v + 1u < done) { v = done; m->up_base = left + done; }    /* the card's room was worked out again */
    r[7] = v;
}

/* audio meter bars are filled straight into the screen, from the rectangles in the item table: turn those */
IMG_FN static void og31_meters(u32 ori)
{
    ogm_t *m = ogm_get();
    u32 k, e;
    if (!m || m->mt_ori == ori) return;
    for (k = 0u; k < 68u; k++) {
        u32 j = k >= 34u ? k - 34u : k;
        if (j >= 2u && j <= 5u) continue;                                          /* L and R are ordinary widgets */
        e = og31_el(OG31_METER, k);
        if (!e) return;
        volatile signed short *q = (volatile signed short *)(e + 0xAu);
        const volatile signed short *s = (const volatile signed short *)(e + 0xAu - OG31_DATA);
        s32_v x = s[0], y = s[1], w = s[2] - s[0], h = s[3] - s[1];
        if (ori == 1u || ori == 2u) {
            s32_v px = x + 4, py = y + (k >= 34u ? 231 : 101);
            x = ori == 2u ? py : 720 - py - h;
            y = ori == 2u ? 480 - px - w : px;
            { s32_v t = w; w = h; h = t; }
        }
        q[0] = (signed short)x; q[1] = (signed short)y; q[2] = (signed short)(x + w); q[3] = (signed short)(y + h);
    }
    m->mt_ori = ori;
}

/* portrait place of the items only movie mode has, or has elsewhere; 0 = the photo rules */
IMG_FN static u32 og31_locate(s32_v x, s32_v y, s32_v w, s32_v h, s32_v *px, s32_v *py)
{
    s32_v dx, dy;
    ogm_t *m = ogm_get();
    if (!m || !m->vp_on) return 0u;
    if (y < 20 && x >= 80 && x + w <= 176) { dx = 8; dy = 40; }                    /* red dot, REC: second row, left */
    else if (y < 20 && x >= 186 && x + w <= 264) { dx = -100; dy = 0; }
    else if (y < 38 && x >= 560) {
        u32 e = og31_el(0x17u, 8u);                                                /* the time's other place, in the top row */
        if (!e || *(volatile const u8 *)(e + 1u) != 1u) return 0u;
        dx = -247; dy = 41;
    }
    else if (y >= 43 && y < 84 && x >= 455) { dx = -247; dy = -3; }                /* card, size and rate, time: second row, right */
    else if (y >= 86 && y < 120 && x >= 495) { dx = -247; dy = 32; }
    else if (y >= 126 && y < 160 && x >= 495 && x + w <= 620) { dx = -247; dy = 26; }
    else if (y >= 40 && y < 92 && x + w <= 92 && x < 88) { dx = 3; dy = 240; }
    else if (y >= 40 && y < 80 && x >= 88 && x < 150) { dx = 2; dy = 40; }
    else if (y >= 88 && y < 124 && x < 40 && w < 40) { dx = 3; dy = 240; }
    else if (y >= 178 && y < 186 && x < 70) { dx = 4; dy = 235; }                  /* microphone, its other place */
    else if (y >= 222 && y < 262 && x < 20 && w <= 18) { dx = 4; dy = 231; }       /* L, R of the meters there */
    else if (y >= 228 && y < 236 && x < 8 && w >= 30) { dx = 42; dy = 98; }
    else if (y >= 266 && y < 308 && x < 112) { dx = 4; dy = 105; }                 /* frequency response */
    else if (y >= 308 && y < 350 && x < 140) { dx = 4; dy = 105; }                 /* microphone, wind, attenuator */
    else if (y >= 352 && y < 392 && x < 20 && w <= 18) { dx = 4; dy = 101; }       /* L, R */
    else if (y >= 335 && y < 392 && x < 90) { dx = 145; dy = 101; }                /* FLICKER */
    else if (y >= 430 && x >= 58 && x + w <= 114) { dx = 8; dy = 160; }
    else if (y >= 392 && y < 434 && x >= 596 && x + w <= 680) { dx = x < 638 ? -420 : -500; dy = -314; }   /* Bluetooth and its neighbour: third row */
    else return 0u;
    (void)h;
    *px = x + dx; *py = y + dy;
    return 1u;
}

#include "og33_border.inc"
