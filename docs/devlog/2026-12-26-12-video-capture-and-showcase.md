# D-2026-12-26-12 离线捕获模式与展示视频

- 状态：完成
- 视频成片：`out/video/SymphonicRain_showcase_1080p60.mp4`（1920×1080 60fps，
  H.264 + AAC，2:46.5；本地生成，不入库）；SR01 训练器预览
  `out/video/preview/sr01_preview.mp4`（53.5s，1280×720 原生画面）。
- 捕获模式（`src/reader/main.cpp`、`src/app/app_session.*`，显式开启）：
  - `--capture-script <json>` + `--capture-video <mp4>`；隐藏 1280×720 窗口真实
    SDL + ImGui 渲染，60fps 虚拟时钟推进；
  - 每帧 `captureFrameRgba()` 读帧并通过管道交给 ffmpeg；写 `<video>.trace.csv`；
  - 脚本动作：ui / difficulty / play / seek（可拖动）/ speed / loop_a / loop_b /
    loop_enable / hand_hints / scroll / move；`auto_hits` 按谱面手动音符注入判定；
    自动滚动+高亮目标控件、鼠标高亮圈、点击脉冲与中文文字提示；
  - 捕获模式禁用音频设备 / intro / 实时输入轮询，默认运行路径不变；
  - 训练器面板在捕获模式固定 390×360 置于左上角，不侵入音符区；
  - `--trainer-arg` 兼容后，`srplayer_main` 的直接调用识别补上 capture 参数。
- 离线音频：`tools/video/render_trace_audio.py` 按 trace 逐帧 song_s/playing/speed
  解码原曲并做保持音高 tempo 拉伸，输出 48kHz WAV，不抓系统声卡；
  `tools/video/showcase/` 为 HTML 场景 + Playwright 逐帧截图 + ffmpeg 合成。
- 视频结构：开屏（default/original 主画面切换）→ Title/Song Select 过渡 →
  SR01 训练器实机（UI/难度/暂停/时间拖动 41.6→150s/速度/A-B 循环/Hand hints/
  状态面板，面板顶部显示理论最高分）→ 多时钟时间线 → 三种时钟路径 →
  SR02 0.11ms 相位案例 → precise 误差分解与掉帧优化 → Vision 三端 9441/9441
  与 SR05 lead sweep → 双后端/时间参数/文档/脚本 → 结尾 GitHub + MIT。
- 回归：16 个 C++ 测试、`srvision_tracker_test`、`player_selftest`、
  `continuous_app_verify`、`trainer_selftest` 通过；`fixture_verify.py --pixel`
  仅剩既有环境相关 `menu_transition title_press_hold` 失败（未改菜单/UI）。
  全量 11 曲 × 3 profile 的 Vision clean matrix 为长耗时验证（约 2 小时），
  在视频完成之后按性能口径单独执行。
