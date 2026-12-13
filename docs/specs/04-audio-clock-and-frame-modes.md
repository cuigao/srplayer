---
status: verified (clock) / draft (latency)
confidence: high (静态/主时钟) / medium (输入/延迟)
evidence: [D-2026-10-18-05, D-2026-12-09-15]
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

当前 `srreader` 已接入 miniaudio + stb_vorbis，以音频播放光标作为谱面时间源；
key-down 判定用当前音频 tick（可叠加 `--input-offset-ms`）；Auto/Miss/谱号/
灯按 30Hz 更新，渲染跟随显示器。

## 帧率对行为的影响

- 音符位置、判定窗口：**不受影响**（音频时钟）。
- 输入采样：每帧一次，60Hz 约 16.7ms，144Hz 约 6.9ms。
- 反馈动画：谱号/HitLamp 已确认按 **30Hz update tick** 计数；
  是否还有按渲染帧计数的动画，待 30/60/144Hz 实测。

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

## 仍未确定

- 原版 `now` 与流对象位置的逐帧对齐（需要先让一次键按下把 `TMusicUnit`
  指针暴露给 hook；工具已就绪）。
- 输入事件是否真的每帧轮询（静态 `0x451570/0x451D05` 倾向每帧；
  DInput8 hook 已加，待一次有效按键 trace）。
- 原版输出延迟的绝对值（需游戏脉冲 + 同一时钟的 loopback 对齐）。
- `FULL` 在 60/120/144Hz 下的表现（需改刷新率实测）。
