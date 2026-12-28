# 2026-12-28-06 每图参数预设、矢量/赛璐璐重绘与本地筛选矩阵

- 状态：完成（本地矩阵在 `out/win31/cg-matrix/`）
- 工具：`tools/cg_matrix.py`、`importer/win31_cg_style.py`、
  `importer/presets/SR01.json`

## 方法

- 同一套处理脚本支持 `mode=raster|vector`，vector 模式先中值平滑 +
  median-cut 到 `posterize` 个平涂区，再映射到固定 16 色、3×3 众数滤波
  清理孤立点，并用 Sobel 边缘重绘 1/2px 深色轮廓；
- 每张 CG 可用 preset/override JSON 覆盖全部参数：
  `fit/focus_x/focus_y/smooth/contrast/brightness/saturation/gamma/
   dither/dither_strength/edge_threshold/mode/posterize/outline/outline_color`；
- `tools/cg_matrix.py` 为每张 CG 输出 3 列矩阵：
  tuned / orig_ref / old_lanczos / raster_sel22 / raster_sel12 /
  raster_none / contain_sel22 / vector_p6 / vector_p8 / vector_p12 /
  vector_p8_o2 / vector_p6_s0，并生成 `index.html` 与 `variant_params.json`。

## SR01 每图选择（presets/SR01.json）

- `songbg_zh`：raster selective 0.22（人物头发有轻微渐变）；
- `01`(KOGADO)、`02`、`04`(logo)：raster dither=none，避免 logo 边缘噪点；
- `03`(街景)：vector posterize=12 + 1px 轮廓，建筑线稿感更清晰；
- `05`(脸部特写)：vector posterize=8 + 1px 轮廓，赛璐璐平涂轮廓更明显。

## 结论

- logo/文字类画面禁用抖动；人物/风景可用 vector 重绘（posterize 8–12）
  或低强度 selective；预设按歌曲 ID 自动加载，可随时用 `--cg-overrides`
  局部覆盖。
- 本地矩阵用于目视筛选，不提交受版权保护的原图/CG 产物。
