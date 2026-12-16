# 机内 3D LUT 与实时取景预览（B86–B99 / B108）实现原理与源码导览

> C140 起拍照改用 `.L84` 直查表，取景预览重新拟合，见 [LUT_L84.md](LUT_L84.md)。本文描述 B86–B113 的 `.WL3` 引擎，旧文件在 C140 中仍可读取。

本文档介绍 Z5 Extensions 机内 3D LUT 成片引擎（`lut_core.h` / `lut_site.inc`）与 **B108 实时取景 MIPU 拟合预览**（`lut_lv.h` / `lut_lv.inc`）的实现原理与核心代码。普通用户使用指南请见 [LUT_GUIDE.md](LUT_GUIDE.md)。

> 对应源码：`src/card_module/lut_core.h`、`lut_lv.h`、`lut_lv.inc`、`lut_site.inc`、`lut_popup.inc`

---

## 1. `.WL3` 预设文件格式与 8.3 短文件名原因

相机底层文件 API 仅可靠支持 **8.3 短文件名**，因此存储卡 `LUT\` 目录下固定扫描 `1.WL3` ～ `10.WL3` 共 10 个槽位。每个 `.WL3` 文件约 31 KB，内部自带元数据，因此改名不影响相机显示风格名称与缩略图：

- 魔数与版本号（`WL3L`）
- 预设中文名（UTF-16）与英文名（ASCII）
- 160×120 RGB565 菜单缩略图
- `17 × 17 × 17 × 3` 个 `u16` 3D LUT 查找表（红通道最快，0–65535 映射到 0.0–1.0）

离线浏览器转换器（`tools/lut_converter/convert.html` + `lut_convert.js`）可将标准 `.cube`、`.3dl` 或 HaldCLUT 直接重采样并封装为 `.WL3`。

---

## 2. 成片处理：YCbCr 空间四面体 3D LUT（`lut_core.h`）

相机 JPEG 编码前拿到的是 **4:2:2 全范围 YCbCr** 缓冲。如果每个像素都做 `YCbCr → RGB → 3D RGB LUT → YCbCr`，2400 万像素（6016×4016）会非常慢。

我们的优化思路是 **「加载时预烘焙 YCbCr 查表 + 编码时 4-bit 四面体插值」**：

### 2.1 预烘焙（`lut_build`）
在菜单选定 LUT 或切换强度时（一次仅耗时几毫秒），把 RGB 17³ 表与强度 `strength` 预先折叠成三张面向 YCbCr 4:2:2 的查表：
- `C[256]`：中性灰轴亮度曲线 `Y → Y'`（`Cb = 128, Cr = 128`）
- `D[17³]`：每个网格点相对中性轴的亮度偏移 `Y' - C[node_Y]`（`s16`）
- `P[17³]`：打包后的色度输出 `Cb' | (Cr' << 16)`（`u32`，一条 32-bit 乘加同时插值 Cb 和 Cr！）

### 2.2 逐行四面体插值（`lut_pair` / `lut_row`）
4:2:2 中每对相邻像素 `(p0, p1)` 共用一对 `(Cb, Cr)`。对每个像素对只做 **1 次四面体插值**（4 个顶点，比三线性 8 个顶点少一半访存与乘加），再用 ARM 单周期饱和指令 `__usat` 输出两个像素的 `Y'`：

```c
/* lut_core.h: 4-bit tetrahedral interpolation on packed Cb'|Cr'<<16 and luma delta D */
static inline __attribute__((always_inline)) u32 lut_pair(
    u32 ya, u32 cb, u32 cr, const u32 *P, const s16 *D, s32 *dout)
{
    u32 f0 = ya & 15u, f1 = cb & 15u, f2 = cr & 15u;
    u32 s0 = LUT_N * LUT_N, s1 = LUT_N, s2 = 1u, t;
    u32 base = (ya >> 4) * (LUT_N * LUT_N) + (cb >> 4) * LUT_N + (cr >> 4);
    /* 降序排列三个 4-bit 小数部分，确定所在四面体的 4 个顶点 */
    if (f1 > f0) { t = f0; f0 = f1; f1 = t; t = s0; s0 = s1; s1 = t; }
    if (f2 > f1) { t = f1; f1 = f2; f2 = t; t = s1; s1 = s2; s2 = t; }
    if (f1 > f0) { t = f0; f0 = f1; f1 = t; t = s0; s0 = s1; s1 = t; }
    const u32 *pb = P + base;
    const s16 *db = D + base;
    u32 c1 = s0, c2 = c1 + s1, c3 = c2 + s2;
    u32 w0 = 16u - f0, w1 = f0 - f1, w2 = f1 - f2, w3 = f2;
    u32 acc = w0 * pb[0] + w1 * pb[c1] + w2 * pb[c2] + w3 * pb[c3];
    s32 ds  = (s32)w0 * db[0] + (s32)w1 * db[c1] + (s32)w2 * db[c2] + (s32)w3 * db[c3];
    *dout = (ds + 8) >> 4;
    acc += 0x00080008u;   /* 单条加法同时对低 16 位(Cb)和高 16 位(Cr)四舍五入 */
    return ((acc >> 4) & 0xFFu) | ((acc >> 12) & 0xFF00u);
}
```

- 与柔光共享同一遍逐行读写：从非缓存平面批量拷入缓存行缓冲 →（若开柔光）先做柔光 → 做 `lut_row` → 批量写回。主图与 `S3/S4/S5` 预览同步处理。

---

## 3. B108 实时取景预览：MIPU 矩阵 + 曲线拟合（`lut_lv.h` / `lut_lv.inc`）

实时取景的硬件 ISP（MIPU）没有 3D LUT 硬件单元，但它在线性 RGB 域有一个 **3×3 色彩矩阵（CMAT，Q10）**，其后接三通道 **206 点色调曲线（TONE，线性到显示）**。

### 3.1 数学拟合模型（`lv_fit`）
我们将 17³ 3D LUT 近似分解为：

$$\text{out}_c = U_c\!\left(S\!\left((A \cdot S^{-1}(\text{in}))_c\right)\right)$$

- $S^{-1}(x) \approx (4x^2 + x^3)/5$（近似显示 gamma 逆变换，纯定点无浮点）；
- $U_c$（每通道 17 点，Q12）：直接取 3D LUT 灰轴 $(k, k, k)$ 经强度混合后的单调曲线；
- $A$（3×3 Q10 矩阵，每行之和强制为 1024，保证中性灰严格留在 $U_c$ 上）：在全部 $17^3 = 4913$ 个网格点上，用加权最小二乘法（低饱和度权重 4，高饱和度权重 1）求解 2×2 正规方程组（Cortex-A7 硬件 `sdiv`）。

### 3.2 固件挂点与原厂参数合成（`lut_lv.inc`）
- **固件挂点**：B108 在原厂实时取景参数应用函数 `0x100D16C2` 返回 0 后的 5 个取景/录像返回点插入钩子（`kind = 58`），静态拍照路径不挂钩，确保成片仍走精确 3D LUT。
- **合成与恢复**：
  - 每当原厂下发 `CMAT`（`params + 0x54`，`s16[10]`，随白平衡更新）或 6 组 `TONE`（`params + 0x5C`，6 个 `u16[206]` 指针，随优化校准更新）时，先缓存原厂副本；
  - LUT 开启时计算 `CMAT' = A × stock_CMAT`、`TONE'_i = U_(i>>1) ∘ stock_TONE_i`，调用原厂硬件写函数 `0x10125ED4`（CMAT）和 `0x10125F84`（TONE）即时生效；
  - LUT 关闭时将缓存的原厂副本一次性写回，无任何残留。

```c
/* lut_lv.inc: compose LUT approximation onto stock MIPU CMAT & TONE tables */
if (on) {
    if ((I->have & 0x100u) && (cm || changed)) {
        lv_cmat(L->A, I->cm, I->tcm);
        ((void (*)(u32, const s16 *))LV_CMAT_W)(h, I->tcm);
    }
    for (u32 i = 0; i < 6u; ++i) {
        if (!(I->have & (1u << i)) || !((fresh >> i) & 1u || changed)) continue;
        lv_tone(I->tone[i], L->U + (i >> 1) * LV_N, I->tmp);
        ((void (*)(u32, u32, u32, const u16 *))LV_TONE_W)(h, i & 1u, i >> 1, I->tmp);
    }
} else if (changed) {
    if (I->have & 0x100u) ((void (*)(u32, const s16 *))LV_CMAT_W)(h, I->cm);
    for (u32 i = 0; i < 6u; ++i)
        if (I->have & (1u << i)) ((void (*)(u32, u32, u32, const u16 *))LV_TONE_W)(h, i & 1u, i >> 1, I->tone[i]);
}
```

---

## 4. 验证状态

- 3D LUT 核心与 MIPU 拟合模型均有 Python 参考模型及 Unicorn ARM 逐位一致性测试。
- 作者实机验证通过（B99 成片 + B108 实时取景预览）。
