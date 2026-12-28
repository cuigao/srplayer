# D-2026-12-28-19 Win3.1 CG 特殊图算法扩展与专项矩阵

- 状态：完成；主线 `master`；SR01 预设与成片暂未改动
- `win31_cg_style.py` 新增可选参数（默认值保持原 raster_sel22 行为）：
  - `unsharp` / `unsharp_radius` / `unsharp_threshold` 局部锐化；
  - `edge_mode="adaptive"` + `edge_percentile` + `min_edge` 自适应 Sobel 轮廓；
  - `raster_outline`（1/2）在 raster 结果上叠加轮廓；
  - `lightness_weight` / `chroma_weight` / `forbid_palette` 调色板匹配权重与
    禁用色；
  - `dither="fs"` 已有实现重新接入矩阵（0.45/0.65/0.80）。
- `tools/cg_matrix.py` 新增 `--only` 与 `--variants focus`：6 张目标图
  （06/17/25/28/29/30）× 25 个变体，输出 `out/win31/cg-matrix-special/`
  并打开 `index.html`。
- 初步可见：
  - 06：`raster_unsharp_ol` / `raster_lowcontrast` / `raster_adaptive_ol` /
    `vector_adapt_u` 可恢复左侧头像与面部轮廓；
  - 17：`raster_lowcontrast` / `raster_adaptive_ol` / `raster_fs65` 提升
    头发与背景区分度；
  - 25：`contain_sel22` / `contain_fs55` 保留四人全宽，上下留黑边；
  - 28：`raster_nored` / `raster_nored_sel12` 去掉亮红阴影，改为灰/银；
  - 29：`raster_fs45/65/80` 保留落日渐变与背影关系；
  - 30：`raster_fs45` 保留淡人物且较干净，`raster_sel22_ol` 轮廓更明显。
- 测试：`test_win31.py` 新增自适应轮廓 + FS + unsharp + 禁用红色 + chroma
  权重组合用例；4/4 通过。
