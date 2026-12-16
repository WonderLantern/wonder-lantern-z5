"""Generate pxs_jpeg_tables.inc: the constant tables of the in-camera JPEG writer as plain u32 stores.

    python -B research/pixel-shift/jpeg/make_jpeg_tables.py [--quality 92] [--ev 0.0]

Module heap-image code must not read .rodata (research/imgscan), so the tables are emitted as one function that
stores them word by word into a workspace blob (PXJ_BLOB_* offsets):
  zigzag[64]          natural index of zigzag position k
  dqt_l[64], dqt_c[64] quant tables in zigzag order (as written to DQT)
  rq_l[64], rq_c[64]  u16 reciprocals, natural order: round(2^16 / (8 * q)) for the islow FDCT (output x8)
  huff: bits[16] + vals for DC-L (12), AC-L (162), DC-C (12), AC-C (162)  (ITU T.81 Annex K)
  tone[256]           u16 thresholds: output level o is used for linear input (Q14, 0..16383) >= tone[o]
  rgb_cam[9]          s16 Q12 camera RGB (white balanced) -> linear sRGB, from the DNG ColorMatrix1
"""
import argparse
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent

STD_L = [16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56,
         14, 17, 22, 29, 51, 87, 80, 62, 18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92,
         49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99]
STD_C = [17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99,
         47, 66, 99, 99, 99, 99, 99, 99] + [99] * 32
ZZ = [0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14,
      21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60,
      61, 54, 47, 55, 62, 63]
DC_L_BITS = [0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0]
DC_C_BITS = [0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0]
DC_VALS = list(range(12))
AC_L_BITS = [0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d]
AC_L_VALS = [
    0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14,
    0x32, 0x81, 0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09,
    0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a,
    0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65,
    0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88,
    0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9,
    0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca,
    0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea,
    0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa]
AC_C_BITS = [0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77]
AC_C_VALS = [
    0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32,
    0x81, 0x08, 0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1, 0x0a, 0x16,
    0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38, 0x39,
    0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64,
    0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86,
    0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7,
    0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8,
    0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9,
    0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa]

# Nikon Z 5 ColorMatrix1 (D65), the same numbers pxs_build_dng_header writes
CM1 = np.array([[8092, -2673, -647], [-4789, 12770, 2236], [-637, 1326, 6164]]) / 10000.0
XYZ_SRGB = np.array([[0.412453, 0.357580, 0.180423], [0.212671, 0.715160, 0.072169], [0.019334, 0.119193, 0.950227]])


def scaled_q(tbl, quality):
    s = 5000 // quality if quality < 50 else 200 - quality * 2
    return [min(255, max(1, (v * s + 50) // 100)) for v in tbl]


def srgb(x):
    return np.where(x <= 0.0031308, 12.92 * x, 1.055 * np.power(np.maximum(x, 0), 1 / 2.4) - 0.055)


def tone_curve(x, ev):
    """Linear 0..1 -> display 0..1: exposure, a gentle film-like shoulder, sRGB encoding, mild S contrast."""
    x = x * 2.0 ** ev
    x = x / (1.0 + 0.08 * x * x)             # soft shoulder so bright areas do not clip hard
    x = x * 1.08
    y = srgb(np.clip(x, 0, 1))
    y = y - 0.025 * np.sin(2 * np.pi * y)    # light S curve; smooth, stays monotonic (slope >= 0.84)
    return np.clip(y, 0, 1)


def tone_curve_cam(x):
    """X39 (user 2026-12-12: the JPG was much darker than the DNG / camera JPEG): fitted to the camera's own JPEG
    of DSC_3869 (Picture Control Standard) against the X38 merge of the same set, by luminance percentiles.
    +2.5 EV with an extended-Reinhard shoulder (monotone, white exactly at sensor saturation), sRGB, S 0.06,
    output gamma 1.2 (deep shadows like the camera)."""
    k = 2.0 ** 2.5
    xe = x * k
    yl = xe * (1 + xe / (k * k)) / (1 + xe)
    y = srgb(np.clip(yl, 0, 1))
    y = y - 0.06 * np.sin(2 * np.pi * y)
    return np.clip(y, 0, 1) ** 1.2


# X40 (user 2026-12-12: X39 text looks grey, camera text black): anchors (linear / saturation -> 8-bit) from
# PXS_0004.DNG vs the camera JPEG DSC_3869: background p5 / p25 / p50, text ink p1 / p5 and paper, highlights.
# The camera's background p75 (72) cannot be met together with black text by any global curve (Active
# D-Lighting is local), so the subject wins. Ink 0.0416 -> 48 (camera 42 with its sharpening).
# X42 (user 2026-12-12: X40 looks closer to the camera than the ADL-off re-anchoring of X41): back to the X40
# anchors. X41's set kept for reference:
#   [(1e-5, 0), (0.00052, 2), (0.00143, 5), (0.00351, 9), (0.0222, 42), (0.0418, 46), (0.0576, 58), (0.2526, 209),
#    (0.2757, 215), (0.327, 222), (0.6, 245), (1.0, 255)]
TONE_ANCHORS = [(1e-5, 0.0), (0.00052, 4.0), (0.00163, 8.0), (0.00358, 15.0), (0.0416, 48.0), (0.0581, 68.0),
                (0.2751, 221.0), (0.6, 245.0), (1.0, 255.0)]


def pchip(x, xk, yk):
    """Monotone cubic (Fritsch-Carlson) interpolation, numpy only."""
    xk = np.asarray(xk, float); yk = np.asarray(yk, float)
    h = np.diff(xk); dlt = np.diff(yk) / h
    m = np.zeros_like(yk)
    m[0], m[-1] = dlt[0], dlt[-1]
    for i in range(1, len(xk) - 1):
        if dlt[i - 1] * dlt[i] <= 0:
            m[i] = 0.0
        else:
            w1, w2 = 2 * h[i] + h[i - 1], h[i] + 2 * h[i - 1]
            m[i] = (w1 + w2) / (w1 / dlt[i - 1] + w2 / dlt[i])
    i = np.clip(np.searchsorted(xk, x) - 1, 0, len(xk) - 2)
    t = (x - xk[i]) / h[i]
    h00 = (1 + 2 * t) * (1 - t) ** 2; h10 = t * (1 - t) ** 2; h01 = t * t * (3 - 2 * t); h11 = t * t * (t - 1)
    return h00 * yk[i] + h10 * h[i] * m[i] + h01 * yk[i + 1] + h11 * h[i] * m[i + 1]


def tone_curve_anchor(x):
    lx = np.log2(np.maximum(x, 1e-5))
    xk = [np.log2(a) for a, _ in TONE_ANCHORS]
    yk = [b for _, b in TONE_ANCHORS]
    return np.clip(pchip(lx, xk, yk), 0, 255) / 255.0


def thresholds(ev, cam=True):
    xs = np.arange(16384) / 16383.0
    ys = (tone_curve_anchor(xs) if cam else tone_curve(xs, ev)) * 255.0
    ys = np.maximum.accumulate(ys)
    th = []
    for o in range(256):
        idx = np.searchsorted(ys, o - 0.5, side='left') if o else 0
        th.append(int(min(idx, 16384)))
    return th


def chroma_sat(s0, y0, y1):
    """X44 (user 2026-12-12: dark text red-brown, camera neutral): chroma scale by luma Y (Q8, 256 = 1):
    s0 at Y <= y0, smooth step to 1 at Y >= y1. The per-channel tone curve is steep in the shadows and spreads the
    small channel differences of dark tones."""
    out = []
    for y in range(256):
        t = min(1.0, max(0.0, (y - y0) / max(1, y1 - y0)))
        t = t * t * (3 - 2 * t)
        out.append(min(255, round((s0 + (1 - s0) * t) * 256)) if t < 1 else 255)
    return out


def rgb_cam_q12():
    cam_rgb = CM1 @ XYZ_SRGB
    cam_rgb = cam_rgb / cam_rgb.sum(axis=1, keepdims=True)
    m = np.linalg.inv(cam_rgb)
    q = np.round(m * 4096).astype(int)
    for r in range(3):                       # keep rows summing to exactly 4096 (neutral stays neutral)
        q[r, r] += 4096 - q[r].sum()
    return q.flatten().tolist(), m


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--quality', type=int, default=92)
    ap.add_argument('--ev', type=float, default=0.0)
    ap.add_argument('--out', default=str(HERE / 'pxs_jpeg_tables.inc'))
    ap.add_argument('--csat-s0', type=float, default=0.5)    # X44: PC test on PXS_0006 vs DSC_3917
    ap.add_argument('--csat-y0', type=int, default=40)
    ap.add_argument('--csat-y1', type=int, default=100)
    a = ap.parse_args()
    ql, qc = scaled_q(STD_L, a.quality), scaled_q(STD_C, a.quality)   # natural order
    blob = bytearray()

    def put(name, data, width=1):
        nonlocal blob
        while len(blob) % 4:
            blob.append(0)
        off = len(blob)
        for v in data:
            blob += int(v & ((1 << (8 * width)) - 1)).to_bytes(width, 'little')
        offs.append((name, off, len(data)))

    offs = []
    put('ZZ', ZZ)
    put('DQT_L', [ql[ZZ[k]] for k in range(64)])
    put('DQT_C', [qc[ZZ[k]] for k in range(64)])
    put('RQ_L', [round(65536 / (8 * q)) for q in ql], 2)
    put('RQ_C', [round(65536 / (8 * q)) for q in qc], 2)
    put('DCL_BITS', DC_L_BITS); put('DCL_VALS', DC_VALS)
    put('ACL_BITS', AC_L_BITS); put('ACL_VALS', AC_L_VALS)
    put('DCC_BITS', DC_C_BITS); put('DCC_VALS', DC_VALS)
    put('ACC_BITS', AC_C_BITS); put('ACC_VALS', AC_C_VALS)
    put('TONE', thresholds(a.ev), 2)
    m, mf = rgb_cam_q12()
    put('RGB_CAM', m, 2)
    put('CSAT', chroma_sat(a.csat_s0, a.csat_y0, a.csat_y1), 1)
    while len(blob) % 4:
        blob.append(0)
    words = [int.from_bytes(blob[i:i + 4], 'little') for i in range(0, len(blob), 4)]
    lines = [f'/* Generated by research/pixel-shift/jpeg/make_jpeg_tables.py --quality {a.quality} (tone: tone_curve_anchor, X40 anchors) - do not edit.',
             f' * rgb_cam (camera WB RGB -> linear sRGB): {np.round(mf, 4).tolist()} */']
    for name, off, n in offs:
        lines.append(f'#define PXJ_{name} {off}u   /* {n} entries */')
    lines.append(f'#define PXJ_BLOB_SZ {len(blob)}u')
    lines.append('PXJ_FN static void pxj_fill_blob(u32 *w)')
    lines.append('{')
    for i, v in enumerate(words):
        lines.append(f'    w[{i}] = 0x{v:08X}u;')
    lines.append('}')
    Path(a.out).write_text('\n'.join(lines) + '\n', encoding='utf-8')
    print('wrote', a.out, len(blob), 'bytes,', len(words), 'stores')


if __name__ == '__main__':
    main()
