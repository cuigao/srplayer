# D-2026-12-28-09 Win3.1 每图 CG 参数预设、vector 重绘与本地筛选矩阵

- 状态：完成；分支 `port/win31`，合回 `master`
- 新增/扩展：
  - `win31_cg_style.py`：`mode=raster|vector`；vector = median 平滑 +
    median-cut posterize 平涂 + 固定 16 色映射 + 3×3 众数滤波 +
    Sobel 边缘 1px/2px 深色轮廓（outline_color 可调）；
  - `win31_import.py`：`--cg-mode/posterize/outline/outline-color`；
    自动加载 `importer/presets/<ID>.json`（`--no-cg-preset` 关闭），
    `--cg-overrides` 可覆盖；
  - `importer/presets/SR01.json`：按图调优（logo 用 raster no-dither，
    街景 vector p12，脸部特写 vector p8，songbg raster selective22）；
  - `tools/cg_matrix.py`：本地筛选矩阵（每图 12 个变体 + HTML 索引 +
    variant_params.json），产物写到 `out/win31/cg-matrix/`（gitignored）；
- 实测矩阵：SR01 6 张事件图生成 `matrix_*.png`/`index.html`；
  logo 类禁用抖动更干净，vector 对街景/脸部特写有赛璐璐线稿效果；
- 测试 4/4（新增 vector 输出合法性测试）；art-log 2026-12-28-06 更新。
