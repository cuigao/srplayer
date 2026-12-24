# D-2026-12-24-10 precise 高频输入时间戳与音频回调锚点

- 状态：完成（精确时钟默认启用且实测全 Perfect；`--no-precise-input-poll` 可回退）
- 关联：`specs/22-timing-model.md`、`docs/evidence/logs/2026-12-24-precise-input-poll-fix.txt`、
  `tools/analysis/srvision_timing_sim.py`
- 上游：`D-2026-12-24-09`（精确定位 SDL 时间戳/锚点抖动来源）

## 1. 根因

D-09 指出 SDL `event.key.timestamp` 实际是 60Hz 事件泵处理时刻；继续测量
又确认第二层问题：

- 音频 cursor 由音频回调按 period（48kHz 下 441 帧 = 9.19ms）推进；
- 主循环只在 60Hz 帧读取 cursor，并把**帧观察时刻**记成锚点时间；
- 因此锚点位置永远落在 441 帧边界，但时间晚了 0..9.19ms，形成锯齿误差；
- `handleKeyDown` 调 `currentRawWords()` 刷新锚点后 clamp，进一步丢掉事件
  时间戳。

所以 precise 的 std ~5.5ms 由“事件泵延迟（~4.7ms）+ 帧观察锚点锯齿”共同
组成，只改事件时间戳或只改锚点外推都不够。

## 2. 实现

1. **独立高频 Win32 输入时间戳**（`src/reader/main.cpp`）
   - Windows 且 `--clock precise`（非 fixture/screenshot/calibrate）默认
     启用 `PreciseInputPoller`；`--precise-input-poll` 仍可显式指定，
     `--no-precise-input-poll` 回退旧路径。
   - 独立 `THREAD_PRIORITY_TIME_CRITICAL` 线程每 ~1ms 轮询 30 个键的
     `GetAsyncKeyState`，检测到按下沿时记录 QPC 并推入队列；
   - 主循环在 `playing && judgeActive` 时取出事件，用 QPC 转音频 words；
     旧 SDL lane 判定在该模式下不再重复触发（其它 UI/flow 键仍走 SDL）；
   - 为减少检测延迟抖动，精确模式的主循环 `monotonicNow()` 改用 QPC
     亚毫秒时钟（仅启用该模式时；legacy/original 保持原 SDL ticks 路径）。

2. **音频回调锚点**（`src/audio/audio_clock.h/.cpp`）
   - `AudioClock` 在 dataCallback 每次更新 cursor 时，用 seqlock 发布
     `(cursorFrames, steady_clock)` 锚点；
   - 新增 `positionAnchor(audible, tickRate, words, seconds)` 和
     `monotonicSeconds()`；
   - reader 启动时校准 QPC 与 steady_clock 的固定差，将 poll 事件 QPC
     直接映射到回调锚点，不再使用主循环观察时刻；
   - `playPositionClock`（audible）与 write cursor 两种口径都支持。

## 3. 实测结果

profile 仍为固定 `srvision_clone_precise.json`（`lead_ms=-19`,
`schedule_horizon_ms=22`, `play_ofs_px=18`）：

| 版本 | 曲目/notes | Perfect | Great | offset mean/std | 备注 |
|---|---|---:|---:|---:|---|
| 旧 D-09 映射 | SR01 短前缀 65 | 65 | 0 | -0.25 / 5.63 ms | handle 延迟 7.61ms std4.67 |
| 仅高频 poll（帧锚点） | SR01 短前缀 66 | 64 | 2 | +5.37 / 3.79 ms | 早偏 +16ms Great |
| poll + 回调锚点 | SR01 短前缀 66 | 66 | 0 | +1.05 / 3.09 ms | poll 延迟 1.17/0.58ms |
| poll + 回调锚点 | SR01 全曲 235 | 235 | 0 | +1.96 / 3.32 ms | max |err| 10.02ms |
| poll + 回调锚点 | SR08 全曲 310 | 310 | 0 | +1.88 / 3.59 ms | matrix_v2 中曾失败 |

- 两首整曲合计 **545/545 Perfect**（mean ~1.90ms, std ~3.46ms,
  max |error| 10.02ms < 13.33ms Perfect 阈值）；
- poll 实测检测延迟均值 ~1.17ms、std ~0.59ms（旧 SDL 泵延迟均值 7.6ms、
  std 4.67ms）；
- 短前缀“仅 poll”阶段的 +5.37ms 平均早偏和 2 个 +16ms Great 说明：只提高
  输入时间戳频率不够，必须同时消除帧观察锚点锯齿；修复锚点后均值回到
  ~1.05ms，固定 `lead_ms=-19` 不需要重调。

## 4. 仿真更新

`srvision_timing_sim.py` 保留旧矩阵的 precise 映射参数（用于复现
matrix_v2 的 99.58%/0.424%），并新增 D-10 默认精确模型：

- `bias_precise_fixed=1.9`, `precise_fixed_sigma=0.5`；
- 200k 样本：Perfect 99.924% / Great 0.076%，444-note 整曲全 Perfect
  约 71.4%（与 545/545 实测一致）；
- audio-trigger 表同时给出旧/新映射：新映射消除了相位惩罚，但外部
  harness 的 0.15% 长尾仍使 σ_audio=0 时 444-note 全 Perfect 仅约 78%。

## 5. 验证

- `srplayer` 重新构建通过；16 个既有 C++ 测试、`sraudio_test`、
  `srvision_tracker_test` 通过；
- 仿真报告已更新：`docs/evidence/logs/2026-12-24-srvision-timing-sim.txt/.json`；
- 默认 `--judge-trace` 5 列格式未变，fixture 回放语义未变。
