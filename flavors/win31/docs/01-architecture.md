# 01 架构

## 目标与边界

Win3.1 版是一个**娱乐向移植**，不是精确复刻：

- 目标平台：Windows 3.1 / Win16 3.x；
- 可执行文件：16 位 NE `SR.EXE`；
- 不依赖 SDL/ImGui/现代 C++ 运行时/外部 DLL；
- 不修改主线代码，不依赖主线构建产物；只消费 `sr-song/1` 标准歌曲包。

## 数据流

```text
sr-song/1 歌曲包
  song.json / chart/*.csv / audio / bg
              │
              ▼  importer/win31_import.py（宿主机 Python）
Win3.1 资源包（8.3 ASCII 文件名）
  PACK.INI : 元数据/时长/文件名
  CHART.TXT: time_ms,vk,lane
  BG.DAT   : 320x240 4bpp 底朝上原始帧（固定 16 色）
  AUDIO.WAV: PCM 8-bit mono 11025Hz（可选）
              │
              ▼  DOSBox-X / 86Box 共享或复制到虚拟机
SR.EXE（Win16 NE）
```

## Player 模块

```text
src/sr.h        公共类型/常量/原型
src/main.c      WinMain、窗口、消息循环、定时器、键盘分发、SR.LOG
src/game.c      PACK.INI/CHART.TXT 解析、状态机、判定、计分、气槽
src/render.c    320x240 4bpp 画布、5x7 点阵字、界面/谱面绘制、
                StretchDIBits 整数倍放大到窗口
src/audio.c     RIFF/WAVE 解析 + waveOut 双缓冲流式播放
src/font5x7.h   5x7 ASCII 点阵字模（仅大写）
```

### 状态机

```text
STATE_TITLE --SPACE/ENTER--> STATE_PLAY --durationMs--> STATE_RESULT
     ^                           │  ESC                      │ R/SPACE
     └───────────────ESC─────────┘                           │
                                                             ▼
                                                         STATE_PLAY
```

- 标题界面：背景 + 标题/副标题 + 闪烁提示；
- Play：启动/重置音频，按 `timeGetTime() - startMs` 推进谱面；
  按键立即判定；定时器驱动自动 Miss、结束检查、绘制；
- Result：显示 Perfect/Great/Good/Miss、分数、最大连击、CLEAR/FAILED；
  `R`/`SPACE`/`ENTER` 重试，`ESC` 退出。

### 判定与计分

时间源为 `timeGetTime()`，谱面时间为毫秒（`tick / 88.2`，导入器算好）：

```text
|noteMs - nowMs| <= 13   -> Perfect，+1000，气槽 +3，连击 +1
|noteMs - nowMs| <= 53   -> Great，  +700，气槽 +2，连击 +1
|noteMs - nowMs| <= 107  -> Good，   +300，气槽 +1，连击 +1
超过 noteMs + 107 未命中 -> Miss，气槽 -5，连击清零
```

- 气槽初始 20，上限 100；降到 0 视为 FAILED；
- 同一次按键只命中该键（VK）对应、尚未处理且距离最近的音符；
- 不惩罚空按；不实现原版长按/滑条/特殊音符/歌词动画。

### 渲染

- 内部画布固定 **320×240，4bpp**（160 字节/行，38,400 字节），
  固定 Windows 3.1 标准 16 色色板，`StretchDIBits` 2× 最近邻到 640×480；
- 画面采用原版 1280×720 布局的 4:3 风格化适配：
  - 顶部 `320×150`：CG 画面（原版 1280×454 图片 + `anime.json` 时间线；
    支持直接切换和约 280ms Bayer 抖动淡入）；
  - 底部左侧 `67×90`：score/gauge/clef/hit-lamp 面板；
  - 底部右侧 `253×90`：横向五线谱曲谱（原版 sheet/note 几何，右→左滚动，
    10 个音高行，打击线 x=98，约 0.075 px/ms 滚动）；
- 资源文件（8.3 命名，全部 4bpp 底朝上 raw）：
  - `BOTTOM.DAT` 320×90（14,400 B）：面板+乐谱静态底图；
  - `NOTE.DAT`：10 个 10×24 带 1bpp mask 的音符 sprite（每记录 168 B）；
  - `CLEF.DAT` 22×58、`LAMP.DAT` 10×12（带 mask）；
  - `CG.SCR` + `CGnn.DAT` 320×150（每帧 24,000 B），按 elapsedMs 播 CG 时间线；
- 原版 `assets/ui/original` 的 note/clef/lamp 纹理与歌曲 `bg/anime.json`
  可由 `--ui-dir` 导入；原版 ornate 面板直接缩小到 16 色会产生噪点，因此
  按原版布局/配色重新绘制清晰的 16 色像素面板（art-log 2026-12-28-04）；
- 击键动态：音符命中后下移 2px/短暂保留；clef 弹跳；hit_lamp 亮起；
  score 数字刷新/高亮；gauge 大格（>=40 时闪烁）与小格更新；底部判定词；
- **16 位 int 注意**：4bpp 缓冲 38,400 字节超过 16 位 `int` 上限 32,767；
  所有缓冲区偏移/循环使用 `unsigned long`。

### 音频

- 只支持 PCM 8-bit mono WAV（导入器统一转换 11025Hz）；
- **必须用 `PCMWAVEFORMAT`（含 `wBitsPerSample=8`）调用 `waveOutOpen`**；
  Win3.1 MMSYSTEM 对 PCM 会读取 `wBitsPerSample`，只传 14 字节
  `WAVEFORMAT` 会返回 `WAVERR_BADFORMAT (32)`；
- 流式读取：2 个 8KB 缓冲区 + `WAVEHDR`，`waveOutOpen(WAVE_MAPPER)`，
  `audio_update()` 轮询 `WHDR_DONE` 后补下一块；
- `waveOutOpen` 失败或文件不合法时记 `SR.LOG`（含 `devs=`/`open_rc=`）
  并静音继续，不阻塞玩法；
- 不使用音频时钟做判定，避免 Win3.1 波形设备差异影响玩法。

### 窗口/循环

- 固定 **640×480 全屏无边框弹窗**（`WS_POPUP | WS_VISIBLE`，位于 (0,0)）；
  避免 Win3.1 把带标题栏的窗口限制到 640×461 客户区，确保 320×240 画布
  严格 2× 放大到 640×480；
- `WM_PAINT` 先 `FillRect` 黑色清屏再 `StretchDIBits`，避免 Win3.1
  `WM_ERASEBKGND return 1` 时残留旧窗口像素；启动后 `ShowWindow(SW_SHOWNORMAL)`/
  `BringWindowToTop`/`SetActiveWindow`/`SetFocus` 确保盖过 Program Manager；
- `SetTimer(hwnd, 1, 10, NULL)` + `GetMessage` 消息循环；Win3.1 实际
  `WM_TIMER`/`timeGetTime` 约 55ms 粒度，按键判定会有几十毫秒量化误差，
  符合“非精确移植”；
- 按键在 `WM_KEYDOWN` 中即时判定（忽略 bit30 重复标志），不等待定时器；
- **16 位 int 注意**：4bpp 缓冲 38,400 字节超过 16 位 `int` 上限 32,767；
  所有缓冲区偏移/循环使用 `unsigned long`，`put_px` 用
  `(unsigned long)row * 160 + (x >> 1)`，否则 Win3.1 实机会只复制/绘制
  低地址部分导致背景花屏；
- `SR.LOG`：当前目录追加文本日志（startup、BG 加载首尾字节、client 尺寸、
  play start、每次 hit 的 note/diff/grade、result 统计、audio 状态），
  便于虚拟机内冒烟检查。

## 与原版的差异

- 无原版精确 30Hz 逻辑 tick/10ms 音频量子/输入延迟校准；
- 无谱号/HitLamp 逐帧动画、歌词、立绘/BGA 动画、选曲/设置/编辑器/Vision；
- 谱面 30 个逻辑 lane 按实际最大 lane 数横向排布（demo 8 lane，
  SR01 23 lane），不同键位组用青绿/黄/品红区分；
- 背景只取静态 `background.base` 单图并风格化，不做动画层；
- 音频只保留 BGM 前 `--max-seconds`（默认 60s，可设 0 为整曲）。
