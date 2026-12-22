#!/usr/bin/env python3
"""Build the Z5 extension firmware from your own copy of Nikon's Z 5 C 1.50 update.

    python patch.py --source Z_5_0150.bin --output output/

No firmware is stored in this repository. The tool checks the SHA-256 of the file
you supply, decodes its MAIN module, verifies the original bytes of every edit,
applies them, and refuses to write anything unless the result matches the firmware hash
in the release manifest. Your input file is never changed and nothing is overwritten.

Decoding uses z5mod (https://github.com/youyli03/z5mod). It is downloaded once, at
a fixed commit with checked hashes, into third_party/. Use --z5mod to point at a
checkout you already have.

Python 3.10 or newer, standard library only.
"""
import argparse
import binascii
import gzip
import hashlib
import importlib
import io
import json
import shutil
import struct
import sys
import tarfile
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
DATA = HERE / 'patch_data' / 'patches.json'
CARD_MODULE = HERE / 'card' / 'Z5APP.BIN'
THIRD_PARTY = HERE / 'third_party' / 'z5mod'
# Settings file: every user-facing feature starts off (shutter sound off, portrait display off, and the "off" bits 28,
# 29, 30 set for focal length, battery percent and portrait touch). Sound type 1 and volume 5 stay pre-selected.
MENU_DAT = struct.pack('<II', 0x4D53355A, (1 << 8) | (5 << 16) | (1 << 28) | (1 << 29) | (1 << 30))
# Output layout (since C140): the files for the card sit at the top of the result folder, the SHUTTER folder for a card
# without one sits in NEW_CARD_DIR (an existing SHUTTER folder holds the user's settings and sounds: keep it).
NEW_CARD_DIR = 'new-card-only'
RECORD_FILES = 20          # empty test-record files A:\Z5LOG\DIAG01.BIN .. DIAG20.BIN (copied with SHUTTER)
RECORD_SIZE = 0x40000
LENS_FILES, LENS_SIZE = 10, 17408   # empty lens calibration files A:\Z5LENS\Z5JL01.DAT .. Z5JL10.DAT; the camera only fills existing ones
LUT_CONVERTER = ('tools/lut_converter/Z5-LUT-Converter.html', 'Z5-LUT-Converter.html')
PC_TOOLS = (('tools/pixel_shift_merge/Z5PixelShiftMerge.exe', 'Z5PixelShiftMerge.exe'),)
MANUALS = {'zh': ('docs/manual/Z5-D39-使用说明.pdf', 'docs/manual/Z5-D39-功能介绍.pdf'),
           'en': ('docs/manual/en/Z5-D39-Guide.pdf', 'docs/manual/en/Z5-D39-Features.pdf')}
LICENSE_FILES = (('licenses/LUT-NextZ5-MIT.txt', 'licenses/LUT-1-9-NextZ5-MIT.txt'),)
# Stock MAIN alone, for going back to stock without re-flashing the EX sub-processor (see RESTORE_NOTE).
RESTORE_DIR = 'restore-stock-MAIN'
RESTORE_NOTE = """恢复原厂 MAIN（Restore stock MAIN） / English below

本文件夹的 EG165050.BIN 是尼康 Z 5 C 1.50 的原厂 MAIN 模块，从你自己的 Z_5_0150.bin 中原样取出，没有任何修改
（SHA-256 1d9742a951ea8a8ebe695fa9bb1f29a3be73e16dfe4a8372d997e903bbc58e98）。
刷入后相机的 MAIN 回到原厂 C 1.50。副处理器 EX 等其他部分不会被重新写入；本项目的固件从未改动过它们。

请用这个文件刷回原厂，不要用尼康官网的完整包 Z_5_0150.bin。
完整包除了 MAIN，还会重新写入副处理器 EX。如果这一段中途断电或取出电池，
相机可能完全无法开机，并且不能用软件修复。

步骤：
1. 电池充满。取下第三方镜头，装上尼康镜头或机身盖。
2. 只把本文件夹里的 EG165050.BIN 复制到存储卡（卡槽 1）根目录。
   卡上不要同时有本项目的 EG165050.BIN 或 Z_5_*.BIN。删除卡上的 Z5APP.BIN。
3. 设定菜单 → 固件版本 → 更新，按屏幕提示进行。
4. 更新过程中不要关机、不要取出电池或存储卡、不要按键。
   如果进度长时间不动，请继续等待，拍下屏幕，然后联系维护者，不要取出电池。

--------------------------------------------------------------------------------

EG165050.BIN in this folder is the stock MAIN module of the Nikon Z 5 C 1.50 firmware, taken unchanged from your own
Z_5_0150.bin (SHA-256 above). Installing it returns MAIN to stock C 1.50. The EX sub-processor and the other parts are
not written again; this project's firmware never changed them.

Use this file to go back to stock, not Nikon's full Z_5_0150.bin. The full package also re-flashes the EX
sub-processor; if power is lost or the battery is removed during that part, the camera may not turn on at all and
cannot be repaired by software.

Steps:
1. Charge the battery fully. Remove third-party lenses; fit a Nikon lens or the body cap.
2. Copy only EG165050.BIN from this folder to the root of the card in slot 1. Do not also keep this project's
   EG165050.BIN or a Z_5_*.BIN on the card. Delete Z5APP.BIN from the card.
3. Setup menu -> Firmware version -> Update, and follow the screen.
4. During the update do not turn the camera off, remove the battery or the card, or press buttons. If the progress
   stops for a long time, keep waiting, photograph the screen and contact the maintainer; do not remove the battery.
"""


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def fetch_z5mod(pin):
    """Download only the decoder files of z5mod at the pinned commit."""
    url = 'https://codeload.github.com/youyli03/z5mod/tar.gz/' + pin['commit']
    print('Downloading the z5mod decoder at commit %s ...' % pin['commit'][:7])
    with urllib.request.urlopen(url, timeout=120) as response:
        blob = response.read()
    wanted = pin['files']
    found = {}
    with tarfile.open(fileobj=io.BytesIO(blob), mode='r:gz') as tar:
        for member in tar.getmembers():
            relative = member.name.split('/', 1)[-1]
            if relative in wanted and member.isfile():
                found[relative] = tar.extractfile(member).read()
    if set(found) != set(wanted):
        raise SystemExit('z5mod download is missing: %s' % sorted(set(wanted) - set(found)))
    for relative, data in found.items():
        if sha256(data) != wanted[relative]:
            raise SystemExit('z5mod file hash differs: %s' % relative)
    for relative, data in found.items():
        target = THIRD_PARTY / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)


def load_decoder(args, pin):
    if args.z5mod:
        source = Path(args.z5mod) / 'firmware' / 'src'
    else:
        source = THIRD_PARTY / 'firmware' / 'src'
        missing = [f for f in pin['files'] if not (THIRD_PARTY / f).exists()]
        if missing:
            fetch_z5mod(pin)
    if not (source / 'z5mod_fw' / 'container.py').exists():
        raise SystemExit('z5mod decoder not found under %s' % source)
    sys.path.insert(0, str(source))
    return importlib.import_module('z5mod_fw.container')


_FONT_BASE = 0x10020000
_FONT_TABLE_LIT, _FONT_SIZES_LIT = 0x10445DB4, 0x10445DB8
_FONT_TABLE, _FONT_SIZES, _FONT_COUNT = 0x10A0643C, 0x10A0649C, 24
_FONT_REGION_START = 0x1076D2E9
_FONT_REGION_END = _FONT_TABLE
_FONT_TABLES_END = _FONT_SIZES + 4 * _FONT_COUNT
_HIF_HEADER = 0x40


def _font_runs(mapping):
    entries = []
    for cp in sorted(mapping):
        if entries and entries[-1][0] + entries[-1][2] == cp and entries[-1][1] + entries[-1][2] == mapping[cp]:
            first, glyph, run = entries[-1]
            entries[-1] = (first, glyph, run + 1)
        else:
            entries.append((cp, mapping[cp], 1))
    return entries


def _extend_hif_ranges(blob, glyphs):
    """Add encoded glyph records to a mapped hif font, splitting index ranges at 64 KiB."""
    blob = bytes(blob)
    if blob[:4] != b'hif\x01' or blob[6] != 6:
        raise SystemExit('Font 2 is not a mapped hif font; nothing was written.')
    index, data = struct.unpack_from('<II', blob, 0x2C)
    features, = struct.unpack_from('<I', blob, 0x3C)
    sections, _length = struct.unpack_from('<HI', blob, _HIF_HEADER)
    descriptors = [(blob[_HIF_HEADER + 6 + 5 * i], struct.unpack_from('<I', blob, _HIF_HEADER + 7 + 5 * i)[0])
                   for i in range(sections - 1)]
    primary = _HIF_HEADER + 6 + 5 * (sections - 1)
    count, = struct.unpack_from('<H', blob, primary)
    primary_end = primary + 2 + 6 * count
    if not (primary_end <= _HIF_HEADER + min(o for _t, o in descriptors) and index < features < data):
        raise SystemExit('Unexpected hif font section order; nothing was written.')
    stock = list(struct.iter_unpack('<3H', blob[primary + 2:primary_end]))
    mapping = {cp: glyph + cp - first for first, glyph, run in stock for cp in range(first, first + run)}
    ranges, = struct.unpack_from('<H', blob, index)
    cursor, last = index + 2, 0
    for _ in range(ranges):
        first, _base, span = struct.unpack_from('<HIH', blob, cursor)
        cursor += 8 + 2 * span
        last = max(last, first + span)
    if cursor != features:
        raise SystemExit('Unexpected hif glyph index layout; nothing was written.')
    records, new_ranges, glyph_id = bytearray(), [], last
    for cp in sorted(glyphs):
        rec = glyphs[cp]
        if (not new_ranges or len(records) + len(rec) - new_ranges[-1][1] + (len(blob) - data) > 0xFFFF
                or len(new_ranges[-1][2]) >= 0xFFFF):
            new_ranges.append([glyph_id, len(blob) - data + len(records), []])
        new_ranges[-1][2].append(len(blob) - data + len(records) - new_ranges[-1][1])
        records += rec
        mapping[cp] = glyph_id
        glyph_id += 1
    entries = [(0, 0, 0)] * (stock[0] == (0, 0, 0)) + _font_runs({cp: g for cp, g in mapping.items() if cp})
    cmap = struct.pack('<H', len(entries)) + b''.join(struct.pack('<3H', *e) for e in entries)
    grow_map = len(cmap) - (primary_end - primary)
    index_add = b''.join(struct.pack('<HIH', first, base, len(offs)) + struct.pack(f'<{len(offs)}H', *offs)
                         for first, base, offs in new_ranges)
    header = bytearray(blob[:primary])
    struct.pack_into('<II', header, 0x2C, index + grow_map, data + grow_map + len(index_add))
    struct.pack_into('<I', header, 0x3C, features + grow_map + len(index_add))
    for i, (_tag, offset) in enumerate(descriptors):
        struct.pack_into('<I', header, _HIF_HEADER + 7 + 5 * i, offset + grow_map)
    index_body = bytearray(blob[index:features])
    if new_ranges:
        struct.pack_into('<H', index_body, 0, ranges + len(new_ranges))
        index_body += index_add
    return bytes(header) + cmap + blob[primary_end:index] + bytes(index_body) + blob[features:] + bytes(records)


def _supplement_records(blobs, extra, folder):
    """Glyph records to add to one font: open-source ones from a data file, or ones the user's own firmware already
    holds in another font. The manifest then only says where they are: [code point, offset, length, flags, position of
    the advance, advance]; flags -1 = the record is copied as it is."""
    if 'glyphs_file' in extra:
        raw = (folder / extra['glyphs_file']).read_bytes()
        if sha256(raw) != extra['glyphs_sha256']:
            raise SystemExit('Glyph data hash differs from manifest; nothing was written.')
        return {ord(c): bytes.fromhex(h) for c, h in json.loads(gzip.decompress(raw).decode('utf-8'))['glyphs'].items()}
    source, records = blobs[extra['from_font']], {}
    for cp, offset, length, flags, at, advance in extra['copy']:
        rec = source[offset:offset + length]
        if flags >= 0:
            rec = struct.pack('<H', flags) + rec[2:at] + struct.pack('<h', advance) + rec[at:]
        records[cp] = rec
    return records


def repack_fonts_in_place(body, cfg, glyphs_path):
    """Repack the stock hif font region locally from the user's MAIN and open-source Noto Sans SC glyphs."""
    def word(addr):
        return struct.unpack_from('<I', body, addr - _FONT_BASE)[0]

    if word(_FONT_TABLE_LIT) != _FONT_TABLE or word(_FONT_SIZES_LIT) != _FONT_SIZES:
        raise SystemExit('Stock font table literals differ; nothing was written.')
    region = bytes(body[_FONT_REGION_START - _FONT_BASE:_FONT_TABLES_END - _FONT_BASE])
    if sha256(region) != cfg['stock_region_sha256']:
        raise SystemExit('Stock font region differs from Z 5 C 1.50; nothing was written.')
    raw_gz = glyphs_path.read_bytes()
    if sha256(raw_gz) != cfg['glyphs_sha256']:
        raise SystemExit('Glyph data hash differs from manifest; nothing was written.')
    glyph_doc = json.loads(gzip.decompress(raw_gz).decode('utf-8'))
    glyphs = {ord(c): bytes.fromhex(h) for c, h in glyph_doc['glyphs'].items()}
    ptr = [word(_FONT_TABLE + 4 * i) for i in range(_FONT_COUNT)]
    size = [word(_FONT_SIZES + 4 * i) for i in range(_FONT_COUNT)]
    blobs = {i: bytes(body[ptr[i] - _FONT_BASE:ptr[i] - _FONT_BASE + size[i]]) for i in range(_FONT_COUNT)}
    target = {i: i for i in range(_FONT_COUNT)}
    for item in filter(None, cfg.get('alias', '').split(',')):
        a, b = map(int, item.split('='))
        if blobs[a] != blobs[b]:
            raise SystemExit('Font alias mismatch; nothing was written.')
        target[a] = b
    drop_to = cfg.get('drop_to', 16)
    for d in cfg.get('drop', []):
        target[d] = drop_to
    for i in range(_FONT_COUNT):
        while target[target[i]] != target[i]:
            target[i] = target[target[i]]
    blobs[2] = _extend_hif_ranges(blobs[2], glyphs)
    grown = {}
    for extra in cfg.get('supplements', []):
        i, before = extra['font'], len(blobs[extra['font']])
        blobs[i] = _extend_hif_ranges(blobs[i], _supplement_records(blobs, extra, glyphs_path.parent))
        if sha256(blobs[i]) != extra['result_sha256']:
            raise SystemExit('Supplemented font %d differs from manifest; nothing was written.' % i)
        if extra.get('grow_align'):                      # the fonts behind it move by a multiple of this
            grown[i] = -(len(blobs[i]) - before) % extra['grow_align']
    kept = sorted(set(target.values()))
    address, new_ptr = _FONT_REGION_START, {}
    for i in kept:
        new_ptr[i] = address
        address += len(blobs[i]) + grown.get(i, 0)
    if address > _FONT_REGION_END:
        raise SystemExit('Repacked fonts overflow stock region; nothing was written.')
    out_region = bytearray(_FONT_REGION_END - _FONT_REGION_START)
    for i in kept:
        o = new_ptr[i] - _FONT_REGION_START
        out_region[o:o + len(blobs[i])] = blobs[i]
    body[_FONT_REGION_START - _FONT_BASE:_FONT_REGION_END - _FONT_BASE] = out_region
    for i in range(_FONT_COUNT):
        struct.pack_into('<I', body, _FONT_TABLE + 4 * i - _FONT_BASE, new_ptr[target[i]])
        struct.pack_into('<I', body, _FONT_SIZES + 4 * i - _FONT_BASE, len(blobs[target[i]]))


def apply_patches(module, data):
    """Check every original byte, repack fonts locally if configured, apply edits and appends, reseal the CRC."""
    if sha256(module) != data['stock_main_sha256']:
        raise SystemExit('The MAIN module is not the expected Z 5 C 1.50 module; nothing was written.')
    if binascii.crc_hqx(module, 0):
        raise SystemExit('The MAIN module CRC is not valid; nothing was written.')
    body = bytearray(module[:-2])
    if 'font_repack' in data:
        repack_fonts_in_place(body, data['font_repack'], DATA.parent / data['font_repack']['glyphs_file'])
    edits = sorted(data['edits'], key=lambda e: int(e['offset'], 16))
    position = 0
    for edit in edits:
        offset = int(edit['offset'], 16)
        expected, replacement = bytes.fromhex(edit['expected']), bytes.fromhex(edit['replacement'])
        if offset < position or len(expected) != len(replacement) or offset + len(expected) > len(body):
            raise SystemExit('Patch data is inconsistent at %s.' % edit['name'])
        if body[offset:offset + len(expected)] != expected:
            raise SystemExit('Original bytes differ at %s; nothing was written.' % edit['name'])
        position = offset + len(expected)
    for append in data['appends']:
        align = append['align']
        start = (len(body) + align - 1) & ~(align - 1)
        body += bytes(start - len(body)) + bytes.fromhex(append['data'])
    for edit in edits:
        offset = int(edit['offset'], 16)
        replacement = bytes.fromhex(edit['replacement'])
        body[offset:offset + len(replacement)] = replacement
    body += binascii.crc_hqx(body, 0).to_bytes(2, 'big')
    if binascii.crc_hqx(body, 0):
        raise SystemExit('Internal error: the new CRC does not verify; nothing was written.')
    return bytes(body)


def write_new(path, data):
    if path.exists():
        raise SystemExit('%s already exists; choose a new --output folder.' % path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description='Build the Z5 extension firmware from your own Z_5_0150.bin.')
    parser.add_argument('--source', required=True, type=Path, help='Nikon Z 5 C 1.50 update file (Z_5_0150.bin)')
    parser.add_argument('--output', default=Path('output'), type=Path, help='new or empty folder for the results')
    parser.add_argument('--z5mod', help='use this z5mod checkout instead of downloading')
    parser.add_argument('--manual-lang', choices=('zh', 'en', 'both'), default='both',
                        help='which PDF manuals to put in the output (default: both)')
    args = parser.parse_args()

    data = json.loads(DATA.read_text(encoding='utf-8'))
    raw = args.source.read_bytes()
    if sha256(raw) != data['stock_package_sha256']:
        raise SystemExit('This is not the Nikon Z 5 C 1.50 update file (SHA-256 differs); nothing was written.')
    container = load_decoder(args, data['z5mod'])
    _, modules = container.load(args.source)
    main_module = container.main_module(modules)
    output = apply_patches(main_module.data, data)
    if sha256(output) != data['output_sha256']:
        raise SystemExit('The result does not match the release manifest; nothing was written.')
    card = CARD_MODULE.read_bytes()
    if sha256(card) != data['card_module_sha256']:
        raise SystemExit('card/Z5APP.BIN does not match the release manifest; nothing was written.')
    stock = bytes(main_module.data)
    if sha256(stock) != data['stock_main_sha256'] or binascii.crc_hqx(stock, 0):
        raise SystemExit('The stock MAIN module does not verify; nothing was written.')

    if sha256(MENU_DAT) != data['menu_dat_sha256']:
        raise SystemExit('Internal error: MENU.DAT template differs from the release manifest; nothing was written.')

    def checked(relative, digest_key=None):
        blob = (HERE / relative).read_bytes()
        digest = data['files'][relative] if digest_key is None else digest_key
        if sha256(blob) != digest:
            raise SystemExit('%s does not match the release manifest; nothing was written.' % relative)
        return blob

    out = args.output
    write_new(out / RESTORE_DIR / 'EG165050.BIN', stock)
    write_new(out / RESTORE_DIR / 'README.txt', RESTORE_NOTE.replace('\n', '\r\n').encode('utf-8-sig'))
    write_new(out / 'EG165050.BIN', output)
    write_new(out / 'Z5APP.BIN', card)
    for name, digest in data['card_luts'].items():
        write_new(out / 'LUT' / name, checked('card/LUT/' + name, digest))
    write_new(out / NEW_CARD_DIR / 'SHUTTER' / 'MENU.DAT', MENU_DAT)
    for name, digest in data['card_sounds'].items():
        write_new(out / NEW_CARD_DIR / 'SHUTTER' / name, checked('card/SHUTTER/' + name, digest))
    for i in range(1, RECORD_FILES + 1):    # test-record slots; the camera only overwrites existing files
        write_new(out / NEW_CARD_DIR / 'Z5LOG' / ('DIAG%02d.BIN' % i), bytes(RECORD_SIZE))
    for i in range(1, LENS_FILES + 1):
        write_new(out / NEW_CARD_DIR / 'Z5LENS' / ('Z5JL%02d.DAT' % i), bytes(LENS_SIZE))
    write_new(out / LUT_CONVERTER[1], checked(LUT_CONVERTER[0]))
    for source, target in PC_TOOLS + LICENSE_FILES:
        write_new(out / target, checked(source))
    for lang in (('zh', 'en') if args.manual_lang == 'both' else (args.manual_lang,)):
        for source in MANUALS[lang]:
            write_new(out / Path(source).name, checked(source))
    print('Built %s' % (out / 'EG165050.BIN'))
    print('  SHA-256 %s' % data['output_sha256'])
    print('Card files: %s, %s; whatever the card lacks of SHUTTER, Z5LENS and Z5LOG is in %s (never overwrite existing ones)'
          % (out / 'Z5APP.BIN', out / 'LUT', out / NEW_CARD_DIR))
    print('Includes 10 starter 3D LUTs (LUT/1.L84..10.L84), the LUT converter, the pixel shift merge tool for Windows,')
    print('5 shutter sounds, the settings file with every extension off, 20 Z5LOG record slots and 10 empty lens files.')
    print('Stock MAIN for going back to stock: %s (use it instead of the full Z_5_0150.bin)'
          % (out / RESTORE_DIR / 'EG165050.BIN'))

if __name__ == '__main__':
    main()
