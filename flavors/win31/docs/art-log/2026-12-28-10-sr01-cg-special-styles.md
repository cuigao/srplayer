# 2026-12-28-10 SR01 问题 CG 专项风格与保留变体

- 状态：SR01 逐图预设已定稿；未选中的算法/变体全部保留在代码和矩阵生成器中
- 关联：`win31_cg_style.py`、`tools/cg_matrix.py`、`importer/presets/SR01.json`
- 复现：
  ```powershell
  # 31 张全量基础矩阵
  python flavors\win31\tools\cg_matrix.py --song data\songs\SR01 `
    --out out\win31\cg-matrix --max-seconds 0
  # 06/17/25/28/29/30 专项（25 变体）
  python flavors\win31\tools\cg_matrix.py --song data\songs\SR01 `
    --out out\win31\cg-matrix-special --only 06,17,25,28,29,30 `
    --variants focus --max-seconds 0
  # 28 暗红专项（18 变体）
  python flavors\win31\tools\cg_matrix.py --song data\songs\SR01 `
    --out out\win31\cg-matrix-28 --only 28 --variants focus28 --max-seconds 0
  ```

## 根因

- 标准 16 色缺少肤色/褐色中间色；CIELAB 最近色在低饱和暗部常落入灰阶或
  maroon/red。
- 选择性 Bayer 只加统一亮度偏移，不能混合色相；边缘像素又跳过抖动。
- 预模糊 + BOX 缩小 + vector 的固定阈值 42 会抹平低对比轮廓（06 头像、
  17 头顶、30 背景淡人物）。
- 28 顶部阴影 RGB 约 `(106,63,16)` 最近色是 palette 1 maroon，不是 9 red。

## 新增算法参数（全部保留）

| 参数 | 作用 | 默认 |
|---|---|---|
| `unsharp` / `unsharp_radius` / `unsharp_threshold` | 缩图后局部锐化 | 0.0 / 2.0 / 2 |
| `edge_mode="adaptive"` / `edge_percentile` / `min_edge` | 按梯度分位数取轮廓阈值 | fixed / 0.88 / 8 |
| `raster_outline` | raster 结果叠加 1/2px 轮廓 | 0 |
| `outline_color` | 轮廓色板索引（0 黑 / 8 灰等） | 0 |
| `lightness_weight` / `chroma_weight` | 调色板匹配亮度/色度权重 | 1.15 / 1.0 |
| `forbid_palette` | 单图禁用调色板索引（如 `[1,9]`） | 无 |
| `dither="fs"` + `dither_strength` | RGB 误差扩散，可做色相混合 | 已有实现，新增矩阵档位 0.45/0.65/0.80 |

## 专项矩阵保留的变体

### 通用专项（focus，25 个）

- 基线：`orig_ref`、`raster_sel22`、`raster_sel12`、`raster_none`、
  `raster_sel18`、`raster_sel26`、`contain_sel22`、`contain_fs55`
- FS：`raster_fs45`、`raster_fs65`、`raster_fs80`、`raster_fs65_ol`
- 低对比/轮廓：`raster_unsharp`、`raster_unsharp_ol`、`raster_lowcontrast`、
  `raster_adaptive_ol`、`raster_sel22_ol`、`raster_soft_ol`、
  `raster_unsharp_soft_ol`
- 禁用红色：`raster_nored`、`raster_nored_sel12`、`raster_nored_fs45`
- vector：`vector_p6_o0`、`vector_p8_o0`、`vector_p12_o0`、`vector_p6`、
  `vector_p8`、`vector_p12`、`vector_adapt_p8`、`vector_adapt_p12`、
  `vector_adapt_u`

### 28 暗红专项（focus28，18 个）

- `raster_fs65`、`raster_fs65_ol`、`raster_fs65_ol_thin`、
  `raster_fs65_ol_gray`、`raster_fs65_ol_thin_gray`
- `raster_fs65_no1`、`raster_fs65_no19`、`raster_fs65_no19_ol`、
  `raster_fs55_no19`、`raster_fs80_no19`
- `raster_sel12_no19`、`raster_sel22_no19`
- `raster_fs65_bright`、`raster_fs65_soft`、`raster_fs65_chroma05`、
  `raster_fs65_no1_bright`、`raster_fs65_no19_bright`

## SR01 当前选中预设

| 图 | 预设 | 说明 |
|---|---|---|
| `bg/06.png` | `raster_sel22_ol` | 恢复透明头像；未选但保留 `raster_fs65_ol` 等 |
| `bg/17.png` | `raster_fs65` | FS 0.65 提升头发与背景区分 |
| `bg/25.png` | `contain_sel22` | 保留四人全宽，上下黑边 |
| `bg/28.png` | `raster_fs65_ol_thin_gray` | FS 0.65 + adaptive 0.93/min_edge16 + 灰色 1px 轮廓 |
| `bg/29.png` | `raster_fs65` | 保留落日渐变和背影关系 |
| `bg/30.png` | `raster_fs65` | 保留背景淡人物且较干净 |

其余 25 张继续使用默认 `raster_sel22`。未选中的风格参数和矩阵变体均未删除，
可用上面命令重新生成对照。
