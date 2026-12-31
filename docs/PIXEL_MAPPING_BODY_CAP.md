# Pixel Mapping with Body Cap Only (No Lens Required)

Enables Nikon Z 5 (firmware C 1.50) **Setup Menu → Pixel mapping** to run with only the BF-N1 body cap fitted (no Z-mount lens or FTZ adapter attached).

## Summary of Change

A single 1-byte read-only data edit in `MAIN` (`eg1650_015001.bi`, load base `0x10020000`), with zero executable instructions modified:

| Location | Before | After | Meaning |
| --- | --- | --- | --- |
| VA `0x10A06D04` (file offset `0x009E6D04`) | `0x07` | `0x06` | Reduce Check ID `0x71` predicate count from 7 to 6, dropping only trailing predicate `0x6C` |

Output `EG165050.BIN` SHA-256 (D34 + this 1-byte edit):
`1b4a93679853e6ec38296ac2c9fd7d004be2ea8911d16696f50fc0d6d3bad2bd`

## Static Analysis (Z 5 C 1.50 MAIN)

### 1. Menu Availability Gate

- Setup Menu Row 18 (`0x114A3C30`, string ID `0x06D7` `"Pixel mapping"`, item ID `0x20D9`, Page `0x01F7`) checks availability via `0x10495EB2` → `check_eval(0x71)` at `0x104B54A8` (remote/PTP also calls `check_eval(0x71)` at `0x102BFA30`).
- `check_eval` (`0x104B54A8`) reads descriptor table `0x10A06978 + check_id * 8` (`{ u32 pred_ptr; u16 count; u16 pad; }`), loops `for (r4 = 0; r4 < count; r4++)`, and calls each predicate via `0x10A064FC[pred_id]`. Any nonzero return disables the menu item and stores the failing predicate ID in `0xC181ADE0`; otherwise it stores `0x9B` and returns `0` (enabled).
- Check ID `0x71` (`0x10A06D00`) has `pred_ptr = 0x10A068A2`, `count = 7`, with predicate list:
  `[0x61, 0x1D, 0x1F, 0x09, 0x08, 0x6B, 0x6C]`
- Predicate `0x6C` (`0x104B800E`) is **exclusive to Check ID `0x71`** (no direct `BL` callers, no other references in `0x10A06978`, and `0x104B54FA` single-predicate evaluator has zero `BL` callers):
  - Calls `SETTING_READ(0x2014)` (`0x10456098`) and returns `1` (disabled) iff `(val & 0xFF) == 0`.
  - Setting `0x2014` is the attached lens type (`0` = no lens / body cap, `1` = F-mount CPU via FTZ, `2` = non-CPU lens via FTZ, `3` = Z-mount CPU lens).
- Reducing `count` at `0x10A06D04` from `7` to `6` skips only index `6` (`0x6C`) while keeping all 6 other availability checks intact (`0x61`, `0x1D`, `0x1F`, `0x09`, `0x08`, and `0x6B` / `0x2903` in `AccessoryStateService.c`).

### 2. Downstream Hardware & Safety Audit

Tracing the Pixel Mapping Start handler (`0x10495F16`), 10-step state machine (`0x1022A820`–`0x1022AB22`), `FrontEndService`, `CaptureSequenceService`, `CSEQEV10`, and `PixelMappingService` (`0x1029056E`–`0x10293664`) confirms that `0x2014 == 0` requires no electronic lens communication and takes the same no-lens path as Nikon's already-allowed FTZ + non-CPU lens mode (`0x2014 == 2`):

- **Dark-frame parameter setup (`0x1015A5D0` case `2` → `0x10075538`)**: Both `0x2014 == 0` and `0x2014 == 2` branch to `0x10075560`, initializing the APEX aperture structs to invalid (`-1`) via `0x101DF962` without calling any lens APIs.
- **Capture sequence preparation (`0x100766BC` → `0x1020678C` → `0x102084FC` case `3`)**:
  - `0x1020371A` parks body IBIS (`0x101E6068`) and skips lens VR (`0x102036C0` returns immediately when lens VR capability is 0).
  - `0x1020355A` guards aperture drive (`0x101E9470`) on lens query success, diaphragm type, and `Av != -1`; with no lens attached it branches cleanly to `0x10202C90` (0 ms stop-down delay, no-op completion).
- **Shutter release (`0x1020576A` case `3` @ `0x102057FC`)**: Explicitly skips `0x10205736` (lens/VR pre-release commands) and only invokes mechanical shutter control (`0x100F284C` → `0x101B9EFA` / `0x101B917C`).
- **Lens busy check (`0x10186710`)**: Returns `{0, 1}` (not busy) immediately when `[0xC18C8C68 + 6]` is neither `1` nor `3`.
- **Unmodified hardware & NVRAM guards**:
  - Low-battery check (`0x1901` → Dialog `0x150`) and sensor temperature limits (`0x1022CB78` → Dialog `0x14E`) remain intact.
  - Dark-frame brightness check (`0x10291A00` + `0x102918FA` + `0x1029175E` → Dialog `0x14F`, `"The operation cannot be completed; the ambient lighting is too bright."`) remains intact; on any nonzero error code, `0x10496132` skips the NVRAM commit (`0x104498AC` / `0x104498C6`) and jumps straight to cleanup (`0x104498F0`).

### 3. Compatibility with D34 / D39 `Z5APP.BIN`

- `0x009E6D04` does not overlap any of the 211 D34 edits or the font repack region (which ends at `0x10A064FC`).
- Scanning all 32-bit words in `card/Z5APP.BIN` (`77103082…`) and `d34_appended_code` found zero references to `0x10A068A2`, `0x10A06D00..0x10A06D07`, or `0x104B800E`.

## Verification

- **Static / build**: `patch.py` builds `EG165050.BIN` cleanly with valid `CRC-16 HQX` (`0x6C81`, full-image remainder `0x0000`), byte-diffing D34 at exactly 3 bytes (`0x009E6D04: 07 → 06` + 2-byte CRC trailer). `tools/windows_packager` unit tests pass.
- **Camera tested**: Flashed `EG165050.BIN` (D34 + this 1-byte edit) onto a physical Nikon Z 5 running C 1.50; **Setup Menu → Pixel mapping** became selectable with only the body cap fitted and ran to `"Pixel mapping complete."` cleanly.

## Usage Note

When running Pixel Mapping with only the body cap fitted, ensure the body cap is firmly locked and run in a dark room (or with the capped body covered) at room temperature to avoid stray light leaking around the cap edges.
