# D-2026-12-26-14 成片音轨续接与 4:3 封面

- 状态：完成
- 音轨：移除上一版合成 pad（后半段“嗡嗡声”来源），改为全程 SR01 原曲：
  - 0–17s 开屏/菜单：SR01 8.017→25.017s（前 ~1s 为原曲静音，9s 起自然进入音乐）
  - 17–70.5s 实机：沿用 trace 渲染音频（结尾暂停在 34.317s）
  - 70.5–166.5s：从 34.317s 自然续播，0.3s 淡入、0.8 增益、161.5–166.0s 淡出，
    最后 0.5s 静音；视频流 `-c:v copy` 未重编码。
  - 新音频脚本 `tools/video/build_showcase_audio.py`，输出 `out/video/build/final_audio_v2.wav`；
    成片 `out/video/SymphonicRain_showcase_1080p60.mp4` 保持 1920×1080@60、166.5s。
- 封面：新增 `tools/video/showcase/cover.html`（1600×1200，4:3），底图取实机预览
  `sr01_preview_video.mp4` 第 52 帧（original UI、训练器面板可见、无遮挡）；上方
  叠加渐变描边艺术字 `Symphonic Rain` + 副标题 `判定分析与复刻`；输出
  `out/video/cover_4x3.png` 与 `.jpg`。
- 工具：`render_frames.py` 增加 `--width/--height` 以支持非 1920×1080 页面；
  `tools/video/README.md` 更新音频/封面说明。
- 产物在 `out/video/`（gitignore）；未改动视频画面或运行时代码。
