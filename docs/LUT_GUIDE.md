# Z5 机内 3D LUT 与 100 种预设库使用指南 / In-Camera 3D LUT Guide

适用于 **C140 及以上版本**（固件 C125 + 卡上模块 C140）。相机在 JPEG 生成时直接查表套用 LUT（NEF 原始数据不变），取景画面实时预览近似效果。格式与实现原理见 [LUT_L84.md](LUT_L84.md)。

> 从 B113 升级：C140 改用 `.L84` 格式，槽位从 10 个增加到 16 个。旧的 `.WL3` 仍能读，但建议换成新文件。

## 1. 随包预设与 100 种预设库

- 安装器输出的 `LUT\` 文件夹已有 10 个起步预设 `1.L84` ～ `10.L84`（按新取景算法重新拟合）。
- 发布页单独提供 **`Z5-LUT-100-L84.zip`**：100 种预设（文件名如 `001-FILM.L84`），附离线预览网页 `index.html`（中英文名称，按住样片对比原图）。1–9 号来自 NextZ5（MIT），31–100 号改编自 RawTherapee Film Simulation Collection（CC BY-SA 4.0），许可文件都在压缩包里；分享时请遵守相应许可。

## 2. 放到存储卡上（8.3 短文件名）

1. 在卡槽 1 存储卡根目录打开或新建 `LUT` 文件夹。
2. 放入最多 16 个 `.L84` 文件，并改名为 `1.L84` ～ `16.L84`：
   ```text
   A:\LUT\1.L84
   A:\LUT\2.L84
   ...
   A:\LUT\16.L84
   ```
   相机只认 8.3 短文件名。风格名称存在文件里，改名后菜单仍显示「经典胶片」等名称。
3. 每个 `.L84` 约 4 MiB。切换 LUT 时相机读一次（约零点几秒），拍照时不再读卡。

## 3. 在相机上使用

- 入口：设定菜单 → 扩展功能 → 图像效果 → LUT；或照片 i 菜单第 2 页的 LUT 格（后拨轮选风格、前拨轮调强度）。
- 建议把原厂「设定优化校准」设为标准（SD）或中性（NL），避免叠加过度。
- 取景预览是原厂取景参数的近似，与成片会有差别，以成片为准。

## 4. 导入自己的 LUT

打开安装器输出目录里的 `Z5-C140-LUT转换器.html`（英文版为 `Z5-LUT-Converter.html`），全程离线，推荐新版 Chrome 或 Edge：
1. 拖入适用于普通照片的 sRGB / Rec.709 LUT：`.cube`、`.3dl`、HaldCLUT PNG，也可以导入旧的 `.WL3` / `.WL3L`；一次最多 16 个；
2. 可修改中英文菜单名和卡上编号（1–16）；按住预览图看原图。预览照片会嵌入导出文件作为菜单缩略图，分享前请确认照片和 LUT 的使用许可；
3. 单个下载放进卡上 `LUT\`；批量下载为 ZIP，解压后把里面的 `LUT` 文件夹合并到卡根目录。同名文件会替换原预设，想保留随包 10 款可从 11 号开始。浏览器若给文件名加了括号，请改回 `1.L84` ～ `16.L84`。

转换器同时生成四档取景预览拟合参数，写在文件头里。

---

## English summary

C140 reads `LUT\1.L84` .. `LUT\16.L84` (8.3 names; the style name is stored inside the file). The installer output has 10 starter LUTs and `Z5-LUT-Converter.html`, an offline page that turns `.cube` / `.3dl` / HaldCLUT into `.L84`. The 100-preset library is a separate download, `Z5-LUT-100-L84.zip`, with an `index.html` gallery. Menu: Setup > Extensions > Image effects > LUT, or photo i-menu page 2 (rear dial = style, front dial = strength). The converter also imports old `.WL3` files (up to 16 per batch) and lets you set the menu names and slot number. Old `.WL3` files still load in the camera. Live view shows an approximation; the JPEG is the reference.
