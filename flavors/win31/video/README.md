# Win3.1 演示视频管线

输出到 `out/win31/video/`（已 gitignore），源素材不入库。

## 步骤

```powershell
# 1) 实机录制：Win3.1 启动 -> SR.EXE -> Song Select -> SR01 -> 全曲到 RESULT
python flavors\win31\video\record_win31.py --out-dir out\win31\video

# 2) 渲染右侧 480x1080 幻灯片（10 张，HTML -> PNG）
python flavors\win31\video\render_slides.py --out-dir out\win31\video\slides

# 3) 合成 1920x1080 60fps 成片
python flavors\win31\video\build_video.py `
  --record out\win31\video\record.json `
  --slides-dir out\win31\video\slides `
  --out out\win31\video\SR_win31_demo_1080p60.mp4
```

## 录制说明

- 使用 DOSBox-X 内置视频捕获 `DX-CAPTURE /V win`：
  AVI + ZMBV 视频 + PCM 48kHz 立体声音频，输出到 `out\win31\video\capture/`。
- `record_win31.py` 在宿主机注入键盘事件：
  - `Alt+F -> R` 运行 `D:\SRWIN31\SR.EXE`；
  - `SPACE` 进入 Song Select，`DOWN/UP` 浏览后 `ENTER` 开始 SR01；
  - 录制开始前先把 Win3.1 软件光标移到窗口右下角，再把宿主鼠标停到
    DOSBox-X 窗口外的桌面角落，避免画面中央出现鼠标指针；
  - 按 `CHART.TXT` 的 `time_ms` 注入 note 按键；在首个音符前于 1.5s / 5.5s
    发送两次不在谱面内的 VK 0x30 探测按键，读取 `SR.LOG` 的 `elapsed` 校准
    Win3.1 `timeGetTime` 相对宿主时钟的偏差与速率，再结合 `game: hit ... diff=`
    反馈修正；
  - 等到 `game: result` 后停留 8 秒，再退出 SR.EXE 与 Win3.1，结束捕获。
- 只使用主线 `out/win31/deploy` 里的本地曲库；SR01 为 31 张 CG、235 notes、
  3:19。

## 封面

```powershell
python flavors\win31\video\make_cover.py --time 198 --out-dir out\win31\video
```

从捕获主段 `--time` 秒抽一帧（默认 198s，SR01 主视觉 CG + 两个音符），生成：

```text
out\win31\video\cover_frame.png
out\win31\video\cover_16x9.png / .jpg   1920x1080
out\win31\video\cover_4x3.png / .jpg    1600x1200
```

16:9 为左 1440x1080 实机画面 + 右 480x1080 深色标题栏；4:3 为实机画面
1600x1200 铺满 + 顶部渐隐标题区。标题/参数只写客观信息。

## 成片布局

- 左 1440x1080：640x480 实机捕获 2.25x 最近邻放大；
- 右 480x1080：`slides/slides.json` + `slides/rail.html` 渲染的技术说明卡片；
- 曲目阶段卡片切换点见 `out/win31/video/timeline.json`；
- 音轨直接取自 DOSBox-X 捕获的 PCM 音频，片尾 1.2s 淡出。
