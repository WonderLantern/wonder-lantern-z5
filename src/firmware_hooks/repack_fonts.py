"""Repack the 24 stock hif UI fonts inside MAIN: share duplicates, drop unused languages, grow font 2.

    python -B research/fonts/repack_fonts.py --main <MAIN file> --out <new MAIN file>
        [--alias 5=4,8=7,12=11] [--drop 4,6,7,9,10,11 --drop-to 16] [--hans-glyphs glyphs.json]
        [--report report.json]

Z 5 C 1.50 keeps 24 fonts back to back in MAIN, 0x1076D2E9..0x10A0643C, followed directly by the pointer
table 0x10A0643C and the size table 0x10A0649C (24 words each). The boot code references the two tables only
through the literals 0x10445DB4 / 0x10445DB8, and no code references a font start directly (checked on
C 1.50, research/fonts/stock-font-inventory-2026-12-02.md). The tool therefore rewrites only that region:
the kept fonts are laid out again from the region start, the tables get the new addresses and sizes, and
the rest of the region up to the tables is zero-filled. The file size never changes and nothing outside
the region changes except the trailing module CRC (when the input carries one).

  --alias A=B   table entry A points at font B (stock pairs 4/5, 7/8, 11/12 are byte-identical).
  --drop        table entries whose font is removed; they point at --drop-to (default 16, the Latin/
                Greek/Cyrillic/Vietnamese font), so Latin text still draws in those languages.
  --hans-glyphs make_glyphs.py JSON: glyphs added to font 2 (more than 64 KiB of records is split over
                several glyph index ranges).

Input: a MAIN file as the camera update takes it (EG1650??.BIN, trailing big-endian CRC16, as produced by
z5mod patch.py) or the same without the CRC. Before writing, the font region of the input must equal the
stock C 1.50 region (SHA-256 below); anything else aborts. camera_verified: false.
"""
import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from hif import _HEADER, _runs  # noqa: E402

BASE = 0x10020000
FONT_TABLE_LITERAL, FONT_SIZES_LITERAL = 0x10445DB4, 0x10445DB8
FONT_TABLE, FONT_SIZES, COUNT = 0x10A0643C, 0x10A0649C, 24
REGION_START = 0x1076D2E9
REGION_END = FONT_TABLE                       # fonts must end before the pointer table
TABLES_END = FONT_SIZES + 4 * COUNT
STOCK_REGION_SHA256 = 'f2cbff5a3770561dae01640e4f608fe26330cb973ea64bfa786e04ca4ae4b5a0'  # REGION_START..TABLES_END
HANS = 2
LATIN = 16
MAX_RANGE_RECORDS = 0xFFFF                    # glyph offsets inside one index range are u16

FONT_NAMES = {0: 'Traditional Chinese', 1: 'language name "中文繁體"', 2: 'Simplified Chinese',
              3: 'language name "简体中文"', 4: 'Arabic/Persian', 5: 'Arabic/Persian (copy of 4)',
              6: 'Bengali', 7: 'Devanagari (Hindi/Marathi)', 8: 'Devanagari (copy of 7)', 9: 'Tamil',
              10: 'Telugu', 11: 'Thai', 12: 'Thai (copy of 11)', 13: 'Japanese',
              14: 'language name "日本語"', 15: 'Japanese (28 code points)', 16: 'Latin/Greek/Cyrillic/Vietnamese',
              17: 'Latin/Cyrillic (64 code points)', 18: 'ASCII', 19: 'ASCII', 20: 'ASCII', 21: 'ASCII',
              22: 'Korean', 23: 'language name "한글"'}


def crc16(data, crc=0):
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def word(data, address):
    return struct.unpack_from('<I', data, address - BASE)[0]


def extend_font_ranges(blob, glyphs):
    """hif.extend_font with the added records split over index ranges of at most 64 KiB each.

    Same layout rules as hif.extend_font (header, primary map, tagged maps, glyph index, feature table,
    glyph data); with records under 64 KiB the result is byte-identical to hif.extend_font.
    glyphs: {code point: encoded record bytes}.
    """
    blob = bytes(blob)
    if blob[:4] != b'hif\x01' or blob[6] != 6:
        raise ValueError('Not a mapped hif font')
    index, data = struct.unpack_from('<II', blob, 0x2C)
    features, = struct.unpack_from('<I', blob, 0x3C)
    sections, _length = struct.unpack_from('<HI', blob, _HEADER)
    descriptors = [(blob[_HEADER + 6 + 5 * i], struct.unpack_from('<I', blob, _HEADER + 7 + 5 * i)[0])
                   for i in range(sections - 1)]
    primary = _HEADER + 6 + 5 * (sections - 1)
    count, = struct.unpack_from('<H', blob, primary)
    primary_end = primary + 2 + 6 * count
    if not (primary_end <= _HEADER + min(o for _t, o in descriptors) and index < features < data):
        raise ValueError('Unexpected font section order')
    stock = list(struct.iter_unpack('<3H', blob[primary + 2:primary_end]))
    mapping = {cp: glyph + cp - first for first, glyph, run in stock for cp in range(first, first + run)}
    clash = sorted(cp for cp in glyphs if cp in mapping)
    if clash:
        raise ValueError('Glyphs already in the font: ' + ''.join(map(chr, clash)))
    ranges, = struct.unpack_from('<H', blob, index)
    cursor, last = index + 2, 0
    for _ in range(ranges):
        first, _base, span = struct.unpack_from('<HIH', blob, cursor)
        cursor += 8 + 2 * span
        last = max(last, first + span)
    if cursor != features:
        raise ValueError('Glyph index does not end at the feature table')
    records = bytearray()
    new_ranges = []                      # [first glyph, base, [offsets]]
    glyph_id = last
    for cp in sorted(glyphs):
        rec = glyphs[cp]
        if not new_ranges or len(records) + len(rec) - new_ranges[-1][1] + (len(blob) - data) > MAX_RANGE_RECORDS \
                or len(new_ranges[-1][2]) >= 0xFFFF:
            new_ranges.append([glyph_id, len(blob) - data + len(records), []])
        new_ranges[-1][2].append(len(blob) - data + len(records) - new_ranges[-1][1])
        records += rec
        mapping[cp] = glyph_id
        glyph_id += 1
    if glyph_id > 0xFFFF:
        raise ValueError('Too many glyphs for 16-bit glyph ids')
    entries = [(0, 0, 0)] * (stock[0] == (0, 0, 0)) + _runs({cp: g for cp, g in mapping.items() if cp})
    if len(entries) > 0xFFFF:
        raise ValueError('Character map has too many runs')
    cmap = struct.pack('<H', len(entries)) + b''.join(struct.pack('<3H', *e) for e in entries)
    grow_map = len(cmap) - (primary_end - primary)
    index_add = b''.join(struct.pack('<HIH', first, base, len(offs)) + struct.pack(f'<{len(offs)}H', *offs)
                         for first, base, offs in new_ranges)
    header = bytearray(blob[:primary])
    struct.pack_into('<II', header, 0x2C, index + grow_map, data + grow_map + len(index_add))
    struct.pack_into('<I', header, 0x3C, features + grow_map + len(index_add))
    for i, (_tag, offset) in enumerate(descriptors):
        struct.pack_into('<I', header, _HEADER + 7 + 5 * i, offset + grow_map)
    index_body = bytearray(blob[index:features])
    if new_ranges:
        struct.pack_into('<H', index_body, 0, ranges + len(new_ranges))
        index_body += index_add
    return (bytes(header) + cmap + blob[primary_end:index] + bytes(index_body)
            + blob[features:] + bytes(records))


def parse_pairs(text):
    out = {}
    for item in filter(None, text.split(',')):
        a, b = item.split('=')
        out[int(a)] = int(b)
    return out


def repack(main, alias, drop, drop_to, hans_glyphs):
    data = bytearray(main)
    if word(data, FONT_TABLE_LITERAL) != FONT_TABLE or word(data, FONT_SIZES_LITERAL) != FONT_SIZES:
        raise SystemExit('font table literals are not the stock C 1.50 values')
    region = bytes(data[REGION_START - BASE:TABLES_END - BASE])
    if hashlib.sha256(region).hexdigest() != STOCK_REGION_SHA256:
        raise SystemExit('font region differs from stock C 1.50; refusing to repack')
    ptr = [word(data, FONT_TABLE + 4 * i) for i in range(COUNT)]
    size = [word(data, FONT_SIZES + 4 * i) for i in range(COUNT)]
    blobs = {i: bytes(data[ptr[i] - BASE:ptr[i] - BASE + size[i]]) for i in range(COUNT)}

    target = {i: i for i in range(COUNT)}
    for a, b in alias.items():
        if blobs[a] != blobs[b]:
            raise SystemExit(f'--alias {a}={b}: fonts differ, sharing would change font {a}')
        target[a] = b
    for d in drop:
        if d in (HANS, drop_to):
            raise SystemExit(f'cannot drop font {d}')
        target[d] = drop_to
    for i in range(COUNT):                     # resolve chains (e.g. 5 -> 4 -> 16)
        seen = set()
        while target[target[i]] != target[i]:
            if i in seen:
                raise SystemExit('alias loop')
            seen.add(i)
            target[i] = target[target[i]]
    if hans_glyphs:
        blobs[HANS] = extend_font_ranges(blobs[HANS], hans_glyphs)

    kept = sorted(set(target.values()))
    address, new_ptr = REGION_START, {}
    for i in kept:
        new_ptr[i] = address
        address += len(blobs[i])
    if address > REGION_END:
        raise SystemExit(f'fonts need {address - REGION_START} bytes, region holds {REGION_END - REGION_START}')
    out_region = bytearray(REGION_END - REGION_START)
    for i in kept:
        o = new_ptr[i] - REGION_START
        out_region[o:o + len(blobs[i])] = blobs[i]
    data[REGION_START - BASE:REGION_END - BASE] = out_region
    for i in range(COUNT):
        struct.pack_into('<I', data, FONT_TABLE + 4 * i - BASE, new_ptr[target[i]])
        struct.pack_into('<I', data, FONT_SIZES + 4 * i - BASE, len(blobs[target[i]]))
    report = dict(
        region=[hex(REGION_START), hex(REGION_END)],
        used=address - REGION_START, free=REGION_END - address,
        stock_used=REGION_END - REGION_START,
        fonts=[dict(index=i, name=FONT_NAMES[i], target=target[i], address=hex(new_ptr[target[i]]),
                    size=len(blobs[target[i]]), stock_address=hex(ptr[i]), stock_size=size[i])
               for i in range(COUNT)],
        hans_added=len(hans_glyphs or {}))
    return bytes(data), report


def selfcheck(data, report):
    """Re-read the written tables and fonts from the output image."""
    for f in report['fonts']:
        a = word(data, FONT_TABLE + 4 * f['index'])
        s = word(data, FONT_SIZES + 4 * f['index'])
        assert a == int(f['address'], 16) and s == f['size']
        assert REGION_START <= a and a + s <= REGION_END
        assert data[a - BASE:a - BASE + 4] == b'hif\x01'


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--main', type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--alias', default='')
    ap.add_argument('--drop', default='')
    ap.add_argument('--drop-to', type=int, default=LATIN)
    ap.add_argument('--hans-glyphs', type=Path)
    ap.add_argument('--report', type=Path)
    a = ap.parse_args()
    if a.out.exists() or (a.report and a.report.exists()):
        raise SystemExit('output exists; not overwriting')
    raw = a.main.read_bytes()
    has_crc = crc16(raw) == 0
    body = raw[:-2] if has_crc else raw
    glyphs = None
    if a.hans_glyphs:
        j = json.loads(a.hans_glyphs.read_text(encoding='utf-8'))
        if j.get('font') != HANS:
            raise SystemExit('glyph JSON is not for font 2')
        glyphs = {ord(c): bytes.fromhex(h) for c, h in j['glyphs'].items()}
    drop = [int(x) for x in filter(None, a.drop.split(','))]
    new, report = repack(body, parse_pairs(a.alias), drop, a.drop_to, glyphs)
    selfcheck(new, report)
    changed = [i for i in range(len(body)) if body[i] != new[i]]
    if changed and not (REGION_START - BASE <= changed[0] and changed[-1] < TABLES_END - BASE):
        raise SystemExit('internal error: bytes outside the font region changed')
    out = new + struct.pack('>H', crc16(new)) if has_crc else new
    a.out.write_bytes(out)
    report.update(input=str(a.main), input_sha256=hashlib.sha256(raw).hexdigest(), crc=has_crc,
                  output_sha256=hashlib.sha256(out).hexdigest(), size=len(out),
                  changed_bytes=len(changed), alias=a.alias, drop=drop, drop_to=a.drop_to,
                  camera_verified=False)
    if a.report:
        a.report.write_text(json.dumps(report, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    if has_crc:
        # Patch report in the z5mod / research/qemu/patched_main.py format (<out>.json next to the image),
        # so the emulator can re-derive the image from stock + this one declared edit before loading it.
        lo, hi = REGION_START - BASE, TABLES_END - BASE
        patch = dict(input=dict(sha256=report['input_sha256'], size=len(raw)),
                     output=dict(sha256=report['output_sha256'], size=len(out)),
                     edits=[dict(name='font_repack', address=hex(REGION_START), offset=hex(lo),
                                 expected=body[lo:hi].hex(), replacement=new[lo:hi].hex())],
                     appends=[], features=[dict(name='font_repack')])
        path = a.out.with_name(a.out.name + '.json')
        if path.exists():
            raise SystemExit(f'{path} exists; not overwriting')
        path.write_text(json.dumps(patch) + '\n', encoding='utf-8')
    print(f"{a.out}: {len(out)} B, sha256 {report['output_sha256']}")
    print(f"fonts use {report['used']} of {report['stock_used']} B, free {report['free']} B; "
          f"{len(changed)} bytes changed; hans glyphs added {report['hans_added']}")


if __name__ == '__main__':
    main()
