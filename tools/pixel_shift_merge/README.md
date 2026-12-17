# 像素位移电脑合成工具 / Pixel Shift PC Merge Tool

`Z5PixelShiftMerge.exe`（SHA-256 `01d542d9e98ac6b529a7d6ebee98167cbfa20b4252b392e717dc1fd93ff35458`）把 Z 5 像素位移拍的 NEF 合成为 DNG / JPG / 16 位 TIFF。合成代码直接包含相机模块里的同一份源码，结果与机内合成一致（16 张 DNG + JPG 已与相机逐字节核对）。

- 用法：双击运行，把照片文件夹拖进窗口，按拍摄时间自动分组，选格式和保存位置后开始合成。只支持 FX、14 位、无压缩 NEF。
- 源码：`pctool/`（界面、命令行、核心），`hires/`、`jpeg/` 是从卡上模块共享过来的合成与 JPEG 代码。说明见 [pctool/README.md](pctool/README.md)。
- 编译：Visual Studio 2022+ 的 C 工具，运行 `pctool\build.cmd [输出目录]`（静态 CRT，只依赖系统 DLL）。MSVC 输出含时间戳，重新编译的 exe 不会逐字节相同，合成结果相同。
- 原理：见 [docs/PIXEL_SHIFT.md](../../docs/PIXEL_SHIFT.md)。

English: drag the folder with the pixel-shift NEFs (FX, 14-bit, uncompressed) into the window; sets are grouped by capture time; choose DNG / JPG / TIFF and start. The merge code is the same source as the in-camera merge. Build with `pctool\build.cmd` (Visual Studio 2022+ C tools).

左侧「还原」可将单张非压缩 Z5 NEF 输出为 DNG，保留原始 Bayer 数据。 / Restore exports individual uncompressed Z5 NEFs to mosaic DNG.
