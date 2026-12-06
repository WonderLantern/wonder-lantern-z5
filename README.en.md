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
> - **Rescue limits:** the SAPP rescue can repair MAIN only. It cannot help when EX is damaged.
>
> Full steps: [Going back to stock](#going-back-to-stock-use-the-stock-main-file-not-nikons-full-package).

> [!TIP]
> ### 📖 [3D LUT & 100-Preset Guide →](docs/LUT_GUIDE.md) · 🔧 [Technical Notes (B52 → B113) →](docs/NEW_FEATURES_B52_TO_B113.md)
> Current release: **B113** (firmware **B108** + card module **B113**).
> **Rescue (SAPP):** a broken MAIN firmware can be repaired without opening the camera; see [WonderLantern/z5-sapp-rescue](https://github.com/WonderLantern/z5-sapp-rescue).

[简体中文](README.md) · **English**

Feature extensions for the Nikon Z 5 (firmware C 1.50). **This repository contains no Nikon firmware and no Nikon stock font bytes.** You supply the official `Z_5_0150.bin` update file, and the standalone Windows tool or `patch.py` verifies it and builds the update locally on your computer.

Not affiliated with, authorised by, or supported by Nikon. **Flashing modified firmware can damage your camera. Use at your own risk.**

---

## Downloads (Windows Automated Installer + Separate 100-LUT Preset Packs)

Download from the **[B113 Release Page](https://github.com/WonderLantern/wonder-lantern-z5/releases/tag/b113-20261206)**:

| Download | Description |
| --- | --- |
| **[`Z5Extensions-EN.exe`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/b113-20261206/Z5Extensions-EN.exe)** | **Windows Standalone Installer (English, no Python needed)**: select your official `Z_5_0150.bin` to generate B108 firmware, B113 card module, 10 starter 3D LUTs, offline browser LUT converter, shutter sound converter, and the stock-MAIN restore file |
| **[`Z5Extensions.exe`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/b113-20261206/Z5Extensions.exe)** | **Windows Standalone Installer (Chinese UI & guide)** |
| **[`Z5-LUT-100-EN.zip`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/b113-20261206/Z5-LUT-100-EN.zip)** | **100 In-Camera 3D LUT Presets (English filenames)**: `001-FILM.WL3` .. `100-WARM-HIGHLIGHT.WL3` + offline `index.html` gallery (5 CC0 sample scenes; press & hold any image to compare with original) |
| **[`Z5-LUT-100-ZH.zip`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/b113-20261206/Z5-LUT-100-ZH.zip)** | **100 In-Camera 3D LUT Presets (Chinese filenames)**: `001-经典胶片.WL3` .. `100-暖高光.WL3` + Chinese `index.html` gallery |

> The older B52 installer release has been retired. To upgrade, download the new `Z5Extensions-EN.exe` and regenerate. The first run downloads and SHA-256-verifies the pinned `z5mod` decoder (manual browser-archive import is built in if a proxy/antivirus blocks direct download).
>
> **⚠️ Important when upgrading from B52 or earlier**: you **must flash the newly generated `EG165050.BIN` (B108 firmware)** — do not only replace `Z5APP.BIN` on the SD card. Keeping older firmware will cause missing Chinese characters (boxes) in LUT/new menus and will prevent Wide-area AF subject detection, LUT live-view preview, and photo i-menu page 2 from working.

---

## Features (Full List, Including B52 → B113 Additions)

Every feature in Z5 Extensions is listed below; **🆕** marks features added from **B52 to B113**:

| Feature | Description | Camera Tested |
| --- | --- | --- |
| 🆕 In-Camera 3D LUT + Live-View Preview | 17×17×17 trilinear 3D LUT (`.WL3` format with embedded bilingual names & 160×120 thumbnails), 0%–100% strength; **B108 adds real-time Live-View preview via MIPU matrix/curve fitting**; ships with 10 starter LUTs, separate 100-preset packs, and offline `.cube/.3dl/HaldCLUT` browser converter; NEF raw data untouched. See [LUT Guide](docs/LUT_GUIDE.md) · [Engine Notes](docs/LUT_ENGINE.md) | **Tested on author's camera** (B108) |
| 🆕 Soft Focus (White Mist / Black Mist) | Image Effects → Soft Focus (`White Mist / Black Mist`, levels 1–3), sharing the Y-plane pass with 3D LUT for natural highlight halation. See [docs/SOFT_FOCUS.md](docs/SOFT_FOCUS.md) | **Tested on author's camera** (B110) |
| 🆕 Portrait Skin Softening (F5) | Image Effects → Skin Softening (`Off / Low / Med / High`): face-detector latch + 4×4 block-mean edge-preserving smoothing + feathered ellipse & gradient gate keeping eyes and hair sharp. See [docs/SKIN_SOFTENING.md](docs/SKIN_SOFTENING.md) | **Tested on author's camera** (B84) |
| 🆕 Wide-Area AF (L/S) Subject Detection | Enables in-box face/eye/animal detection in Wide-area AF (L) and (S) when Custom Setting `a4` is set to People or Animal; includes sticky tracking ID, dead-band stabilization, 12-frame dropout hold, native face-box colors, and hiding the wide box on AF-S focus lock. See [docs/WIDE_AREA_AF.md](docs/WIDE_AREA_AF.md) | **Tested on author's camera** (B65) |
| 🆕 Photo i-Menu Page 2 & Native Dial Strips | Adds a 2nd page to the photo i-menu (Aspect, LUT, Skin, Soft Focus, Grain) and expands `f1` (Customize i menu) to 42 rows; uses Nikon's **native 1-row/2-row dial strips** and 2px black-outlined titles; B113 adds a 2-row dial strip for LUT (front dial strength, rear dial preset). See [docs/IMENU_PAGE2_DIAL.md](docs/IMENU_PAGE2_DIAL.md) | B107/B110/B112 tested on camera; **B113 LUT 2-row dial strip `camera_verified: false`** |
| 🆕 Repacked In-Firmware CJK UI Font (B56) | Repacks the stock font region locally from your `Z_5_0150.bin` and adds 3,000 open-source Noto Sans CJK SC (SIL OFL 1.1) glyphs so Chinese extension menus have no missing-glyph boxes (replaces Arabic, Bengali, Devanagari, Tamil, Telugu, and Thai fonts with Latin fallback; English/Chinese unaffected). See [docs/FONT_REPACK.md](docs/FONT_REPACK.md) | **Tested on author's camera** (B56) |
| 🆕 Video Bitrate Enhancement (B85) | Directly raises 13 entries of the firmware video bitrate table at `0x1071C858` (**no menu selector**, always active in firmware): 4K 30/25/24p High 144/120→135/134 Mbps, Normal 72/60→100/95; 1080p 60/50p High 56/48→135/134, Normal 28/24→80/75; 1080p 30/25/24p High 28/24→90/85 Mbps (V30+ card recommended) | Values verified to 135 Mbps by NextZ5; this Z5 build `camera_verified: false` |
| 🆕 Burst Frame-Hold Option (B82) | Optional frame-hold setting during continuous shooting | Integrated |
| Custom shutter sound | Plays a WAV from the card, up to 5 sounds, with sound and volume settings and separate switches for electronic and mechanical shutter (mechanical off by default) | **Tested on author's camera** (A55) |
| English / Chinese menus | Every menu of the card module has English and Simplified Chinese text and follows the camera language automatically | Chinese: author's camera; English: emulator checked |
| Photo aspect | 4:3, 5:4 or 2.33:1 in the photo shooting menu; JPG and NEF are recorded in that shape. **Native live-view crop**: monitor and viewfinder show the stock black frame with no distortion, restored automatically at power-on. Known issues: [docs/PHOTO_ASPECT.md](docs/PHOTO_ASPECT.md) (Chinese) | **Tested on author's camera** (B18) |
| Film grain FILM | FUJI400 / HP5, strength 1–6, on the JPG and NEF embedded preview (~1.1 s per image; avoid high-speed bursts). Details: [docs/FILM_GRAIN.md](docs/FILM_GRAIN.md) (Chinese) | **Tested on author's camera** (A52) |
| Lightroom grain inside the NEF | With "NEF write: On", writes matching Lightroom grain into the NEF's own XMP (no sidecar files) | **Tested on author's camera** (Lightroom Classic 13.2) |
| Film date stamp | Setup menu → Extensions → Film features → Film date stamp: prints upright shooting date in JPEG lower right; 5 formats, 4 colors, optional glow, off by default; supports all aspects; NEF raw untouched; saved in `SHUTTER\Z5STAMP.CFG` | **Tested on author's camera** (B52) |
| Timed Bulb | Set hours, minutes, seconds, shot count and interval in the photo shooting menu; starts ~1.5 s after leaving the menu. Details: [docs/TIMED_BULB.md](docs/TIMED_BULB.md) (Chinese) | **Tested on author's camera** (A55) |
| Custom DISP | Per-page level, histogram and details for DISP0–DISP3 with separate LCD and EVF page memory | User reported A39 worked; A52 tested on author's camera |
| Histogram with level | Shows the histogram on the virtual horizon page | Yes (photo mode, rear monitor) |
| Framing grid styles | Adds 3×3 and 2×2 to Custom Setting d8 (stock "On" remains 4×4) | Yes (photo mode, rear monitor) |
| Photo highlight display (zebra) | Brings the stock movie highlight display to photo live view, with its own switch in the Setup menu | Yes (photo mode, rear monitor) |
| Portrait UI (test) | Shooting display, i menu and setting pages turn upright when the camera is held vertically | Author's camera, still in testing |
| Portrait touch (test) | Touch follows the portrait layout, including strip dragging; can be turned off | Author: "mostly usable" |
| Focal length | Shown for every CPU lens (stock: power-zoom lenses only); can be turned off | Yes |
| Battery percent | Remaining charge shown inside the battery icon (Noto Sans glyphs, red at ≤20%); can be turned off | Yes (B19/B20 on camera) |
| Standby wake fix | Keeps features when waking immediately after display off; B50 fixes Portrait UI preventing standby (#14, awaiting confirmation) | Yes |
| Extensions menu | All switches grouped under Setup menu → Extensions (Shutter sound, Portrait, Display, Image Effects, Film, Custom DISP) | Yes |
| Loading with two / slow cards | Retries boot load every 100 ms up to 40 times so dual cards, slow cards and quick power cycles load reliably | **Tested on author's camera** (B46+B47) |
| Faster photo listing over USB | Speeds up listing photos on a computer over USB (port of Z30 mtp-fast) | Ran on camera, **effect not verified** |
| Burst speed-up (test) | Mechanical 233 → ~195 ms/frame; silent no clear gain yet; **AF-S only**, off at every power-on. See [docs/BURST_SPEED.md](docs/BURST_SPEED.md) | Older upstream mechanical tested; this combination awaits camera testing |
| USB direct link (experimental) | Firmware adds PTP vendor ops `0x9FF0..0x9FF7` (allow-listed memory read and card file read/write); no desktop tool bundled; see [docs/PTP_USB.md](docs/PTP_USB.md) | **Tested on author's camera** (B45/B47) |
| Test records | One-press diagnostic record (`Z5LOG`, 20 rotating slots) holding only UI, touch and battery state (no image content) | Yes |

> Technical implementation & source guide for B52 → B113: **[docs/NEW_FEATURES_B52_TO_B113.md](docs/NEW_FEATURES_B52_TO_B113.md)**; development notes: [docs/PROGRESS.md](docs/PROGRESS.md); roadmap: [PLAN.md](PLAN.md).

---

## Using 3D LUTs & the 100-Preset Library (Important)

The installer already puts **10 starter presets** in `card/LUT/1.WL3` .. `10.WL3`. To swap in presets from the 100-LUT library or your own `.cube` files:

1. **Browse & pick**: download and unzip `Z5-LUT-100-EN.zip` (or `Z5-LUT-100-ZH.zip`), then open `index.html` in any browser to preview all 100 looks across 5 CC0 sample scenes (**press and hold any image to compare with the original**).
2. **Copy to SD card & rename to `1.WL3` .. `10.WL3` (Required!)**:
   - Create or open the `LUT` folder in the root of the SD card (slot 1).
   - Copy up to **10** `.WL3` files into `LUT\` and **rename them to**:
     ```text
     A:\LUT\1.WL3
     A:\LUT\2.WL3
     A:\LUT\3.WL3
     ...
     A:\LUT\10.WL3
     ```
   - **Why rename?** The camera filesystem API used by the module requires **8.3 short filenames** (long names or non-ASCII filenames will not be loaded). **Don't worry:** each `.WL3` header embeds its own English/Chinese name and thumbnail, so the camera menu still displays the real preset name (e.g. `FILM`, `PORTRA 400`), not numbers.
3. **In-camera use & Picture Control tip**:
   - Open **Setup menu → Extensions → Image Effects → LUT**, or press the **i button → Page 2 → LUT**.
   - **Avoid color clashes**: set Nikon's Picture Control to **Neutral (NL)** or **Standard (SD)** when using a LUT. NEF raw data is never altered.
4. **Convert your own `.cube` / `.3dl` / HaldCLUT**: open `lut_converter/convert.html` in the installer's output folder (100% offline in your browser), export `.WL3`, and rename to `1.WL3` .. `10.WL3` in `LUT\`.

Full guide: **[docs/LUT_GUIDE.md](docs/LUT_GUIDE.md)**.

---

## Command-Line Build (Python 3.10+)

1. Obtain Nikon's official Z 5 C 1.50 update `Z_5_0150.bin` (SHA-256 `efc0ce70dcafdd96c64e95d8d50f6b7f0509fc0c2840b28d12b6f9e4877ee776`).
2. Run:
   ```bash
   python patch.py --source Z_5_0150.bin --output output
   ```
3. Verify output SHA-256s:
   - `output/EG165050.BIN` (B108 firmware): `2427efaaca7ed4f6d98d08f5757d2b9b52ba6de731bd8383498aae4f3073814f`
   - `output/card/Z5APP.BIN` (B113 module): `decac24659e4d1881bdfee6a8c84081da2c6670e04582307438a8c16dae6f29b`
   - `output/restore-stock-MAIN/EG165050.BIN` (stock MAIN): `1d9742a951ea8a8ebe695fa9bb1f29a3be73e16dfe4a8372d997e903bbc58e98`
4. **Flash firmware once** (required when upgrading from B52 or earlier): full battery, Nikon lens or body cap, put only `EG165050.BIN` on card slot 1 root → Setup menu → Firmware version → Update → power off, remove/reinsert battery, delete `EG165050.BIN`.
5. **Copy `output/card/` contents** to the card root (`Z5APP.BIN`, `SHUTTER/`, `LUT/`, `Z5LOG/`).

---

## Known Issues & Reporting a Problem

- **Photo aspect** (recorded photo unaffected): with NEF only, the first zoom in instant review is sometimes black or garbled (pressing zoom again works); at 2.33:1 the small navigator window in zoomed playback is slightly distorted; playback zoom works only for photos in the currently selected aspect. See [docs/PHOTO_ASPECT.md](docs/PHOTO_ASPECT.md).
- **Film grain**: adds ~1.1 s per shot; avoid high-speed bursts with grain on (low-speed 3 fps runs continuously). See [docs/FILM_GRAIN.md](docs/FILM_GRAIN.md).
- **Portrait UI**: still in testing; after waking from standby, battery and focal length may appear only after a half-press. See [docs/PORTRAIT_UI.md](docs/PORTRAIT_UI.md).
- **B113 LUT 2-row dial strip**: photo i-menu page 2 LUT front/rear dial strip is awaiting final camera confirmation (`camera_verified: false`).
- **Reporting a problem**: stay on the screen where the issue shows, take a phone photo, immediately run Setup menu → **Save log**, and send the written `Z5LOG\DIAG*.BIN` file(s) along with the photo and a brief note (logs contain only UI, touch and battery state, never image content).

## Recovery

If the camera freezes: remove the battery, remove the card (or delete `Z5APP.BIN` on a computer), reinsert the battery, and power on.

### Going back to stock (use the stock MAIN file, not Nikon's full package)

Use `EG165050.BIN` inside the installer's `restore-stock-MAIN` folder (SHA-256 `1d9742a9…e98`):
1. Charge the battery fully; fit a Nikon lens or the body cap.
2. Put only that `EG165050.BIN` in the root of the card in slot 1 and delete `Z5APP.BIN`.
3. Setup menu → Firmware version → Update. Never remove the battery during the update.

---

## Repository Contents

| Path | Contents |
| --- | --- |
| `patch.py`, `patch_data/` | Local patcher, 105 small code edits, and open-source Noto Sans SC glyph archive (zero Nikon firmware or stock font bytes) |
| `card/Z5APP.BIN`, `card/LUT/`, `card/SHUTTER/` | Prebuilt B113 card module, 10 starter `.WL3` LUTs, and 5 test shutter sounds |
| `src/firmware_hooks/` | Firmware hook sources (including B65 Wide-area AF `wide_af_subject.S` and `repack_fonts.py`) |
| `src/card_module/` | Card module implementation sources (`lut/`, `soft_focus/`, `imenu/`, `skin_softening/`, etc.) |
| `tools/lut_converter/` | Offline browser `.cube` / `.3dl` / HaldCLUT → `.WL3` converter |
| `tools/windows_packager/` | Standalone Windows installer build script & GUI source |
| `docs/` | [LUT Guide](docs/LUT_GUIDE.md), [3D LUT & Live-View](docs/LUT_ENGINE.md), [Soft Focus](docs/SOFT_FOCUS.md), [Skin Softening](docs/SKIN_SOFTENING.md), [Wide-Area AF](docs/WIDE_AREA_AF.md), [i-Menu Page 2 & Dials](docs/IMENU_PAGE2_DIAL.md), [Font Repack](docs/FONT_REPACK.md), [B52→B113 Overview](docs/NEW_FEATURES_B52_TO_B113.md), and existing feature docs |

---

## Credits & Licence

Released under the MIT Licence; see [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md). Embedded CJK glyphs are converted from Google Noto Sans CJK SC (SIL OFL 1.1, `licenses/OFL-Noto-CJK.txt`).

Thanks to [z5mod](https://github.com/youyli03/z5mod), [wonder-lantern-z30](https://github.com/WonderLantern/wonder-lantern-z30), [WonderLantern-z6](https://github.com/WonderLantern/WonderLantern-z6), and [z7-qemu](https://github.com/WonderLantern/z7-qemu) / [z6-qemu](https://github.com/WonderLantern/z6-qemu).
