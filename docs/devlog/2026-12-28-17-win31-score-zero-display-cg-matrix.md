# D-2026-12-28-17 Win3.1 分数显示修正与 SR01 全 CG 矩阵

- 状态：完成；主线 `master`
- `render.c:draw_panel`：分数前导零判断由“非末位 0 视为前导零”改为
  按首个非零位 `first_sig` 判断；`200` 显示为暗色前导零 + 亮色 `200`
  （原先中间两个 0 都被当作前导零）。`SR.EXE` 重建为 40,218 字节，
  同步 `out/win31/deploy`、`release/win31`。
- `tools/cg_matrix.py --song data/songs/SR01 --out out/win31/cg-matrix
  --max-seconds 0`：生成 SR01 全部 31 张唯一 `bgpic` 事件图的矩阵
  （`matrix_songbg_zh.png` + `matrix_01..30.png`），每张 14–15 个变体，
  重写 `index.html` 与 `variant_params.json`；当前 SR01 预设仅 6 张
  有独立 `tuned` 项，其余使用全局 `raster_sel22`。
- 暂不重新导入 CG、不重录视频，等确认每张图的风格选择后再调整
  `importer/presets/SR01.json` 并重新生成。
