# D-2026-12-28-22 Win3.1 演示视频封面

- 状态：完成；主线 `master`
- 新增 `flavors/win31/video/make_cover.py`：从最新捕获主段抽帧（默认
  `--time 198`，SR01 主视觉 CG + 已命中音符 + HUD），用本地 Edge/Playwright 渲染。
- 生成文件（out/win31/video，gitignored）：
  - `cover_16x9.png/.jpg`：1920x1080，左 1440x1080 实机画面 2.25x，
    右 480x1080 深色标题栏（Symphonic Rain / Windows 3.1 移植 / 平台、画面、
    运行参数 / SR01·BEYOND THE SKY / flavors/win31）；
  - `cover_4x3.png/.jpg`：1600x1200，实机画面 2.5x 铺满 + 顶部渐隐标题区，
    底部小字参数与路径。
- 更新 `flavors/win31/video/README.md`。
