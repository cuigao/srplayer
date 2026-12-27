---
status: verified (clock chain) / environment-dependent (hardware output latency)
confidence: high (静态/主时钟/输入判定) / medium (输出延迟绝对值)
evidence: [D-2026-10-18-05, D-2026-12-09-15, D-2026-12-20-03]
---

# 04 音频、时钟与帧率

## 音频资源

| 文件 | 内容 |
|---|---|
| `song.ogg` | 44.1kHz 立体声 16-bit，歌曲/伴奏 |
| `Key.pak` | 该曲按键样本 OGG，按谱面 `sample` 字段索引 |
| `EvSE.pak` / `Game.pak` | 系统 SE |

样本触发：

- 命中 Perfect/Great/Good：播放样本。
- Miss：不播放。
- Auto：在音符时间播放。
- 静态代码未发现样本变调参数；倾向原速播放，待试听确认。

## 主时钟

```text
1 frame = 2 words
88,200 words/s
t_now = 已播放的 16-bit word 数
```

判定、滚动、自动演奏全部使用 `t_now`。

## 播放速度与时间伸缩（训练器）

训练器支持 `0.25x`–`2.0x` 播放速度，并且保持音高。

```text
rate = 1.0            直接 memcpy，零延迟、零处理
rate != 1.0           Signalsmith Stretch 做时间伸缩，音高不变
依赖缺失              退回线性重采样（会变调），UI 显示提示
```

实现要点：

- 每个音频回调输出 `N` 帧，向伸缩器输入 `round(N * rate)` 帧，因此**消耗的输入帧数就是流逝的歌曲时间**，时钟仍为 `cursor / sampleRate`；
- 跳转（seek / A-B 循环 / 速度切换）用 `outputSeek()` 重新对齐，保证输出与目标位置对齐；
- 伸缩器只在音频线程访问，UI 通过原子 `seekRequest` 请求重新对齐；
- 参数栈：输入/输出使用平面缓冲，最大块按需扩容。

```text
Push 依赖：local/deps/signalsmith-stretch + local/deps/signalsmith-linear
许可证：MIT
```

验证：`srtimestretch_test` 用 440 Hz 正弦在 `0.5 / 0.75 / 1.5 / 2.0` 四档测试，输出频率保持 440 Hz（±15 Hz），seek 后立刻有声音，游标走完全曲。

## 原版 FPSMode

| 配置 | 内部值 | 行为 |
|---|---:|---|
| `NOSYNC` | 3 | 立即 Present，不锁帧 |
| `FULL` | 2 | VSync，跟随显示器刷新率（默认） |
| `30FPS` | 1 | VSync + 30FPS 限帧 |
| `15FPS` | 0 | VSync + 15FPS 限帧 |

默认值来自构造函数：`FULL`。

## 复刻程序模式

| 模式 | 说明 |
|---|---|
| `FULL` | 默认，VSync，跟随显示器 |
| `NOSYNC` | 不锁帧 |
| `30FPS` | 30FPS 限帧 |
| `15FPS` | 15FPS 限帧 |
| `FIXED60` | 固定 60Hz 输入/逻辑更新，训练器用 |

当前 `srplayer` 已接入 miniaudio + stb_vorbis，以音频播放光标作为谱面时间源；
key-down 判定用当前音频 tick（可叠加 `--input-offset-ms`）；Auto/Miss/谱号/
灯按 30Hz 更新，渲染跟随显示器。

## 帧率对行为的影响

- 音符位置、判定窗口阈值：**不受影响**（音频时钟 words、1176/4704/9408 阈值，
  `0x451870`/`0x452000` 不读 FPSMode）。
- 主循环唤醒（2026-12-28 复核，详见 `specs/19` §1）：
  - `[form+314h]` 是主循环 mutex（`CreateMutexA` 对象），`Wait ...[+314] INFINITE`
    是加锁/解锁，不是事件等待；
  - FULL/NOSYNC 不等待事件，仅当 `[0x6C2190]==2` 时 `Sleep(1)`，否则忙转；
  - 30/15 在加锁后 `WaitForSingleObject([form+8Ch], 100ms)`，`[form+8Ch]` 由
    30Hz 心跳 `0x41E43A` pulse；
  - gate：FULL/NOSYNC 恒 step；30FPS 需 `frames>0`（约 30Hz step，delta≈1）；
    15FPS 需 `frames>1`（约 15Hz step，delta≈2）。
- 输入采样：FULL 下 step 高频执行，`0x451870` 更新门控为 `delta>0 || 音频
  位置(10ms 量化)变化`，按键消费按 `delta>0` 约 30Hz tick；30FPS step 约
  30Hz；15FPS 输入消费/扫描约 15Hz、`[lo,hi]` 窗口变宽（约 66.7ms 量级），
  有效判定时序会变化。
- 输入采样（按渲染帧角度）：60Hz 约 16.7ms，144Hz 约 6.9ms；但按键消费
  仍受 `delta>0` 30Hz tick 门控。
- 反馈动画：谱号/HitLamp 已确认按 **30Hz update tick** 计数；15FPS 下每
  step 一次（约 15Hz 调用）也会改变反馈节奏。
- 原版没有暴露 FPSMode 的正常配置入口（只有内部 `[form+9Ch]` 与字符串映射代码）；
  30/15 只能作为调试器/内存 patch 实验，不是正常游戏设置。

**强制 FPSMode 动态实测（2026-12-28，`D-2026-12-28-03`）**

dev hook `SRHOOK_FPSMODE=30|15` 强制写 `[form+0x9C]`，配合匹配采样率
fixture 在 SR01 上实测：

| 模式 | step 频率 | rawDelta | judge `[lo,hi]` 窗口 | 61-note 偏移矩阵 P/G/gd/M |
|---|---:|---|---:|---:|
| FULL（60fps 限帧） | 59.9/s | 0/1 交替 | 中位 40ms（30–50ms） | 14 / 27 / 20 / 0 |
| 30FPS | 29.84/s | 1（偶有 2/3） | 中位 40ms（30–60ms） | 14 / 27 / 20 / 0 |
| 15FPS | 15.01/s | 2（偶有 3） | 中位 70ms（60–90ms） | 28 / 20 / 13 / 0 |

（窗口列取自 30s baseline 命中子集；61-note 偏移矩阵对应的窗口中位为
FULL/30=30ms、15=70ms。）

- 30FPS 判定难度与 FULL 的 `delta>0` judge tick 基本一致；差别只失去
  FULL 在 `delta=0` 帧跟随 10ms 音频量子的额外完整更新（扫描/视觉/Auto/Miss）。
- 15FPS 窗口约为 2 倍，输入量化到约 66.7ms 网格，早/晚按键都更易拿到
  高 grade（Perfect 翻倍、Good 减少、无额外 Miss），但输入延迟与反馈
  节奏明显变粗；属于“判定宽松、手感滞后”，不是变难。
- 复现工具：`tools/analysis/fpsmode_probe.py`；原始结果在
  `out/fpsmode/probe_results.csv`。

## 复刻要求

- 默认 `FULL`，与原版一致。
- `FIXED60` 只用于训练器，UI 明确标注。
- 调试面板显示：
  - 实际 FPS；
  - 音频缓冲帧数；
  - 输入采样间隔；
  - `t_now` 与最近一次判定的差值。

## 原版时钟链（已确定）`[静态+实测]`

静态（D-2026-10-18-05，`0x451870` / `0x4518A7`）：

```asm
mov ecx, [esi + 0x1B2C]      ; TMusicUnit 的音频流对象
mov eax, [ecx]
call dword ptr [eax + 0x18]  ; 取流位置（字节）
mov ebx, eax
shr ebx, 1                   ; bytes -> 16-bit words
```

- 有流对象：`now = 流位置 / 2`（words）；
- 无流对象：退回 `TMusicUnit+0x1B30` 的计时值；
- 单位 88,200 words/s；立体声 44.1kHz 16-bit；
- 判定窗口、音符滚动、自动演奏都用它，**不是墙钟**。

实测（D-2026-12-09-15，`judge.hit` / `judge.trace`）：

```text
d(now)/d(ms) = 88.225 (hit) / 88.185 (trace)   -> 与 88,200 words/s 一致
最小量子     = 882 words = 10.00 ms
```

2026-12-14 复核（`tools/analysis/clock_steps.py`，`trace.log`）：

```text
step_words  count  step_ms
      2646    120   30.000
      3528     61   40.000
      1764      1   20.000
min=1764 max=132300  882-word multiples: True
```

- 所有差值都是 **882 的整数倍**，没有 1/2 words 的步进；
- `0x451870` 看到的 `now` 已经是 882 words 块量化值；
- 关键修正：`[esi+1C]` 是 **IDirectSoundBuffer**，
  `0x4089A0` 的 `[eax+0x10]` 就是 `GetCurrentPosition`；
  `0x408450` 的 `[ecx+0x34]`/`[ecx+0x30]` 是
  `SetCurrentPosition(0)` / `Play`；
- 因此 882 words 是 **DSound play cursor 的 10ms 更新/通知粒度**，
  不是 decoder 块，也不是应用层 feeder；
- DSound 次缓冲 705600 bytes、4 blocks，每块 176400 bytes = 1 秒；
  `[esi+24h]` 的 4 个 event handle 按 1 秒块重填；
  10ms 是 play cursor 更新粒度，不是通知间隔；
- 之前“无 dsound.pos”不能证明没调用：hook 没 hook COM vtable
  的 `GetCurrentPosition`，所以日志为空；
- `0x4089A0` 只做取位置/回绕修正，不做 10ms 取整；
- 绝对 `now` 可能带 2-word 相位（如 `824672 = 935×882 + 2`），
  块内仍有字节/采样偏移，但对外步进仍是 882 words；
- 判定链没有减去音频输出延迟；输出延迟是客观听感偏移，不影响判定值。
- `timeGetTime` 只被 `SR.exe+0x41B81B` 每帧读一次（中位 17ms），用于帧时间/限帧，不是判定时钟。

## 逻辑更新驱动（已确定）`[静态]`

C2 的更新循环不在渲染帧里。它由 **5ms/10ms 心跳定时器 + 主循环 delta** 驱动
（D-2026-12-09-16，已修正早先的直连链）：

```asm
; 0x4856F4
push 1                 ; TIME_PERIODIC
push timerObj
push 485660h           ; callback
push [timerObj+4]      ; resolution
push [timerObj]        ; delay (5/10ms)
call timeSetEvent
```

心跳 `0x41E3D0`：

```asm
inc [form+0A4h]        ; 子计数器
; 10ms: 3/6/10 回零；5ms: 6/13/20 回零
inc [form+318h]        ; 逻辑帧计数
call PulseEvent([form+8Ch])
```

主循环 `0x41E970`：

```asm
delta = [form+318h] - [form+31Ch]
[form+31Ch] = [form+318h]
0x41E550(delta, device)
  -> 0x423BC0(&[form+2E8], delta, device)
    -> 0x4042B0 thunk -> 0x432E50
      -> 0x44E730(delta, device)
        -> delta>0: 0x44F250（谱号）
        -> 0x451870(delta, device)
```

因此：

- **心跳**：5ms/10ms；
- **逻辑 delta**：`+318 - +31C`，通常为 1，约 30Hz；
- **输入排空**：`0x44E730` 每次调用；
- **扫描/判定**：`delta>0` 或音频时间变化（10ms 量子）时；
- **谱号/反馈**：`delta>0`；
- **渲染**：独立 VSync。

## 音频缓冲（已确定）

```text
id 2/3   192000 B  48000 Hz  stereo 16-bit   1.0 s   菜单/BGM 流
id 4     705600 B  44100 Hz  stereo 16-bit   4.0 s   曲目流
```

- 曲目流是 4 秒环形缓冲（4 blocks × 1s）；
- 流对象 `[esi+1C]` 是 `IDirectSoundBuffer`，`0x4089A0` 调
  `GetCurrentPosition`；`0x408450` 调 `SetCurrentPosition(0)`/`Play`；
- 从 hook 线程直接调用 `GetCurrentPosition` 会返回
  `DSERR_PRIOLEVELNEEDED (0x88780046)`，所以运行时时钟采样改为读
  `[TMusicUnit+0x1B2C]` 的流对象（vtable +0x18）；
- play cursor 以 882 words（10ms）为步进；重填通知是 4×1s 块；
- 本机 WDM-KS loopback 基线约 135ms，但包含 loopback 设备/流启动
  偏移，不是原版 DSound 输出延迟，不能直接用于判定补偿。

## 时钟链实测闭环（D-2026-12-20-03）

### 输入事件 → 判定

`clock_pos1.log`（23 个 `judge.hit` / 24 个 key-down）：

```text
DInput keydown.dwTimeStamp -> judge.hit 处理 tms:
  0ms ×4, 15ms ×8, 16ms ×7, 32ms ×4；中位15ms，p95 32ms，max32ms
dinput_trace2.log（75 hit / 75 down）:
  0ms ×22, 15ms ×23, 16ms ×24, 31ms ×6；中位15ms，p95 31ms
```

结论：DInput 缓冲事件在下一次 30Hz delta 更新消费；同帧/排空及时为0ms，
典型一个16.7ms帧，hitch时最多两个更新（31/32ms）。事件时间戳不参与分级，
分级只使用扫描窗口；空按/错 lane 也在这次更新中进入 `0x45208A`。

### 音频窗口与 tick

`clock_pos1.log` 1404 个活跃 `clock.sample`：

```text
now % 882 = 2 (全部)
now - streamPos/2 = 0×1276, -882×82, -3528×43, -1764×2, -2646×1
now - lo = 0×681, 882×233, 1764×490
Present gap: 中位16ms, p95 31ms, max32ms
flow.trace state3 delta: 0×975, 1×977, 2×1
```

`now` 始终是 `882k+2`；`clock.sample` 在 Present 采样到的缓存窗口与当前
`streamPos` 最多差几个10ms量子（hitch/Present相位），不是判定误差。
`srplayer` live 面板新增：

- `AudioClock::submittedSeconds/audibleSeconds/bufferLatencySeconds`
  （兼容旧 `positionSeconds/playPositionSeconds`）；
- `submitted` / `audible` 与 buffer ms；
- frame dt、30Hz tick jitter（EWMA）；
- 最近 keydown 事件年龄、输入偏移、输出延迟选项；
- last judgment 的墙钟/音频时间差；`FIXED60` 模式显式显示与启动行
  `fixed60: enabled (60Hz frame pacing)`。

输出延迟绝对值依赖驱动/硬件；`--output-latency-ms` 默认仍为0，`--audio-clock
write|play` 可选 audible 估算；本机 WDM-KS loopback 约135ms仅作环境基线，
不作为原版补偿。

### SDL2 vs DirectInput 输入路径探针（D-2026-12-21-03）

用 `tools/win32/input/srinput_probe.cpp` + Interception 驱动级注入，在不经过
srplayer 的情况下实测：
- spin 轮询：SDL 中位 744us/p95 1561us，DirectInput 中位 691us/p95 1511us
  （N=300/路径，timeout/mismatch/repeat=0）；
- 轮询节拍主导：30Hz 中位 ~17.2ms/p95 ~32ms，60Hz ~8.75ms/16.1ms，
  144Hz ~4.0ms/7.1ms，两路径一致；
- A+S 同发：两路径 100/100 双键到达，A→S 顺序保持，到达差 p95 ~0.75ms；
- 30 键扫描：两路径 30/30 scancode 匹配。
探针需本地 Interception 驱动/DLL（`tools/analysis/input_latency_probe.py`，
不可用时跳过）；不包含物理键盘硬件与声卡绝对延迟。`srplayer` 实时模式、`srreplay` 回放和 `--fixed60`
（60Hz 渲染/输入节拍，音频主时钟与30Hz判定不变）已复核。

### 30 / 60 / 144Hz offset 分布

`tools/analysis/clock_chain_report.py` 用 fixture 行音频重建原版扫描器 hi
（`judge.hit.now` 是 `0x452000` 断点处尚未刷新的旧 `1B30` 缓存，不是扫描
clock），再与 clone `--judge-trace` 的 `offset_words = note - hi` 比较：

```text
fps30  n=64  原版/克隆 offset_diffs=0 grade_mismatch=0
  中位 -25.99ms  p5 -47.40  p95 -10.18  range -51.53..-0.29
fps60  n=58  原版/克隆 offset_diffs=0 grade_mismatch=0
  中位 -13.12ms  p5 -38.85  p95 -10.18  range -38.92..-0.29
fps144 n=14  原版/克隆 offset_diffs=0 grade_mismatch=0
  中位 -18.00ms  p5 -25.88  p95 -10.17  range -25.91..-10.16
```

同一谱面在三档回放的 key hit offset 逐项0 words差、grade全同；可接受容差
定为**扫描窗口分级一致、offset 0 words差**，窗口本身 ±2 words 内由模型
量化；输入事件时间与判定窗口不同源。

### `MusicTimingMode` WAVE / TIMER（D-2026-12-20-04 静态闭环）

- 配置全局 `[0x6C3D0C]` 初值 **1 = WAVE**；配置解析
  `0x40F296..0x40F31E`：`MusicTimingMode=WAVE` 写 1、
  `=TIMER` 写 0（未知值保留原值）；
- Free Play 入口 `0x4033E5..0x4033EA` 把该值复制到
  `[music+0x25C]`（`[music+0x134]==0` 时）；
- `0x45187E`：`[music+0x25C] != 0`（WAVE）→ 读
  `[music+0x1B2C]` 流对象 vtable+0x18，位置 bytes `>>1`（音频时钟）；
  `==0`（TIMER）→ 取 `[app+0x328]` 毫秒累加值，换算
  `words = ms*88 + ms/5`（=ms×88.2；0x4518A7 的 magic 除法为 `ms/5`）。
- `[app+0x328]` 由 timer callback `0x41E3EB` 每次加 `[app+0xA0]`
  （常规初始化 `0x41CE0E` 设 5ms），并在进入/退出 Play 等状态
  `0x44EA38/0x44EAE7/...` 清零；TIMER 模式不使用音频流位置。
- 采样 Play 调用点（均调用 16 声道 `0x451310`）：
  - Auto 音符：`0x451A4E`，scan 距离 0 且 `note+0x14!=0`、
    `note+8>=0`；同时气槽+1、写 `[music+0x1B18]`；
  - 手动命中/Good/Great/Perfect：`0x452045`，消费 pending lane 的
    note 且 `note+8>=0`；写 `[music+0x1B18]`；
  - 空候选分支 `0x452064..0x45206F`：若旧 `[music+0x1B18]>=0` 仍以该
    id 调用 `0x451310`（精确调用点已定位；克隆默认空按不主动发声，
    仅保留文档记录）。
- 克隆：默认 WAVE；新增实验开关 `--music-timing wave|timer`，
  TIMER 用 `TimelineClock::timerWordsFromMs(ms)` 从进入 Play 的单调时钟
  毫秒派生 raw words，不改默认/回放。`freeplay_flow_test` 覆盖
  0/1/5/10/250/1000ms 换算。

- 训练器/FIXED60 非交互自检（D-2026-12-20-06）：`srplayer --loop-a/--loop-b/
  --max-loops` 支持 fixture 与非 fixture 回绕；`tools/analysis/trainer_selftest.py`
  验证 30/60/144 × `--audio-clock write|play` × `--fixed60` 12 组合与非法参数；
  `sraudio_test` 覆盖 submitted/audible 换算；`fixture_verify.py` 默认套件包含
  `trainer_selftest`。`--live` 无音频 `--fixed60` 循环实测 `frames=20` 正常退出。

### 输出延迟与 loopback 现状

- 本机 `audio_latency.py` 当前单独运行：WASAPI/WDM-KS 混合设备组合报
  `Illegal combination of I/O devices`；同 host API 组合（21/19、15/18）
  无回环信号，工具现明确报 `no loopback signal captured`。历史环境基线
  ~135ms 保留参考但**不能**当作原版绝对输出延迟；
- 原版绝对输出延迟需要可用的同钟游戏脉冲/回环路由；当前不改变
  `--output-latency-ms` 默认 0，clone 面板提供
  `submitted/audible/bufferLatency` 供用户按设备校核；
- `AudioClock` 明确定义 submitted（设备游标）与 audible（减缓冲估计）
  接口，输出现状与限制已在 devlog 记录。

## 2026-12-24/25 当前实现补充（clone / vision 验证后）

- **precise 时钟输入**（默认开启）：独立 1kHz Win32 `GetAsyncKeyState`
  QPC poll 线程记录按下沿（检测延迟 mean 1.17ms/std 0.59ms），替代 SDL
  事件泵时间戳（旧路径 handle delay 1.5–16.3ms/std 4.7ms）；
  `--no-precise-input-poll` 可回退旧路径。
- **AudioClock 锚点**：在音频回调中以 `(cursorFrames, steady_clock)` 发布
  锚点（seqlock），消除 441 帧/9.19ms 回调边界被 60Hz 帧观察时刻标记的
  0..9.2ms 锯齿；`wordsAt(t)` 由锚点线性换算（D-2026-12-24-10）。
- **vision 帧时钟**：`srvision_player` 默认使用 DXGI `LastPresentTime`
  作为帧内容时钟（`trigger.use_present_qpc`），从 tracker/dueQpc 剔除
  acquire→present 滞后（原版实测 mean 0.98/std 1.65/max 12.09ms；
  D-2026-12-24-11）。
- **启动相位锁相**：`--start-phase-ms <ms>` / `--lock-start-phase` /
  `--no-lock-start-phase`；仅 Play 首个音频回调锚点后一次性重锚定 30Hz
  heartbeat，不做持续 PLL/重采样；precise 默认锁相 0，clone_original
  默认自由运行（全册验证固定 `--start-phase-ms -10`）。与
  `--input-offset-ms`（输入/谱面偏移）和 `--output-latency-ms`
  （音频输出延迟补偿）是不同概念（D-2026-12-25-06、D-2026-12-26-01）。
- **判定/时机最终参数**：precise `h30 + OLS fit_x + lead -22`；
  clone_original `h30 + OLS fit_x + lead -35.7`，固定 phase -10；
  original `h30 + OLS fit_x + lead -35.2`。全 11 曲 clean 矩阵
  三 profile 均 3147/3147 Perfect（合计 9441/9441），详见
  `specs/22-timing-model.md`、`specs/24-vision-verification-summary.md`。
- 判定窗口阈值与 original scan pad 可由 `RhythmJudge::setWindowConfig`
  配置，reader CLI 对应 `--judge-perfect-ms`/`--judge-great-ms`/
  `--judge-good-ms`/`--judge-scan-pad-ms`，默认值不变
  （D-2026-12-25-06）。

## 仍未确定

- 原版输出延迟的绝对值（当前本机无有效回环信号，需硬件/路由侧同钟
  loopback 对齐；clone 已提供缓冲估算与输出延迟选项）。
- `FULL` 在实际显示器 60/120/144Hz 下的 live 长时表现（fixture 30/60/144
  与回放分布已覆盖；DInput 事件时间戳本身不受刷新率影响）。
- 水波/Halo/雪/雨等 AVG 特效的时钟归属：已闭合（D-2026-12-20-05），
  `TStageUnit` 场景 tick/绘制，不接入 `reader_scene`。
