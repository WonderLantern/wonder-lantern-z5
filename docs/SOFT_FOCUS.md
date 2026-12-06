# 机内柔光：白柔 / 黑柔（B109–B110）实现原理与源码导览

本文档介绍 Z5 Extensions 机内柔光滤镜（白柔 White Mist / 黑柔 Black Mist）的光学模型、网格模糊算法与源码实现。

> 对应源码：`src/card_module/soft_focus/soft_core.h`、`src/card_module/soft_focus/soft_site.inc`、`src/card_module/lut/lut_site.inc`

---

## 1. 整体架构与处理顺序

光学上柔光滤镜装在镜头最前端，因此机内处理顺序固定为：**柔光 → 3D LUT → 胶片颗粒 → 日期水印**。

- **与 LUT 共享逐行扫描**：挂在 `lut_site.inc` 中，对主图（`S1`）与所有预览平面（`S3` / `S4` / `S5`）同步生效，机内回看与成片观感一致。未开 LUT 时只读写 Y 平面，不触碰 CbCr。
- **分辨率无关的模糊半径（`soft_plan`）**：根据平面宽度 `W` 自动选择下采样网格边长 $B = 2^{\text{lb}} \le 32$（使网格宽度 `gw ≥ 150`）以及 `[1 2 1]` 模糊迭代次数 `passes`，保证 6016px 主图与 1620px / 640px 预览图的相对光晕半径完全一致（$\sigma \approx 0.75\% \times W$）。
- **两阶段流水线**：
  1. **建模糊网格（`soft_prepare`）**：先只读采样行（主图每 4 行读 1 行）累加进 `gw × gh` 的 Q4 `u16` 网格，再做水平 + 垂直分离 `[1 2 1]` 盒式迭代近似高斯模糊。
  2. **逐行混合（`soft_line`）**：每处理一行图像，先对模糊网格做垂直双线性插值得到行缓存 `rv[gw]`，再按单元格分段线性步进（`soft_run`）原地更新 Y 平面，主图耗时约 1 秒。

---

## 2. 白柔 vs 黑柔核心公式（`soft_core.h`）

### 2.1 采样阶段（`soft_acc`）
- **白柔（White Mist，mode 1）**：网格直接采样全亮度 `Y`，模糊后包含亮部与中灰，混合时会柔和整体反差并带出柔和雾感。
- **黑柔（Black Mist，mode 2）**：网格**仅提取高光**（门槛 `SOFT_T_HI = 176`），把 `[176, 255]` 线性拉伸到 `[0, 255]` 后再模糊：
  $$h = \operatorname{clamp}\!\left(\frac{(Y - 176) \times 826}{256},\; 0,\; 255\right)$$
  这样只有高光区域向外产生光晕外溢，暗部保持通透扎实，不会像白柔那样发灰。

### 2.2 像素混合阶段（`soft_run`）
- **白柔**：与模糊亮度 $G$（Q4 定点）线性混合，`k = 51 / 90 / 128`（对应 20% / 35% / 50%）：
  $$Y' = Y + \frac{k \cdot (G - 16 Y) + 2048}{4096}$$
- **黑柔**：采用 **Screen（滤色）叠加**，`k = 96 / 160 / 224`，暗处会被邻近高光光晕柔和照亮，已很亮的高光本身不会被推爆：
  $$Y' = Y + \frac{k \cdot G \cdot (255 - Y)}{2^{20}}$$

```c
/* soft_core.h: inner pixel loop (linear stepping inside each grid cell, zero division) */
static inline __attribute__((always_inline)) void soft_run(
    u8 *p, u32 cnt, s32 acc, s32 dacc, u32 mode, s32 k)
{
    if (mode == 1u) {
        for (u32 t = 0; t < cnt; ++t, acc += dacc) {
            s32 y = p[t], G = acc >> 8;
            y += (k * (G - 16 * y) + 2048) >> 12;
            p[t] = (u8)(y < 0 ? 0 : y > 255 ? 255 : y);
        }
    } else {
        for (u32 t = 0; t < cnt; ++t, acc += dacc) {
            s32 y = p[t], G = acc >> 8;
            y += (k * G * (255 - y)) >> 20;
            p[t] = (u8)(y > 255 ? 255 : y);
        }
    }
}
```

---

## 3. 配置持久化与菜单联动（B110）

- 配置文件位于 `X:\SHUTTER\Z5SOFT.CFG`（5 字节 `MWB\r\n`：总状态 `0–6`、白柔记忆档 `0–2`、黑柔记忆档 `0–2`，兼容 B109 的 1 字符旧文件）。
- 扩展菜单「图像效果 → 柔光」采用两级选择（关闭 / 白柔 / 黑柔 → 弱 / 中 / 强），并在照片 i 菜单（扩展码 `0x54`）与 `f1` 列表第 42 行接入原厂双排拨轮条（前拨轮切风格、后拨轮调 1–3 档）。

---

## 4. 验证状态

- Python 参考模型与 ARM 代码在 34 组平面/模式/强度下逐位一致；每像素仅约 14.2–17.2 条指令。
- 作者实机验证通过（B110）。
