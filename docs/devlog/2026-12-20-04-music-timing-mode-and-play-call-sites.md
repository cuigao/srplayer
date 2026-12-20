# D-2026-12-20-04 `MusicTimingMode` WAVE/TIMER、采样 Play 调用点与输出延迟边界

- 状态：完成（静态闭环 + 可选 TIMER 开关/单测；原版绝对输出延迟本机回环无信号，明确保留为环境限制）
- 关联：`specs/04-audio-clock-and-frame-modes.md`、`specs/17-mechanisms.md`、
  `docs/tasks/clock-chain.md`、`src/game/timeline_clock.{h,cpp}`、`src/reader/main.cpp`
- 结论标记：`[实测/静态]` 来自 `SR.exe` 反汇编、`.data` 初值与配置解析

## 1. `MusicTimingMode`：默认 WAVE，TIMER 是独立的 timer-ms 时钟

### 1.1 配置与默认值

- `.rdata` 字符串：`MusicTimingMode` @ `0x681460`，`WAVE` @ `0x681470`，
  `TIMER` @ `0x681478`。
- 配置全局 `[0x6C3D0C]` 在镜像 `.data` 初值为 **1** → 默认 `WAVE`。
- 配置解析 `0x40F296..0x40F31E`：
  ```text
  MusicTimingMode == "WAVE"  -> [0x6C3D0C] = 1
  MusicTimingMode == "TIMER" -> [0x6C3D0C] = 0
  其它/缺失                   -> 保留当前值
  ```
- Free Play 入口 `0x4033DC..0x4033EA`（`[music+0x134]==0` 时）：
  ```text
  [music+0x25C] = [0x6C3D0C]
  ```

### 1.2 两分支（`0x45187E`）

```asm
0045187e: cmp dword ptr [esi+0x25c], 0
00451885: jne 0x4518a7                   ; WAVE (1)

; TIMER (0):
mov eax, [0x6D0430]                     ; app/timer owner
mov ecx, [eax+0x328]                    ; accumulated timer ms
imul ebx, ecx, 0x58                     ; 88 * ms
; magic 0xCCCCCCCD >>34 = ms / 5
add ebx, edx
jmp 0x4518d5

; WAVE:
004518a7: mov ecx, [esi+0x1B2C]         ; stream wrapper
call [vtable+0x18]                      ; stream position bytes
shr eax, 1                              ; bytes -> words
```

- `[app+0x328]`：timer callback `0x41E3EB` 每 tick 加 `[app+0xA0]`
  （常规初始化 `0x41CE0E` 设为 **5 ms**）；进入/退出 Play 的状态切换
  `0x44EA38 / 0x44EAE7 / 0x44EB0A ...` 清零。
- 因此 TIMER 时钟是**进入 Play 后独立累计的 5ms timer-ms × 88.2
  words/ms**，不读音频流位置；WAVE 才是音频主时钟。
- 与原版 fixture/log 一致：默认 WAVE（fixture `now` 为流位置 `882k+2`）。

### 1.3 clone 与验证

- `TimelineClock::timerWordsFromMs(ms) = ms*88 + ms/5`。
- `srreader` 新增实验开关 `--music-timing wave|timer`（默认 `wave`）：
  - TIMER 从进入 Play 的单调时钟毫秒派生 raw words，并把 `view.timeSeconds`
    切换到同一秒数；`--music-timing timer` 启动打印 `music timing: timer
    (0x45187E timer-ms clock)`；
  - 面板显示 `MusicTimingMode: WAVE/TIMER`；默认路径和 fixture/回放不变。
- `freeplay_flow_test` 覆盖 0/1/5/10/250/1000ms 的换算：
  0→0、1→88、5→441、10→882、250→22050、1000→88200 words。

## 2. 判定 / Auto / 空候选的采样 Play 精确调用点

三处均调用 16 声道音色播放 `0x451310`：

| 路径 | 调用点 | 条件/后果 |
|---|---|---|
| Auto 音符 | `0x451A4E` | 扫描距离 0 且 `note+0x14 != 0`（auto）且 `note+8(sample) >= 0`；随后气槽 +1、写 `[music+0x1B18]`、`note+0x18=5` |
| 手动命中（Good/Great/Perfect） | `0x452045` | pending lane noteIdx>=0 且 `note+8 >= 0`；写 `[music+0x1B18]`、`note+0x18=5`，再按 grade 分支计分/气槽/谱号 |
| 空候选分支 | `0x452064..0x45206F` | `noteIdx < 0`（空按/错 lane/未入窗等）时若旧 `[music+0x1B18] >= 0`，以旧 sample id 再调用 `0x451310` |

说明：

- Good/Miss 共用 `0x45208A` 档，但若命中了 Good 音符，样本在进入 grade
  分支前的 `0x452045` 已触发；空候选没有新 note sample。
- 空候选沿用旧 `[1B18]` 的 `0x45206F` 调用是原版静态路径事实；其可闻效果
  需要音频回环才能确认，本轮未在 clone 空按路径追加发声（像素/窗口行为
  已由 D-2026-12-20-01 闭环），已在 `specs/04` 标注。
- 主曲目流启动 Play 在音乐状态 2→3 的 `0x44EA05..0x44EA2D`：
  `ecx=[music+0x1B2C]; call [vtable+0x10](0)`；状态机同时把
  `[app+0x328]` 清零（`0x44EA38`），与上节 TIMER 起点一致。

## 3. 输出延迟与 loopback 实测限制

本轮重新尝试本机 `tools/analysis/audio_latency.py` 与设备列表：

```text
输出16(Realtek WASAPI) + 输入19(Stereo Mix WDM-KS):
  Error opening Stream: Illegal combination of I/O devices (-9993)
输出21(WDM-KS Speakers1) + 输入19(Stereo Mix WDM-KS), 44100/48000:
  静音（原工具误报 -200ms）
输出15(ToDesk WASAPI) + 输入18(ToDesk Mic WASAPI):
  无信号
```

- 工具已改进：捕获能量 <0.01 时直接报
  `no loopback signal captured; route the output to the selected input or
  use a host API with loopback`，不再把静音误算成 -200ms。
- 因此本机当前**无法**得到原版绝对输出延迟；历史 WDM-KS 基线约135ms
  仍只作为环境记录，不写入默认补偿。
- clone 侧保留 `AudioClock::submittedSeconds/audibleSeconds/
  bufferLatencySeconds` 与面板显示，`--output-latency-ms` 默认0；
  需要精确补偿时由用户在目标设备上用外部 loopback 校准。
- `MusicTimingMode` 分支与采样调用点已在 `docs/tasks/clock-chain.md`、
  `specs/04`、`specs/17` 勾选/记录；原版绝对输出延迟仍为唯一时钟相关
  环境未决项（硬件/路由侧同钟 loopback）。

## 4. 验证

```text
srfreeplay_test.exe: freeplay flow ok
srreader --music-timing timer --fixed60 --no-audio --screenshot ...
  -> fixed60: enabled (60Hz frame pacing)
  -> music timing: timer (0x45187E timer-ms clock)
  -> saved screenshot
```

## 5. 涉及文件

```text
src/game/timeline_clock.h
src/game/timeline_clock.cpp
src/reader/main.cpp
tests/freeplay_flow_test.cpp
tools/analysis/audio_latency.py
docs/devlog/2026-12-20-04-music-timing-mode-and-play-call-sites.md
docs/devlog/INDEX.md
docs/specs/04-audio-clock-and-frame-modes.md
docs/specs/17-mechanisms.md
docs/tasks/clock-chain.md
docs/roadmap.md
```
