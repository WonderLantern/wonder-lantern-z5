# NOTICE

## Project licence and scope (2026-12-24)

Required Notice: Copyright (c) 2026 Z5 Extensions contributors.

The project's own code and documentation, to the extent that the respective copyright holders have authorized these terms, are offered under MIT + Commons Clause 1.0 with project-specific supplementary terms and permissions (see LICENSE). Professional photography and filmmaking, commercial sale or licensing of the resulting media, and ordinary resale of a used camera without a software-related surcharge or premium are expressly permitted. The licence does not grant paid redistribution, paid downloads or paid firmware installation, or a premium attributable to preinstalled project software.

This change does not revoke permissions already granted for earlier versions or separately licensed contributions. The former project MIT licence remains available in `licenses/legacy-project-MIT.txt`; the previous PolyForm Noncommercial 1.0.0 text is archived in `licenses/legacy-project-PolyForm-Noncommercial-1.0.0.txt` for historical reference. All third-party code and assets retain their own licences and attribution requirements. No rights over Nikon firmware are granted.
## No affiliation

This is an independent, experimental project. It is not affiliated with, authorised by, endorsed by, or supported by Nikon Corporation. "Nikon" and "Z 5" are trademarks of their owners and are used only to describe compatibility.

## No firmware

This repository does not contain Nikon firmware, in original or modified form, decryption keys, extracted modules, or memory dumps. `patch_data/patches.json` holds addresses, short original-byte fragments used to verify the input, and this project's own code. For the 71 characters added to the Traditional Chinese font it holds only their places and sizes; `patch.py` copies them from the user's own firmware. You must obtain the stock firmware from Nikon yourself and comply with Nikon's terms. Do not redistribute the generated `EG165050.BIN`.

Running `patch.py` downloads z5mod's decoder files, including its XOR mask, into `third_party/`. They are not part of this repository and are covered by z5mod's own LICENSE and NOTICE.

## Third-party work

- **z5mod** (https://github.com/youyli03/z5mod, MIT, z5mod contributors): the module loader, the SDK linked into `card/Z5APP.BIN`, and the firmware decoder used at build time. `src/card_module/z5mod-sdk.patch` holds this project's changes to its SDK.
- **wonder-lantern-z30** (https://github.com/WonderLantern/wonder-lantern-z30): the approach for histogram on the level page, for the grid parameters, and for photo zebra was studied from this project. Its code is not copied here; the Z 5 hooks were written and located separately.
- **wonder-lantern-z30** (MIT, Copyright (c) 2026 Wonder Lantern Z30 contributors) and **z7ii-extensions** (https://github.com/JKWTCN/z7ii-extensions, MIT, Copyright (c) 2026 JKWTCN): the direction mark for clips shot upright (track header matrix) was ported from these projects, and replacing the recorder's in-memory limit follows the approach of the second one. The MIT terms printed at the end of this file apply to them as well.
- **WonderLantern-z6** (https://github.com/WonderLantern/WonderLantern-z6): feature design for custom shutter sounds and framing guides was studied. No code from it is used.
- **z7-qemu** (https://github.com/WonderLantern/z7-qemu, by R3tr0ooo and contributors), **z6-qemu** (https://github.com/WonderLantern/z6-qemu) and **z7ii-qemu** (https://github.com/nightglasses/z7ii-qemu): the separate z5-qemu emulator used during development derives from the first two and consulted the third. None of their code is in this repository.

- **Noto Sans** (The Noto Project Authors, SIL OFL 1.1, same license text as licenses/OFL-Noto-CJK.txt): the digits and % of the battery percent (B19), rendered offline at 1 px into src/card_module/bat_font.inc.
- **Noto Sans CJK SC** (Adobe / Google, SIL OFL 1.1, see licenses/OFL-Noto-CJK.txt): the glyphs in `patch_data/hans_glyphs.json.gz` and 22 katakana in `patch_data/katakana_glyphs.json.gz`, converted to the camera's font format; the frame-size pictures in `src/card_module/og15_png.inc` (Noto Sans SC); and five glyphs the card module adds to the Simplified Chinese font at run time. The font-extension layout follows wonder-lantern-z30 `extend_font` (MIT).

## Test sounds

`card/SHUTTER/1.WAV` to `5.WAV` are default test sounds provided by the maintainer, who states that they are open-source audio with no copyright restrictions. `2.WAV` had its leading silence trimmed.

## z5mod licence

MIT License, Copyright (c) 2026 z5mod contributors

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
