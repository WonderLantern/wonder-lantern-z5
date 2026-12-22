# 卡模块构建与 fork 发布

## D39：逐字节重建 `card/Z5APP.BIN`

当前发布的模块 `card/Z5APP.BIN`（D39，SHA-256 `771030826a25ce2b78bd29ac053e509127a1e8afb38e8eb40878c6e0d83203b4`）可以从本仓库源码逐字节重建（作者 2026-12-23 在 Windows 上复现，选项与 C140 相同）。需要：

- Python 3.10+，带 `capstone`（SDK 的映像检查用）；
- `arm-none-eabi-gcc` **14.2.1** 与配套 binutils，放在 PATH 里；
- 仓库内的 SDK `src/z5mod-sdk/`：z5mod SDK（MIT，见其中的 LICENSE），已按本项目需要修改，构建前会按 `src/card_module/custom_disp/sdk_sources.json` 逐个核对文件摘要。`.gitattributes` 让这些文件保持原样的 CRLF 换行，摘要在任何系统上都一致；
- 两个只读的 MAIN 输入，构建只从里面核对原厂函数与常量，不生成、不刷写固件。都可以用本仓库自己的历史版本、从你的 `Z_5_0150.bin` 生成：
  - `--firmware`：第 108 组 MAIN，SHA-256 `6389847f…04bf`。检出标签 `portrait-test-119`，运行那个版本的 `patch.py`，得到的 `EG165050.BIN` 就是它；
  - `--legacy-firmware`：SHA-256 `e7e4ec54…4d61`。检出标签 `windows-tool-v0.1.0`，同样运行其 `patch.py`。不提供这个文件也能构建，但为兼容早期用户的函数指纹不同，输出不会与发布版逐字节相同。

```sh
export Z5_EXTRA="-DB2_LVSZ -DJPEG_LOG -DBURST_EXTRA_BITS=0x60u -DJPEG_A42 -DJPEG_A43=1 -DJPEG_A44 -DJPEG_A45 -DSETUP_SAVE_REOPEN -DLIGHTROOM_GRAIN -DA48_CRD -DJPEG_A50 -DBURST_BOOT_OFF -DA51_KERNEL2 -DFONT_EXT -DASPECT43_FX -DA83_TRACE -DA84_FW -DA43_MASK_COLOR=0xB3000000u -DB1_LVWIN -DBAT_FONT2 -DLOAD_CLIP_FIX -DASYNC_CLIP_LOAD -DB50_WAKE_USER -DB50_DATE_STAMP -DB51_GROUP_MENU -DB82_HOLD -DSKIN_F1 -DSKIN_F2 -DSKIN_F5 -DSKIN_F7 -DIMAGE_FX_MENU -DLUT3D -DLUT_YIELD -DLUT_POPUP -DLUT_THUMBS -DIMENU_P2 -DIMENU_B101 -DIMENU_EXT -DLUT_LV -DSOFT_FOCUS -DIMENU_LUT2 -DLV_MIST -DLV_PCKICK -DLV_PCKICK_FAST -DB22_SYSMAP -DB23_PERIPH -DC12_CLKSCAN -DPXS_CAPTURE -DLIVE_PHOTO"
python -B src/card_module/build.py --sdk src/z5mod-sdk \
  --firmware /path/to/group108/EG165050.BIN \
  --legacy-firmware /path/to/legacy/EG165050.BIN \
  -o build/d39/Z5APP.BIN
```

`build.py` 自带 `-DVUI_DIAG_FOCUS -DBULB_MENU`，其余选项由 `Z5_EXTRA` 传入（即上面的列表）。输出目录必须不存在。结尾打印的 `module sha256` 应为 `77103082…03b4`。

C140 起的构建不再需要下面旧章节里的 `z5mod-sdk.patch` 步骤：SDK 已经放在仓库里。以下为 B52–B113 时期的说明，留作参考。

---

普通用户使用根目录的预编译 `card/Z5APP.BIN`，不需要 SDK。自定义 DISP 在已有第 108 组固件上只替换插件并完全断电重启即可；上游连拍功能需要带其入口的新版固件。当前 patches.json 保留上游 b8ffd1c 的固件 edits/appends/输出摘要，本 fork 不另改固件补丁。以下步骤供维护者重建源码使用；构建器只读取 MAIN 文件，不生成或刷写固件。

## 依赖

- Python 3.10+、宿主 C 编译器 `cc`（宿主测试）。
- `arm-none-eabi-gcc` 和配套 binutils 在 PATH；当前发布使用 GCC 14.3.1。
- Python `capstone==5.0.7`，用于 SDK 的保留映像检查。
- z5mod SDK 基础提交 `8cf0fb425a4988abdb9442f33a2773c7a242dc23`，应用本仓库的 [z5mod-sdk.patch](../src/card_module/z5mod-sdk.patch)。这是 SDK 来源提交；与 `patch.py` 下载固件解码器的提交是两回事。
- 自备的第 108 组 **MAIN 模块**，不是外层官方更新包。摘要为 `6389847f5ae1e65fb8b06569bde48252486ec1818041b076b03263c562b604bf`，地址基准 `0x10020000`。

准备 SDK 的示例，所有命令在本仓库根目录运行：

```sh
python3 -m venv build/venv
. build/venv/bin/activate
python -m pip install capstone==5.0.7

git clone https://github.com/youyli03/z5mod third_party/z5mod-sdk
git -C third_party/z5mod-sdk checkout --detach 8cf0fb425a4988abdb9442f33a2773c7a242dc23
# -p1 后路径是 sdk/...，因此在 z5mod 根目录应用。
patch --batch -p1 -d third_party/z5mod-sdk < src/card_module/z5mod-sdk.patch
```

补丁只包含本模块实际需要的六个 SDK 文件修改，修复状态锚点、音频和 UI 等兼容点；构建前逐一校验 [sdk_sources.json](../src/card_module/custom_disp/sdk_sources.json) 中的文件摘要。不要跳过指纹检查或盲目改成新 SDK 的哈希；应先审核 ABI 和服务调用。

如需从自己的更新文件提取 MAIN，可先按主 README 运行 `patch.py` 得到本地更新文件，再用其固定版本解码器的 `container.load()` / `container.main_module()` 读出 MAIN。上游带连拍入口的最终更新包摘要为 bf821031…，不等同于上述构建用基础 MAIN；请保留基础 MAIN 供源码构建。这里只接受具有上述摘要的输入，不分发解码后的模块、更新文件或内存转储。

## 两种构建

仅适配当前第 108 组固件，不需要旧实验固件：

```sh
python src/card_module/build.py \
  --sdk third_party/z5mod-sdk/sdk \
  --firmware /path/to/current-main.BIN \
  -o build/card-current/Z5APP.BIN
```

重建仓库预编译的双固件指纹版本，还需提供自己的旧版 MAIN：

```sh
python src/card_module/build.py \
  --sdk third_party/z5mod-sdk/sdk \
  --firmware /path/to/current-main.BIN \
  --legacy-firmware /path/to/legacy-main.BIN \
  -o build/card-release/Z5APP.BIN
```

旧 MAIN 的 SHA-256 为 `e7e4ec5477a301f6128d30352429f2e6d31eaaa22f13255ceebf531215e24d61`。这个可选参数保留早期 L3/L6 用户的 自定义 DISP 函数指纹兼容性；发布、安装和竖拍功能仍以当前第 108 组固件为基准，不代表旧固件支持全部竖拍钩子。没有旧文件时使用第一条命令即可，输出会因指纹条件不同而与预编译版本不同。

输出目录必须不存在。目录中有模块、`report.json`、生成目标头、布局检查和 ELF；均为本机构建产物。构建会检查原厂函数/常量、模块 CRC、三个常驻代码段的搬移和直接分支，并编译 ABI/SDK 容量断言。原有四个 dx/dy/dw/dh 未使用变量告警保留，其他警告按错误处理。

## 测试

以下测试编译实际 C 函数在宿主运行，不运行 ARM、QEMU、GUI 或 ISP：

```sh
python3 -B tests/card_module/verify_custom_disp.py
python3 -B tests/card_module/verify_config.py
python3 -B tests/card_module/verify_custom_menu.py
python3 -B tests/card_module/verify_disp_routing.py
python3 -B tests/card_module/verify_native_level.py
python3 -B tests/card_module/verify_refresh_override.py
python3 -B tests/card_module/verify_histogram_raster.py
python3 -B tests/card_module/verify_output_sync.py
```

显示掩码测试还可核对自备 MAIN 的真实初始描述符，参数可重复：

```sh
python3 -B tests/card_module/verify_custom_disp.py \
  --firmware /path/to/current-main.BIN \
  --firmware /path/to/legacy-main.BIN
```

现有打包工具回归（Python 需带 Tkinter；测试不会打开窗口）：

```sh
python3 -B -m unittest discover -s tools/windows_packager -p 'test_*.py'
```

A39 设置检查额外覆盖精确 8／12／16／20 字节读取、总开关和两端逻辑页记忆、旧格式迁移、打开／定位／短读失败保留配置、500ms GUI 延迟重试、有效基底恢复后才允许编辑、不截断保存及长度／内容回读。路由检查编译实际 C，验证原厂按键门控、绘制前映射、两端循环及恢复；仍需相机冷启动确认介质持久性和原厂运行时行为。

宿主逻辑通过不代表真机帧率、触控、传感器或待机唤醒通过。当前验证范围见 [CUSTOM_DISP_HANDOFF.md](CUSTOM_DISP_HANDOFF.md)。

## A52：胶片颗粒

A52 在同一源码上用环境变量 `Z5_EXTRA` 追加定义（不设时等同 A39，构建结果与 A39 模块 `5ff920e0…` 逐字节相同）：

```sh
Z5_EXTRA='-DJPEG_LOG -DBURST_EXTRA_BITS=0x60u -DJPEG_A42 -DJPEG_A43=1 -DJPEG_A44 -DJPEG_A45 -DSETUP_SAVE_REOPEN -DLIGHTROOM_GRAIN -DA48_CRD -DJPEG_A50 -DBURST_BOOT_OFF -DA51_KERNEL2' python src/card_module/build.py --sdk third_party/z5mod-sdk/sdk --firmware /path/to/current-main.BIN   --legacy-firmware /path/to/legacy-main.BIN -o build/a52/Z5APP.BIN
```

结果 `b3ed50ebf369d332015b521fa231ef392920ef60e1c0853d3a0700f966f4132a`（GCC 13.3.1）。A52 配套固件 `a3704c6f…` 在 A39 配套固件上增加 MTP 列表加速、JPEG 编码入口闸门和 NEF `crd:` 闸门，钩子源码见 `src/firmware_hooks/z5_mtp_fw.py`、`z5_grain_fw.py`、`z5_crd_fw.py`；用户用 `patch.py` 从原厂文件生成。FILM 设置的主机测试：`tests/card_module/verify_film_config.py`。实现说明见 [FILM_GRAIN.md](FILM_GRAIN.md)。

## A81：照片画幅

A52 的 `Z5_EXTRA` 再加 `-DFONT_EXT -DASPECT43_FX`，GCC 13.3.1 结果 `274c864d156920d93ef8d85567ab1c55db888c6d6a0dc998dc158bb60e014a89`（从仓库源码重建一致）。配套固件 `13525d9ba3d461833e816ba838cf86369181445f0598378352069546118de6c5` 在 `a3704c6f…` 上增加照片画幅钩子。实现见 [PHOTO_ASPECT.md](PHOTO_ASPECT.md)。

## 更新发布文件

1. 把审核过的构建产物复制到根目录 `card/Z5APP.BIN`。
2. 只更新 `patch_data/patches.json` 中的 `card_module_sha256`；本轮不修改固件 edits、appends 或输出 SHA-256。
3. 根据本次 `report.json` 更新 [card-module-release.json](card-module-release.json)；更新版本、摘要和验证说明。
4. 运行上述测试，核对根目录插件与清单一致。
5. 重新构建 `Z5Extensions.exe`。发布页只提供这个程序，不再制作模块更新包。

## 提交边界

本地实验目录、构建结果、固件和转储都忽略；不要把这些文件强制加入 Git。正式源码、宿主测试、说明、插件和发布摘要才是维护入口。额外个人音效（例如 `6.WAV`）不在默认五个音效发布范围。用 `git diff --stat` 和 `git status --short` 核对本次变动后自行提交/推送 fork。

## A91：只拍 NEF 的回放

A81 的 `Z5_EXTRA` 再加 `-DA83_TRACE -DA84_FW -DA43_MASK_COLOR=0xB3000000u`，即：

```sh
Z5_EXTRA='-DJPEG_LOG -DBURST_EXTRA_BITS=0x60u -DJPEG_A42 -DJPEG_A43=1 -DJPEG_A44 -DJPEG_A45 -DSETUP_SAVE_REOPEN -DLIGHTROOM_GRAIN -DA48_CRD -DJPEG_A50 -DBURST_BOOT_OFF -DA51_KERNEL2 -DFONT_EXT -DASPECT43_FX -DA83_TRACE -DA84_FW -DA43_MASK_COLOR=0xB3000000u' python src/card_module/build.py --sdk third_party/z5mod-sdk/sdk --firmware /path/to/current-main.BIN --legacy-firmware /path/to/legacy-main.BIN -o build/a91/Z5APP.BIN
```

GCC 13.3.1 结果 `1176e275fa2b3b928208ad51368e29f731e137bbfb40f8cdfeda2ac9da4e28cb`（作者实机测试的那一版）。`A84_FW`：照片画幅的判断逻辑在模块（`aspect_fw.inc`），固件只留跳转；
`A83_TRACE`：照片画幅的诊断记录写入“保存测试记录”；遮罩为 70% 黑。配套固件 `1f838b83f624397182813ee68c4e9fb0b697b40c5a48843f5bb6081a5dcb5cca`，构建与检查见
`src/firmware_hooks/z5_aspect43_a90m_fw.py`。实现见 [PHOTO_ASPECT.md](PHOTO_ASPECT.md)。

## B18：原生取景和 5:4（发布版）

A91 的 `Z5_EXTRA` 再加 `-DB6_LVSNAP -DB2_LVSZ -DB1_LVWIN`，即：

```sh
Z5_EXTRA='-DB6_LVSNAP -DB2_LVSZ -DJPEG_LOG -DBURST_EXTRA_BITS=0x60u -DJPEG_A42 -DJPEG_A43=1 -DJPEG_A44 -DJPEG_A45 -DSETUP_SAVE_REOPEN -DLIGHTROOM_GRAIN -DA48_CRD -DJPEG_A50 -DBURST_BOOT_OFF -DA51_KERNEL2 -DFONT_EXT -DASPECT43_FX -DA83_TRACE -DA84_FW -DA43_MASK_COLOR=0xB3000000u -DB1_LVWIN' python src/card_module/build.py --sdk third_party/z5mod-sdk/sdk --firmware /path/to/current-main.BIN --legacy-firmware /path/to/legacy-main.BIN -o build/b18/Z5APP.BIN
```

GCC 13.3.1 结果 `eb0d323d66fd812af1c7762703da5066c9d677762ca025699d914401c10cda75`（作者实机测试的那一版，105,680 字节）。

- `B2_LVSZ`：原生取景（种类、ELBY、LV_crop、ELBR、画面框、0x1624 注入、5:4 预览），并关闭软件遮罩。
- `B1_LVWIN`、`B6_LVSNAP` 和 `B2_LVSZ` 里的消息读数：只在“保存测试记录”时把取景状态写进记录，平时不写卡。发布的就是实机测试的这一版，所以保留了这些读数。
- 配套固件 `b1f8cdc9ae599c63f4da9cf0e32cec1ab5790ed129f518774d235a25c730384c`，构建与检查见 `src/firmware_hooks/z5_aspect43_b18m_fw.py`。
- 不加这三个开关构建，结果仍与 A91 `1176e275` 逐字节相同。

## B46：电量字体、音量修复、后台读 1.WAV、开机窗口 60 秒（发布版，配 B47 固件）

B18 的 `Z5_EXTRA` 再加 `-DBAT_FONT2 -DLOAD_CLIP_FIX -DASYNC_CLIP_LOAD`；`CM_START_WINDOW_MS` 的默认值已改为 60000（源码默认，不需要另加开关），即：

```sh
Z5_EXTRA='-DB6_LVSNAP -DB2_LVSZ -DJPEG_LOG -DBURST_EXTRA_BITS=0x60u -DJPEG_A42 -DJPEG_A43=1 -DJPEG_A44 -DJPEG_A45 -DSETUP_SAVE_REOPEN -DLIGHTROOM_GRAIN -DA48_CRD -DJPEG_A50 -DBURST_BOOT_OFF -DA51_KERNEL2 -DFONT_EXT -DASPECT43_FX -DA83_TRACE -DA84_FW -DA43_MASK_COLOR=0xB3000000u -DB1_LVWIN -DBAT_FONT2 -DLOAD_CLIP_FIX -DASYNC_CLIP_LOAD' python src/card_module/build.py --sdk third_party/z5mod-sdk/sdk --firmware /path/to/current-main.BIN --legacy-firmware /path/to/legacy-main.BIN -o build/b46/Z5APP.BIN
```

GCC 13.3.1 结果 `b6dd42eddecc178ddd516568a846214c35c8af07d4ce2d1f5c38976d295f2a64`（109,504 字节），与作者实机测试的 B46 逐字节相同；`research/imgscan` 的 rodata 表扫描通过。

- `BAT_FONT2`（B19）：电量百分比的数字和 % 用 Noto Sans 字形（`bat_font.inc`）。
- `LOAD_CLIP_FIX`（B20）：音量→增益不再生成镜像外的 `.rodata` 跳转表，修复运行中改音效类型或音量时读取已释放内存。
- `ASYNC_CLIP_LOAD`（B27）：开机时 1.WAV 由后台 `burst_task` 读取，避免慢卡开机卡住。
- `CM_START_WINDOW_MS` 6000→60000：双卡、慢卡或快速开关机时开机超过 6 秒也能加载（以前模块自己放弃，显示 `X3 A1`）。
- 配套固件 B47 `86b43103b24c3df9c43bfc73e46d0ee483c91adf48197c504fb3457220721852` = B18 + USB 直连命令 + 加载重试 100 ms×40，见 [PTP_USB.md](PTP_USB.md)。

## B50：待机唤醒重绘等真实半按（发布版，未经实机测试）

B46 的 `Z5_EXTRA` 再加 `-DB50_WAKE_USER`。GCC 13.3.1 结果 `dcae74c851e78a48993198983d6e8f543e9c3abb8514aa7c52ac5669ba62d268`（109,552 字节），rodata 表扫描通过；不加这个开关仍与 B46 `b6dd42ed` 逐字节相同。

- 问题（[#14](https://github.com/WonderLantern/wonder-lantern-z5/issues/14)）：开着竖拍显示时，第 116–118 组的待机唤醒重绘在“绘制停顿 2 秒后又开始”时模拟一次半按快门；相机待机前会先把屏幕变暗并再画一次，被误当成唤醒，半按又把屏幕叫醒，于是永远不进待机。B18 起就有这个问题。
- 修复：停顿之后的重绘要等到一次真实半按（不是模块自己模拟的）；`vui_wk_two = 2` 表示还在等。开机那次重绘不变。SDK 状态块已无余量，所以没有新增 `cm_t` 字段。
- 代价：如果唤醒相机的那次按键没有传给模块，唤醒后电量和焦距可能要再半按一次才出现（与 README 原有的已知情况相同）。
- **未经实机测试**（作者相机已修好，待测试），理论上可以解决。

## B52：胶片日期水印、扩展功能分组、回放预览水印（发布版，作者实机测试通过）

B50 的 `Z5_EXTRA` 再加 `-DB50_DATE_STAMP -DB51_GROUP_MENU`。**编译器改为 Arm GNU Toolchain 14.2.Rel1（GCC 14.2.1）**，命令与 B46 相同：

```sh
Z5_EXTRA='-DB6_LVSNAP -DB2_LVSZ -DJPEG_LOG -DBURST_EXTRA_BITS=0x60u -DJPEG_A42 -DJPEG_A43=1 -DJPEG_A44 -DJPEG_A45 -DSETUP_SAVE_REOPEN -DLIGHTROOM_GRAIN -DA48_CRD -DJPEG_A50 -DBURST_BOOT_OFF -DA51_KERNEL2 -DFONT_EXT -DASPECT43_FX -DA83_TRACE -DA84_FW -DA43_MASK_COLOR=0xB3000000u -DB1_LVWIN -DBAT_FONT2 -DLOAD_CLIP_FIX -DASYNC_CLIP_LOAD -DB50_WAKE_USER -DB50_DATE_STAMP -DB51_GROUP_MENU' python src/card_module/build.py --sdk third_party/z5mod-sdk/sdk --firmware /path/to/current-main.BIN --legacy-firmware /path/to/legacy-main.BIN -o build/b52/Z5APP.BIN
```

结果 `a965f49477d8aaed2e7d62657961bd6391e1aa823d403b55cd85bbd6ca5f4d61`（117,060 字节），与作者实机测试的 B52 逐字节相同。SDK 的 `imgcheck` 0 处违规，`research/imgscan` 的 rodata 表扫描通过；宿主测试 `tests/card_module/verify_grouped_menu.py`、`verify_stamp_settings.py`、`verify_date_stamp.py` 全部通过（后者需要 `unicorn` 和 `arm-none-eabi-gcc`）。

- `B50_DATE_STAMP`：JPEG 回调里在主图（以及 RAW+JPEG 的 JPG、全画面回放预览）右下角绘制拍摄日期，时间取自拍摄信息 `+0x261C`，方向取自 EXIF `+0x260D`；挂点复用 B47 的 `0x1009F33A`。适配 3:2、1:1、16:9、DX 和自定义画幅 4:3、5:4、2.33:1、3:1 的主图和预览尺寸。
- `B51_GROUP_MENU`：“扩展功能”分为竖拍功能、显示功能、胶片功能三组，新增胶片日期页（开关、5 种格式、4 种颜色、光晕），中英文跟随相机语言。
- 设置文件：`A:\SHUTTER\Z5STAMP.CFG`，四个 ASCII 数字（格式 1–5、颜色 0–3、光晕 0/1、启用 0/1）；找不到时读取旧的根目录 `Z5STAMP.CFG`（B50 的三位数格式视为已启用）。机内修改后写入并回读一致才生效，失败时菜单行显示 `!`。没有有效配置时默认关闭。
- 实机：作者用这个文件测试了 JPEG 与 RAW+JPEG 的全画面回放、各画幅横竖拍、设置保存与断电保留（固件为 B49，模块用到的挂点与 B47 相同）。B50 的待机修复（#14）未单独确认。
