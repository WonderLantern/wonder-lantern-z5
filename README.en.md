<h2 align="center">🌐 <a href="README.md">简体中文</a> &nbsp;｜&nbsp; <b>English</b></h2>

# Z5 Extensions

> [!CAUTION]
> ## ⚠️ Read before going back to stock (updated 2026-12-05)
>
> **Go back to stock with `EG165050.BIN` from the installer's "restore-stock-MAIN" folder. Do not use Nikon's full package `Z_5_0150.bin`.**
>
> - **Why:** this project changes only MAIN. The stock-MAIN-only file rewrites only MAIN and leaves the EX sub-processor and everything else alone. Tested on the author's camera: going back to stock with it, then installing the extension firmware again, both worked.
> - **What the full package does:** besides MAIN it re-flashes the **EX sub-processor, the body VR (stabiliser) and the touch panel**. All of this happens while the progress bar shows **the first cell**, which can last a long time. **If the battery is removed then, the camera may not turn on at all and cannot be repaired by software; only opening the camera or Nikon service can fix it.**
> - **It has happened:** a user went back to stock with the full package, it **stayed in the first cell for about 20 minutes**, the battery was removed, and the camera no longer works.
> - **Before updating:** charge the battery fully. **Remove third-party lenses**; fit a Nikon lens or the body cap. Keep only one firmware file on the card.
> - **During the update:** do not turn the camera off, remove the battery or card, or press buttons. If the progress stops for a long time, **keep waiting**, photograph the screen and contact the maintainer; **do not remove the battery**.
> - **Lens compatibility:** tested only with **Nikon, Tamron and Viltrox** lenses. Other third-party lenses (especially other Chinese brands) are **not guaranteed** to work. One report so far: a Yongnuo 85 mm lens is not recognised with this firmware; under investigation.
>   - **If a third-party lens does not work properly, first update the lens firmware to the maker's latest release** (with the maker's own updater or dock) and try again. **Some lenses have already started working normally after a lens firmware update.**
> - **Rescue limits:** the SAPP rescue can repair MAIN only. It cannot help when EX is damaged.
>
> Full steps: [Going back to stock](#going-back-to-stock-use-the-stock-main-file-not-nikons-full-package).

> [!TIP]
> ### 📖 [Guide (PDF)](docs/manual/en/Z5-C140-Guide.pdf) · [Features (PDF)](docs/manual/en/Z5-C140-Features.pdf) · 🔧 [Technical Notes (B113 → C140) →](docs/NEW_FEATURES_B113_TO_C140.md)
> Current release: **C140 (2026-12-18 update)**: firmware **C125** unchanged + new card module (SHA-256 starts 5b48b7f9), tested on camera.
> This update: the Live Photo still now gets the LUT too; Live Photo keeps single-frame release while on (it never triggers in CL/CH); the JPG is found by the camera's real file prefix (Adobe RGB names included), RAW-only shows "needs JPEG"; after a power-off with Live Photo on, the camera returns to FX at power-up; pixel shift fixes E31 on the first frame on some bodies, uses one folder per shot count and switches to FX while shooting; LUT names up to 24 characters (new converter).
> Existing C140 users only need to replace Z5APP.BIN. Copy missing Z5LOG slots from new-card-only without overwriting settings or logs. Run python tools/decode_c140_diag.py DIAG01.BIN on the numbered record.
> **Rescue (SAPP):** a broken MAIN firmware can be repaired without opening the camera; see [WonderLantern/z5-sapp-rescue](https://github.com/WonderLantern/z5-sapp-rescue).

Feature extensions for the Nikon Z 5 (firmware C 1.50). **This repository contains no Nikon firmware and no Nikon stock font bytes.** You supply the official `Z_5_0150.bin` update file, and the standalone Windows tool or `patch.py` verifies it and builds the update locally on your computer.

Not affiliated with, authorised by, or supported by Nikon. **Flashing modified firmware can damage your camera. Use at your own risk.**

---

## Downloads

From the **[C140 release page](https://github.com/WonderLantern/wonder-lantern-z5/releases/tag/c140-20261218)**:

| Download | Description |
| --- | --- |
| **[`Z5Extensions-EN.exe`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/c140-20261218/Z5Extensions-EN.exe)** | **Windows standalone installer (English, no Python needed)**: select your official `Z_5_0150.bin` to generate the C125 firmware, the C140 card module, 10 starter LUTs, the LUT converter, the pixel shift merge tool, the English PDF manuals (Guide, Features), the shutter sound converter and the stock-MAIN restore file |
| **[`Z5Extensions.exe`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/c140-20261218/Z5Extensions.exe)** | Same, Chinese interface, folder names and PDF manuals |
| **[`Z5PixelShiftMerge.exe`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/c140-20261218/Z5PixelShiftMerge.exe)** | Pixel shift merge tool for Windows (also inside the installer's output) |
| **[`Z5-LUT-100-L84.zip`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/c140-20261218/Z5-LUT-100-L84.zip)** | 100 in-camera LUT presets (`.L84`) with an offline `index.html` gallery |

> **⚠️ Upgrading from B113 or older: you must flash the newly generated `EG165050.BIN` (C125 firmware) once.** Replacing only `Z5APP.BIN` is not enough: Live Photo and the wide-area face focusing / focus-point record need the new firmware.
>
> The first run downloads and SHA-256-verifies the pinned `z5mod` decoder; if a proxy or antivirus blocks it, the program gives you the link and imports the archive you download in a browser.

---

## Features

**🆕** marks what is new or changed from **B113 to C140**. How it works: [docs/NEW_FEATURES_B113_TO_C140.md](docs/NEW_FEATURES_B113_TO_C140.md).

| Feature | Description | Camera tested |
| --- | --- | --- |
| 🆕 Live Photo | Photo shooting menu → Live Photo: a half-press pre-records 1080p video; after the shutter the photo and the clip are merged into one `LVP_xxxx.JPG` (Samsung / Google Motion Photo format). Holding the half-press for 3 s can take the shot automatically. See [docs/LIVE_PHOTO.md](docs/LIVE_PHOTO.md) (Chinese) | **Tested on author's camera** (C140) |
| 🆕 Pixel shift + PC merge | Photo shooting menu → Pixel shift: 4 / 8 / 16 / 24 shots; 16 shots ≈ 48 MP, 24 shots ≈ 96 MP. **By default it only shoots NEFs; merge them on the PC with `Z5PixelShiftMerge.exe`** (byte-identical to the in-camera merge, ~1 s for 8 shots), or choose an in-camera DNG / JPG merge. FX only, use a tripod. See [docs/PIXEL_SHIFT.md](docs/PIXEL_SHIFT.md) (Chinese) | **Tested on author's camera** (C140); PC tool matches the camera |
| 🆕 New LUT engine (L84, 16 slots) | `.L84` 4 MiB direct tables, graded on both cores in tiles; live-view preview refitted to the hardware slot order (offline mean ΔE 6.49 → ~3.8); 10 starter LUTs, a 100-preset library and a new offline converter. See [LUT Guide](docs/LUT_GUIDE.md) · [Engine](docs/LUT_L84.md) (Chinese) | **Tested on author's camera** (C140) |
| 🆕 Soft focus in live view | White / black mist visible in live view | Tested (B126) |
| 🆕 Wide-area face: real AF target and focus-point record | In wide-area S/L with a face found, the lens now focuses on the face box and playback shows the focus point on the face. See [docs/WIDE_AREA_AF.md](docs/WIDE_AREA_AF.md) | **Tested on author's camera** (C121) |
| 🆕 Settings file on a new card | Without `SHUTTER\MENU.DAT`, the first press on an extension switch creates it (everything off) | **Tested on author's camera** (C140) |
| 🆕 Fixes | Focal length overlap when zoomed, battery display after portrait off, shutter sound repeat / switching, standby wake, i-menu backup (`SHUTTER\Z5IMENU.BAK`), timed bulb state | **Tested on author's camera** (C140) |
| Wide-area AF (L/S) subject detection | In-box face / eye / animal detection in wide-area AF (Custom Setting `a4`), sticky tracking, stabilisation, dropout hold, native face-box colours | **Tested** (B65) |
| Photo i-menu page 2 & dial strips | Second page (aspect, LUT, skin, soft focus, grain); LUT cell: rear dial = style, front dial = strength; `f1` list up to 42 rows | Tested (B107/B110/B112) |
| Skin softening / Soft focus | Image effects → Skin softening (off/low/med/high); Soft focus (white/black mist 1–3) | **Tested** |
| Repacked CJK UI font | 3,000 open-source Noto Sans CJK SC glyphs in firmware (6 minor-script fonts fall back to Latin) | **Tested** |
| Video bitrate | Built into the firmware, up to 135 Mbps, no menu; V30+ card recommended | Firmware table |
| Burst frame hold / burst speed-up (test) | Frame-hold switch; mechanical 233 → ~195 ms/frame, AF-S only | Partly tested |
| Custom shutter sound, EN / ZH menus, photo aspect, film grain (+ Lightroom grain in NEF), film date stamp, timed bulb, custom DISP, histogram with level, grids, zebra, portrait UI and touch (test), focal length, battery percent, dual / slow card loading, faster USB listing, USB direct link (experimental) | Unchanged from B113; see the feature documents in `docs/` | As in B113 |

**Not in this release:** bird detection and the 4K 24/25p field-of-view extension (still research; their firmware hooks stay inert with this module, see the technical notes, section 3).

**Every extension starts off**; turn features on under Setup menu → Extensions.

---

## Steps

1. Run `Z5Extensions-EN.exe`, choose the official `Z_5_0150.bin`; a result folder is created.
2. **Flash the firmware** (required when upgrading from B113 or older): full battery, remove third-party lenses, put only `EG165050.BIN` in the root of the card in slot 1, Setup menu → Firmware version → Update; the update screen shows **A 1.50 → A 1.50**; this is normal (the file contains MAIN only and the version number is unchanged), select Yes. Then power off and delete `EG165050.BIN` from the card.
3. **Copy to the card root (slot 1)**: `Z5APP.BIN` and the whole `LUT` folder.
4. **New cards only** (no `SHUTTER` folder yet): also copy `SHUTTER` and `Z5LOG` from `new-card-only`. On a card that already has `SHUTTER`, do not copy it; it holds your settings and sounds.
5. Merge pixel shift shots with `Z5PixelShiftMerge.exe`: drag the photo folder in, sets are grouped automatically, choose the formats and start (FX, 14-bit, uncompressed NEF only).

Result folder (English installer):

```text
EG165050.BIN                    C125 firmware (do not distribute)
Z5APP.BIN                       C140 card module
LUT\1.L84 .. 10.L84             10 starter LUTs
new-card-only\SHUTTER\          MENU.DAT (all extensions off) + 1.WAV .. 5.WAV
new-card-only\Z5LOG\            20 test-record slots
Z5-LUT-Converter.html           offline LUT converter (.cube / .3dl / HaldCLUT / old .WL3 → .L84)
Z5PixelShiftMerge.exe           pixel shift merge tool
Z5-C140-Guide.pdf / Features.pdf  illustrated manuals
licenses\                       MIT licence of starter LUTs 1–9 (NextZ5)
ShutterSoundConverter.exe etc.  shutter sound converter (GPL-2.0)
restore-stock-MAIN (...)\       stock MAIN for going back to stock
```

SHA-256: `EG165050.BIN` (C125) `a425a4f3e9ae38252a1f13819cbe982898a6b9c3e5f05572210740c18606743e`; `Z5APP.BIN` (C140) `5b48b7f92a3356fc04314667c9e639d676fde744227701d024817954a80aab10`; stock MAIN `1d9742a951ea8a8ebe695fa9bb1f29a3be73e16dfe4a8372d997e903bbc58e98`.

Command line (Python 3.10+): `python patch.py --source Z_5_0150.bin --output output`.

---

## LUTs

- Card files `LUT\1.L84` .. `LUT\16.L84` (8.3 names; the style name is stored inside the file, so the menu still shows it).
- 100 presets: download `Z5-LUT-100-L84.zip`, pick in `index.html`, copy and rename to `1.L84` .. `16.L84`.
- Your own `.cube` / `.3dl` / HaldCLUT: convert with `Z5-LUT-Converter.html`.
- Menu: Setup → Extensions → Image effects → LUT, or photo i-menu page 2. Picture Control Standard or Neutral is recommended.

---

## Known issues

- Live Photo and pixel shift cannot be used together. `LVP_` files are not visible over USB (MTP); use a card reader.
- Live Photo saving takes about 3 s; a half-press in that time does not start a new pre-roll. If the encoder misbehaves, the screen keeps showing ERR; if it does not clear, switch the camera off and on.
- The PC merge tool reads FX, 14-bit, uncompressed NEFs only; the camera switches to that for the run and restores your setting afterwards.
- LUT live view is an approximation; judge by the photo. LUT and Live Photo together were not timed as a whole.
- **Reporting a problem**: stay on the screen, photograph it, run Setup menu → **Save log** at once, and send the written `DIAG*.BIN` (in `Z5LOG` or `SHUTTER`) with the photo and a short note (no image content is recorded).

## Recovery

If the camera freezes: remove the battery, remove the card (or delete `Z5APP.BIN` on a computer), reinsert the battery, and power on.

### Going back to stock (use the stock MAIN file, not Nikon's full package)

Use `EG165050.BIN` inside the installer's `restore-stock-MAIN` folder (SHA-256 `1d9742a9…e98`):
1. Charge the battery fully; fit a Nikon lens or the body cap.
2. Put only that `EG165050.BIN` in the root of the card in slot 1 and delete `Z5APP.BIN`.
3. Setup menu → Firmware version → Update. Never remove the battery during the update.

---

## Repository contents

| Path | Contents |
| --- | --- |
| `patch.py`, `patch_data/` | Local patcher; 132 byte-checked edits plus appended code; open-source Noto Sans SC glyphs (no Nikon firmware or stock font bytes) |
| `card/` | Prebuilt C140 card module, 10 starter `.L84` LUTs, 5 test shutter sounds |
| `src/card_module/` | Full card module source (byte-for-byte rebuild: [docs/CARD_MODULE_BUILD.md](docs/CARD_MODULE_BUILD.md)) |
| `src/z5mod-sdk/` | The z5mod SDK used for the build (MIT, modified for this project) |
| `src/firmware_hooks/` | Firmware hook sources (B65 wide-area AF, font repack, ...) |
| `tools/pixel_shift_merge/` | Pixel shift PC merge tool source and prebuilt program |
| `tools/lut_converter/` | Offline LUT converter (single web page) |
| `tools/windows_packager/` | Standalone Windows installer source |
| `docs/` | [B113→C140 notes](docs/NEW_FEATURES_B113_TO_C140.md), [Live Photo](docs/LIVE_PHOTO.md), [Pixel shift](docs/PIXEL_SHIFT.md), [L84 LUT](docs/LUT_L84.md), [LUT Guide](docs/LUT_GUIDE.md), [Wide-area AF](docs/WIDE_AREA_AF.md), [B52→B113 notes](docs/NEW_FEATURES_B52_TO_B113.md), PDF manuals (`docs/manual/`, English in `docs/manual/en/`) and the earlier feature documents |

---

## Credits & licence

Released under the MIT Licence; see [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md). Embedded CJK glyphs are converted from Google Noto Sans CJK SC (SIL OFL 1.1, `licenses/OFL-Noto-CJK.txt`). Starter LUTs 1–9 come from NextZ5 (MIT, `licenses/LUT-NextZ5-MIT.txt`). `src/z5mod-sdk/` comes from z5mod (MIT).

Thanks to [z5mod](https://github.com/youyli03/z5mod), [NextZ5](https://github.com/11ly322/nextz5-fw), [wonder-lantern-z30](https://github.com/WonderLantern/wonder-lantern-z30), [WonderLantern-z6](https://github.com/WonderLantern/WonderLantern-z6), and [z7-qemu](https://github.com/WonderLantern/z7-qemu) / [z6-qemu](https://github.com/WonderLantern/z6-qemu).
