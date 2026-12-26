# 展示视频离线制作管线

`srplayer` 新增显式启用的离线捕获模式，用于在不录屏的情况下生成实机画面：

```powershell
.\build-cmake\Release\srplayer.exe --song data\songs\SR01 `
  --ui assets\ui\original --language zh --difficulty hard `
  --capture-script tools\video\scripts\sr01_preview.json `
  --capture-video out\video\preview\sr01_preview_video.mp4
```

- 在隐藏的 1280×720 SDL 窗口里用真实渲染后端 + ImGui 渲染，60fps 虚拟时钟推进；
- 每帧调用 `captureFrameRgba()` 读回帧缓冲，原始 RGBA 通过管道交给 ffmpeg 编码；
- 捕获模式自动禁用音频设备、intro 和实时输入轮询，不会走默认运行路径；
- 脚本动作可包含 `ui` / `difficulty` / `play` / `seek`（可带 `duration` 做成拖动）/
  `speed` / `loop_a` / `loop_b` / `loop_enable` / `hand_hints` / `scroll` / `move`；
  `auto_hits` 按谱面手动音符时刻注入判定；动作可带 `label` 在鼠标高亮旁显示文字；
- 捕获模式同时写出 `<video>.trace.csv`（逐帧 song_s / playing / speed / score / gauge /
  ui_pack / panel_scroll / cursor / label），供音频与剪辑对齐；正常 `srplayer` 行为不受影响。

## 离线音频

`tools/video/render_trace_audio.py` 读取 trace，解码原曲 `audio/song.ogg`，按逐帧
`playing`/`song_s`/`speed` 还原时间线：暂停静音、seek/loop 跳转、速度段用 ffmpeg
`atempo` 做保持音高拉伸，输出与视频等长的 48kHz 立体声 WAV。不抓取系统声卡。

```powershell
python tools\video\render_trace_audio.py `
  --trace out\video\preview\sr01_preview_video.mp4.trace.csv `
  --song data\songs\SR01\audio\song.ogg `
  --out out\video\preview\sr01_preview_audio.wav
```

成片音轨由 `tools/video/build_showcase_audio.py` 生成：全程使用 SR01 原曲，不使用
合成 pad。开屏/菜单 0–17s 使用原曲 8.017→25.017s；17–70.5s 使用上面的实机音频；
70.5s 起从实机暂停位置的 34.317s 以 0.8 增益继续播放（0.3s 淡入），片尾前最后 4.5s
淡出并在片尾留 0.5s 静音（当前总长 169.5s，淡出 164.5–169.0s）。最后用 `-c:v copy` 替换原视频的音轨。

```powershell
python tools\video\build_showcase_audio.py
ffmpeg -i out\video\SymphonicRain_showcase_1080p60.mp4 -i out\video\build\final_audio_v2.wav `
  -map 0:v:0 -map 1:a:0 -c:v copy -c:a aac -b:a 192k -shortest -movflags +faststart `
  out\video\build\showcase_audio_v2.mp4
```

## 幻灯片与成片

`tools/video/showcase/` 是 1920×1080 的 HTML/CSS/JS 场景，每页暴露 `window.setTime(t)`；
`render_frames.py` 用 Playwright（优先本机 Edge/Chrome，无需下载 Chromium）逐帧截图：

```powershell
python tools\video\showcase\render_frames.py --page section2a.html --fps 30 `
  --duration 14 --out out\video\build\section2a
```

场景时长（30fps 基础帧，最终统一编码为 60fps）：

| 顺序 | 页面 | 时长 | 说明 |
|---:|---|---:|---|
| 1 | `opening.html` | 12.0s | 开屏 default/original 主画面切换、项目特点、GitHub |
| 2 | `menu_flow.html` | 5.0s | Title → Free Play → SR01 → PLAY 过渡 |
| 3 | `section1.html` + 捕获画面 | 53.5s | 训练器实机嵌入 1280×720 原尺寸画面 |
| 4 | `section2a.html` | 14.0s | 音频 10ms / 30Hz / 60Hz / 判定窗口时间线 |
| 5 | `section2b.html` | 17.0s | 原版 / 复刻 legacy / 复刻 precise 机理 |
| 6 | `section2c.html` | 14.0s | SR02 启动相位 0.11ms 案例 |
| 7 | `section2d.html` | 15.0s | precise 误差分解与掉帧优化 |
| 8 | `section2e.html` | 19.0s | Vision 原理框图（抓屏→AI→注入）、三端结果与 SR05 lead sweep |
| 9 | `section3.html` | 13.0s | 双后端、时间参数、文档、脚本 |
| 10 | `endcard.html` | 7.0s | GitHub URL 与许可 |

`section1` 合成：30fps 基础帧 `fps=60` 后叠加 60fps 捕获视频（位置 64,170），
游戏音频延迟到 17.0s 与视频对齐。最终产物在 `out/video/`（已 gitignore）：

- `SymphonicRain_showcase_1080p60.mp4`：1920×1080 60fps，H.264 + AAC，2:49.5
- `preview/sr01_preview.mp4`：SR01 训练器 53.5s 预览
- `cover_4x3.png` / `cover_4x3.jpg`：4:3 封面（1600×1200），训练器实机帧 + 艺术字标题 + 右侧三行要点
- `cover_16x9.png` / `cover_16x9.jpg`：16:9 封面（1920×1080），同一风格全幅训练器画面 + 艺术字 + 要点

封面底图取实机预览第 52 帧：

```powershell
ffmpeg -y -i out\video\preview\sr01_preview_video.mp4 `
  -vf "select=eq(n\,52)" -vframes 1 out\video\assets\cover_trainer.png
python tools\video\showcase\render_frames.py --page cover.html --fps 1 --times 0 `
  --width 1600 --height 1200 --out out\video\build\cover
python tools\video\showcase\render_frames.py --page cover_16x9.html --fps 1 --times 0 `
  --width 1920 --height 1080 --out out\video\build\cover16
```

原版游戏素材只在本地使用，不入库。

## 本地快照与 `out/` 清理

`out/` 是可随时删除的工作目录，所有生成/重新渲染的新版本仍写入 `out/video/`。
`archive/out-archive/video/` 保存了当前版本的锁定快照（成片、封面、`contact_final.png`、
`assets/`、`preview/` 的 SR01 捕获文件、回归日志），该目录已在 `.gitignore` 中。
`out/` 被清空后：

- `render_frames.py` 渲染前会自动把缺失的 `out/video/assets/*` 从
  `archive/out-archive/video/assets/` 复制回 `out/`（也可用 `--archive` 或
  `SR_OUT_ARCHIVE` 指定快照根目录）；
- `build_showcase_audio.py` 的 `--preview-wav` / `--trace` 默认先找 `out/video/preview/`，
  找不到再回退到 `archive/out-archive/video/preview/`，输出仍写入 `out/video/build/`；
- 需要 `out/video/preview/sr01_preview_video.mp4`（例如重新抽封面第 52 帧）时，可先运行
  上面的捕获命令重新生成，或从快照复制：
  `Copy-Item archive\out-archive\video\preview out\video\preview -Recurse`。
