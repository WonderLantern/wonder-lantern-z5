<h2 align="center">🌐 <b>简体中文</b> &nbsp;｜&nbsp; <a href="README.en.md">English</a></h2>

# Z5 Extensions

<h2 align="center">📘 <a href="docs/manual/Z5-C140-图文安装教程.pdf">图文安装教程（PDF）</a></h2>
<p align="center">第一次安装请先看这份：从下载到开机的 9 个步骤，附安装包里每个文件的说明</p>

> [!CAUTION]
> ## ⚠️ 刷回原厂必读（2026-12-17 更新）
>
> **请用安装器生成的“刷回原厂用这个（只含原厂MAIN）”文件夹里的 `EG165050.BIN` 恢复原厂。不要用尼康官网的完整包 `Z_5_0150.bin`。**
>
> - **为什么**：本项目只改 MAIN。原厂 MAIN 单文件只重写 MAIN，副处理器 EX 等其他部分都不动。作者已实机测试：用它刷回原厂，再刷回扩展固件，都正常。
> - **用完整包会怎样**：完整包除了 MAIN，还会重写**副处理器 EX、机身防抖 VR、触摸屏**。这几部分都在进度条的**第 1 格**里完成，可能停很久。**如果这时取出电池，相机可能完全无法开机，并且不能用软件修复，只能拆机或送尼康维修。**
> - **已经发生过**：一位用户用完整包刷回原厂，在**第 1 格停了约 20 分钟**后取出电池，相机无法使用。
> - **刷机前**：电池充满。**取下第三方镜头**，装尼康镜头或机身盖。卡上只放一个固件文件。
> - **刷机中**：不要关机、不要取出电池或存储卡、不要按键。进度长时间不动时**继续等待**，拍下屏幕并联系维护者，**不要取出电池**。
> - **镜头兼容性**：作者只用**尼康原厂、腾龙和唯卓仕**镜头测试过。其他第三方镜头（特别是其他国产品牌）**不能保证**正常使用。已有一例报告：永诺 85 mm 在本固件下无法识别光圈环、无法激活镜头，原因调查中。
>   - **副厂镜头不能正常使用时，请先把镜头固件更新到厂商发布的最新版本再试**（用厂商自己的更新工具或底座）。**已经有镜头通过更新固件恢复正常使用的案例。**
> - **救砖的范围**：SAPP 救援只能救 MAIN。EX 损坏时它也无能为力。
>
> 完整步骤见下方[恢复](#恢复)。

> [!TIP]
> ### 📖 [使用说明 PDF](docs/manual/Z5-C140-使用说明.pdf) · [功能介绍 PDF](docs/manual/Z5-C140-功能介绍.pdf) · 🔧 [B113 → C140 实现说明 →](docs/NEW_FEATURES_B113_TO_C140.md)
> 当前发布版为 **C140（2026-12-18 更新）**：固件 **C125** 不变 + 新卡上模块（SHA-256 以 5b48b7f9 开头），各项已上机。
> 本次更新：实况照片主图也套 LUT；实况开着时自动保持单张（连拍下实况不触发）；按相机实际文件名前缀找 JPG（支持 Adobe RGB），只拍 RAW 时提示“需要JPEG”；开着实况关机后开机自动回到 FX 全画幅；像素位移修复部分机身第一张报 E31、每种张数只用一个文件夹、拍摄时临时切 FX；LUT 名称最多 24 字符（配新版转换器）。
> 已使用 C140 的用户只需更换卡根目录的 Z5APP.BIN（不用重刷固件）。缺少 Z5LOG 时仅补齐新卡模板中缺少的日志文件，保留已有设置和记录。
> **救砖（SAPP）**：MAIN 固件损坏可以不拆机救回，原理和方法见 [WonderLantern/z5-sapp-rescue](https://github.com/WonderLantern/z5-sapp-rescue)。

尼康 Z 5（固件 C 1.50）的功能扩展。**本仓库不含任何尼康固件或原厂字库字节**：你需要自备官方更新文件，由自动安装器或 `patch.py` 在本机校验并生成刷机文件。

与尼康公司无关，也未获其授权或支持。**刷入修改过的固件有使相机损坏的风险，一切后果自负。**

---

## 下载

前往 **[C140 发布页](https://github.com/WonderLantern/wonder-lantern-z5/releases/tag/c140-20261218)** 下载：

| 下载文件 | 说明 |
| --- | --- |
| **[`Z5Extensions.exe`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/c140-20261218/Z5Extensions.exe)** | **Windows 中文自动安装器**（无需安装 Python）：选择自备的原厂 `Z_5_0150.bin`，生成 C125 固件、C140 卡上模块、10 个起步 LUT、LUT 转换器、像素位移电脑合成工具、两份 PDF 说明、快门声音转换器和原厂 MAIN 恢复文件 |
| **[`Z5Extensions-EN.exe`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/c140-20261218/Z5Extensions-EN.exe)** | Windows 英文自动安装器（英文界面，附英文 PDF 说明） |
| **[`Z5PixelShiftMerge.exe`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/c140-20261218/Z5PixelShiftMerge.exe)** | 像素位移电脑合成工具（单独下载；安装器输出里也有同一个文件） |
| **[`Z5-LUT-100-L84.zip`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/c140-20261218/Z5-LUT-100-L84.zip)** | 100 种机内 LUT 预设（`.L84`）+ 离线预览网页 `index.html` |

> **⚠️ 从 B113 或更早版本升级，必须刷一次本次生成的 `EG165050.BIN`（C125 固件）**，只换卡上的 `Z5APP.BIN` 不行：实况照片、宽区人脸实际对焦和对焦点记录都需要新固件。
>
> 首次生成需联网下载并校验 `z5mod` 解码器；若因代理/加速器下载失败，程序会给出链接，用浏览器下载后在程序里导入即可（仍逐文件核对 SHA-256）。

---

## 功能一览

带 **🆕** 的是 **B113 → C140** 新增或有较大变化的功能。实现原理见 [docs/NEW_FEATURES_B113_TO_C140.md](docs/NEW_FEATURES_B113_TO_C140.md)。

| 功能 | 说明 | 实机验证 |
| --- | --- | --- |
| 🆕 实况照片 | 照片拍摄菜单 → 实况照片：半按预录 1080p 视频，按下快门后照片与视频合成一个 `LVP_xxxx.JPG`（三星 / Google Motion Photo 格式），也可半按住满 3 秒自动拍。见[实现说明](docs/LIVE_PHOTO.md) | **作者实机测试通过**（C140） |
| 🆕 像素位移 + 电脑合成 | 照片拍摄菜单 → 像素位移：4 / 8 / 16 / 24 张，16 张约 4800 万像素、24 张约 9600 万像素。**默认只拍 NEF，用随包的 `Z5PixelShiftMerge.exe` 在电脑上合成**（与机内合成结果逐字节相同，8 张约 1 秒），也可选机内合成 DNG / JPG。需要 FX 画幅、三脚架。见[实现说明](docs/PIXEL_SHIFT.md) | **作者实机测试通过**（C140）；电脑工具与相机结果一致 |
| 🆕 LUT 新引擎（L84，16 槽） | `.L84` 4 MiB 直查表，拍照时双核分块处理；取景预览按硬件槽位顺序重新拟合（离线平均色差 6.49 → 约 3.8）；随包 10 个预设，另有 100 种预设库和新版离线转换器。见[使用指南](docs/LUT_GUIDE.md) · [实现原理](docs/LUT_L84.md) | **作者实机测试通过**（C140） |
| 🆕 柔焦实时取景 | 白柔 / 黑柔在取景画面里就能看到效果 | B126 实机通过 |
| 🆕 宽区人脸实际对焦与对焦点记录 | 宽区 S/L 识别到人脸时，相机真正按人脸框对焦；照片回放的对焦点落在人脸上。见[实现说明](docs/WIDE_AREA_AF.md) | **作者实机测试通过**（C121） |
| 🆕 新卡设置文件 | 卡上没有 `SHUTTER\MENU.DAT` 时，第一次按扩展开关会自动建立（全部关闭） | **作者实机测试通过**（C140） |
| 🆕 修正 | 放大取景时焦距叠字、关闭竖拍后电量显示、快门声重复播放与切换、待机唤醒、i 菜单配置备份（`SHUTTER\Z5IMENU.BAK`）、定时 B 门状态 | **作者实机测试通过**（C140） |
| 宽区域 AF（L/S）框内识别 | 宽区 L/S 下识别框内人脸 / 眼部 / 动物（自定义设定 `a4`），跟踪 ID 粘滞、防抖、短暂丢失保持、原厂人脸框配色 | **作者实机测试通过**（B65） |
| 照片 i 菜单第 2 页与拨轮条 | 第 2 页快捷格（画幅、LUT、美颜、柔焦、颗粒），LUT 格后拨轮选风格、前拨轮调强度；`f1` 列表扩到 42 行。见[说明](docs/IMENU_PAGE2_DIAL.md) | B107/B110/B112 实机通过 |
| 人像美颜磨皮 | 图像效果 → 美颜磨皮：关 / 低 / 中 / 高。见[说明](docs/SKIN_SOFTENING.md) | **作者实机测试通过** |
| 柔焦（白柔 / 黑柔） | 图像效果 → 柔焦，各 1–3 档。见[说明](docs/SOFT_FOCUS.md) | **作者实机测试通过** |
| 固件内置常用汉字字库 | 本机重排原厂字库区，注入 3,000 个开源 Noto Sans CJK SC 汉字（会移除 6 种小语种字库，中英文不受影响）。见[说明](docs/FONT_REPACK.md) | **作者实机测试通过** |
| 视频码率提升 | 固件内置、默认生效，最高 135 Mbps，菜单不可调；建议 V30 以上存储卡 | 固件表改动 |
| 连拍定格 / 连拍提速（测试） | 连拍画面定格开关；机械快门 233 → 约 195 ms/张，只适合 AF-S。见[说明](docs/BURST_SPEED.md) | 部分上机 |
| 自定义快门声音 | 卡上 WAV，最多 5 个，电子 / 机械快门分开开关 | **作者实机测试通过** |
| 中英文菜单 | 跟随相机语言：简体 / 繁体中文显示简体中文，其他语言显示英文 | 中文实机；英文模拟器核对 |
| 照片画幅 | 4:3、5:4、2.33:1，原生裁切取景。见[说明](docs/PHOTO_ASPECT.md) | **作者实机测试通过** |
| 胶片颗粒 / NEF 写入 Lightroom 颗粒 | FUJI400 / HP5，强度 1–6；可把颗粒设置写进 NEF 的 XMP。见[说明](docs/FILM_GRAIN.md) | **作者实机测试通过** |
| 胶片日期水印 | JPG 右下角印日期，5 种格式、4 种颜色 | **作者实机测试通过** |
| B 门定时 | 照片拍摄菜单设时长、张数、间隔。见[说明](docs/TIMED_BULB.md) | **作者实机测试通过** |
| 自定义 DISP / 直方图水平仪同框 / 网格 / 斑马纹 | DISP0～DISP3 分别设置；d8 增加 3×3、2×2 网格；照片高光显示 | 通过 |
| 竖拍显示与触控（测试） | 竖拿相机时界面和触控转为竖版 | 作者实测 |
| 焦距显示 / 电量百分比 | 所有 CPU 镜头显示焦距；电池图标内显示百分比 | 通过 |
| 双卡 / 慢卡加载、待机唤醒修复 | 开机每 100 ms 重试，最多 40 次 | **作者实机测试通过** |
| USB 读取加速、USB 直连（实验） | 电脑读照片列表加速；PTP 厂商命令 `0x9FF0～0x9FF7`。见 [docs/PTP_USB.md](docs/PTP_USB.md) | 直连实机通过 |
| 测试记录 | 设定菜单「保存测试记录」，写入 `Z5LOG`（循环 20 份），不含照片内容 | 修复版离线验证 |

**本版不含**：鸟类识别、4K 24/25p 视野扩展（仍在研究，固件里的相关挂点在本版模块中不起作用，见实现说明第 3 节）。

**所有扩展功能默认关闭**，在 设定菜单 → 扩展功能 里按需打开。

---

## 使用步骤

完整图文步骤见安装器输出里的 **`Z5-C140-使用说明.pdf`**。简要：

1. 运行 `Z5Extensions.exe`，选择原厂 `Z_5_0150.bin`，生成结果文件夹。
2. **刷固件**（从 B113 或更早升级时必须）：电池充满，取下第三方镜头；把 `EG165050.BIN` 单独放在卡槽 1 根目录；设定菜单 → 固件版本 → 更新；更新画面会显示 **A 1.50 → A 1.50**，这是正常的（这个包只含 MAIN，版本号没有改），选「是」继续；完成后关机，删除卡上的 `EG165050.BIN`。
3. **复制卡上文件**到卡槽 1 根目录：`Z5APP.BIN` 和整个 `LUT` 文件夹。
4. **只有新卡**（卡上还没有 `SHUTTER` 文件夹）才把「新卡才用」里的 `SHUTTER`、`Z5LOG` 复制到根目录；老卡不要复制，以免覆盖你的设置和音效。
5. 像素位移的照片用 `Z5PixelShiftMerge.exe` 在电脑上合成：把照片文件夹拖进窗口，自动分组，选格式后开始合成（只认 FX、14 位、无压缩 NEF）。

安装器输出（中文版）：

```text
EG165050.BIN                    C125 固件（请勿分发）
Z5APP.BIN                       C140 卡上模块
LUT\1.L84 ~ 10.L84              10 个起步 LUT
新卡才用\SHUTTER\               MENU.DAT（全部扩展关闭）+ 1.WAV ~ 5.WAV
新卡才用\Z5LOG\                 20 个测试记录槽位
Z5-C140-LUT转换器.html                离线 LUT 转换器（.cube / .3dl / HaldCLUT / 旧 .WL3 → .L84）
Z5PixelShiftMerge.exe           像素位移电脑合成工具
Z5-C140-使用说明.pdf / 功能介绍.pdf
许可\                            随包 LUT 1–9 的 MIT 许可（NextZ5）
快门声音转换工具.exe 等            快门声音转换器（GPL-2.0）
刷回原厂用这个（只含原厂MAIN）\    原厂 MAIN 单文件
```

核对 SHA-256：
- `EG165050.BIN`（C125）：`a425a4f3e9ae38252a1f13819cbe982898a6b9c3e5f05572210740c18606743e`
- `Z5APP.BIN`（C140）：`5b48b7f92a3356fc04314667c9e639d676fde744227701d024817954a80aab10`
- 原厂 MAIN：`1d9742a951ea8a8ebe695fa9bb1f29a3be73e16dfe4a8372d997e903bbc58e98`

命令行（Python 3.10+）：`python patch.py --source Z_5_0150.bin --output output`（英文目录名：`new-card-only`、`licenses`、`Z5-LUT-Converter.html`）。

---

## LUT

- 卡上 `LUT\1.L84` ～ `LUT\16.L84`，最多 16 个，必须用数字短文件名（风格名存在文件里，菜单照常显示名称）。
- 100 种预设：下载 `Z5-LUT-100-L84.zip`，打开 `index.html` 挑选，复制后改名为 `1.L84` ～ `16.L84`。
- 自己的 `.cube` / `.3dl` / HaldCLUT：用 `Z5-C140-LUT转换器.html` 转换。
- 菜单：设定菜单 → 扩展功能 → 图像效果 → LUT，或照片 i 菜单第 2 页。建议原厂优化校准设为标准或中性。

详见 [docs/LUT_GUIDE.md](docs/LUT_GUIDE.md)。

---

## 菜单位置

```text
照片拍摄菜单   照片画幅、B门定时、实况照片、像素位移
设定菜单最后   扩展功能（快门声音、竖拍、显示、图像效果、胶片、自定义DISP）、连拍提速、保存测试记录
自定义设定     d8 网格 3×3 / 2×2；f1 可把画幅 / LUT / 美颜 / 柔焦 / 颗粒放进照片 i 菜单（含第 2 页）
```

### 已知问题与注意事项

- 实况照片与像素位移不能同时用（实况强制 16:9 取景流程，像素位移需要 FX）。`LVP_` 文件通过 USB 看不到，请用读卡器。
- 实况照片保存约 3 秒，这段时间里再半按不会开始新的预录。编码器异常时屏幕保持 ERR，长时间不消失请关机重开。
- 像素位移电脑工具只认 FX、14 位、无压缩 NEF；本版拍摄时会自动切换，拍完恢复。
- LUT 取景预览是近似效果，以成片为准；LUT 与实况照片同时开的速度未整体实测。
- 照片画幅、胶片颗粒、竖拍显示的已知问题见各自说明文档。

### 反馈测试问题

1. 让问题出现，停在出问题的画面，拍一张屏幕照片。
2. 马上进入设定菜单最后一行「保存测试记录」按 OK，记下编号，写一句当时做了什么、看到了什么。
3. 把卡上 `Z5LOG`（或 `SHUTTER`）里写过的 DIAG 文件、照片和说明一起发给维护者。记录包含像素位移、实况照片等最近状态、错误码、编号和耗时，不含照片内容。用 python tools/decode_c140_diag.py DIAG01.BIN 读取对应编号的文件。

---

## 恢复

死机时电源开关和拔卡可能没有反应：
1. 取下电池；
2. 拔卡或在电脑上删除卡上的 `Z5APP.BIN`；
3. 重新装电池开机（无模块时相机按原厂流程运行）。

### 刷回原厂（请用原厂 MAIN 单文件，不要用尼康完整包）

使用安装器输出目录中的「刷回原厂用这个（只含原厂MAIN）」（或 `restore-stock-MAIN/`）里的 `EG165050.BIN`（SHA-256 `1d9742a9…e98`）：
1. 电池充满，取下第三方镜头，装尼康镜头或机身盖。
2. 卡槽 1 根目录只放这份原厂 `EG165050.BIN`，删除 `Z5APP.BIN`。
3. 设定菜单 → 固件版本 → 更新；更新中切勿断电或拔电池。

---

## 仓库内容

| 路径 | 内容 |
| --- | --- |
| `patch.py`、`patch_data/` | 本机补丁器、132 处原字节核对的修改与追加代码清单、开源 Noto Sans SC 字形（不含尼康固件或原厂字库字节） |
| `card/` | C140 预编译卡上模块、10 个起步 `.L84` LUT、5 个测试快门音效 |
| `src/card_module/` | 卡上模块完整源码（可逐字节重建，见[构建说明](docs/CARD_MODULE_BUILD.md)） |
| `src/z5mod-sdk/` | 构建用的 z5mod SDK（MIT，已按本项目修改） |
| `src/firmware_hooks/` | 固件挂点源码（B65 宽区域 AF、字库重排等） |
| `tools/pixel_shift_merge/` | 像素位移电脑合成工具源码与预编译程序 |
| `tools/lut_converter/` | 离线 LUT 转换器（单个网页） |
| `tools/windows_packager/` | Windows 免安装自动安装器源码 |
| `docs/` | [B113→C140 实现说明](docs/NEW_FEATURES_B113_TO_C140.md)、[实况照片](docs/LIVE_PHOTO.md)、[像素位移](docs/PIXEL_SHIFT.md)、[L84 LUT](docs/LUT_L84.md)、[LUT 使用指南](docs/LUT_GUIDE.md)、[宽区域 AF](docs/WIDE_AREA_AF.md)、[B52→B113 实现说明](docs/NEW_FEATURES_B52_TO_B113.md)、PDF 说明（`docs/manual/`，英文版在 `docs/manual/en/`）及各功能说明 |

---

## 致谢与许可

本项目代码以 MIT 许可发布，见 [LICENSE](LICENSE) 和 [NOTICE.md](NOTICE.md)。内置汉字字形来自 Google Noto Sans CJK SC（SIL OFL 1.1，`licenses/OFL-Noto-CJK.txt`）。随包 LUT 1–9 号来自 NextZ5（MIT，`licenses/LUT-NextZ5-MIT.txt`）。`src/z5mod-sdk/` 来自 z5mod（MIT）。

感谢 [z5mod](https://github.com/youyli03/z5mod)、[NextZ5](https://github.com/11ly322/nextz5-fw)、[wonder-lantern-z30](https://github.com/WonderLantern/wonder-lantern-z30)、[WonderLantern-z6](https://github.com/WonderLantern/WonderLantern-z6) 与 [z7-qemu](https://github.com/WonderLantern/z7-qemu) / [z6-qemu](https://github.com/WonderLantern/z6-qemu) 的作者和贡献者。
