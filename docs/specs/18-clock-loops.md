# 18 时钟循环与刷新对象

> **文档原则：原版 only。**
>
> 本文只描述 `SR.exe` 原版的机制，不描述复刻实现，也不把复刻的
> 设计/取舍混进来。所有“应该怎么做”都不属于本文；本文只回答
> “原版是什么、证据是什么、哪些还没确定”。
>
> 复刻与本文的差异，应另开审计文档逐项对照，而不是修改本文。
>
> **2026-12-26 注记**：本文保留 2026-12-14 的静态/动态时钟循环全景；
> 后续原版与 clone 的统一物理判定模型、precise 高频输入/回调锚点、
> startup phase lock 等以 `specs/22-timing-model.md` 与
> `specs/24-vision-verification-summary.md` 为准。下文 C1 表 `JudgeWindow`
> 的 “10ms 宽” 是早期误记：10ms 是音频量子/缓存量化粒度，实际 update 间
> `[lo,hi]` 宽度主要为 30/40ms（D-2026-12-15-06、D-2026-12-24-08）。

- 状态：C1–C5、C7–C8 静态/实测较实；C6 媒体/视频仍有部分未决;
  多时钟当前口径补丁见文首 2026-12-26 注记
- 关联：`specs/04`、`specs/05`、`specs/17`、`reference/addresses.md`
- 主循环函数地图：`specs/19-main-loop-map.md`
- 关联任务：`docs/tasks/clock-chain.md`
- 置信度标记：`[实测]` / `[静态]` / `[推导]` / `[未决]`

## 0. C1–C8 总览

| 线 | 时间源 | 周期/量化 | 状态 |
|---|---|---|---|
| C1 音频主时钟 | DSound 流位置 `vtable+0x18 >>1` | 88,200 words/s；882 words = 10ms | 高；输出延迟未测 |
| C2 逻辑更新 | 5/10ms 心跳 → `+318`；主循环 `delta` | 30Hz 逻辑 tick；step 忙循环 | 核心闭；外围部分 |
| C3 输入 | DInput 缓冲 + 8 键轮询 | 随 `0x451870`，约 10ms | 机制清楚；延迟分布未测 |
| C4 命中反馈 | `delta` 逻辑 tick | 30Hz；谱号 4 tick/级、灯 3 tick | 清楚 |
| C5 墙钟/限帧 | `timeGetTime` / Present | 中位 17ms；FULL/30/15 | 清楚 |
| C6 媒体/视频 | DirectShow / 媒体对象 | 媒体帧 | 部分；视频→演奏未决 |
| C7 AVG/背景 | `Anime_xx.txt` 歌曲时间 / `TStageUnit` 场景 tick | BGANIM/ECHAR；AVG 背景 transition；30Hz 场景 tick | BGA/ECHAR 清楚；AVG 水波/Halo/雪/雨归属已闭合（D-2026-12-20-05） |
| C8 菜单/UI | 事件/30Hz 菜单 tick | 按钮状态帧/光标已实测 | 结果/选曲返回、按钮文字烘焙与状态帧、AnimeWait、Cursor frame0 已确认（D-2026-12-20-11） |

关键同步：

```text
音频流位置（10ms 量子）
  → 0x451870 早退：delta==0 且 words 未变
  → 扫描/输入/HUD
心跳 30Hz → delta → 场景/谱号/灯
Present → FPSMode，独立于 10ms 量子
```

![C1–C8 总览](../diagrams/timeline-overview.svg)

源：`docs/diagrams/timeline-overview.mmd`；重生成脚本同其他图。

## 1. 目的与范围

目标是建立整个游戏的**时钟循环全景**：

- 有几条时钟线；
- 每条线负责刷新哪些对象；
- 每个对象的时基、周期、职责和证据；
- 哪些同步点是确定的，哪些仍未决。

范围是**整个游戏**：演奏画面、菜单/选曲、开场/菜单视频、BGM/歌曲/SE、
AVG 背景与特效。不同区域的证据密度不同，文档会逐项标注。

## 2. 术语与置信度

```text
时间源 (time source)   提供“现在几点”
调度器 (scheduler)     决定“什么时候处理”
消费者 (consumer)      被刷新的对象
```

| 标记 | 含义 |
|---|---|
| `[实测]` | 动态 trace / 日志直接观测 |
| `[静态]` | 反汇编、导入表、资源结构直接证据 |
| `[推导]` | 由多条证据组合推出，未直接测量 |
| `[未决]` | 目前没有足够证据 |

**重要区分**：

- **时间值粒度** ≠ **update 周期**。10ms 是音频时间切片，不一定是逻辑 tick。
- **输入事件时间戳** ≠ **判定时间**。原版事件时间戳存而不用。
- **渲染帧率** ≠ **逻辑频率**。画面可以每帧刷新，逻辑仍按固定 tick。

## 3. 分层模型

```text
时间源
  T1 音频流时钟      DirectSound / stream cursor
  T2 墙钟            timeGetTime / timeSetEvent / QPC
  T3 媒体时钟        DirectShow / quartz

调度器
  S1 逻辑更新        gameplay update（~30Hz，驱动未定）
  S2 图形帧          Present / VSync / 限帧
  S3 输入排空        DirectInput 缓冲事件
  S4 菜单/UI 循环    Title / Song Select
  S5 AVG 时间线      BGA / ECHAR / 特效

消费者
  → 第 5 节的对象清单
```

核心是 **C1–C3**；C4 是事件队列，不是独立时钟；C5 是墙钟/限帧；
C6–C8 是辅助时间线。

## 4. 时钟线总览

| ID | 时钟线 | 时基/单位 | 周期/触发 | 负责什么 | 置信度 |
|---|---|---|---|---|---|
| **C1** | 音频流循环 | 16-bit words，88,200 words/s | 流位置；10ms 量化（882 words） | 歌曲/菜单 BGM 时间、判定窗口、滚动、歌词/BGA/口型时间轴 | `[实测]` |
| **C2** | 逻辑更新循环 | 采样 C1 | 5/10ms 心跳（5ms≈200/s）→ 主循环 `delta`；扫描约 10ms，反馈约 30Hz | 音符扫描/判定、自动 Miss/Auto、分数/气槽、谱号、灯、幕布状态机 | `[静态+动态]` |
| **C3** | 图形帧循环 | 墙钟/VSync | 刷新率（FULL 默认） | 软件合成、脏矩形、文本栅格、D3D9 上传、Present | `[静态]` |
| **C4** | 输入事件循环 | DirectInput 时间戳（不用于判定） | 事件缓冲，C2 排空 | 键事件→scan code→lane→判定入口 | `[实测-静态]` |
| **C5** | 墙钟/限帧循环 | ms / QPC | 每帧 / `timeSetEvent 5ms` | 帧 delta、30/15FPS 限帧、定时器精度 | `[部分]` |
| **C6** | 媒体/视频循环 | DirectShow 时间戳 | 媒体帧 | 开场/菜单视频、BGM/歌曲/SE 流 | `[静态]` |
| **C7** | AVG/背景时间线 | BGA: 歌曲时间；AVG: `TStageUnit` 30Hz 场景 tick | 30Hz 场景/transition | BGA/ECHAR；AVG 水波/Halo/雪/雨（非曲目画面） | `[静态/实测]` |
| **C8** | 菜单/UI 循环 | 事件/30Hz 菜单 tick | 按钮状态帧（AnimeWait）/Cursor；Free Play 过场遮罩 32×30Hz tick | 按钮文字烘焙贴图；Title/SongSelect 按钮 hover/press/disabled 帧与光标；结果→选曲已确认（D-2026-12-20-11）；Swirl/Windmill 遮罩 32 tick 阈值揭示（D-2026-12-23-03） | `[实测]` |

## 5. 刷新对象清单

### C1 音频流循环

| 术语 | Overview |
|---|---|
| `SongTime` | 当前歌曲位置（words），演奏时间基准 |
| `JudgeWindow` | `[lo,hi]`（值取到 update tick 间累计窗口；30/40ms 为主；10ms 为音频量子，不是窗口宽度，见文首注记） |
| `NoteScroll` | 音符横向位置：`x = 124 + (note - now)/294` |
| `LyricLine` | 当前歌词行/进度，按 tick 选择 |
| `BgaCue` | 背景图/动画事件（BGPIC/BGANIM）的当前 cue |
| `MouthFrame` | 口型帧，233.3ms/单元 + 30ms 偏移 |
| `CurtainPhase` | 开场幕布：负时间 pre-roll + 60/21 tick |
| `BgmTime` | 菜单/BGM 流的播放位置 |

### C2 逻辑更新循环

| 术语 | Overview |
|---|---|
| `NoteGrade` | 每 lane 当前最佳 grade（0..3） |
| `KeyConsume` | 键事件消费当前 grade，调判定入口 |
| `AutoMiss` | 超过 Good 窗口自动 Miss |
| `AutoPlay` | Auto 音符到点播放/加气槽 |
| `ScoreLedger` | 分数、Perfect 连击、气槽 |
| `ClefFeedback` | 谱号等级/衰减（4 次调用/档） |
| `HitLamp` | 灯计数器（3 tick） |
| `GaugeFeedback` | 气槽显示/爆闪（原版动画未定） |
| `CurtainTick` | 幕布状态机（60 关闭 + 21 打开） |

### C3 图形帧循环

| 术语 | Overview |
|---|---|
| `Framebuffer` | 1280×720 软件合成缓冲 |
| `DirtyRect` | 脏矩形 blit；静态层缓存，动态层重画 |
| `DynamicLayer` | 音符、光标、灯、谱号、歌词条等 |
| `TextRaster` | GDI `TextOutW`，歌词每帧重新栅格化 |
| `D3D9Upload` | `tex1` 上传 + `DrawPrimitiveUP` |
| `Present` | `Present`/VSync/限帧 |

### C4 输入事件循环

| 术语 | Overview |
|---|---|
| `BufferedKeyEvent` | `GetDeviceData` 取出的 scan code/pressed/timestamp |
| `PolledKeyState` | `0x451570` 的 8 键轮询（疑似手柄/第二设备） |
| `LaneMap` | `0x670A10` 表 + 难度折叠 |
| `EventTimestamp` | `+0x1B18`，存而不用 |

### C5 墙钟/限帧循环

| 术语 | Overview |
|---|---|
| `FrameDelta` | `timeGetTime` 每帧读取，用于帧时间 |
| `FpsLimiter` | FULL/30/15 的 Present/定时器限帧 |
| `TimerResolution` | `timeBeginPeriod(5)` / `timeSetEvent` |

### C6 媒体/视频循环

| 术语 | Overview |
|---|---|
| `MovieFrame` | quartz DirectShow 视频帧 |
| `BgmStream` | 192000 B @48k 菜单/BGM 流 |
| `SongStream` | 705600 B @44.1k 曲目流 |
| `SeVoice` | 命中样本/语音（DSound） |

### C7 AVG/背景时间线

| 术语 | Overview |
|---|---|
| `BgaAnim` | BGPIC/BGANIM 背景切换与帧循环 |
| `EcharMouth` | ECHAR/Kuchi 口型帧 |
| `WaterRipple` | 径向位移水波 |
| `Halo` | 加法光晕 |
| `Snow` | 雪粒子 |
| `Rain` | 雨（可能是视频层） |

### C8 菜单/UI 循环

| 术语 | Overview |
|---|---|
| `TitleMenu` | Title 菜单项/高亮 |
| `SongSelect` | Free Play 选曲 |
| `DifficultyState` | 难度选择 |
| `CursorAnim` | 音符鼠标指针（2 帧） |
| `SongCard` | songtitle/songdata 卡面 |
| `ProgramCard` | program 文本/装饰 |

## 6. 证据明细

### 6.1 C1 音频流循环

**SongTime** `[实测]`
- 时基/单位：16-bit words，88,200 words/s。
- 周期/触发：音频流位置；缓存值以 **882 words（10ms）** 为步进。
- 职责：演奏时间基准；判定窗口、滚动、歌词/BGA/口型都用它。
- 证据：
  - `0x451870` 读 `[TMusicUnit+0x1B2C]` 流对象，`call [eax+0x18]`，`shr 1` → words；无流对象退回 `+0x1B30`；
  - 流对象 vtable `0x6811E8`，`+0x18` = `0x4089A0`；
    `[esi+1C]` 是 **IDirectSoundBuffer**，`[eax+0x10]` =
    `GetCurrentPosition`；`0x408450` 的 `[ecx+0x34]/[ecx+0x30]` =
    `SetCurrentPosition(0)` / `Play`；
  - `judge.hit`/`judge.trace`：`d(now)/d(ms) = 88.2`，最小量子 882 words；
  - 2026-12-14 动态复核（`clock_steps.py`）：`now` 差值全部是 882 的
    整数倍（2646/3528/1764 …），没有 1/2 words 步进；
  - 882 words 是 **DSound play cursor 的 10ms 更新/通知粒度**，
    不是 decoder 块，也不是应用层 feeder；之前无 `dsound.pos`
    是因为 hook 没 hook COM vtable；
  - 底层 DSound 游标 4 bytes/帧 → 2 words/帧；`0x451870` 看到的是
    882 words/步（10ms），不是 1/2 words；
  - 判定链没有输出延迟补偿；输出延迟只影响听感，不影响判定值。
  - `D-2026-10-18-05`、`D-2026-12-09-15`、`D-2026-12-14-06`。
- 未决：DSound 驱动的 play cursor 更新粒度是否严格 10ms；
  通知/重填为 4×1s 块，不是 10ms。

**JudgeWindow** `[实测]`
- 时基：words。
- 周期：随 SongTime 更新；窗口宽 882 words。
- 职责：判定用 `[lo,hi]`，距离取到最近边界。
- 证据：`+0x1B38`=lo、`+0x1B30`=hi；`D-2026-12-09-12`。
- 未决：窗口更新是否严格每 10ms。

**NoteScroll** `[实测]`
- 时基：words。
- 周期：每帧按 SongTime 重算。
- 职责：`x = 124 + (note - now)/294`，300px/s。
- 证据：`specs/03`、`0x451870` 的时钟消费。

**LyricLine** `[实测]`
- 时基：song tick。
- 周期：按当前 tick 选行；文本每帧重栅格化。
- 职责：歌词行切换与进度。
- 证据：`D-2026-12-09-04/05/06/07`、`specs/05`。

**BgaCue** `[静态/推导]`
- 时基：`timeSeconds`。
- 周期：cue 时间比较。
- 职责：BGPIC/BGANIM 选择与切换。
- 证据：`Anime_xx.txt` 的 `[Load]/[Init]/[Before]/[Perform]/[After]`；`D-2026-10-19-05`、`D-2026-10-25-18`。
- 未决：BGANIM 帧时长/过渡的精确时序。

**MouthFrame** `[静态/推导]`
- 时基：`video_time = song_time + 12.921s`。
- 周期：233.333ms/单元，起始偏移 +30ms。
- 职责：ECHAR/Kuchi 口型帧。
- 证据：`D-2026-10-19-05`。
- 未决：`S266` 单位与逐帧切换的精确对应。

**CurtainPhase** `[实测]`
- 时基：`timeSeconds`（pre-roll 为负）。
- 周期：30Hz tick；60 关闭 + 21 打开。
- 职责：开场幕布；开完 `seek(0)+play()`。
- 证据：`D-2026-10-26-07/08`、`specs/05`。

**BgmTime** `[实测]`
- 时基：菜单/BGM 流位置。
- 周期：流位置；10ms 级。
- 职责：菜单 BGM 播放。
- 证据：`192000 B @48k` 流；`D-2026-12-09-15`。

### 6.2 C2 逻辑更新循环

动态复核（`SRHOOK_TICK_SET=5`，D-2026-12-09-16）：心跳 `0x41E3D0` =
200/s（5ms）；主循环 `0x41E970` / step `0x41E550` = 582/s（忙循环）；
`update 0x44E730` 仅在演奏时挂载。逻辑 tick 由 `+318` 门控，不是每次主循环。
Free Play 入口 `0x4032F0` 在装好 music 委托后调 `0x422860`，把
`[form+84h]` 置 **4**；`0x41E550` 因此按 mode 4 走音乐/场景更新。

![定时器循环](../diagrams/timer-loop.svg)

![主循环](../diagrams/main-loop.svg)

源：`docs/diagrams/timer-loop.mmd`、`docs/diagrams/main-loop.mmd`；
重生成：`powershell -ExecutionPolicy Bypass -File tools/docs/render_diagrams.ps1`。

逐地址的主循环函数地图见 `specs/19-main-loop-map.md`（事件泵、8 键轮询、
`0x44E730`、`0x451870` 判定链）。

**NoteGrade** `[静态]`
- 时基：采样 C1 的 words（88,200 words/s）。
- 周期：主循环 `delta>0` 或音频时间变化（10ms 量子）时扫描。
- 职责：按 `noteTime - now` 与 `lastNow - noteTime` 算距离，
  `<=1176 / 4704 / 9408` words → 等级 3 / 2 / 1 / 0（Perfect/Good/过窗/晚）。
  每 lane 只在更好时覆盖 `[+2BD0h]` 等级与 `[+2B58h]` 音符索引。
- 证据：`0x41E3D0`（心跳）、`0x41E970`（主循环 delta）、`0x41E550`（step）、
  `0x423BC0`/`0x4042B0`（委托）、`0x44E730`、`0x451870`、`0x451BD4`；
  `D-2026-12-09-16`、`D-2026-12-14-03`。
- 说明：5ms 下 `+A4` 触发点 13 = 65ms，是 66.7ms 在 5ms 粒度的
  取整（与 30/100 一起把 3 个 tick 均分到 100ms）`[推导]`。

**KeyConsume** `[静态]`
- 时基：主循环 step + 扫描路径。
- 周期：`0x44E730` 每次调用排空输入；事件处理随 `0x451870` 的扫描。
- 职责：按键消费该 lane 的等级并调 `0x452000`：
  0/1→Miss、2→Good（+8）、3→Perfect（`0x451730(3)`）。
  8 键轮询用 `0x451570` 边沿检测；DInput 缓冲事件用 `0x670A10` 映射 lane。
- 证据：`0x44E730` 的 `0x406040` 排空、`0x451CEB`、`0x451D7F`、
  `0x4521D8 = [0x45208A,0x45208A,0x452102,0x452174]`；
  `D-2026-12-09-10`、`D-2026-12-09-16`、`D-2026-12-14-03`。

**AutoMiss / AutoPlay** `[静态]`
- 时基：`delta` 逻辑 tick。
- 周期：C2。
- 职责：音符已过 `[+1B38h]` 且无输入 → 气槽清 0、气槽--、`[note+18h]=1`；
  Auto 音符在距离 0 时自动 `0x451310` 播放并气槽++。
- 证据：`0x451A27`、`0x451A37..0x451A84`、`0x451BC1`；`D-2026-12-09-11`、
  `D-2026-12-14-03`。

**ScoreLedger** `[实测/静态]`
- 时基：事件驱动（判定）。
- 周期：C2。
- 职责：分数 `[+2D5Ch]`（上限 999,999,999）、Perfect 连击 `[+2D60h]`（≤10）、
  气槽 `[+2D58h]`（0..59，>=40 过关）。
- 证据：`specs/03`、`0x451730`、`0x4517D0`（分数 9 位精灵）、
  `0x451670`（气槽数字）、`0x4521D8`；`D-2026-12-14-03`。

**ClefFeedback** `[静态]`
- 时基：`delta = +318 - +31C`（逻辑帧数）。
- 周期：`delta > 0` 时调用；4 次调用/档。
- 职责：谱号等级 6→5→4→3→2 / 4→3→2 / 0→1→2。
- 证据：`0x41E429`（`+318++`）、`0x41EA32`（delta）、
  `0x44EA9A..0x44EAA1`（`delta>0` 才调 `0x44F250`）；`D-2026-10-18-13/14`、
  `D-2026-12-09-09`、`D-2026-12-09-16`。
- 未决：`+318` 的 30/65/100ms 节奏与 30Hz 的精确对应。

**HitLamp** `[静态]`
- 时基：update tick。
- 周期：3 tick。
- 职责：`0x451A09` 距离 ≤1176 置 3；`0x451F64` 递减。
- 证据：`D-2026-12-09-08`、`D-2026-10-19-02`。

**GaugeFeedback** `[未决]`
- 时基：判定/显示。
- 周期：C2。
- 职责：气槽显示；原版 7 帧爆闪的时序未确认。
- 证据：`SongPopLarge/Small`；`specs/05`。

**CurtainTick** `[实测]`
- 时基：30Hz tick。
- 周期：60+21。
- 职责：幕布状态机。
- 证据：`D-2026-10-26-07/08`。

### 6.3 C3 图形帧循环

**Framebuffer / DirtyRect** `[静态]`
- 时基：渲染帧。
- 周期：每帧。
- 职责：软件合成；静态层缓存，动态层重画。
- 证据：`D-2026-12-09-01/02/03`、`specs/17`。

**TextRaster** `[静态]`
- 时基：渲染帧。
- 周期：每帧。
- 职责：歌词 `TextOutW`、颜色条/mask 合成。
- 证据：`D-2026-12-09-04..07`。

**D3D9Upload / Present** `[静态]`
- 时基：渲染帧。
- 周期：每帧 / VSync。
- 职责：`tex1` 上传、`DrawPrimitiveUP`、`Present`。
- 证据：`D-2026-12-09-01`、`specs/17`。

### 6.4 C4 输入事件循环

**BufferedKeyEvent** `[实测-静态]`
- 时基：DirectInput 缓冲事件。
- 周期：由 C2 排空。
- 职责：取 scan code/pressed/timestamp。
- 证据：`0x451CEB → 0x406040`；`D-2026-12-09-10`。

**EventTimestamp** `[实测-静态]`
- 时基：DInput ms。
- 周期：随事件。
- 职责：存 `+0x1B18`；**不参与判定**。
- 证据：`D-2026-12-09-10/12`。

**LaneMap** `[实测]`
- 时基：无。
- 周期：事件处理。
- 职责：scan code→lane；难度折叠。
- 证据：`0x670A10 = [0,1,2,3,8,9,4,5,6,7]`；`D-2026-12-09-10`。

**PolledKeyState** `[推测]`
- 时基：每帧/轮询。
- 周期：未定。
- 职责：8 键轮询 → lane 0..7。
- 证据：`0x451570`；`D-2026-12-09-10`。

### 6.5 C5 墙钟/限帧循环

**FrameDelta** `[实测]`
- 时基：ms。
- 周期：每帧。
- 职责：帧时间/限帧基础。
- 证据：`timeGetTime` caller `SR.exe+0x41B81B`，中位 17ms；`D-2026-12-09-15`。

**FpsLimiter** `[静态]`
- 时基：ms/Present interval。
- 周期：FULL/30/15。
- 职责：限帧。
- 证据：`D-2026-10-18-05`、`ADR-0002`。
- 2026-12-28 复核（`specs/19` §1）：主循环 `[form+314h]` 是 mutex
  （`0x424310 → CreateMutexA`，`WaitForSingleObject(..., INFINITE)` /
  `ReleaseMutex`），不是等待事件。FULL/NOSYNC 不等待事件，仅当
  `[0x6C2190]==2` 时 `Sleep(1)`；30/15 才在加锁后
  `WaitForSingleObject([form+8Ch], 100ms)`，`[form+8Ch]` 是 auto-reset
  心跳事件（`0x41E43A` 由 `0x41E3D0` 在 `+318++` 后 pulse，另有
  `0x41CFF2`/`0x41D06A` 状态切换 pulse）。gate 在 `0x41EA32..0x41EA6C`：
  FULL/NOSYNC 恒 pass，30FPS 需 `frames>0`，15FPS 需 `frames>1`。
  强制 patch 实测（`D-2026-12-28-03`）：30FPS 约 29.8 step/s（rawDelta≈1），
  15FPS 约 15.0 step/s（rawDelta≈2）；15FPS judge 窗口约 60–90ms。

**TimerResolution** `[实测]`
- 时基：ms。
- 周期：5ms。
- 职责：`timeBeginPeriod(5)` / `timeSetEvent` 精度。
- 证据：`D-2026-12-09-01`。

### 6.6 C6 媒体/视频循环

**MovieFrame** `[静态]`
- 时基：DirectShow 时间戳。
- 周期：媒体帧。
- 职责：开场/菜单视频。
- 证据：`quartz.dll`、`tex4/5/6`、`StretchRect`；`D-2026-12-09-01`、`specs/17`。

**SongStream / BgmStream** `[实测]`
- 时基：DSound 流位置。
- 周期：流回调/播放。
- 职责：歌曲/BGM 播放。
- 证据：`705600 B @44.1k`、`192000 B @48k`；`D-2026-12-09-15`。

**SeVoice** `[静态]`
- 时基：事件触发。
- 周期：判定/播放。
- 职责：命中样本/语音。
- 证据：`specs/04`、`specs/03`。

### 6.7 C7 AVG/背景时间线

**BgaAnim / EcharMouth** `[静态/推导]`
- 时基：`Anime_xx.txt` 的 `timeSeconds`。
- 周期：BGANIM 帧时长/ECHAR 233.3ms。
- 职责：背景切换、口型。
- 证据：`D-2026-10-19-05`、`D-2026-10-25-18`。

**SceneGraphTick** `[静态]`
- 时基：`delta` 逻辑 tick（30Hz）。
- 周期：主循环 `delta > 0` 时，`for i < delta` 调用 `0x49B190`。
- 职责：递归遍历场景图（背景/人物/精灵/动画节点），对每个节点
  派发一次 tick 事件（`vtable+0x24` → `0x4993B0` → 节点 `vtable+4`）。
- 证据：`0x49B190`、`0x4993B0`、`0x41E550`、`0x440A71`、`0x440C90`；
  `D-2026-12-14-01`。
- 说明：**ADV 与 Free Play 共用**；Free Play 只用它的背景/人物层，
  音符判定仍在 `0x451870`。`0x49B000`/`0x499420` 是同一场景图的点命中。
- Free Play 启动的全局模式已确认是 **4**（`0x4032F0` → `0x422860`）。

**WaterRipple / Halo / Snow / Rain** `[静态/实测]`（D-2026-12-20-05）
- 时基：AVG `TStageUnit` 的 30Hz 场景 tick / 绘制命令相位；不读歌曲音频流 words。
- 周期：每场景 tick 更新/每帧绘制；Halo/雪为帧表；雨为音频/预渲染背景。
- 职责：仅 AVG 阶段（`TStageUnit`）的背景特效，非 Free Play 曲目画面。
- 证据：Water 表由 `0x412390` 载入 `TStageUnit+0x170`（`0x459BCF`）；
  Halo 图由 `0x412900` 载入 `+0x18C`（`0x459BF2`）；`Snow.bmp` 由
  `TStageUnit::BGStatCreate`（`0x456F87`）载入；径向水波 `0x4125A0` 由
  `0x4139C0/0x413C20/0x413DD0` 图层绘制包装调用；
  `AVGBGEFFECT`（`0x42A040`）写 `[0x6D56C8]`，所有消费点都是 AVG 背景/转场并写入
  AVG bg `+0x1BC`，`0x4582F0`/`0x4583E4`/`0x45860D` 选择背景帧；`TMusicUnit`
  （`0x44E..0x452`）无 `0x6D56C8`/Water/Halo/Snow 引用。
- 雨：`MesRain.png` 是 DFM `MesWin.MesRain` 消息条贴图；`rain%02d*.ogg` 由
  `0x420610` 作为音频加载；无雨滴粒子资源/渲染器；视觉雨来自 BGA/视频/Anime。
- 实现范围：不接入 `reader_scene`；`src/game/water_ripple.*`/`halo_blend.*`/
  `effect_assets.*` 仅保留为 AVG 参考算法与单测。

### 6.8 C8 菜单/UI 循环

**TitleMenu / SongSelect / DifficultyState** `[实测]`（D-2026-12-20-11）
- 时基：事件驱动；按钮焦点扫光按 30Hz tick × AnimeWait 推进；Title/SongSelect
  按钮文字烘焙在 `Title*.png`（3 帧）/`SSelBtn*.png`（6/4 帧）中，无运行时文本层。
- 状态帧：
  - Title（`NumBlock=3, PatFocus=1, PatDown=1, AnimeWait=8`）：0 普通全亮
    （`unselected_mod=255`，无默认高亮）/1 悬停蓝光/2 按下绿光；鼠标离开选项
    清空悬停高亮、点击不保留焦点、Select/Option 返回 Title 复位，仅键盘 Up/Down
    保留焦点（D-2026-12-23-02）；左键在 Title 项按下后该项整个按住期间保持
    frame2 绿色（光标移出仍保持），在按下项上松开才触发动作，移到别处松开取消；
    `--menu-mouse-down` 保持绿色测试态，`--menu-click` 一帧模拟按下+松开
    （D-2026-12-23-05）；
  - Song Select 6 帧组 Back/Next/Play（`PatFocus=3, PatDown=1, PatDisable=1,
    AnimeWait=4`）：0 普通；1..3 悬停扫光循环（每 4 tick 换帧，12 tick=0.4s）；
    逐帧边界 tick 0/3/4/7/8/11/12 → 帧 1/1/2/2/3/3/1，30Hz 换算 33ms=0→
    34ms=1、999ms=29→1000ms=30（`srconfig_test`，D-2026-12-20-17）；
    4 按下；5 禁用（PLAY 当前难度谱面缺失）；
  - Exit 4 帧组（`PatFocus=1, PatDown=1, PatDisable=1`）：0 普通/1 焦点/2 按下/3 禁用。
- 证据：`out/p1_title_{neutral,hover_option,down_option}.png`、
  `out/p1_select_{initial,back_hover,back_down}.png` 与原版 atlas 逐像素分类；
  DFM `TitleMenu`/`SongSelectMenu`；`docs/evidence/logs/2026-12-20-menu-button-frames.txt`。
- 连续应用窗口生命周期（D-2026-12-20-18）：`srplayer_main` 持有唯一 `AppSession`，
  菜单与 Reader 在同一 SDL 窗口/后端（`--renderer sdl|gl`）/ImGui 上下文内切换；
  `--app-trace` 记录 `window.create`/`scene.enter`/`window.destroy`/
  `menu.mode`/`cursor.visible`/`imgui.init`，`continuous_app_verify.py` 断言
  menu→reader→menu 仅一次创建/销毁且句柄不变；Title 菜单项单击触发（D-19），
  Song Select `EXIT` 返回 Title，菜单隐藏系统光标（`cursor.visible=0`），
  Reader 恢复（`cursor.visible=1`）。

**FreePlayFadeMask / LoadingCard** `[静态+实测]`（D-2026-12-23-03/04）
- 时基：30Hz 逻辑 tick；`AppSession` 用墙钟 `elapsed*30/1000` 映射 30Hz
  tick（mask 标准 32 进度 tick，返回 Title 加速路径 16 进度 tick）。首次实际
  绘制对齐 `p=0/f=0`。
- 周期/映射：遮罩 `p=0..31` `threshold=p*8`，新画面条件
  `mask > 255 - threshold`；`p>=32` 全显示新画面（原版 `0x4231B0` 控制器 /
  `0x433010` / `0x4150F0`）。加载卡 `out = (1-f)*old + f*WaitFrame`，`f=t/N`；
  原版 `Wait.bmp`（`0x681b48`，`0x41cb70` 初始化载入 `[app+0x138]`）顶部
  240×72 卡在逻辑 `(1024,632)`，目标黑底。Title→Select `N=32 + black4 +
  Windmill32`；Select→Title `N=16 + black3 + Windmill16`；Select→Reader
  `N=32 + black19 + Swirl32`；Reader→Select `Windmill32`（旧画面关闭幕布帧）。
- 职责：入口 `Swirl`/返回 `Song Select` 的 `Windmill`、Title↔Song Select
  加载卡与 Windmill 揭示；`--fixture`/`--screenshot`/`--calibrate`/
  `--menu-shot`/`--menu-auto-quit`/`--menu-tick` 跳过或禁用变体，保持确定性。
- 证据：`out/fade_probe*`、`out/probe_title_exit*` 捕获；
  `mask_transition_verify.py` 与 `menu_transition_verify.py` 双后端
  `mask/loading.start/tick/phase/end` 全通过；
  `docs/evidence/logs/2026-12-23-freeplay-fade-masks.txt` 与本日 loading 证据。

**CursorAnim** `[实测]`（D-2026-12-20-11）
- 时基：菜单期间不切换帧。
- 周期：资源 `Cursor.png` 64×32 = 2 帧 32×32（frame0 白色音符，frame1 彩色三连音）；
  原版 Title neutral/hover/down 与 Song Select initial/hover/down 截屏光标处均为
  frame0（不透明像素 265/265 精确匹配；frame1 仅 3/265）。
- 职责：菜单鼠标指针；frame1 在菜单中不出现，克隆不再做 250ms 0/1 交替。

**SongCard / ProgramCard** `[静态]`
- 时基：状态驱动。
- 周期：切歌时。
- 职责：songtitle/songdata 贴图与文字。
- 证据：`Game.pak`/`Song.pak` 资源；`D-2026-12-09-14`。

## 7. 跨线同步点

| 同步点 | 涉及时钟线 | 说明 | 置信度 |
|---|---|---|---|
| 曲目开始 | C1+C2+C3 | 幕布 60+21 tick，开完 `seek(0)+play()` | `[实测]` |
| 暂停/恢复 | C1+C2+C3 | 音频暂停、逻辑状态保持、首帧重画 | `[部分]` |
| seek/A-B | C1+C2 | 流位置重置、判定状态重建 | `[部分]` |
| 曲末 | C1+C2 | `gauge>=40`，停止/结算 | `[实测]` |
| 菜单→选曲→演奏 | C8→C1/C2/C3 | UI 状态切换（按钮文字/状态帧/光标已实测，D-2026-12-20-11） | `[实测]` |
| 结果→选曲 | C8→C1/C2 | 结果码 0/1/2 都回选曲；仅 0 更新最高分；返回时 32 tick Windmill 遮罩揭示选曲 | `[静态/推导+实测]` |
| Free Play 过场遮罩/加载卡 | C8 | Title↔Select 加载卡 crossfade + 黑场 + Windmill（32/16 tick）；Select→Reader 加载卡32+黑19+Swirl32 | `[实测]` |
| 视频→演奏 | C6→C1 | 媒体时间线切到音频时钟 | `[未决]` |
| 背景切换 | C1+C7 | BGA cue 与歌曲时间对齐 | `[静态/推导]` |

## 8. 未决项

1. ~~`+A4` 触发点 6/13/20 的意图~~：已解。100ms 内 3 个 tick 的理想位置
   是 33.3/66.7/100ms；5ms 粒度取 30/65/100，10ms 粒度取 30/60/100。
2. ~~`+318` 的 30/65/100ms 节奏与 30Hz 的对应~~：同上，3 tick/100ms。
3. 多媒体定时器/主循环的动态硬件断点不可靠；C2 的动态复核需要 inline detour
   或 x32dbg 手动断点。
4. 输出延迟中属于声卡/驱动的部分。
5. 30/60/144Hz 下各对象的实际差异。
6. ~~C7 特效的时钟归属（歌曲时间/相位/视频）~~：已解（D-2026-12-20-05），
   AVG/TStageUnit 场景 tick，不属于曲目画面。
7. ~~C8 菜单/UI 的输入路径与动画刷新率~~：按钮状态帧/AnimeWait/光标 frame0 已实测
   （D-2026-12-20-11）；菜单 30Hz tick 的全局刷新率与期前影片/视频区间仍未单独标定。

## 9. 审计不变量（只描述原版应满足的行为）

这些是“原版行为不变量”，可用于对照实现差异；不包含实现建议。

- 音符位置只由 SongTime 决定，不由渲染帧计数决定。
- 判定距离只由 `[lo,hi]` 决定，不由输入事件时间戳决定。
- 逻辑更新由 5ms 周期定时器驱动，不由 Present/渲染帧驱动。
- 扫描/判定在 `delta>0` 或音频时间（10ms 量子）变化时执行。
- 谱号/灯在 `delta` tick（~30Hz）上变化，不随渲染帧率线性变化。
- 歌词每帧重新栅格化，不是静态贴图。
- Present 跟随 FPSMode：FULL=VSync，30/15 限帧。
- 曲目/菜单 BGM 使用 DSound 流，不是墙钟推进。
- 开场幕布在 pre-roll 期间使用负 `timeSeconds`，音频在 0 点开始。
- AVG 背景/特效属于 `TStageUnit`/AVG 背景层，不是节奏画面独立层；
  Free Play 曲目画面不加载 Water/Halo/Snow，也不消费 `0x6D56C8`
  （D-2026-12-20-05）。

## 附录 A：地址/字段索引

| 地址/字段 | 含义 |
|---|---|
| `0x41E3D0` | 心跳回调：`+A4` 子计数、`+318++`、`PulseEvent` |
| `0x41E970` | 主循环：`delta = +318 - +31C` |
| `0x41E550` | 主循环 step（`delta, device`，`ret 8`） |
| `0x49B190` | 场景图递归 tick（子节点 + `vtable+0x24`） |
| `0x4993B0` | 场景节点事件派发（构造 `0x1025` 帧推进/tick 事件） |
| `0x49B000` / `0x499420` | 场景图点命中（坐标→子节点） |
| `0x440A71` | 场景启动：复制全局模式到 `[scene+0x88]` |
| `0x440C90` | 按 `[scene+0x88]` 选择 mode 3/4/5/7/8 |
| `0x422540` / `0x422860` / `0x422920` | 置全局 mode 3 / 4 / 5 |
| `0x423BC0` | music update 包装（`&[form+2E8]`，2 参） |
| `0x432E50` | music 委托 → `[app+28h]`（Free Play = `0x44E730`） |
| `0x4035EC` | 创建 `0x44E730` 委托（vtable `0x6700FC`） |
| `0x44E730` | 主循环 update 委托（`delta, device`） |
| `0x44EA9A..0x44EAAA` | `delta>0` 调谱号衰减；随后调 `0x451870` |
| `0x4856F4` | `timeSetEvent(5/10ms,0x485660,obj,TIME_PERIODIC)` |
| `0x485660` | 定时器回调 thunk → `0x4857C0` |
| `0x4857C0` | 定时器包装，调 `0x41E3D0` |
| `0x4042B0` | 委托 thunk → `0x44E730` |
| `0x41B815` | `timeGetTime` 调用点（帧时间） |
| `0x451870` | 主循环 tick 更新/判定入口（`[静态]`） |
| `0x4518A7` | 读音频流位置 |
| `0x4519E2` | 计算到 `[lo,hi]` 的距离 |
| `0x451BD4` | 分级阈值 1176/4704/9408 |
| `0x452000` | 判定入口（消费 lane grade） |
| `0x4521D8` | 等级→谱号跳表 |
| `0x451730` | 加分 |
| `0x451570` | 8 键轮询 |
| `0x451CEB` | GetDeviceData |
| `0x451D05` | 输入事件处理 |
| `0x451D7F` | 调判定入口 |
| `0x44EAA1` | 调 `0x44F250` |
| `0x44F250` | 谱号等级衰减 |
| `0x44EF10` | 谱号缩放/重绘 |
| `0x451A09` | 灯触发（≤1176） |
| `0x451A27` | 自动 Miss 范围（≤9408） |
| `0x451F64` | 灯递减 |
| `0x44EB6C` | 曲末 `gauge>=40` |
| `0x406040` | 取 DInput 缓冲事件 |
| `0x670A10` | 扫描码列→lane 表 |
| `0x670AE0` | 音符纵坐标表 |
| `0x670A40` | 音符类型表 |
| `+0x1B2C` | 音频流对象 |
| `+0x1B30` | 时间窗上界 / fallback timer |
| `+0x1B38` | 时间窗下界 |
| `+0x1B18` | 输入事件时间戳（存而不用） |
| `+0x2BD0` | 每 lane grade |
| `+0x2B58` | 每 lane note index |
| `+0x2D58` | 气槽 |
| `+0x2D5C` | 分数 |
| `+0x2D60` | Perfect 连击 |
| `+0x218` | 谱号等级 |
| `+0x21C` | 上次绘制等级 |
| `+0x2B4C` | 谱号 4-tick 计数器 |
| `+0x220` | 灯计数器 |

## 附录 B：trace op 索引

| op | 来源 | 用途 |
|---|---|---|
| `judge.hit` | `SRHOOK_JUDGE_WATCH=1` | 键按下判定：now/lo/noteTime/delta |
| `judge.trace` | 同上 | Present 时每 lane grade/noteIdx |
| `clock.sample` | `SRHOOK_CLOCK_WATCH=1` | now/lo、流对象位置、play/write |
| `dsound.buffer` | srhook | 缓冲大小/采样率/声道 |
| `winmm.timegettime` | srhook | 墙钟读取点 |
| `dinput.event/state` | srhook | 输入事件/状态变化 |

## 附录 C：证据文档

- `D-2026-10-18-05`：主循环、音频时钟、输入路径、FPSMode
- `D-2026-10-18-13/14`：谱号 30Hz
- `D-2026-10-19-02`：灯与音符方向
- `D-2026-10-19-05`：BGANIM/ECHAR、口型 233.3ms
- `D-2026-10-25-18`：BGANIM 帧循环
- `D-2026-10-26-07/08`：幕布/pre-roll
- `D-2026-12-09-01/02/03`：渲染/软件合成/blit
- `D-2026-12-09-04..07`：歌词/文本
- `D-2026-12-09-08`：HitLamp
- `D-2026-12-09-09`：谱号单次缩放
- `D-2026-12-09-10/12`：输入/判定/时间窗
- `D-2026-12-09-11`：气槽归零/Auto
- `D-2026-12-09-13`：水波/光晕
- `D-2026-12-09-15`：时钟链动态
- `D-2026-12-09-16`：C2 更新循环（5ms 定时器 + delta tick）
- `D-2026-12-14-01`：场景图层（Free Play 与 ADV 共用）
- `D-2026-12-14-03`：Free Play 判定与重绘（主循环闭合）
- `specs/03`、`specs/04`、`specs/05`、`specs/17`
- `reference/addresses.md`
