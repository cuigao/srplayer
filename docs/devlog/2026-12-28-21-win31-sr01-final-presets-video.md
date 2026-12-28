# D-2026-12-28-21 SR01 最终预设、全风格留存与成片重录

- 状态：完成；主线 `master`
- `presets/SR01.json` 定稿：12 张独立预设（06 `raster_sel22_ol`、17 `raster_fs65`、
  25 `contain_sel22`、28 `raster_fs65_ol_thin_gray`、29 `raster_fs65`、
  30 `raster_fs65`，此前另有 songbg/01–05 条目）。
- 全部测试过的风格代码与参数保留：
  - `win31_cg_style.py` 的 unsharp、adaptive edge、raster_outline、palette 权重/禁色、
    FS 等参数均保留默认兼容；
  - `tools/cg_matrix.py` 保留 `full` / `focus` / `focus28` 三组变体及 `--only`；
  - `docs/art-log/2026-12-28-10-sr01-cg-special-styles.md` 记录全部专项变体、
    未选风格与复现命令；`10-art-experiments.md` 增加索引行。
- 重新导入 SR01（自动加载 presets）：235 notes / 31 CG / 33 CG 事件 / 199.4s；
  同步 `out/win31/library` 与 `out/win31/deploy`；`check_library.py` 12 首 0 errors。
- 重新生成幻灯片（CG 卡片更新为按图预设说明）并重录成片：
  - DOSBox-X 内置捕获 + 光标移出画面 + 两次时间探测校准（guest_rate=0.99875）；
  - 235/235 命中，P178 / G57 / gd0 / Miss0 / MaxCombo235 / score217900，
    平均绝对偏差 9.1ms，最大 34ms；
  - `out/win31/video/SR_win31_demo_1080p60.mp4`：3:46.13，1920x1080 60fps，
    约 53.8MB；抽帧确认 Run/Select/Play/Result 均无居中鼠标指针。
