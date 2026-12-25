# D-2026-12-25-06 启动相位诊断/锁定与可配置判定窗口

- 状态：启动相位锁相、phase_trace、漂移统计、可配置判定窗口已实现；
  clone_original SR01/SR10 相位测试完成；precise 默认锁相已在 10 曲全
  Perfect，SR06 单次被 39ms 宿主 stall 污染后重跑 444/444 Perfect；
  lead_sweep 工具与 SR05 pilot（-25/-35/-45）已完成
- 上游：`D-2026-12-25-05`（h30+OLS fit_x 全 Perfect 基线）

## 1. 启动相位锁定（per-run，非每曲调优）

启动参数（全部是本次运行的启动参数，不写入按曲目覆盖的 profile）：

```text
--start-phase-ms <ms>     启用锁相并指定偏移
--lock-start-phase        启用锁相，偏移0
--no-lock-start-phase     关闭锁相
--phase-trace <csv>       逐帧相位诊断
```

实现语义：

- 仅在 Play 开始的第一次音频回调之后执行一次 `heartbeat.reset()`；
- reset 目标 = 首个音频回调锚点时刻 + `start_phase_ms`，映射到 reader 当前
  monotonic 时钟域（legacy 用 SDL ticks，precise 用高精度 perf counter）；
- 不做连续 PLL、不重采样、不做运行期音画同步，保持 clone_original 后续
  retail legacy 行为；
- 之后只记录漂移，不修正。`--no-lock-start-phase` 可恢复旧自由运行心跳；
- precise 模式完成 clean 验证后默认启用锁相（偏移0）；clone_original
  保持可选（显式传 `--start-phase-ms` 才锁相），以保持 retail 默认行为。

## 2. 诊断记录

`phase_trace.csv` 逐帧记录：

```text
frame, wall_ms, present_ms, playing, audio_playing, time_ms,
audio_seconds, audio_words, anchor_words, anchor_ms, anchor_age_ms,
delta_ticks, logic_tick, frame_raw_words, window_lo_words, window_hi_words,
scan, judge_lo_words, judge_hi_words, pending, audio_offset_ms, audio_drift_ms
```

结束输出 `phase: summary`：

- 请求/实际偏移、回溯到的音频 anchor words/ms、reset 时间；
- 活跃播放期 anchor 线性漂移 ms/ppm、漂移绝对最大；
- deltaTicks 直方图（0/1/2/…）；
- original 扫描窗口宽度 mean/min/max/计数。

新增 `tools/analysis/srvision_phase_report.py` 离线汇总；活跃播放期按
`time_ms` 对 `audio_drift_ms` 做线性回归，给出 slope ppm、全程漂移、anchor
age、deltaTicks、扫描窗口分布，并可从 `clone_live_judge.csv` 计算按
`RhythmJudge::handleKeyWindow` 同一距离规则的最坏 distance / Perfect 余量。

`srvision_verify.py collect-clone` 自动写入 `phase_trace.csv`，支持
`--start-phase-ms` / `--lock-start-phase`。

## 3. SR01/SR10 相位实验（clone_original，clean 宿主）

SR01 原始旧行为（无锁相，之前 full matrix）：

- 235 notes, 234 Perfect + 1 Great(-43.59ms)；
- 目标 note 距离 = 13.628ms，Perfect 边界 13.333ms，超 0.295ms。

锁相后 SR01：

| start_phase_ms | 结果 | 全曲 max window distance | Perfect 最小余量 | 活跃漂移 |
|---:|---|---:|---:|---|
| 0 | 235/235 Perfect | 7.551ms | 5.782ms | 约 -1.47 ppm / 全程 -0.294ms |
| +10 | 235/235 Perfect | 7.914ms | 5.420ms | 约 -1.95 ppm / 全程 -0.388ms |
| -10（第一次） | 235/235 Perfect | 3.628ms | 9.705ms | 约 -1.75 ppm / 全程 -0.348ms |
| -10（重复） | 235/235 Perfect | 9.683ms | 3.651ms | 约 -1.38 ppm / 全程 -0.275ms |
| SR10 -10 | 255/255 Perfect | 9.603ms | 3.730ms | 约 -1.90 ppm / 全程 -0.348ms |

结论：

- 锁相在相位0即可把 SR01 从 1 Great 变为全 Perfect，最坏余量从约
  1ms（旧 full matrix 中其他 note）提升到 5.78ms；
- `-10ms` 在 SR01 一次达 9.7ms 余量，但重复运行因逐帧调度/音频回调抖动
  变为 9.68ms distance（3.65ms 余量），说明启动锁相不能消除宿主的
  逐帧抖动；因此保留为可调硬件相位参数，不把单次最优 -10 当作通用常数；
- 活跃播放期音频 cursor 相对 monotonic 漂移约 -1.4～-1.9ppm，整首约
  -0.28～-0.35ms；anchor age mean≈4.9ms、std≈2.9ms、max≈10.3ms；
- deltaTicks 稳定为 0/1 交替（个别 2）；original 扫描窗口主要为
  30/40ms，少量 20/50/60ms，和旧日志一致。

## 4. precise 锁相验证

- clean 宿主，`--start-phase-ms 0`：
  - SR01 235/235 Perfect，offset mean +0.35ms，max window distance
    4.637ms，最小 Perfect 余量 8.70ms；
  - SR10 255/255 Perfect，offset mean +0.33ms，max distance 5.488ms，
    最小余量 7.85ms；
- 因此 precise 默认启用启动锁相（偏移0）。
- 默认锁相下全 11 曲矩阵 `out/srv/phase_default_precise_matrix`：
  除 SR06 外 10/11 曲全 Perfect；SR06 在一次运行时出现 1 Great(-16.67ms)
  和 1 Miss：phase_trace 显示 song time 131.5s 处 present 间隔 39.3ms，
  正好覆盖该 note 的 keydown 到 keyup（33.3ms hold），导致 precise poller
  未捕获 down 沿而 auto-Miss；另一 note 偏晚16.67ms 判 Great。
  单独重跑 SR06（`out/srv/phase_precise_default_sr06_retry`）得到
  444/444 Perfect、late0，确认失败来自宿主长 stall 而非锁相或精确判定
  逻辑（锁相只重锚 heartbeat，不改变 precise judgeLane 的事件时间戳判定）。
  该事件说明剩余可靠性瓶颈是宿主 stall 跨过 hold 期，必要时需加长 hold
  或进一步降低宿主 stall，而不是调相位。
- clone_precise 默认锁相开关已打开；可用 `--no-lock-start-phase` 关闭。

## 5. 判定窗口参数可配置化

`RhythmJudge` 原写死的阈值抽出为成员，并新增：

```cpp
void setWindowConfig(perfectWords, greatWords, goodWords, scanPadWords = 0);
```

- 默认仍为 Perfect 1176、Great 4704、Good 9408 words，scan pad=0，
  retail/fixture/benchmark 行为不变；
- `scanPadWords` 只扩展 original-clock `handleKeyWindow` 的 `[lo,hi]`
  窗口，precise 单 tick `handleKey` 不受影响；
- reader CLI 新增：
  `--judge-perfect-ms`、`--judge-great-ms`、`--judge-good-ms`、
  `--judge-scan-pad-ms`，仅显式传参才覆盖默认；
- `srjudge_test` 新增配置阈值和窗口 pad 的边界测试；后续训练面板可直接
  绑定同一配置结构，测试/基准阶段继续使用默认值。

## 6. lead sweep 初步结果

新增 `tools/analysis/srvision_lead_sweep.py`：对单个固定 profile 沿
`lead_ms` 列表生成临时 profile 并调用 `srvision_matrix.py`，汇总
perfect/great/good/miss 和 offset 均值/方差到 `lead_sweep.csv`。

SR05 pilot（lead=-25/-35/-45，每点 414 notes）：

| lead_ms | clone_original | original |
|---:|---|---|
| -25 | 414/414 Perfect, off mean -16.06ms | 414/414 Perfect, off mean +4.79ms |
| -35 | 414/414 Perfect, off mean -23.33ms | 414/414 Perfect, off mean -4.82ms |
| -45 | 378P/36 Great, off mean -33.52ms | 389P/25 Great, off mean -14.80ms |

结论：在当前最佳附近 ±10ms 的早侧仍保持全 Perfect；继续向晚侧扫到
-45ms 时两者都开始劣化（clone_original 36G、original 25G），且偏移均值
都向晚侧移动约 10ms，支持两者判定窗口/容差定性相似；clone_original
劣化更快，符合其 30ms 窄扫描窗口/量化叠加的预期。要精确比较曲线宽度
还需要细步进、多曲目和 more repeats。

## 7. 验证

- `rhythm_judge_test`（新增配置测试）通过；
- 16 个既有 C++ 测试通过；
- py_compile（verify/phase_report/lead_sweep）通过；
- `fixture_verify.py --pixel` 复跑 overall OK（含此前偶发失败的
  menu_transition title_press_hold，SDL+GL 均通过）。
