# 2026-12-28-07 vector 去掉轮廓线对照与 raster_sel22 结论

- 状态：完成；SR01 预设改回全部 raster_sel22
- 背景：用户观察 matrix 后认为 raster_sel22 几乎全胜（保留原画雨的朦胧感/
  渐变细节），vector 的深色 Sobel 轮廓太厚。
- 新增矩阵变体：
  - `vector_p6_o0` / `vector_p8_o0` / `vector_p12_o0`：只做平涂 posterize，
    不绘制任何轮廓线；
  - `raster_sel18` / `raster_sel26`：sel22 邻近强度对照。
- 观察：
  - `vector_*_o0` 去线后不再“脏/粗线”，但仍是平涂色块，缺少原画柔和
    渐变与雨雾层次（尤其 05 脸部、songbg 头发/天空）；
  - `raster_sel22` 保留朦胧感和细腻渐变，且边缘保护不抖动；
  - 结论：默认保持 `raster_sel22`；vector 仅作为可选风格（适合纯线稿/
    需要 cel 风格的场景，且需保留 `outline=0` 选项）。
- `presets/SR01.json` 改为 6 张图都用 `raster selective 0.22`；
  `cg_matrix.py` 保留 o0/o1 变体供继续筛选。
