# D-2026-12-28-20 SR01 单图预设更新与 28 暗红映射定位

- 状态：完成；主线 `master`；SR01 重新导入与视频重录待 28 定稿
- `importer/presets/SR01.json` 新增：
  - `bg/06.png`：`raster_sel22_ol`（adaptive 0.88 / min_edge 12 / raster_outline 1）
  - `bg/17.png`：`raster_fs65`
  - `bg/25.png`：`contain_sel22`
  - `bg/29.png`：`raster_fs65`
  - `bg/30.png`：`raster_fs65`
- 28 的问题定位：源图顶部阴影 RGB 约 `(106,63,16)`，CIELAB 最近色是
  palette 索引 1（maroon `(128,0,0)`），不是索引 9 的亮红；因此之前的
  `forbid_palette:[9]` 无效。
- `cg_matrix.py` 新增 `--variants focus28`：对 28 生成 18 个变体到
  `out/win31/cg-matrix-28/`，包含 `forbid_palette:[1]` / `[1,9]`、更细的
  adaptive 轮廓、灰色轮廓、提亮与 FS 45/65/80 组合；已打开
  `out/win31/cg-matrix-28/index.html`。其中 `raster_fs65_no19`、
  `raster_fs65_no19_ol`、`raster_fs65_no19_bright` 去除了顶部暗红，
  轮廓更细且为灰色选项。
