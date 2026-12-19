# D-2026-12-20-03 真实运行时时钟链：输入延迟、窗口量子、30/60/144 分布与调试指标

- 状态：完成（输入→判定、音频窗口/tick、30/60/144 原版/clone offset 分布、
  实时调试面板与 FIXED60 复核）
- 关联：`specs/04-audio-clock-and-frame-modes.md`、`docs/tasks/clock-chain.md`、
  `src/audio/audio_clock.h`、`src/reader/main.cpp`、
  `tools/analysis/clock_chain_report.py`
- 结论标记：`[实测]` 来自既有原版 hook 日志与本轮工具/克隆回放

## 1. 实测口径说明

原版 `judge.hit` 的 `now/nowLo/delta/dist` 字段在 `0x452000` 入口断点读取，
此时 `[music+0x1B30]` 还是上一次更新缓存的旧值，**不是扫描器实际使用的
当前 hi**（`0x451870` 扫描使用当时读出的当前流位置）。因此：

- 输入事件→判定延迟用 `dinput.event.stamp` 与 `judge.hit.tms` 直接比较；
- 分级 offset 必须用命中 frame 的 fixture 行音频重建扫描 hi：
  `offset = noteTime - fixture.frames[index].audio`；
- `judge.hit.delta` 仅作为旧缓存参考，不能拿来与 clone offset 直接比。

`tools/analysis/clock_chain_report.py` 实现以上口径：
- `live <log...>`：输入延迟直方图、`clock.sample` 窗口/量子、Present gap、
  flow state3 delta；
- `fixture <fixture-dir> <hook-log>`：运行 `srreader --judge-trace`，逐 hit
  对照重建后的原版 offset 与 clone `offset_words`。

## 2. 输入事件 → 判定处理延迟

```text
clock_pos1.log (23 judge.hit / 24 key-down):
  0ms×4, 15ms×8, 16ms×7, 32ms×4
  min=0 median=15 p95=32 max=32 mean=15.65 ms
dinput_trace2.log (75 judge.hit / 75 key-down):
  0ms×22, 15ms×23, 16ms×24, 31ms×6
  min=0 median=15 p95=31 max=31 mean=12.20 ms
```

解释：DInput 缓冲事件在下一次 30Hz 更新（delta>0 或表变化）被消费；事件
刚好在轮询前到达时为0ms，跨一个渲染帧典型15/16ms，遇到 hitch 最多两个更新
周期（31/32ms）。事件时间戳不参与命中分级；命中/空按 `0x452000` 都发生
在这次更新里。当前 clone 的 `--input-offset-ms` 是独立输入补偿，默认0。

## 3. `clock.sample` 与 tick 节奏

`clock_pos1.log` 中 1404 个活跃 `clock.sample`（`streamPos >= 0`）：

```text
now % 882 = 2                         全部 1404
now - streamPos/2:
  0      ×1276
  -882   ×82
  -3528  ×43
  -1764  ×2
  -2646  ×1
now - lo:
  0      ×681
  882    ×233
  1764   ×490
Present gap (clock.sample.tms):
  min=0 p5=15 median=16 p95=31 max=32 ms
flow.trace state3 delta:
  0×975, 1×977, 2×1
```

结论：

- `now` 仍是 `882k+2` 的 10ms 量子，绝对相位固定；
- `clock.sample` 在 Present 同时读取缓存 `now` 与当前 stream hook 时，可出现
  最多几个量子（40ms）的滞后，属于缓存窗口刷新与 Present 相位差；
- 正常窗口 `[lo,now]` 为 0/1/2 个量子；30Hz 更新节奏是 `delta=0/1` 交替
  与偶发 hitch；
- `now` 来源、10ms 量子、30Hz 逻辑更新、输入 30Hz 排空、输出延迟不进入
  判定 clock 的链条均已闭合。

## 4. 30 / 60 / 144Hz 原版 vs clone offset 分布

fixture 均用 SR01 Hard、`--input-offset-ms 0`：

```text
fps30  out/fixture_fps30      flow_fixture_fps30_present.log
  n=64  offset_diffs=0  grade_mismatch=0  unmatched=0
  original offset (note-now, ms):
    min -51.53, p5 -47.40, median -25.99, p95 -10.18, max -0.29, mean -27.91
fps60  out/fixture_fps60      flow_fixture_fps60_present2.log
  n=58  offset_diffs=0  grade_mismatch=0  unmatched=0
    min -38.92, p5 -38.85, median -13.12, p95 -10.18, max -0.29, mean -19.52
fps144 out/fixture_fps144_30  flow_fixture_fps144_30_nopresent.log
  n=14  offset_diffs=0  grade_mismatch=0  unmatched=0
    min -25.91, p5 -25.88, median -18.00, p95 -10.17, max -10.16, mean -18.01
```

每档原版与 clone 的每个 key hit 的 `offset_words` 逐项 0 差，grade 全同。
由于 fixture 输入事件的采样相位随 fps 档位不同，offset 分布的位移是预期
的输入量化，不是判定规则差异；**可接受容差固定为：同一窗口规则下
offset_words 差为 0、grade 一致，窗口模型允许 ±2 words 且不跨 10ms 量子**。

## 5. 实时调试指标与 FIXED60 / 回放复核

- `AudioClock` 新增明确命名：`submittedSeconds/Ticks`（交给设备的游标）、
  `audibleSeconds/Ticks`（减去设备缓冲估计）、`bufferLatencySeconds`；
  旧 `position*/playPosition*` 保留兼容。
- `srreader` Reader 面板新增：
  - `Clock: submitted=... audible=...`、`Buffer latency: ... ms`；
  - `Frame dt: ... ms`、`Tick jitter: ... ms`（30Hz per-tick EWMA）；
  - `Last key event age`（SDL event timestamp 到处理时）；
  - `Input offset` / `Output latency opt`；
  - `Last judgment` 墙钟与音频时间差（`now-lastJudgment`）；
  - `FIXED60` 模式标签。
- `--fixed60` 继续设置 60Hz 帧节拍（`frameCapHz=60`），不改变音频主时钟与
  30Hz 判定/谱号/灯 tick；恢复启动行
  `fixed60: enabled (60Hz frame pacing)`，并在面板标注训练模式。
- `srreader --audio-clock write|play` 两种实时模式沿用：write=提交游标，
  play=设备缓冲后的 audible 估算；输出延迟选项默认0，仅 Precise 模式从
  事件 words 扣除，Original 模式保持原版 `[lo,now]` 判定窗口。
- `srreplay` 仍走同一 `TimelineClock` + `RhythmJudge::updateWithClock`；
  全量 24 个 reader/replay 用例与 40 个路径矩阵用例保持逐行一致。
- 硬件绝对输出延迟仍为环境相关；本机 WDM-KS loopback 约135ms仅作环境
  基线，不写入默认补偿。原版 `MusicTimingMode` WAVE/TIMER 分支、live
  显示器刷新率与 AVG 粒子归属仍未覆盖，已在 `specs/04` 和 tasks 明确列出。

## 6. 验证命令与结果

```text
python tools/analysis/clock_chain_report.py live out/game-run/clock_pos1.log \
  out/game-run/dinput_trace2.log
python tools/analysis/clock_chain_report.py fixture out/fixture_fps30 \
  out/game-run/flow_fixture_fps30_present.log
python tools/analysis/clock_chain_report.py fixture out/fixture_fps60 \
  out/game-run/flow_fixture_fps60_present2.log
python tools/analysis/clock_chain_report.py fixture out/fixture_fps144_30 \
  out/game-run/flow_fixture_fps144_30_nopresent.log
```

以上三次 fixture 报告均 `offset_diffs=0 / grade_mismatch=0 / unmatched=0`。

## 7. 涉及文件

```text
src/audio/audio_clock.h
src/reader/main.cpp
tools/analysis/clock_chain_report.py
docs/devlog/2026-12-20-03-clock-chain-latency-and-offsets.md
docs/devlog/INDEX.md
docs/specs/04-audio-clock-and-frame-modes.md
docs/tasks/clock-chain.md
docs/roadmap.md
```
