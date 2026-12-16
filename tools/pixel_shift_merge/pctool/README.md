# 电脑像素位移合成工具（pctool）

Windows 程序 `Z5PixelShiftMerge.exe`：把 Z5 像素位移拍的 NEF 在电脑上合成为 DNG / JPG / 16 位 TIFF。
合成算法直接复用相机模块的源码，因此结果与机内合成一致：

| 部分 | 来源 |
|---|---|
| 4 / 8 张（理想位置，8 张两两相加） | 移植自 `pxs_merge.inc` 的 `pxs_do_pairs` |
| 16 / 24 张（测位移 + drizzle，×√2 / ×2） | `../hires/pxs_hires_core.inc` 原样包含；选窗口与校验逻辑照搬 `pxs_hires.inc` |
| JPEG（Q98、4:4:4、色调、锐化、暗部色度） | `../jpeg/pxs_jpeg.inc` 原样包含（新增 `pxj_header2`：可传入完整 EXIF） |
| 16 位 TIFF | 与 JPEG 同一条渲染流程（16 位色调表 + 暗部色度表，`make_pc_tables.py` 生成），不锐化 |

电脑端新增：全部 CPU 核心（按 64 列分块分发）、按拍摄时间分组、从第一张 NEF 复制 EXIF（不复制
MakerNote 与序列号）、输出不覆盖已有文件、失败或停止时删除半成品。

## 文件

- `pstool_core.c` / `pstool.h`：NEF 解析、分组、合成、DNG/JPG/TIFF 写出
- `pstool_gui.c`：Win32 窗口（拖放、勾选分组、格式、保存位置、进度），按系统界面语言显示中文或英文
- `pstool_cli.c`：命令行版（测试用）：`pstool_cli [--dng] [--jpg] [--tif] [--out DIR] [--n 16] [--group K] [--list] 路径...`
- `make_pc_tables.py` → `pstool_tables.h`（色调锚点改了要重新生成）
- `pstool.rc`、`pstool.manifest`、`pstool.ico`
- `build.cmd [输出目录]`：用 Visual Studio（MSVC）编译，静态 CRT，只依赖系统 DLL

## 分组规则

按 DateTimeOriginal + SubSecTimeOriginal 排序；相邻两张间隔大于 max(3 s, 2×快门 + 2.5 s)、
换文件夹、或 ISO / 快门 / 光圈 / 焦距变化就分组。张数不是 4/8/16/24 时用更细的间隔
（max(1.8 s, 1.5×快门 + 1.6 s)）再分一次；仍不对就标为“张数不对”。界面里可以手动指定每组张数。
120 张历史测试 NEF：组内间隔 ≤ 1.3 s，组间 ≥ 4 分钟，分组全部正确。

## 核对记录（2026-12-12）

- 8 张（DSC_3479–3486）：DNG 图像数据与相机 `PXS_cam_8shot_3479.DNG` 逐字节相同；JPG 的图像部分与
  `pxj_run.py`（已证与相机一致）逐字节相同。
- 16 张（DSC_3438–3453）：与 `../hires/hr_host.c`（gcc、单线程、16 行分带，固定同一窗口）输出逐字节相同。
- 尚未与相机对同一组 16/24 张的合成结果直接比较。
- 速度（16 线程）：8 张 1.2 s，16 张 2.3–2.6 s，24 张 6.9 s（三种格式一起）。

## 与相机同组对比（2026-12-12，X44 / X47 实拍）

- X44 4 张（113NCZ_5，DSC_3969–3972，理想位置合成）：相机 `PXS_0001.JPG` 图像数据 = 电脑 `--ideal4` 结果，逐字节相同。
- X47 16 张（114PXS16，PXS_3973–3988）：相机 `3973_MRG.DNG` 图像数据与 `3973_MRG.JPG` 图像部分 = 电脑结果，逐字节相同；
  实测位移 16 个全部一致。电脑直接从读卡器读 NEF：20.9 s（相机 7.7 min）。
- X47 4 张（115PXS04，PXS_3989–3992，X46 起按实测位移合成）：相机 `3989_MRG.JPG` 图像部分 = 电脑结果，逐字节相同；
  放大后锯齿消失（X44 理想位置合成有点状锯齿）。实测位移 (0,1.12) (1.24,1.03) (1.23,0.19)。
