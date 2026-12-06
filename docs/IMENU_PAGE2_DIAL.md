# 照片 i 菜单第 2 页与原厂样式拨轮操控（B100–B113）实现原理与源码导览

本文档介绍如何在尼康 Z 5 上给照片 **i 菜单**扩展出 **第 2 页（12 格）**、将自定义功能加入 `f1`（自定义 i 菜单）42 行列表，并用**尼康原厂单排 / 双排拨轮条**实现前后拨轮快速调节。

> 对应源码：`src/card_module/imenu/imenu_ext.inc`、`src/card_module/imenu/imenu_ext_install.inc`、`src/card_module/imenu/imenu_portrait.h`

---

## 1. 整体机制：为什么用“载体格（Carrier）”借壳绘制

尼康照片 i 菜单的 12 格网格构建、焦点移动、图标绘制、触控与竖拍旋转都深度耦合在原厂 UI 状态机里。如果完全自己画一套网格，不仅代码庞大，还会破坏原厂竖拍与触控。

我们采用 **「载体格（Carrier）+ 最小固件钩子 + 原厂状态 2 拨轮条」** 方案：

1. **自定义扩展码**：为 5 个自定义功能分配不与原厂冲突的扩展码（仅保存在卡上 `X:\SHUTTER\Z5IMENU.CFG`，绝不写入相机原厂 NVRAM 设置）：
   - `0x50`：照片画幅（`IMENU_EXT_ASPECT`）
   - `0x51`：3D LUT（`IMENU_EXT_LUT`）
   - `0x52`：胶片颗粒（`IMENU_EXT_GRAIN`）
   - `0x53`：美颜磨皮（`IMENU_EXT_SKIN`）
   - `0x54`：柔光白柔/黑柔（`IMENU_EXT_SOFT`，B110 新增）
2. **载体格借壳（`kind 40` / `kind 54`）**：
   - 切到第 2 页时，为每个自定义格临时借用一个「未出现在当前页且使用固定值图标表的原厂项」作为载体，让原厂网格引擎正常建格、排布、获焦和响应触摸；
   - 将该载体在 scatter RAM 标题表（`0xC1842424`）中的条目临时改指向我们的 UTF-16 文字槽（`kind = 3`），退回第 1 页时立即还原；
   - 在绘制钩子（`kind 54`）中将格子的 `{value, image}` 图标列表替换为我们当前状态对应的图标 ID（包括 LUT 的实时 160×120 缩略图）。
3. **f1 自定义 i 菜单（42 行）**：
   - `kind 41–44` 拦截 `f1` 列表读取与查表（`0x10754B20`），在原厂 37 行后追加 5 个自定义项，并修复第 36 行（无线遥控连接）的 `EV_END` 哨兵（`0x406`），确保单步下翻不会误跳回第 0 页（B107）。

---

## 2. 原厂样式拨轮条（`imenu_ext_strip_open`）

B105–B106 / B110 / B113 放弃了自绘弹窗，直接驱动尼康 i 菜单原厂的 **State 2 拨轮条组件**（`IMENU_STATE_BLK = 0xC18287A4`、`IMENU_STRIP_OBJ = 0xC202B8B0`、`IMENU_STRIP_TOP = 0xC202B0AC`），因此视觉样式、半透明背景、焦点高亮、触摸拖动和横竖屏切换全部与原厂 ISO / 优化校准完全一致：

| 拨轮条类型 | 原厂函数参数 | 适用格子 | 操控方式 |
| --- | --- | --- | --- |
| **单排条（`type = 4`）** | `0x103CD8D8(4)` + `0x103CD934(...)` | 照片画幅、美颜磨皮 | 前/后拨轮循环切换当前项（同原厂优化校准） |
| **双排条（`type = 3`）** | `0x103CD8D8(3)` + `0x103CD952(...)` | 胶片颗粒、柔光、**B113 LUT** | **颗粒/柔光**：上行（前拨轮回绕）切风格，下行（后拨轮夹紧）调强度；**B113 LUT**：上行（前拨轮夹紧）调强度 100/75/50/25%，下行（后拨轮回绕）切风格 |

### 核心代码片段（`imenu_ext.inc`）

```c
/* imenu_ext.inc: open stock State-2 dial strip for custom cells */
((void (*)(void))(0x103CB2A0u | 1u))();       /* 退出 state 0 并记住当前格 */
*(volatile u8 *)IMENU_STATE_BLK = 2u;         /* 进入原厂 state 2（拨轮条） */
...
if (ext == IMENU_EXT_LUT) {
    /* B113: 双排条 type=3，上排前拨轮调强度（夹紧），下排后拨轮切 LUT 风格（回绕） */
    *(volatile u32 *)(IMENU_STATE_BLK + 0x80u) = cur;
    *(volatile u32 *)(IMENU_STATE_BLK + 0x84u) = 1u;  /* 下排回绕 */
    *(volatile u32 *)(IMENU_STATE_BLK + 0x88u) = 0u;  /* 上排夹紧 */
    ((void (*)(u32))(0x103CD8D8u | 1u))(3u);
    ((void (*)(u32, u32, u32, u32, u32))(0x103D2040u | 1u))(
        s->imenu_strip_cbs[0], s->imenu_strip_cbs[1], s->imenu_strip_cbs[2],
        s->imenu_strip_cbs[3], s->imenu_strip_cbs[4]);
    ((void (*)(u32, u32, u32, u32, u32))(0x103CD952u | 1u))(
        cnt, 1u, (u32)ids, IMENU_STRIP_TOP, 0u);
    volatile u32 *ld = (volatile u32 *)IMENU_STRIP_TOP;
    for (u32 i = 0; i < cnt; ++i) {
        ld[5u * i + 0u] = 4u;                         /* 4 档强度 */
        *(volatile u8 *)(ld + 5u * i + 1u) = 1u;      /* kind 1 = u16 图标 ID 数组 */
        ld[5u * i + 2u] = str;
        ld[5u * i + 3u] = 0u;
        ld[5u * i + 4u] = (u32)tids;
    }
}
...
((void (*)(u32))(0x1038DB36u | 1u))(IMENU_STRIP_OBJ); /* 刷新原厂拨轮条对象 */
imenu_strip_title(c, s, ext);                         /* 2px 黑边标题（style 99） */
((void (*)(u32))(0x103CD9A8u | 1u))(action);          /* 立刻消费触发打开的那一格拨轮动作 */
```

- **2px 黑边标题**：复用原厂 36px 描边样式 `IMENU_TITLE_STYLE = 99`（`0xC181FD00 + 99 * 16`），在明亮取景画面上文字依然清晰可读。
- **延迟写卡**：转动拨轮时只在内存实时更新（LUT 同步更新实时取景 MIPU 预览），按 OK 或退出拨轮条时才写回配置文件，保证拨轮手感跟手无卡顿。

---

## 3. 验证状态

- B105 / B106 / B107 / B110 / B112 均已通过 QEMU 与作者实机验证。
- **B113 LUT 双排拨轮条（前拨轮强度、后拨轮风格）**：已通过离线构建与静态检查，尚待实机最终确认（`camera_verified: false`）。
