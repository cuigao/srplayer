# D-2026-12-28-16 Win3.1 演示视频管线与总分溢出修复

- 状态：完成；主线 `master`
- 演示视频流程（`flavors/win31/video/`）：
  - `record_win31.py`：DOSBox-X 内置 `DX-CAPTURE /V win` 捕获
    AVI + ZMBV + PCM 48kHz 音频；宿主机注入启动/选曲按键，按
    `CHART.TXT` 注入 SR01 全曲 note 按键，并读取 `SR.LOG` 的
    `game: hit ... diff=` 反馈修正宿主机与 Win3.1 计时偏差；
  - `render_slides.py` + `slides/rail.html` + `slides/slides.json`：
    Playwright/本地 Edge 渲染 10 张 480x1080 右侧技术说明卡；
  - `build_video.py`：ffmpeg 将 640x480 捕获放大到左 1440x1080，
    右侧叠加幻灯片轨道，输出 1920x1080 60fps H.264 + AAC。
- 录制结果：SR01 235/235 命中，P123 / G109 / gd3 / Miss0 /
  MaxCombo 235，平均绝对偏差 15.4ms；成片 3:45.31，约 50.4MB，
  输出到 `out/win31/video/SR_win31_demo_1080p60.mp4`。
- 修复 `Game.score`：`WORD` 在总分超过 65535 时截断，RESULT 会显示
  负数；改为 `DWORD`，日志与绘制使用 `%lu`，重建 `SR.EXE` 40,202B。
- 恢复并纳入版本管理 `flavors/win31/build/build.ps1`：此前被
  `.gitignore` 的 `build/` 规则忽略，worktree 删除后丢失；增加
  `!flavors/win31/build/` 与脚本例外。
- 文档：`flavors/win31/README.md`、`docs/07-testing.md`、
  `flavors/win31/video/README.md`。
