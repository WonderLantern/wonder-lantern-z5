# B113 → C140 新增功能与实现说明 / Technical Notes (B113 to C140)

本文写给想复刻或继续开发的人：说明 C140（固件 **C125** + 卡上模块 **C140**）相对上一次发布 B113（固件 B108 + 模块 B113）改了什么、每处改动在固件和源码里的位置，以及怎样从本仓库逐字节重建。

> **2026-12-18 模块更新**（固件 C125 不变，模块 `5b48b7f9`，各项已由作者上机验证）：见文末[第 9 节](#9-2026-12-18-模块更新--module-update)。

> 原版验证状态：**C140（C125 固件 + C140 模块）已由作者在相机上验证**（2026-12-17）。各功能此前的单独上机记录写在对应小节。本仓库不含任何尼康固件字节。

相关专题文档：[实况照片](LIVE_PHOTO.md) · [像素位移与电脑合成](PIXEL_SHIFT.md) · [L84 LUT 引擎与取景预览](LUT_L84.md) · [宽区域 AF](WIDE_AREA_AF.md) · [卡模块构建](CARD_MODULE_BUILD.md)

---

## 1. 版本与校验

| 部件 | 版本 | SHA-256 |
|---|---|---|
| 原厂更新包 `Z_5_0150.bin` | C 1.50 | `efc0ce70dcafdd96c64e95d8d50f6b7f0509fc0c2840b28d12b6f9e4877ee776` |
| 原厂 MAIN | C 1.50 | `1d9742a951ea8a8ebe695fa9bb1f29a3be73e16dfe4a8372d997e903bbc58e98` |
| 生成的 `EG165050.BIN` | C125 | `a425a4f3e9ae38252a1f13819cbe982898a6b9c3e5f05572210740c18606743e` |
| `Z5APP.BIN` | C140 | `5b48b7f92a3356fc04314667c9e639d676fde744227701d024817954a80aab10` |
| `Z5PixelShiftMerge.exe` | C140 包 | `01d542d9e98ac6b529a7d6ebee98167cbfa20b4252b392e717dc1fd93ff35458` |

`patch_data/patches.json` 的内容：字库重排参数（与 B113 相同）、132 处原字节核对的修改、一段 16,124 字节的追加代码，以及卡上文件的摘要。`patch.py` 只有在最终结果等于上表哈希时才写出文件。

---

## 2. 用户能看到的变化

| 功能 | 一句话 | 主要源码 | 上机情况 |
|---|---|---|---|
| 实况照片（LVP） | 照片模式半按预录 1080p 视频，按下快门后照片与视频合成一个 `LVP_xxxx.JPG`（三星 / Google Motion Photo 格式） | `livephoto.inc`、`lp_guard140.inc` + 固件 S77 挂点 | C140 实机通过（此前 S98 实测无撕裂、无跳帧） |
| 像素位移 | 4 / 8 / 16 / 24 张 IBIS 位移连拍，默认只拍 NEF，用电脑工具合成；也可机内合成 DNG / JPG | `pxs_*.inc`、`tools/pixel_shift_merge/` | C140 实机通过；电脑工具与相机合成逐字节相同 |
| LUT 新引擎（L84） | 4 MiB 直查表代替 17³ 插值，16 个槽位，取景预览按硬件槽位顺序重新拟合 | `l84.inc`、`nu113.inc`、`tile125.inc`、`lv84.inc`、`lut_lv.inc`、`alias112.inc` | C140 实机通过 |
| 柔焦实时取景 | 白柔 / 黑柔在取景里就能看到 | `soft_site.inc`（`-DLV_MIST`） | B126 实机通过 |
| 宽区域人脸实际对焦与对焦点记录 | 宽区 S/L 识别到人脸时，相机真正按人脸框对焦，照片回放的对焦点落在人脸上 | 固件 C118/C121 挂点 | C121 实机通过（回放对焦点正确） |
| 新卡设置文件 | 卡上没有 `MENU.DAT` 时，第一次按扩展开关会自动建立（全部关） | `main.c`（C140 第 3 项） | C140 实机通过 |
| 稳定性修正 | 放大取景焦距叠字、关闭竖拍后电量显示、快门声重复播放、i 菜单配置备份（`SHUTTER\Z5IMENU.BAK`）、定时 B 门等 | 见第 5 节 | C140 实机通过 |

**移除**：鸟类识别、4K 24/25p 视野扩展（研究分支保留，不在发布版）。固件里与它们相关的挂点仍在，但 C140 模块收到这些调用后立即返回原厂结果，见第 3 节。

所有扩展默认关闭：安装器生成的 `MENU.DAT`（`5A35534D 00010570`）把每个开关都设为关；没有 `MENU.DAT` 时模块的默认值也是关。

---

## 3. 固件：C125 相对 B108 的挂点

C125 的来历：B108 → C2（识鸟入口）→ C8 → C24 / C33 / C36 / C50（4K 视野扩展）→ S56…S77（实况照片）→ C118 / C121（宽区对焦）→ C125（4K 取景显示）。下表把 `patches.json` 里 B108 之外新增的 26 处修改按首次出现的版本归类（地址为 MAIN 内存地址，基址 `0x10020000`）。每处都在原函数入口或调用点放一个 4 字节对齐的 `ldr.w pc, [pc, #0]` 跳板，追加区代码先执行原指令，再调用卡上模块的 `vui_common` 分发（“kind” 号）。**没有卡上模块时，所有挂点都按原厂路径执行。**

| 版本 | 地址 | 用途 | C140 中的状态 |
|---|---|---|---|
| C2 | `0x100B6520` | 设置读取：a4 = 4（识鸟）对原厂代码报告为 0 | C140 不提供第 5 项，等同原厂 |
| C2 | `0x10365694` | 宽区 OSD 挂点 3 的识鸟版：先读模块的识鸟槽，再走 B65 逻辑 | 识鸟槽为 0 → 与 B65 相同 |
| C2 | `0x1047BBF2` | a4 设定页光标（第 5 行） | 不生效 |
| C8 | `0x10194D34` | 宽区半按挂点 2 的识鸟版 | 识鸟槽为 0 → 与 B65 相同 |
| C24 | `0x10198818`、`0x100F9162`、`0x100F918C` | 4K 设置拷贝、前端记录 a / b 查找（kind 60–62） | 模块立即返回（`dxoff139.inc`） |
| C33 | `0x100F947E`、`0x100F9810` | 前端记录宽高、偏移（kind 63–64） | 同上 |
| C36 | `0x1014445E`、`0x101BBC06` | 缓冲规划、采集尺寸（kind 65–66） | 同上 |
| C50 | `0x100F91B8`、`0x101BBCF6` | 表 c 查找、输出尺寸（kind 67–68） | 同上 |
| S77 | `0x10063758` | 快门 S2 边沿只读跟踪 | **实况照片使用** |
| S77 | `0x10063720` | 任务侧 1B 单次提交闸门（半按录像时不吞快门） | **实况照片使用** |
| S77 | `0x100A1866` | ID1D 帧源闸门（照片态取 1080p 帧） | **实况照片使用** |
| S77 | `0x100EED44` | 批次 Y 槽只读跟踪 | **实况照片使用** |
| S77 | `0x101A57D4` | IRQ66 记录（原 W1C 指令原样执行后记帧） | **实况照片使用** |
| S77 | `0x100A31E4`、`0x100A334C`、`0x100A6E72` | 列号 4 覆盖，使照片态取景源稳定 30 fps（只在实况录制时生效） | **实况照片使用** |
| C121 | `0x10195DDE` | 实时 AF 目标读取：宽区命中人脸时以 kind 1（人脸）交给 AF 任务 | **宽区人脸对焦使用** |
| C121 | `0x10194EC2`、`0x1016074C` | 照片对焦记录的两个调用点：原厂分类后把人脸框写入记录 | **对焦点记录使用** |
| C125 | `0x10145354`、`0x101460F2` | 4K 取景显示窗口（kind 69–70） | 模块立即返回 |

B108 原有的 106 处修改（字库、宽区 AF B65 的 6 个挂点、LUT 取景 `0x100D16C2`、画幅、连拍、PTP 等）不变，说明见 [NEW_FEATURES_B52_TO_B113.md](NEW_FEATURES_B52_TO_B113.md)。

**为什么不把不用的挂点删掉**：C125 是作者相机上实际运行、并且各功能分别验证过的固件。删掉挂点就成了没上过机的新固件。这些挂点在模块里被固定为“立即返回原厂结果”（固件 kind 60–71 在 `vui_entry` 直接返回，识鸟槽 `custom_state+0x1550` 保持 0）。

---

## 4. 卡上模块：主要新增源码

都在 `src/card_module/`（C140 与 B113 相比目录变为平铺）：

| 文件 | 内容 |
|---|---|
| `livephoto.inc` | 实况照片主体：半按进入录像管线、硬件 H.264 预录环、全按停录、等原厂出 JPEG、零重编码合成 LVP，含进度条与错误提示 |
| `lp_guard140.inc` | C140：编码器“停止确认前不关闭”、P3 进出请求丢失后的恢复 |
| `lp_h264.inc`、`lp_h264_tables.inc` | 纯 C 的 MP4 封装、Samsung SEFT 与 Google Motion Photo XMP 生成；另含一个 352×240 的纯 C 帧内 H.264 编码器（预录视频本身由相机的硬件编码器生成） |
| `pxs_capture.inc` | 像素位移拍摄：IBIS 位移命令、每张曝光、文件夹与文件名、强制无压缩 14 位 NEF |
| `pxs_merge.inc`、`pxs_hires.inc`、`pxs_hires_core.inc` | 机内合成：4 / 8 张理想位置合并，16 / 24 张测量位移 + drizzle |
| `pxs_jpeg.inc`、`pxs_popup.inc`、`custom_disp/pxs_overlay.h` | 合成 JPEG 输出、进度框、取景叠加层 |
| `l84.inc`、`nu113.inc`、`tile125.inc`、`alias112.inc` | L84 LUT 引擎：读入 4 MiB 直查表或 Z8NU 非均匀表，按列分块、双核、原地处理 |
| `lv84.inc`、`lut_lv.inc` | 取景预览：把 L84 文件头里的拟合参数写进原厂 MIPU（CMAT、TONE、HSL、Y2C） |
| `soft_site.inc` | 柔焦，`-DLV_MIST` 时同时作用于取景 |
| `dxoff139.inc` | 让 4K 扩展的固件 kind 60–71 直接返回 |

完整编译选项见 `src/card_module/` 构建报告或 [CARD_MODULE_BUILD.md](CARD_MODULE_BUILD.md)。

---

## 5. C140 的修正项（来自 C139 离线审查）

1. **半按 300 ms 计时**：旧代码存 `now | 1` 作开始时间，偶数毫秒时这个值落在“未来”，相减回绕，防误触判断被跳过。改为 `c140_mark()`：只在时钟为 0 时换成 `0xFFFFFFFF`。
2. **自动拍照后的 S2 松开**：同一原因，同样修正。
3. **没有 `MENU.DAT`**：其他设置文件打不开时会用模式 `0x101` 新建，只有 `MENU.DAT` 不会，所以新卡上扩展开关点了没反应。现在按键路径会建立它（不截断，只在长度为 0 时写入），默认全关；后台重试不建。
4. **编码器关闭**：原厂工作函数 `0x102CC460` 收到关闭位时，状态 6–7 先清理再确认，**状态 0–5 直接确认、不清理**。如果在停止确认（`0x420C0001`）之前关闭，编码器可能还在写内存时时钟就被释放、P3 也退出了。现在没有停止确认就不关闭，进入隔离（屏幕保持 ERR，不开新会话、不退出 P3），迟到的确认会解除隔离。
5. **P3 请求队列**：请求被拒绝后不再停在 ENTERING / EXITING；3 秒没有回应时先作废这一代次，再按真实档位确定状态；退出失败仍在 P3 时最多重试 20 次。
6. **像素位移**：合成默认关（不保存，关机后恢复为关）；任何张数都强制无压缩 14 位 NEF（电脑工具只认这种）；不合成时等这组 NEF 全部写到卡上，才恢复原来的文件夹和文件名。

离线验证：`verify_c140.py`、`verify_c140_pxs.py`（在作者研究仓库）覆盖计时奇偶与回绕、原厂分发指令下的关闭行为、队列拒绝 / 丢失 / 迟到 / 重复、MENU.DAT 缺失 / 空 / 损坏，以及 4 / 8 / 16 / 24 张 × 合成开关的拍摄序列。

---

## 6. 从本仓库重建

**固件**：`python patch.py --source Z_5_0150.bin --output out`，结果必须是上表的 C125 哈希。`patches.json` 由作者的导出脚本生成：先用本仓库的 `patch.py` 在原厂 MAIN 上做字库重排，再把 C125 与其逐字节比较，原长度内的差异写成 edits（`expected` 即重排后的原厂字节），尾部写成一段 append；导出后立即用 `apply_patches()` 回放，核对哈希。

**卡上模块**：用仓库内的 `src/z5mod-sdk/`（z5mod SDK，MIT，按本项目需要修改过）和 GCC 14.2.1 编译，结果与 `card/Z5APP.BIN` 逐字节相同（作者 2026-12-17 已复现）。步骤见 [CARD_MODULE_BUILD.md](CARD_MODULE_BUILD.md)。

**电脑合成工具**：`tools/pixel_shift_merge/pctool/build.cmd`（Visual Studio 2022+ C 工具）。MSVC 的输出含时间戳，重新编译不会逐字节相同，但合成结果相同。

**LUT 转换器**：`tools/lut_converter/Z5-LUT-Converter.html`，单个离线网页，浏览器打开即可，把 `.cube` / `.3dl` / HaldCLUT 转成 `.L84`。

---

## 9. 2026-12-18 模块更新 / Module update

固件仍是 C125，只换卡上模块（`Z5APP.BIN` SHA-256 `5b48b7f9…ab10`，可由 `src/` 逐字节重建）。各项已上机验证。

| 改动 | 原因 | 源码 |
|---|---|---|
| 实况照片主图也套 LUT | 实况拍照在录像管线（P3）里，主图缓冲 `0xB0CB0000` 不在白名单，且是带写回缓存的内存（PAR `0x…D0`）。现放行该属性，调色前清理并作废缓存、调色后清理缓存；记录码 `0xD5` | `lut_site.inc`（`s105_pages_ok`、`s105_cache`），颗粒/磨皮/水印白名单 |
| 实况开着时保持单张 | 连拍档下半按预录条件不成立，拍完报 E2。释放模式设置 `0x209`（0 = 单张）在实况期间保持为 0，关闭时恢复 | `livephoto.inc`（`lp_sync_aspect`、`lp_watch`） |
| 实况找 JPG | 按“文件命名”实际前缀（RAM `0xC2528568`）找 `PPP_nnnn` / `_PPPnnnn`（Adobe RGB），等待约 8 s；只有 NEF 时报 `0xEA`“需要JPEG” | `livephoto.inc`（`s112_path`） |
| 开机回到 FX | 开着实况关机会留下 16:9；开机约 5 s 后若实况关且画幅为 16:9 则改回 FX | `livephoto.inc`（`lp_watch`） |
| 时长只留 16:9；E3A 改为文字提示 | 视频始终 16:9；像素位移写卡未完成时显示“像素位移写卡中，稍候” | `livephoto.inc` |
| 像素位移 E31 | 部分机身拍第一张即“卡满”：`0x9207` 会话张数 `+0x10` 为 0，设置 `0x1700`=1 时 `0x102196D6` 得 0 → 内部码 7 → `0x200C`。原厂会话设置后 0 补为 1 | `pxs_capture.inc`（`pxs_release_9207`） |
| 像素位移文件夹 | 每种张数只用一个 `nnnPXSnn`（文件夹多了开机变慢） | `pxs_capture.inc` |
| 像素位移强制 FX | 画幅停在 16:9 时拍出的 NEF 电脑工具不能读 | `pxs_capture.inc` |
| LUT 名称 24 字符 | 配新版 `Z5-LUT-Converter.html` | `lut_site.inc`、`imenu_ext.inc` |

English: firmware C125 unchanged, new card module only. Live Photo stills now get the LUT (cached P3 plane handled with cache maintenance); release mode is kept at single frame while Live Photo is on; the JPG is looked up by the real file-naming prefix (Adobe RGB form included) with an 8 s wait and a "needs JPEG" message for RAW-only; a 16:9 area left by Live Photo returns to FX at power-up; pixel shift: E31 fix (frame count 0 -> 1), one folder per shot count, FX forced while shooting; LUT names up to 24 characters. All tested on camera.
