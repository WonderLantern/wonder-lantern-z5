/* Pure-C, zero-.rodata, zero-float, zero-division H.264 Constrained Baseline (avc1.42C015)
 * Intra-only encoder + ISO BMFF MP4 muxer + Samsung SEFT / Google Motion Photo XMP builder.
 *
 * Resolution: 352x240 (22x15 macroblocks, I420). Fixed QP=28.
 * Designed to compile both on host GCC (unit tests) and inside Z 5 IMG_FN heap image.
 */
#ifndef LP_H264_FN
#define LP_H264_FN
#endif

#include "lp_h264_tables.inc"

#define LP_H264_W        352u
#define LP_H264_H        240u
#define LP_H264_MB_W     22u
#define LP_H264_MB_H     15u
#define LP_H264_MAX_FR   60u

/* QP = 28 -> qp_div6 = 4, qp_rem = 4:
 *   Forward MF (pos 0: even,even; pos 1: odd,odd; pos 2: other): 8064, 5243, 6554
 *   qbits = 15 + 4 = 19, deadzone f = (1<<19)/3 = 174762; DC: qbits=20, f_dc=349525
 *   Inverse V  (pos 0: even,even; pos 1: odd,odd; pos 2: other): 16, 25, 20; shift << 4
 */
#define LP_QBITS         19u
#define LP_Q_F           174762
#define LP_Q_FDC         349525

typedef struct {
    u8 *buf;
    u32 cap;
    u32 pos;
    u32 bitbuf;
    u32 bitcnt;
    u32 zero_cnt;
    u32 epb;          /* 1 = insert emulation prevention 0x03 bytes */
    u32 overflow;
} lp_bs_t;

typedef struct {
    u8  tbl[LP_H264_TBL_BYTES];
    u8  rec_top_y[LP_H264_W];
    u8  rec_left_y[16];
    u8  rec_top_u[LP_H264_W / 2u];
    u8  rec_left_u[8];
    u8  rec_top_v[LP_H264_W / 2u];
    u8  rec_left_v[8];
    u8  nz_top_y[LP_H264_MB_W * 4u];
    u8  nz_left_y[4];
    u8  nz_top_u[LP_H264_MB_W * 2u];
    u8  nz_left_u[2];
    u8  nz_top_v[LP_H264_MB_W * 2u];
    u8  nz_left_v[2];
    u8  sps[32];
    u32 sps_len;
    u8  pps[32];
    u32 pps_len;
    u32 sample_sz[LP_H264_MAX_FR];
    u32 sample_dur[LP_H264_MAX_FR];
} lp_h264_t;

LP_H264_FN static u8 lp_clip_u8(s32 v)
{
    if (v < 0) return 0u;
    if (v > 255) return 255u;
    return (u8)v;
}

LP_H264_FN static void lp_bs_init(lp_bs_t *bs, u8 *buf, u32 cap, u32 epb)
{
    bs->buf = buf;
    bs->cap = cap;
    bs->pos = 0u;
    bs->bitbuf = 0u;
    bs->bitcnt = 0u;
    bs->zero_cnt = 0u;
    bs->epb = epb;
    bs->overflow = 0u;
}

LP_H264_FN static void lp_bs_put_byte(lp_bs_t *bs, u8 b)
{
    if (bs->epb && bs->zero_cnt == 2u && b <= 3u) {
        if (bs->pos < bs->cap) bs->buf[bs->pos++] = 3u;
        else bs->overflow = 1u;
        bs->zero_cnt = 0u;
    }
    if (bs->pos < bs->cap) bs->buf[bs->pos++] = b;
    else bs->overflow = 1u;
    if (b == 0u) bs->zero_cnt += 1u;
    else bs->zero_cnt = 0u;
}

LP_H264_FN static void lp_bs_put_bits(lp_bs_t *bs, u32 val, u32 n)
{
    while (n > 0u) {
        u32 take = 24u - bs->bitcnt;
        if (take > n) take = n;
        u32 shift = n - take;
        u32 mask = (take == 32u) ? 0xFFFFFFFFu : ((1u << take) - 1u);
        bs->bitbuf = (bs->bitbuf << take) | ((val >> shift) & mask);
        bs->bitcnt += take;
        n -= take;
        while (bs->bitcnt >= 8u) {
            bs->bitcnt -= 8u;
            lp_bs_put_byte(bs, (u8)((bs->bitbuf >> bs->bitcnt) & 0xFFu));
        }
    }
}

LP_H264_FN static void lp_bs_rbsp_trail(lp_bs_t *bs)
{
    lp_bs_put_bits(bs, 1u, 1u);
    if (bs->bitcnt > 0u) {
        lp_bs_put_bits(bs, 0u, 8u - bs->bitcnt);
    }
}

LP_H264_FN static void lp_bs_ue(lp_bs_t *bs, u32 v)
{
    u32 x = v + 1u;
    u32 bits = 0u;
    u32 t = x;
    while (t > 1u) { t >>= 1; ++bits; }
    if (bits > 0u) lp_bs_put_bits(bs, 0u, bits);
    lp_bs_put_bits(bs, x, bits + 1u);
}

LP_H264_FN static void lp_bs_se(lp_bs_t *bs, s32 v)
{
    u32 u = (v <= 0) ? (u32)(-2 * v) : (u32)(2 * v - 1);
    lp_bs_ue(bs, u);
}

/* 4x4 zig-zag index i (0..15) -> raster offset (0..15), zero .rodata */
LP_H264_FN static u32 lp_zz(u32 i)
{
    /* {0,1,4,8, 5,2,3,6, 9,12,13,10, 7,11,14,15} packed in two u32s */
    if (i < 8u) return (0x63258410u >> (i << 2)) & 0xFu;
    return (0xFEB7ADC9u >> ((i - 8u) << 2)) & 0xFu;
}

/* H.264 4x4 block scan order within 16x16 MB -> (bx, by) in 0..3 */
LP_H264_FN static void lp_blk4_xy(u32 idx, u32 *bx, u32 *by)
{
    u32 b8 = idx >> 2;
    u32 b4 = idx & 3u;
    *bx = ((b8 & 1u) << 1) | (b4 & 1u);
    *by = ((b8 >> 1) << 1) | (b4 >> 1);
}

/* Quantize multiplier for raster pos r (0..15) at QP=28 */
LP_H264_FN static s32 lp_mf(u32 r)
{
    u32 x = r & 3u, y = r >> 2;
    if (!((x | y) & 1u)) return 8064;
    if ((x & 1u) && (y & 1u)) return 5243;
    return 6554;
}

/* Dequantize scale for raster pos r (0..15) at QP=28 (V * 2^4) */
LP_H264_FN static s32 lp_dq(u32 r)
{
    u32 x = r & 3u, y = r >> 2;
    if (!((x | y) & 1u)) return 16 << 4;
    if ((x & 1u) && (y & 1u)) return 25 << 4;
    return 20 << 4;
}

/* Forward 4x4 integer DCT */
LP_H264_FN static void lp_dct4x4(const s16 in[16], s16 out[16])
{
    s32 tmp[16];
    for (u32 i = 0u; i < 4u; ++i) {
        s32 s0 = in[i * 4u + 0u], s1 = in[i * 4u + 1u], s2 = in[i * 4u + 2u], s3 = in[i * 4u + 3u];
        s32 p0 = s0 + s3, p1 = s1 + s2, p2 = s1 - s2, p3 = s0 - s3;
        tmp[i * 4u + 0u] = p0 + p1;
        tmp[i * 4u + 1u] = (p3 << 1) + p2;
        tmp[i * 4u + 2u] = p0 - p1;
        tmp[i * 4u + 3u] = p3 - (p2 << 1);
    }
    for (u32 j = 0u; j < 4u; ++j) {
        s32 s0 = tmp[0u + j], s1 = tmp[4u + j], s2 = tmp[8u + j], s3 = tmp[12u + j];
        s32 p0 = s0 + s3, p1 = s1 + s2, p2 = s1 - s2, p3 = s0 - s3;
        out[0u + j]  = (s16)(p0 + p1);
        out[4u + j]  = (s16)((p3 << 1) + p2);
        out[8u + j]  = (s16)(p0 - p1);
        out[12u + j] = (s16)(p3 - (p2 << 1));
    }
}

/* Inverse 4x4 integer DCT (adds to pred and clips to u8) */
LP_H264_FN static void lp_idct4x4(const s32 in[16], s16 out[16])
{
    s32 tmp[16];
    for (u32 i = 0u; i < 4u; ++i) {
        s32 s0 = in[i * 4u + 0u], s1 = in[i * 4u + 1u], s2 = in[i * 4u + 2u], s3 = in[i * 4u + 3u];
        s32 p0 = s0 + s2, p1 = s0 - s2;
        s32 p2 = (s1 >> 1) - s3, p3 = s1 + (s3 >> 1);
        tmp[i * 4u + 0u] = p0 + p3;
        tmp[i * 4u + 1u] = p1 + p2;
        tmp[i * 4u + 2u] = p1 - p2;
        tmp[i * 4u + 3u] = p0 - p3;
    }
    for (u32 j = 0u; j < 4u; ++j) {
        s32 s0 = tmp[0u + j], s1 = tmp[4u + j], s2 = tmp[8u + j], s3 = tmp[12u + j];
        s32 p0 = s0 + s2, p1 = s0 - s2;
        s32 p2 = (s1 >> 1) - s3, p3 = s1 + (s3 >> 1);
        out[0u + j]  = (s16)((p0 + p3 + 32) >> 6);
        out[4u + j]  = (s16)((p1 + p2 + 32) >> 6);
        out[8u + j]  = (s16)((p1 - p2 + 32) >> 6);
        out[12u + j] = (s16)((p0 - p3 + 32) >> 6);
    }
}

/* 4x4 Hadamard transform (forward: shift=1, inverse: shift=0) */
LP_H264_FN static void lp_had4x4(const s16 in[16], s32 out[16], u32 fwd)
{
    s32 tmp[16];
    for (u32 i = 0u; i < 4u; ++i) {
        s32 s0 = in[i * 4u + 0u], s1 = in[i * 4u + 1u], s2 = in[i * 4u + 2u], s3 = in[i * 4u + 3u];
        s32 p0 = s0 + s3, p1 = s1 + s2, p2 = s1 - s2, p3 = s0 - s3;
        tmp[i * 4u + 0u] = p0 + p1;
        tmp[i * 4u + 1u] = p3 + p2;
        tmp[i * 4u + 2u] = p0 - p1;
        tmp[i * 4u + 3u] = p3 - p2;
    }
    for (u32 j = 0u; j < 4u; ++j) {
        s32 s0 = tmp[0u + j], s1 = tmp[4u + j], s2 = tmp[8u + j], s3 = tmp[12u + j];
        s32 p0 = s0 + s3, p1 = s1 + s2, p2 = s1 - s2, p3 = s0 - s3;
        if (fwd) {
            out[0u + j]  = (p0 + p1) >> 1;
            out[4u + j]  = (p3 + p2) >> 1;
            out[8u + j]  = (p0 - p1) >> 1;
            out[12u + j] = (p3 - p2) >> 1;
        } else {
            out[0u + j]  = p0 + p1;
            out[4u + j]  = p3 + p2;
            out[8u + j]  = p0 - p1;
            out[12u + j] = p3 - p2;
        }
    }
}

/* 2x2 Hadamard transform (for Chroma DC) */
LP_H264_FN static void lp_had2x2(const s16 in[4], s32 out[4])
{
    s32 p0 = in[0] + in[1], p1 = in[0] - in[1];
    s32 p2 = in[2] + in[3], p3 = in[2] - in[3];
    out[0] = p0 + p2;
    out[1] = p1 + p3;
    out[2] = p0 - p2;
    out[3] = p1 - p3;
}

LP_H264_FN static s16 lp_quant(s32 c, s32 mf, s32 f, u32 qbits)
{
    u32 ac = (u32)(c < 0 ? -c : c);
    s32 q = (s32)(((u64)ac * (u64)(u32)mf + (u64)(u32)f) >> qbits);
    if (q > 2047) q = 2047;
    return (s16)(c < 0 ? -q : q);
}

/* Standard ITU-T H.264 CAVLC residual block encoder.
 * max_n: 16 (Luma DC), 15 (Luma/Chroma AC), or 4 (Chroma DC).
 * nC: -1 for Chroma DC, else >= 0.
 * Returns total non-zero coefficients encoded.
 */
LP_H264_FN static u32 lp_cavlc_block(lp_h264_t *h, lp_bs_t *bs, const s16 *lvl, u32 max_n, s32 nC)
{
    s16 nz_val[16];
    u8  nz_pos[16];
    u32 tc = 0u;
    for (u32 i = 0u; i < max_n; ++i) {
        if (lvl[i] != 0) {
            nz_val[tc] = lvl[i];
            nz_pos[tc] = (u8)i;
            tc += 1u;
        }
    }
    u32 t1 = 0u;
    for (s32 i = (s32)tc - 1; i >= 0 && t1 < 3u; --i) {
        if (nz_val[i] == 1 || nz_val[i] == -1) t1 += 1u;
        else break;
    }

    /* 1. coeff_token */
    if (nC < 0) {
        const u16 *ct = (const u16 *)(h->tbl + LP_T_CT_CDC_OFF);
        u16 e = ct[tc * 4u + t1];
        lp_bs_put_bits(bs, e & 0xFFu, e >> 8);
    } else if (nC >= 8) {
        /* Fixed 6-bit FLC for nC >= 8 */
        if (tc == 0u) lp_bs_put_bits(bs, 3u, 6u);
        else lp_bs_put_bits(bs, ((tc - 1u) << 2) | t1, 6u);
    } else {
        u32 tid = (nC < 2) ? 0u : ((nC < 4) ? 1u : 2u);
        const u16 *ct = (const u16 *)(h->tbl + LP_T_CT_OFF);
        u16 e = ct[tid * 68u + tc * 4u + t1];
        lp_bs_put_bits(bs, e & 0xFFu, e >> 8);
    }
    if (tc == 0u) return 0u;

    /* 2. TrailingOnes sign flags (reverse order) */
    for (u32 i = 0u; i < t1; ++i) {
        lp_bs_put_bits(bs, nz_val[tc - 1u - i] < 0 ? 1u : 0u, 1u);
    }

    /* 3. Remaining non-zero levels (reverse order) */
    u32 suf_len = (tc > 10u && t1 < 3u) ? 1u : 0u;
    for (s32 i = (s32)(tc - t1) - 1; i >= 0; --i) {
        s32 lv = nz_val[i];
        u32 code = (lv > 0) ? (u32)((lv << 1) - 2) : (u32)((-lv << 1) - 1);
        if (i == (s32)(tc - t1) - 1 && t1 < 3u) code -= 2u;

        if (suf_len == 0u) {
            if (code < 14u) {
                lp_bs_put_bits(bs, 1u, code + 1u);
            } else if (code < 30u) {
                lp_bs_put_bits(bs, 1u, 15u);
                lp_bs_put_bits(bs, code - 14u, 4u);
            } else {
                u32 esc = code - 30u;
                lp_bs_put_bits(bs, 1u, 16u);
                lp_bs_put_bits(bs, esc, 12u);
            }
        } else if ((code >> suf_len) < 15u) {
            u32 pre = code >> suf_len;
            lp_bs_put_bits(bs, 1u, pre + 1u);
            lp_bs_put_bits(bs, code & ((1u << suf_len) - 1u), suf_len);
        } else {
            u32 esc = code - (15u << suf_len);
            lp_bs_put_bits(bs, 1u, 16u);
            lp_bs_put_bits(bs, esc, 12u);
        }

        if (suf_len == 0u) suf_len = 1u;
        s32 abslv = lv < 0 ? -lv : lv;
        if (abslv > (s32)(3u << (suf_len - 1u)) && suf_len < 6u) suf_len += 1u;
    }

    /* 4. total_zeros */
    u32 total_zeros = (u32)nz_pos[tc - 1u] + 1u - tc;
    if (tc < max_n) {
        if (max_n == 4u) {
            const u16 *tz = (const u16 *)(h->tbl + LP_T_TZ_CDC_OFF);
            u16 e = tz[(tc - 1u) * 4u + total_zeros];
            lp_bs_put_bits(bs, e & 0xFFu, e >> 8);
        } else {
            const u16 *tz = (const u16 *)(h->tbl + LP_T_TZ_OFF);
            u16 e = tz[(tc - 1u) * 16u + total_zeros];
            lp_bs_put_bits(bs, e & 0xFFu, e >> 8);
        }
    }

    /* 5. run_before */
    u32 zeros_left = total_zeros;
    const u16 *rb = (const u16 *)(h->tbl + LP_T_RB_OFF);
    for (s32 i = (s32)tc - 1; i > 0 && zeros_left > 0u; --i) {
        u32 run = (u32)nz_pos[i] - (u32)nz_pos[i - 1] - 1u;
        u32 zl_idx = (zeros_left > 7u) ? 6u : (zeros_left - 1u);
        u16 e = rb[zl_idx * 16u + run];
        lp_bs_put_bits(bs, e & 0xFFu, e >> 8);
        zeros_left -= run;
    }
    return tc;
}

LP_H264_FN static void lp_h264_init(lp_h264_t *h)
{
    lp_h264_fill_tables((u32 *)h->tbl);

    /* Build SPS NAL (without start code) */
    lp_bs_t bs;
    lp_bs_init(&bs, h->sps, sizeof(h->sps), 1u);
    lp_bs_put_byte(&bs, 0x67u);
    bs.zero_cnt = 0u;
    lp_bs_put_bits(&bs, 66u, 8u);   /* profile_idc = Baseline */
    lp_bs_put_bits(&bs, 0xC0u, 8u); /* constraint_set0=1, constraint_set1=1 */
    lp_bs_put_bits(&bs, 21u, 8u);   /* level_idc = 2.1 */
    lp_bs_ue(&bs, 0u);              /* sps_id */
    lp_bs_ue(&bs, 0u);              /* log2_max_frame_num_minus4 */
    lp_bs_ue(&bs, 2u);              /* pic_order_cnt_type = 2 */
    lp_bs_ue(&bs, 0u);              /* max_num_ref_frames */
    lp_bs_put_bits(&bs, 0u, 1u);    /* gaps_in_frame_num_value_allowed_flag */
    lp_bs_ue(&bs, LP_H264_MB_W - 1u);
    lp_bs_ue(&bs, LP_H264_MB_H - 1u);
    lp_bs_put_bits(&bs, 1u, 1u);    /* frame_mbs_only_flag */
    lp_bs_put_bits(&bs, 1u, 1u);    /* direct_8x8_inference_flag */
    lp_bs_put_bits(&bs, 0u, 1u);    /* frame_cropping_flag */
    lp_bs_put_bits(&bs, 0u, 1u);    /* vui_parameters_present_flag */
    lp_bs_rbsp_trail(&bs);
    h->sps_len = bs.pos;

    /* Build PPS NAL (without start code) */
    lp_bs_init(&bs, h->pps, sizeof(h->pps), 1u);
    lp_bs_put_byte(&bs, 0x68u);
    bs.zero_cnt = 0u;
    lp_bs_ue(&bs, 0u);              /* pps_id */
    lp_bs_ue(&bs, 0u);              /* sps_id */
    lp_bs_put_bits(&bs, 0u, 1u);    /* entropy_coding_mode_flag = CAVLC */
    lp_bs_put_bits(&bs, 0u, 1u);    /* bottom_field_pic_order_in_frame_present_flag */
    lp_bs_ue(&bs, 0u);              /* num_slice_groups_minus1 */
    lp_bs_ue(&bs, 0u);              /* num_ref_idx_l0_default_active_minus1 */
    lp_bs_ue(&bs, 0u);              /* num_ref_idx_l1_default_active_minus1 */
    lp_bs_put_bits(&bs, 0u, 1u);    /* weighted_pred_flag */
    lp_bs_put_bits(&bs, 0u, 2u);    /* weighted_bipred_idc */
    lp_bs_se(&bs, 2);               /* pic_init_qp_minus26 = +2 -> QP 28 */
    lp_bs_se(&bs, 0);               /* pic_init_qs_minus26 */
    lp_bs_se(&bs, 0);               /* chroma_qp_index_offset */
    lp_bs_put_bits(&bs, 1u, 1u);    /* deblocking_filter_control_present_flag */
    lp_bs_put_bits(&bs, 0u, 1u);    /* constrained_intra_pred_flag */
    lp_bs_put_bits(&bs, 0u, 1u);    /* redundant_pic_cnt_present_flag */
    lp_bs_rbsp_trail(&bs);
    h->pps_len = bs.pos;
}

/* Encode one 352x240 I420 frame as an IDR NAL (raw NAL bytes, no length prefix).
 * Returns encoded byte length (0 on overflow). */
LP_H264_FN static u32 lp_h264_encode_frame(
    lp_h264_t *h, const u8 *y_in, const u8 *u_in, const u8 *v_in,
    u32 frame_idx, u8 *out, u32 cap)
{
    lp_bs_t bs;
    lp_bs_init(&bs, out, cap, 1u);

    /* IDR Slice NAL header */
    lp_bs_put_byte(&bs, 0x65u);
    bs.zero_cnt = 0u;
    lp_bs_ue(&bs, 0u);              /* first_mb_in_slice */
    lp_bs_ue(&bs, 2u);              /* slice_type = I */
    lp_bs_ue(&bs, 0u);              /* pps_id */
    lp_bs_put_bits(&bs, 0u, 4u);    /* frame_num */
    lp_bs_ue(&bs, frame_idx & 1u);  /* idr_pic_id */
    lp_bs_put_bits(&bs, 0u, 1u);    /* no_output_of_prior_pics_flag */
    lp_bs_put_bits(&bs, 0u, 1u);    /* long_term_reference_flag */
    lp_bs_se(&bs, 0);               /* slice_qp_delta */
    lp_bs_ue(&bs, 1u);              /* disable_deblocking_filter_idc = 1 (OFF) */

    for (u32 mby = 0u; mby < LP_H264_MB_H; ++mby) {
        for (u32 mbx = 0u; mbx < LP_H264_MB_W; ++mbx) {
            u32 x0 = mbx << 4, y0 = mby << 4;
            u8 pred_y[256];
            u8 pred_mode = 2u; /* DC */

            /* Compute DC value */
            u32 dc_val = 128u;
            if (mbx > 0u && mby > 0u) {
                u32 sum = 16u;
                for (u32 k = 0u; k < 16u; ++k) sum += h->rec_top_y[x0 + k] + h->rec_left_y[k];
                dc_val = sum >> 5;
            } else if (mby > 0u) {
                u32 sum = 8u;
                for (u32 k = 0u; k < 16u; ++k) sum += h->rec_top_y[x0 + k];
                dc_val = sum >> 4;
            } else if (mbx > 0u) {
                u32 sum = 8u;
                for (u32 k = 0u; k < 16u; ++k) sum += h->rec_left_y[k];
                dc_val = sum >> 4;
            }

            /* Pick best of DC (2), Vertical (0), Horizontal (1) by SAD */
            u32 best_sad = 0u;
            for (u32 r = 0u; r < 16u; ++r) {
                const u8 *sr = y_in + (y0 + r) * LP_H264_W + x0;
                for (u32 c = 0u; c < 16u; ++c) {
                    s32 d = (s32)sr[c] - (s32)dc_val;
                    best_sad += (u32)(d < 0 ? -d : d);
                }
            }
            if (mby > 0u) {
                u32 sad_v = 0u;
                for (u32 r = 0u; r < 16u; ++r) {
                    const u8 *sr = y_in + (y0 + r) * LP_H264_W + x0;
                    for (u32 c = 0u; c < 16u; ++c) {
                        s32 d = (s32)sr[c] - (s32)h->rec_top_y[x0 + c];
                        sad_v += (u32)(d < 0 ? -d : d);
                    }
                }
                if (sad_v < best_sad) { best_sad = sad_v; pred_mode = 0u; }
            }
            if (mbx > 0u) {
                u32 sad_h = 0u;
                for (u32 r = 0u; r < 16u; ++r) {
                    const u8 *sr = y_in + (y0 + r) * LP_H264_W + x0;
                    u8 lv = h->rec_left_y[r];
                    for (u32 c = 0u; c < 16u; ++c) {
                        s32 d = (s32)sr[c] - (s32)lv;
                        sad_h += (u32)(d < 0 ? -d : d);
                    }
                }
                if (sad_h < best_sad) { pred_mode = 1u; }
            }

            /* Fill winning Luma prediction block */
            for (u32 r = 0u; r < 16u; ++r) {
                for (u32 c = 0u; c < 16u; ++c) {
                    if (pred_mode == 0u) pred_y[r * 16u + c] = h->rec_top_y[x0 + c];
                    else if (pred_mode == 1u) pred_y[r * 16u + c] = h->rec_left_y[r];
                    else pred_y[r * 16u + c] = (u8)dc_val;
                }
            }

            /* 16 Luma 4x4 DCTs + Luma DC extraction */
            s16 y_dc_raw[16];
            s16 y_ac_q[16][15];
            u32 cbp_luma = 0u;
            for (u32 idx = 0u; idx < 16u; ++idx) {
                u32 bx, by;
                lp_blk4_xy(idx, &bx, &by);
                s16 res[16], dct[16];
                for (u32 r = 0u; r < 4u; ++r) {
                    const u8 *sr = y_in + (y0 + by * 4u + r) * LP_H264_W + x0 + bx * 4u;
                    const u8 *pr = pred_y + (by * 4u + r) * 16u + bx * 4u;
                    for (u32 c = 0u; c < 4u; ++c) res[r * 4u + c] = (s16)((s32)sr[c] - (s32)pr[c]);
                }
                lp_dct4x4(res, dct);
                y_dc_raw[by * 4u + bx] = dct[0];
                for (u32 k = 1u; k < 16u; ++k) {
                    u32 rp = lp_zz(k);
                    s16 q = lp_quant(dct[rp], lp_mf(rp), LP_Q_F, LP_QBITS);
                    y_ac_q[idx][k - 1u] = q;
                    if (q != 0) cbp_luma = 15u;
                }
            }

            /* Luma DC 4x4 Hadamard + Quantize */
            s32 y_dc_had[16];
            s16 y_dc_q[16];
            lp_had4x4(y_dc_raw, y_dc_had, 1u);
            for (u32 k = 0u; k < 16u; ++k) {
                y_dc_q[k] = lp_quant(y_dc_had[lp_zz(k)], 8064, LP_Q_FDC, LP_QBITS + 1u);
            }

            /* Chroma U and V (8x8 each, Intra_Chroma_DC mode 0) */
            u32 cx0 = mbx << 3, cy0 = mby << 3;
            u8 pred_c[2][64];
            s16 c_dc_q[2][4];
            s16 c_ac_q[2][4][15];
            u32 has_c_dc = 0u, has_c_ac = 0u;

            for (u32 ch = 0u; ch < 2u; ++ch) {
                const u8 *cin = (ch == 0u) ? u_in : v_in;
                const u8 *ctop = (ch == 0u) ? h->rec_top_u : h->rec_top_v;
                const u8 *cleft = (ch == 0u) ? h->rec_left_u : h->rec_left_v;
                u32 t0 = 0u, t1 = 0u, l0 = 0u, l1 = 0u;
                if (mby > 0u) {
                    for (u32 k = 0u; k < 4u; ++k) { t0 += ctop[cx0 + k]; t1 += ctop[cx0 + 4u + k]; }
                }
                if (mbx > 0u) {
                    for (u32 k = 0u; k < 4u; ++k) { l0 += cleft[k]; l1 += cleft[4u + k]; }
                }
                /* ITU-T H.264 8.3.4.1 exact Chroma DC per 4x4 quadrant */
                u8 qdc[4];
                if (mbx > 0u && mby > 0u) {
                    qdc[0] = (u8)((t0 + l0 + 4u) >> 3);
                    qdc[1] = (u8)((t1 + 2u) >> 2);
                    qdc[2] = (u8)((l1 + 2u) >> 2);
                    qdc[3] = (u8)((t1 + l1 + 4u) >> 3);
                } else if (mby > 0u) {
                    qdc[0] = qdc[2] = (u8)((t0 + 2u) >> 2);
                    qdc[1] = qdc[3] = (u8)((t1 + 2u) >> 2);
                } else if (mbx > 0u) {
                    qdc[0] = qdc[1] = (u8)((l0 + 2u) >> 2);
                    qdc[2] = qdc[3] = (u8)((l1 + 2u) >> 2);
                } else {
                    qdc[0] = qdc[1] = qdc[2] = qdc[3] = 128u;
                }

                s16 dc_raw[4];
                for (u32 b = 0u; b < 4u; ++b) {
                    u32 bx = b & 1u, by = b >> 1;
                    u8 pv = qdc[b];
                    s16 res[16], dct[16];
                    for (u32 r = 0u; r < 4u; ++r) {
                        const u8 *sr = cin + (cy0 + by * 4u + r) * (LP_H264_W / 2u) + cx0 + bx * 4u;
                        for (u32 c = 0u; c < 4u; ++c) {
                            pred_c[ch][(by * 4u + r) * 8u + bx * 4u + c] = pv;
                            res[r * 4u + c] = (s16)((s32)sr[c] - (s32)pv);
                        }
                    }
                    lp_dct4x4(res, dct);
                    dc_raw[b] = dct[0];
                    for (u32 k = 1u; k < 16u; ++k) {
                        u32 rp = lp_zz(k);
                        s16 q = lp_quant(dct[rp], lp_mf(rp), LP_Q_F, LP_QBITS);
                        c_ac_q[ch][b][k - 1u] = q;
                        if (q != 0) has_c_ac = 1u;
                    }
                }
                s32 dc_had[4];
                lp_had2x2(dc_raw, dc_had);
                for (u32 k = 0u; k < 4u; ++k) {
                    s16 q = lp_quant(dc_had[k], 8064, LP_Q_FDC, LP_QBITS + 1u);
                    c_dc_q[ch][k] = q;
                    if (q != 0) has_c_dc = 1u;
                }
            }

            u32 cbp_chroma = has_c_ac ? 2u : (has_c_dc ? 1u : 0u);
            u32 mb_type = 1u + (u32)pred_mode + (cbp_chroma << 2) + (cbp_luma ? 12u : 0u);

            /* Write MB header */
            lp_bs_ue(&bs, mb_type);
            lp_bs_ue(&bs, 0u); /* intra_chroma_pred_mode = DC */
            lp_bs_se(&bs, 0);  /* mb_qp_delta = 0 */

            /* Write Luma DC CAVLC (nC from top/left of 4x4 block 0) */
            s32 nc_dc = 0;
            if (mbx > 0u && mby > 0u) nc_dc = (s32)((h->nz_left_y[0] + h->nz_top_y[mbx * 4u] + 1u) >> 1);
            else if (mby > 0u) nc_dc = (s32)h->nz_top_y[mbx * 4u];
            else if (mbx > 0u) nc_dc = (s32)h->nz_left_y[0];
            lp_cavlc_block(h, &bs, y_dc_q, 16u, nc_dc);

            /* Write Luma AC CAVLC & maintain nz_cache[4][4] */
            u8 nz_cur_y[16];
            for (u32 i = 0u; i < 16u; ++i) nz_cur_y[i] = 0u;
            if (cbp_luma) {
                for (u32 idx = 0u; idx < 16u; ++idx) {
                    u32 bx, by;
                    lp_blk4_xy(idx, &bx, &by);
                    s32 nc = 0;
                    u32 has_l = (bx > 0u) || (mbx > 0u);
                    u32 has_t = (by > 0u) || (mby > 0u);
                    u32 nl = (bx > 0u) ? nz_cur_y[by * 4u + bx - 1u] : (mbx > 0u ? h->nz_left_y[by] : 0u);
                    u32 nt = (by > 0u) ? nz_cur_y[(by - 1u) * 4u + bx] : (mby > 0u ? h->nz_top_y[mbx * 4u + bx] : 0u);
                    if (has_l && has_t) nc = (s32)((nl + nt + 1u) >> 1);
                    else if (has_t) nc = (s32)nt;
                    else if (has_l) nc = (s32)nl;
                    nz_cur_y[by * 4u + bx] = (u8)lp_cavlc_block(h, &bs, y_ac_q[idx], 15u, nc);
                }
            }
            for (u32 k = 0u; k < 4u; ++k) {
                h->nz_top_y[mbx * 4u + k] = nz_cur_y[12u + k];
                h->nz_left_y[k] = nz_cur_y[k * 4u + 3u];
            }

            /* Write Chroma DC CAVLC */
            if (cbp_chroma >= 1u) {
                lp_cavlc_block(h, &bs, c_dc_q[0], 4u, -1);
                lp_cavlc_block(h, &bs, c_dc_q[1], 4u, -1);
            }

            /* Write Chroma AC CAVLC */
            for (u32 ch = 0u; ch < 2u; ++ch) {
                u8 *ntop = (ch == 0u) ? h->nz_top_u : h->nz_top_v;
                u8 *nleft = (ch == 0u) ? h->nz_left_u : h->nz_left_v;
                u8 ncur[4] = { 0u, 0u, 0u, 0u };
                if (cbp_chroma == 2u) {
                    for (u32 b = 0u; b < 4u; ++b) {
                        u32 bx = b & 1u, by = b >> 1;
                        u32 has_l = (bx > 0u) || (mbx > 0u);
                        u32 has_t = (by > 0u) || (mby > 0u);
                        u32 nl = (bx > 0u) ? ncur[by * 2u + bx - 1u] : (mbx > 0u ? nleft[by] : 0u);
                        u32 nt = (by > 0u) ? ncur[(by - 1u) * 2u + bx] : (mby > 0u ? ntop[mbx * 2u + bx] : 0u);
                        s32 nc = 0;
                        if (has_l && has_t) nc = (s32)((nl + nt + 1u) >> 1);
                        else if (has_t) nc = (s32)nt;
                        else if (has_l) nc = (s32)nl;
                        ncur[b] = (u8)lp_cavlc_block(h, &bs, c_ac_q[ch][b], 15u, nc);
                    }
                }
                ntop[mbx * 2u + 0u] = ncur[2];
                ntop[mbx * 2u + 1u] = ncur[3];
                nleft[0] = ncur[1];
                nleft[1] = ncur[3];
            }

            /* Reconstruct bottom & right borders (exact match to H.264 decoder!) */
            s16 y_dc_unzz[16];
            for (u32 k = 0u; k < 16u; ++k) y_dc_unzz[lp_zz(k)] = y_dc_q[k];
            s32 y_dc_ih[16];
            lp_had4x4(y_dc_unzz, y_dc_ih, 0u);
            /* Dequant Luma DC: (y_dc_ih * V0 * 2^(qp_div6 - 2)) = y_dc_ih * 16 * 4 = y_dc_ih << 6 */
            for (u32 idx = 0u; idx < 16u; ++idx) {
                u32 bx, by;
                lp_blk4_xy(idx, &bx, &by);
                /* Only need blocks on right edge (bx==3) or bottom edge (by==3) for border reconstruction! */
                if (bx < 3u && by < 3u) continue;
                s32 dq[16];
                dq[0] = y_dc_ih[by * 4u + bx] << 6;
                for (u32 k = 1u; k < 16u; ++k) {
                    u32 rp = lp_zz(k);
                    dq[rp] = (s32)y_ac_q[idx][k - 1u] * lp_dq(rp);
                }
                s16 diff[16];
                lp_idct4x4(dq, diff);
                if (by == 3u) {
                    for (u32 c = 0u; c < 4u; ++c) {
                        u8 pv = pred_y[15u * 16u + bx * 4u + c];
                        h->rec_top_y[x0 + bx * 4u + c] = lp_clip_u8((s32)pv + (s32)diff[12u + c]);
                    }
                }
                if (bx == 3u) {
                    for (u32 r = 0u; r < 4u; ++r) {
                        u8 pv = pred_y[(by * 4u + r) * 16u + 15u];
                        h->rec_left_y[by * 4u + r] = lp_clip_u8((s32)pv + (s32)diff[r * 4u + 3u]);
                    }
                }
            }

            /* Reconstruct Chroma U/V borders */
            for (u32 ch = 0u; ch < 2u; ++ch) {
                u8 *ctop = (ch == 0u) ? h->rec_top_u : h->rec_top_v;
                u8 *cleft = (ch == 0u) ? h->rec_left_u : h->rec_left_v;
                s32 c_dc_ih[4];
                lp_had2x2(c_dc_q[ch], c_dc_ih);
                /* Chroma DC dequant at QP=28 (qp_div6=4): (c_dc_ih * V0 * 2^(4-1)) = c_dc_ih * 16 * 8 = << 7 */
                for (u32 b = 0u; b < 4u; ++b) {
                    u32 bx = b & 1u, by = b >> 1;
                    if (bx == 0u && by == 0u) continue;
                    s32 dq[16];
                    dq[0] = c_dc_ih[b] << 7;
                    for (u32 k = 1u; k < 16u; ++k) {
                        u32 rp = lp_zz(k);
                        dq[rp] = (s32)c_ac_q[ch][b][k - 1u] * lp_dq(rp);
                    }
                    s16 diff[16];
                    lp_idct4x4(dq, diff);
                    if (by == 1u) {
                        for (u32 c = 0u; c < 4u; ++c) {
                            u8 pv = pred_c[ch][7u * 8u + bx * 4u + c];
                            ctop[cx0 + bx * 4u + c] = lp_clip_u8((s32)pv + (s32)diff[12u + c]);
                        }
                    }
                    if (bx == 1u) {
                        for (u32 r = 0u; r < 4u; ++r) {
                            u8 pv = pred_c[ch][(by * 4u + r) * 8u + 7u];
                            cleft[by * 4u + r] = lp_clip_u8((s32)pv + (s32)diff[r * 4u + 3u]);
                        }
                    }
                }
            }
        }
    }

    lp_bs_rbsp_trail(&bs);
    return bs.overflow ? 0u : bs.pos;
}

/* --------------------------------------------------------------------------
 * ISO BMFF MP4 Muxer (ftyp + mdat + moov with avc1/avcC & orientation matrix)
 * -------------------------------------------------------------------------- */
LP_H264_FN static void lp_be16(u8 *p, u32 v)
{
    p[0] = (u8)(v >> 8); p[1] = (u8)v;
}

LP_H264_FN static void lp_be32(u8 *p, u32 v)
{
    p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v;
}

LP_H264_FN static u32 lp_box_open(u8 *b, u32 pos, u32 fourcc)
{
    lp_be32(b + pos, 0u);
    lp_be32(b + pos + 4u, fourcc);
    return pos + 8u;
}

LP_H264_FN static void lp_box_close(u8 *b, u32 start, u32 end)
{
    lp_be32(b + start, end - start);
}

/* Append `moov` box right after `ftyp` + `mdat` (already written in `mp4[0..mdat_end]`).
 * mdat_data_off = offset of first AVCC sample inside mp4 (typically 32 = 24 ftyp + 8 mdat hdr).
 * Returns total MP4 size in bytes. */
LP_H264_FN static u32 lp_mp4_finish(
    const lp_h264_t *h, u8 *b, u32 pos, u32 mdat_data_off,
    u32 n_frames, u32 ori)
{
    u32 total_dur = 0u;
    for (u32 i = 0u; i < n_frames; ++i) total_dur += h->sample_dur[i];
    if (total_dur == 0u) total_dur = n_frames * 50u;

    /* Helper: zero fill n bytes */
    u32 moov_s = pos; pos = lp_box_open(b, pos, 0x6D6F6F76u); /* moov */

    /* mvhd (108 bytes) */
    u32 mvhd_s = pos; pos = lp_box_open(b, pos, 0x6D766864u);
    for (u32 i = 0u; i < 100u; ++i) b[pos + i] = 0u;
    lp_be32(b + pos + 12u, 1000u);       /* timescale = 1000 (ms) */
    lp_be32(b + pos + 16u, total_dur);   /* duration */
    lp_be32(b + pos + 20u, 0x00010000u); /* rate 1.0 */
    lp_be16(b + pos + 24u, 0x0100u);     /* volume 1.0 */
    lp_be32(b + pos + 36u, 0x00010000u); /* unity matrix */
    lp_be32(b + pos + 52u, 0x00010000u);
    lp_be32(b + pos + 68u, 0x40000000u);
    lp_be32(b + pos + 96u, 2u);          /* next_track_id */
    pos += 100u;
    lp_box_close(b, mvhd_s, pos);

    /* trak */
    u32 trak_s = pos; pos = lp_box_open(b, pos, 0x7472616Bu);

    /* tkhd (92 bytes) */
    u32 tkhd_s = pos; pos = lp_box_open(b, pos, 0x746B6864u);
    for (u32 i = 0u; i < 84u; ++i) b[pos + i] = 0u;
    b[pos + 3u] = 3u;                    /* flags = enabled | in_movie */
    lp_be32(b + pos + 12u, 1u);          /* track_id */
    lp_be32(b + pos + 20u, total_dur);   /* duration */
    /* Orientation matrix (0=0, 1=90CCW/270CW, 2=90CW, 3=180) */
    if (ori == 1u) {                     /* 270 CW (90 CCW) */
        lp_be32(b + pos + 44u, 0xFFFF0000u);
        lp_be32(b + pos + 52u, 0x00010000u);
    } else if (ori == 2u) {              /* 90 CW */
        lp_be32(b + pos + 44u, 0x00010000u);
        lp_be32(b + pos + 52u, 0xFFFF0000u);
    } else if (ori == 3u) {              /* 180 */
        lp_be32(b + pos + 40u, 0xFFFF0000u);
        lp_be32(b + pos + 56u, 0xFFFF0000u);
    } else {                             /* 0 */
        lp_be32(b + pos + 40u, 0x00010000u);
        lp_be32(b + pos + 56u, 0x00010000u);
    }
    lp_be32(b + pos + 72u, 0x40000000u);
    lp_be32(b + pos + 76u, LP_H264_W << 16);
    lp_be32(b + pos + 80u, LP_H264_H << 16);
    pos += 84u;
    lp_box_close(b, tkhd_s, pos);

    /* mdia */
    u32 mdia_s = pos; pos = lp_box_open(b, pos, 0x6D646961u);

    /* mdhd (32 bytes) */
    u32 mdhd_s = pos; pos = lp_box_open(b, pos, 0x6D646864u);
    for (u32 i = 0u; i < 24u; ++i) b[pos + i] = 0u;
    lp_be32(b + pos + 12u, 1000u);       /* timescale = 1000 */
    lp_be32(b + pos + 16u, total_dur);
    lp_be16(b + pos + 20u, 0x55C4u);     /* language = und */
    pos += 24u;
    lp_box_close(b, mdhd_s, pos);

    /* hdlr */
    u32 hdlr_s = pos; pos = lp_box_open(b, pos, 0x68646C72u);
    for (u32 i = 0u; i < 25u; ++i) b[pos + i] = 0u;
    lp_be32(b + pos + 8u, 0x76696465u);  /* 'vide' */
    pos += 25u;
    lp_box_close(b, hdlr_s, pos);

    /* minf */
    u32 minf_s = pos; pos = lp_box_open(b, pos, 0x6D696E66u);

    /* vmhd */
    u32 vmhd_s = pos; pos = lp_box_open(b, pos, 0x766D6864u);
    for (u32 i = 0u; i < 12u; ++i) b[pos + i] = 0u;
    b[pos + 3u] = 1u;
    pos += 12u;
    lp_box_close(b, vmhd_s, pos);

    /* dinf -> dref -> url */
    u32 dinf_s = pos; pos = lp_box_open(b, pos, 0x64696E66u);
    u32 dref_s = pos; pos = lp_box_open(b, pos, 0x64726566u);
    lp_be32(b + pos, 0u); lp_be32(b + pos + 4u, 1u); pos += 8u;
    u32 url_s  = pos; pos = lp_box_open(b, pos, 0x75726C20u);
    lp_be32(b + pos, 1u); pos += 4u;
    lp_box_close(b, url_s, pos);
    lp_box_close(b, dref_s, pos);
    lp_box_close(b, dinf_s, pos);

    /* stbl */
    u32 stbl_s = pos; pos = lp_box_open(b, pos, 0x7374626Cu);

    /* stsd -> avc1 -> avcC */
    u32 stsd_s = pos; pos = lp_box_open(b, pos, 0x73747364u);
    lp_be32(b + pos, 0u); lp_be32(b + pos + 4u, 1u); pos += 8u;
    u32 avc1_s = pos; pos = lp_box_open(b, pos, 0x61766331u);
    for (u32 i = 0u; i < 78u; ++i) b[pos + i] = 0u;
    lp_be16(b + pos + 6u, 1u);           /* data_reference_index */
    lp_be16(b + pos + 24u, LP_H264_W);
    lp_be16(b + pos + 26u, LP_H264_H);
    lp_be32(b + pos + 28u, 0x00480000u); /* 72 dpi */
    lp_be32(b + pos + 32u, 0x00480000u);
    lp_be16(b + pos + 40u, 1u);          /* frame_count */
    lp_be16(b + pos + 74u, 0x0018u);     /* depth 24 */
    lp_be16(b + pos + 76u, 0xFFFFu);
    pos += 78u;

    /* avcC */
    u32 avcc_s = pos; pos = lp_box_open(b, pos, 0x61766343u);
    b[pos++] = 1u;                       /* configurationVersion */
    b[pos++] = h->sps[1];                /* AVCProfileIndication (66) */
    b[pos++] = h->sps[2];                /* profile_compatibility (0xC0) */
    b[pos++] = h->sps[3];                /* AVCLevelIndication (21) */
    b[pos++] = 0xFFu;                    /* lengthSizeMinusOne = 3 (4-byte NAL len) */
    b[pos++] = 0xE1u;                    /* numOfSPS = 1 */
    lp_be16(b + pos, h->sps_len); pos += 2u;
    for (u32 i = 0u; i < h->sps_len; ++i) b[pos++] = h->sps[i];
    b[pos++] = 1u;                       /* numOfPPS = 1 */
    lp_be16(b + pos, h->pps_len); pos += 2u;
    for (u32 i = 0u; i < h->pps_len; ++i) b[pos++] = h->pps[i];
    lp_box_close(b, avcc_s, pos);
    lp_box_close(b, avc1_s, pos);
    lp_box_close(b, stsd_s, pos);

    /* stts (1 entry per frame for exact real-time pacing) */
    u32 stts_s = pos; pos = lp_box_open(b, pos, 0x73747473u);
    lp_be32(b + pos, 0u); lp_be32(b + pos + 4u, n_frames); pos += 8u;
    for (u32 i = 0u; i < n_frames; ++i) {
        lp_be32(b + pos, 1u);
        lp_be32(b + pos + 4u, h->sample_dur[i]);
        pos += 8u;
    }
    lp_box_close(b, stts_s, pos);

    /* stss (all frames are IDR keyframes) */
    u32 stss_s = pos; pos = lp_box_open(b, pos, 0x73747373u);
    lp_be32(b + pos, 0u); lp_be32(b + pos + 4u, n_frames); pos += 8u;
    for (u32 i = 0u; i < n_frames; ++i) {
        lp_be32(b + pos, i + 1u);
        pos += 4u;
    }
    lp_box_close(b, stss_s, pos);

    /* stsc (1 chunk holding all n_frames samples) */
    u32 stsc_s = pos; pos = lp_box_open(b, pos, 0x73747363u);
    lp_be32(b + pos, 0u); lp_be32(b + pos + 4u, 1u); pos += 8u;
    lp_be32(b + pos, 1u); lp_be32(b + pos + 4u, n_frames); lp_be32(b + pos + 8u, 1u); pos += 12u;
    lp_box_close(b, stsc_s, pos);

    /* stsz */
    u32 stsz_s = pos; pos = lp_box_open(b, pos, 0x7374737Au);
    lp_be32(b + pos, 0u); lp_be32(b + pos + 4u, 0u); lp_be32(b + pos + 8u, n_frames); pos += 12u;
    for (u32 i = 0u; i < n_frames; ++i) {
        lp_be32(b + pos, h->sample_sz[i]);
        pos += 4u;
    }
    lp_box_close(b, stsz_s, pos);

    /* stco (single chunk at mdat_data_off) */
    u32 stco_s = pos; pos = lp_box_open(b, pos, 0x7374636Fu);
    lp_be32(b + pos, 0u); lp_be32(b + pos + 4u, 1u); pos += 8u;
    lp_be32(b + pos, mdat_data_off); pos += 4u;
    lp_box_close(b, stco_s, pos);

    lp_box_close(b, stbl_s, pos);
    lp_box_close(b, minf_s, pos);
    lp_box_close(b, mdia_s, pos);
    lp_box_close(b, trak_s, pos);
    lp_box_close(b, moov_s, pos);
    return pos;
}

/* Write ftyp (24 bytes) + mdat header (8 bytes) at start of mp4 buffer. Returns offset 32. */
LP_H264_FN static u32 lp_mp4_begin(u8 *b)
{
    lp_be32(b +  0u, 24u);
    lp_be32(b +  4u, 0x66747970u); /* ftyp */
    lp_be32(b +  8u, 0x69736F6Du); /* isom */
    lp_be32(b + 12u, 0x00000200u); /* minor */
    lp_be32(b + 16u, 0x69736F6Du); /* isom */
    lp_be32(b + 20u, 0x6D703432u); /* mp42 */
    lp_be32(b + 24u, 8u);          /* mdat size (patched later) */
    lp_be32(b + 28u, 0x6D646174u); /* mdat */
    return 32u;
}
