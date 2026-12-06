# Z5 Extensions

> [!CAUTION]
> ## ⚠️ 刷回原厂必读（2026-12-05 更新）
>
> **请用安装器生成的“刷回原厂用这个（只含原厂MAIN）”文件夹里的 `EG165050.BIN` 恢复原厂。不要用尼康官网的完整包 `Z_5_0150.bin`。**
>
> - **为什么**：本项目只改 MAIN。原厂 MAIN 单文件只重写 MAIN，副处理器 EX 等其他部分都不动。作者已实机测试：用它刷回原厂，再刷回扩展固件，都正常。
> - **用完整包会怎样**：完整包除了 MAIN，还会重写**副处理器 EX、机身防抖 VR、触摸屏**。这几部分都在进度条的**第 1 格**里完成，可能停很久。**如果这时取出电池，相机可能完全无法开机，并且不能用软件修复，只能拆机或送尼康维修。**
> - **已经发生过**：一位用户用完整包刷回原厂，在**第 1 格停了约 20 分钟**后取出电池，相机无法使用。
> - **刷机前**：电池充满。**取下第三方镜头**，装尼康镜头或机身盖。卡上只放一个固件文件。
> - **刷机中**：不要关机、不要取出电池或存储卡、不要按键。进度长时间不动时**继续等待**，拍下屏幕并联系维护者，**不要取出电池**。
> - **镜头兼容性**：作者只用**尼康原厂、腾龙和唯卓仕**镜头测试过。其他第三方镜头（特别是其他国产品牌）**不能保证**正常使用。已有一例报告：永诺 85 mm 在本固件下无法识别光圈环、无法激活镜头，原因调查中。
> - **救砖的范围**：SAPP 救援只能救 MAIN。EX 损坏时它也无能为力。
>
> 完整步骤见下方[恢复](#恢复)。

> [!TIP]
> ### 📖 [3D LUT 与 100 种预设使用教程 →](docs/LUT_GUIDE.md) · 🔧 [B52 → B113 新增功能技术实现 →](docs/NEW_FEATURES_B52_TO_B113.md)
> 当前发布版为 **B113**（固件 **B108** + 卡上模块 **B113**）。
> **救砖（SAPP）**：MAIN 固件损坏可以不拆机救回，原理和方法见 [WonderLantern/z5-sapp-rescue](https://github.com/WonderLantern/z5-sapp-rescue)。

**简体中文** · [English](README.en.md)

尼康 Z 5（固件 C 1.50）的功能扩展。**本仓库不含任何尼康固件或原厂字库字节**：你需要自备官方更新文件，由自动安装器或 `patch.py` 在本机校验并生成刷机文件。

与尼康公司无关，也未获其授权或支持。**刷入修改过的固件有使相机损坏的风险，一切后果自负。**

---

## 下载（Windows 免安装自动工具 + 独立 100 种 LUT 预设包）

前往 **[B113 发布页（Releases）](https://github.com/WonderLantern/wonder-lantern-z5/releases/tag/b113-20261206)** 下载：

| 下载文件 | 说明 |
| --- | --- |
| **[`Z5Extensions.exe`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/b113-20261206/Z5Extensions.exe)** | **Windows 中文自动安装器**（无需安装 Python）：选择自备的原厂 `Z_5_0150.bin`，自动生成 B108 固件、B113 卡上模块、10 个起步 LUT、离线 LUT 转换器、快门声音转换器以及原厂 MAIN 恢复文件 |
| **[`Z5Extensions-EN.exe`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/b113-20261206/Z5Extensions-EN.exe)** | **Windows 英文自动安装器**（English UI & guide） |
| **[`Z5-LUT-100-ZH.zip`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/b113-20261206/Z5-LUT-100-ZH.zip)** | **100 种机内 3D LUT 预设库（中文命名版）**，含 `001-经典胶片.WL3` ～ `100-暖高光.WL3` + 离线预览网页 `index.html`（5 组 CC0 样片，按住看原图） |
| **[`Z5-LUT-100-EN.zip`](https://github.com/WonderLantern/wonder-lantern-z5/releases/download/b113-20261206/Z5-LUT-100-EN.zip)** | **100 种机内 3D LUT 预设库（英文命名版）**，含 `001-FILM.WL3` ～ `100-WARM-HIGHLIGHT.WL3` + 英文离线预览网页 `index.html` |

> 旧版 B52 自动安装器已下线，升级请直接下载新版 `Z5Extensions.exe` 重新生成。首次生成需联网下载并校验 `z5mod` 解码器；若因代理/加速器下载失败，程序会弹出链接，用浏览器下载后在程序里导入即可（仍会逐文件核对 SHA-256）。

---

## 本次 B52 → B113 新增了什么

| 版本阶段 | 新增功能 | 说明 | 实机验证 |
| --- | --- | --- | --- |
| **B56** | **固件内置常用汉字字库** | 在本机重排原厂字库区并注入 3,000 个开源 Noto Sans GB2312 一级汉字，扩展菜单不再缺字（说明：会移除阿拉伯/印地/泰文等 6 种小语种字库，中英文正常） | **作者实机验证通过** |
| **B53–B65** | **宽区域 AF（L/S）框内人脸/眼部/动物识别** | 在宽区域 AF (L) 和 (S) 下启用框内人脸/眼部与动物识别（需在 `a4` 开启）；支持跟踪 ID 粘滞、死区防抖、12 帧缺失保持、AF-S 合焦隐藏红框与原厂人脸框配色 | **作者实机验证通过**（B65） |
| **B82** | **连拍定格选项** | 新增连拍画面定格开关 | 已合入模块 |
| **B84** | **人像美颜磨皮（F5）** | 图像效果 → 美颜磨皮（关闭 / 低 / 中 / 高），肤色色度掩膜 + Y 平面保边平滑，保留五官与发丝细节 | **作者实机验证通过** |
| **B85** | **视频码率提升** | 提供原厂 / 均衡 / 高质量三档码率，提升 4K/1080p 高画质码率 | 已合入模块 |
| **B86–B99 / B108** | **机内 3D LUT + 实时取景预览** | 17³ 三线性 3D LUT（`.WL3` 格式，内嵌中英文名与缩略图），支持 0%–100% 强度；**B108 固件新增实时取景 MIPU 拟合预览**；附 10 个起步 LUT + 独立 100 种预设库 + 离线 `.cube/.3dl/HaldCLUT` 浏览器转换器 | **作者实机验证通过**（B108） |
| **B109–B110** | **机内柔焦（白柔 / 黑柔）** | 图像效果 → 柔焦：白柔 / 黑柔 1–3 档，与 LUT 共享亮度遍历，柔和高光并营造胶片光晕 | **作者实机验证通过**（B110） |
| **B100–B107 / B110–B113** | **照片 i 菜单第 2 页 + 原厂样式拨轮条 + f1 扩展** | 照片 i 菜单新增第 2 页快捷格（画幅、LUT、美颜、柔焦、胶片颗粒），`f1` 列表扩展至 42 行；底部调节条全部采用**原厂单排/双排拨轮条**与 2px 黑边标题；B113 将 LUT 格升级为**前拨轮调强度、后拨轮切风格**双排条 | B107/B110/B112 实机通过；**B113 LUT 双排拨轮条 `camera_verified: false`** |

> 完整原有功能（自定义快门声音、照片原生画幅 4:3/5:4/2.33:1、胶片颗粒与 NEF XMP 写入、胶片日期水印、B 门定时多张、自定义 DISP、直方图水平仪同框、取景网格 3×3/2×2、照片斑马纹、竖拍界面/触控、焦距与电量百分比、连拍提速、双卡慢卡开机加载、USB PTP 直连）均完整保留。
> 详细实现原理与源码导览见 [docs/NEW_FEATURES_B52_TO_B113.md](docs/NEW_FEATURES_B52_TO_B113.md)。

---

## 3D LUT 与 100 种预设使用说明（必读）

安装器生成的 `card/LUT/` 已自带 **10 个起步预设**（`1.WL3` ～ `10.WL3`）。想更换为 100 种预设库中的任意风格，或导入自己的 `.cube` 文件，请按以下步骤操作：

1. **浏览挑选预设**：下载并解压 `Z5-LUT-100-ZH.zip`（中文名）或 `Z5-LUT-100-EN.zip`（英文名），双击打开 `index.html` 预览全部 100 种效果（支持切换 5 组 CC0 样片，**按住图片可对比原图**）。
2. **复制到卡并改短文件名（关键！）**：
   - 在存储卡（卡槽 1）根目录新建或打开 `LUT` 文件夹。
   - 挑选最多 **10 个** `.WL3` 文件放进去，并**必须改名为**：
     ```text
     A:\LUT\1.WL3
     A:\LUT\2.WL3
     A:\LUT\3.WL3
     ...
     A:\LUT\10.WL3
     ```
   - **为什么必须改成 `1.WL3`～`10.WL3`？** 相机底层文件接口只认 **8.3 短文件名**（不支持中文名或长文件名）。**放心，每个 `.WL3` 文件内部自带中英文名称和缩略图，改名后相机菜单里依然会正常显示「经典胶片」等风格名，不会变成数字。**
3. **机内使用与优化校准建议**：
   - 菜单入口：**设定菜单 → 扩展功能 → 图像效果 → LUT**，或直接按 **i 键 → 第 2 页 → LUT**。
   - **避免色彩冲突**：使用 LUT 时建议将原厂「设定优化校准」设为 **中性（NL）** 或 **标准（SD）**；NEF 原始 RAW 数据不受 LUT 影响。
4. **导入自己的 `.cube` / `.3dl` / HaldCLUT**：打开安装器输出目录中的 `lut_converter/convert.html`（完全离线），转换导出 `.WL3` 后改名为 `1.WL3`～`10.WL3` 放入卡上 `LUT\` 即可。

更详细的图文说明与技术细节见 **[docs/LUT_GUIDE.md](docs/LUT_GUIDE.md)**。

---

## 快速开始（命令行 / 手动构建）

Windows 用户推荐直接用上方 `Z5Extensions.exe`；命令行用户（Python 3.10+）可按以下步骤构建：

### 1. 准备原厂固件

从尼康官网下载 Z 5 C 1.50 更新文件 `Z_5_0150.bin`，校验 SHA-256：
`efc0ce70dcafdd96c64e95d8d50f6b7f0509fc0c2840b28d12b6f9e4877ee776`

### 2. 本机生成刷机包

```bash
python patch.py --source Z_5_0150.bin --output output
```

首次运行会联网拉取固定提交的 [z5mod](https://github.com/youyli03/z5mod) 解码器并校验哈希。程序会先在本机用原厂固件和开源 Noto Sans 字形重排字库区，再核对全部 105 处代码补丁原字节，只有最终哈希完全匹配清单才会写出文件：

```text
output/EG165050.BIN                 B108 刷机文件（请勿分发）
output/card/Z5APP.BIN               B113 卡上模块
output/card/SHUTTER/MENU.DAT        设置文件（默认全关，必须保留）
output/card/SHUTTER/1.WAV ~ 5.WAV   默认 5 个测试快门音效
output/card/LUT/1.WL3 ~ 10.WL3      10 个起步 3D LUT 预设
output/card/Z5LOG/DIAG01~20.BIN     20 个测试记录槽位
output/lut_converter/               离线浏览器 LUT 转换器
output/restore-stock-MAIN/          刷回原厂专用单 MAIN 文件
```

核对 SHA-256：
- `EG165050.BIN`（B108 固件）：`2427efaaca7ed4f6d98d08f5757d2b9b52ba6de731bd8383498aae4f3073814f`
- `card/Z5APP.BIN`（B113 模块）：`decac24659e4d1881bdfee6a8c84081da2c6670e04582307438a8c16dae6f29b`
- `restore-stock-MAIN/EG165050.BIN`（原厂 MAIN）：`1d9742a951ea8a8ebe695fa9bb1f29a3be73e16dfe4a8372d997e903bbc58e98`

### 3. 刷入固件（从 B52 或更早版本升级需刷一次）

1. 电池充满，**取下第三方镜头**，装尼康镜头或机身盖。卡槽 1 存储卡根目录只放 `EG165050.BIN`。
2. 设定菜单 → 固件版本 → 更新，按屏幕提示完成。
3. 关机，取下电池片刻再装回。
4. 删除卡上的 `EG165050.BIN`。

### 4. 复制卡上文件

将 `output/card/` 里的所有内容复制到卡槽 1 存储卡根目录（升级老用户建议先备份原有 `SHUTTER\MENU.DAT` 和 `1.WAV~5.WAV`）：

```text
A:\Z5APP.BIN
A:\SHUTTER\MENU.DAT
A:\SHUTTER\1.WAV ~ 5.WAV
A:\LUT\1.WL3 ~ 10.WL3
A:\Z5LOG\DIAG01.BIN ~ DIAG20.BIN
```

---

## 菜单结构（B113）

卡上模块设置集中在**设定菜单最后三行**（「扩展功能」「连拍提速」「保存测试记录」），此外照片拍摄菜单含「照片画幅」「B门定时」，自定义设定 `d8` 含 3×3 / 2×2 网格，`f1` 支持将画幅 / LUT / 美颜 / 柔焦 / 颗粒放入照片 i 菜单（含第 2 页）。

```text
扩展功能
├─ 快门声音        电子/机械分开开关、类型 1–5、音量、重新载入
├─ 竖拍功能        竖拍显示、竖拍触控
├─ 显示功能        照片高光显示（斑马纹）、焦距显示、电量显示
├─ 图像效果        LUT（预设/强度/预览）、美颜磨皮（低/中/高）、柔焦（白柔/黑柔 1–3）
├─ 胶片功能        胶片颗粒（FUJI400/HP5、强度 1–6、NEF 写入）、胶片日期水印
├─ 视频码率        原厂 / 均衡 / 高质量
└─ 自定义DISP      DISP0～DISP3 独立配置水平仪、直方图与详细信息
```

菜单语言自动跟随相机设置：简体/繁体中文显示简体中文，其他语言显示英文。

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
| `patch.py`、`patch_data/` | 本机补丁器、105 处代码补丁清单与开源 Noto Sans SC 字形数据（不含任何尼康固件或原厂字库字节） |
| `card/Z5APP.BIN`、`card/LUT/`、`card/SHUTTER/` | B113 预编译卡上模块、10 个起步 `.WL3` LUT 与 5 个测试快门音效 |
| `src/firmware_hooks/` | 固件钩子源码（含 B65 宽区域 AF `wide_af_subject.S`、开源字库重排 `repack_fonts.py` 等） |
| `src/card_module/` | 卡上模块核心源码（含 `lut/`、`imenu/`、`skin_softening/` 等） |
| `tools/lut_converter/` | 离线浏览器 `.cube` / `.3dl` / HaldCLUT → `.WL3` 转换工具 |
| `tools/windows_packager/` | Windows 免安装自动安装器打包脚本与源码 |
| `docs/` | [LUT 使用指南](docs/LUT_GUIDE.md)、[B52→B113 技术实现](docs/NEW_FEATURES_B52_TO_B113.md)、[照片画幅](docs/PHOTO_ASPECT.md)、[胶片颗粒](docs/FILM_GRAIN.md)、[B 门定时](docs/TIMED_BULB.md)、[连拍提速](docs/BURST_SPEED.md)、[卡模块构建](docs/CARD_MODULE_BUILD.md) |

---

## 致谢与许可

本项目代码以 MIT 许可发布，见 [LICENSE](LICENSE) 和 [NOTICE.md](NOTICE.md)。内置汉字字形来自 Google Noto Sans CJK SC（SIL OFL 1.1，见 `licenses/OFL-Noto-CJK.txt`）。

感谢 [z5mod](https://github.com/youyli03/z5mod)、[wonder-lantern-z30](https://github.com/WonderLantern/wonder-lantern-z30)、[WonderLantern-z6](https://github.com/WonderLantern/WonderLantern-z6) 与 [z7-qemu](https://github.com/WonderLantern/z7-qemu) / [z6-qemu](https://github.com/WonderLantern/z6-qemu) 的作者和贡献者。
