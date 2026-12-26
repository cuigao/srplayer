---
status: verified
confidence: high
evidence: [D-2026-10-18-04, D-2026-12-09-12, D-2026-12-20-01, D-2026-12-24-08, D-2026-12-25-05, D-2026-12-25-06, D-2026-12-26-01]
---

# 23 核心音游机制详解

本文是面向读者的端到端说明：一个 Note 从谱面进入画面、被输入命中、得到
判定并计入分数/气槽/结算的完整机制，以及原版与 clone 的时钟差异。细节
常数、原版地址证据和验证记录仍以各专题文档为准：

- 判定/分数/气槽规则：`specs/03-rhythm-rules.md`
- 音频/时钟/帧率：`specs/04-audio-clock-and-frame-modes.md`
- 难度/输入映射：`specs/06-difficulty-and-input.md`
- 多时钟时序模型：`specs/22-timing-model.md`
- 原版时钟循环：`specs/18-clock-loops.md`、`specs/17-mechanisms.md`
- 验证与 vision 修正摘要：`specs/07-validation-and-debugging.md`、
  `specs/24-vision-verification-summary.md`
- 时序图：`docs/diagrams/timing-model.svg`

---

## 1. 单位与时间基

```text
1 word = 1/88,200 s（44.1kHz 16-bit stereo 的单个 16-bit 样本）
10 ms  = 882 words（原版音频位置 10ms 更新/量化粒度）
音符滚动：1 px = 294 words = 1/300 s，速度 300 px/s
判定线：SheetP 内部 x = 124；屏幕 x = 267 + x_sheet
x(t) = 124 + (t_note - t_now) / 294
可见范围：-30 <= x < 1013
```

- **主时钟是音频流位置**（words），不是墙钟 `timeGetTime`，也不是渲染帧计数。
- 原版 `MusicTimingMode`：默认 `WAVE`（读 DSound/流位置 `>>1` 转 words）；
  可选 `TIMER`（timer-ms 累加 `[app+0x328]` × 88.2）。clone 默认 WAVE，
  `--music-timing timer` 可做实验切换。
- 逻辑更新由 5/10ms 心跳驱动的 30Hz tick 推进（`deltaTicks` 0/1 交替）；
  画面渲染通常 60Hz（FULL），**逻辑 tick 与渲染帧率解耦**。
- 原版扫描看到的 `now` 是 10ms 量化 cached 值
  `floor(raw/882)*882 + 2`；`now - nowLo` 可观测 0/10/20/30/40ms，
  这是 hook 锚点差，不是物理判定窗口宽度。

---

## 2. 谱面、音符与显示

- 标准歌曲包：`song.json` + `chart/hard.csv`（`tick,time,sample,key,lane,auto`）；
  `normal/easy` 缺省时按原版规则从 hard 派生。
- `tick` 规范为 88,200 ticks/s；`time` 必须与 tick 一致（±1 tick）。
- lane 0..29 对应物理键位（US QWERTY 物理位置）；Hard 接受全部 30 lane。
- 难度过滤与折叠在判定入口前完成：
  - Normal/Easy 拒绝物理 lane 8/9；
  - Easy 另只接受折叠后的 2..5，其余 Easy lane 成为 Auto Note；
  - 被过滤的按键不进入判定、不扣气槽（见 `specs/06`）。
- 可见音符/判定/反馈（谱号、HitLamp、气槽、分数）由不同层刷新：
  音符位置只由 SongTime 决定；谱号衰减与 HitLamp 走 30Hz tick；
  气槽/分数 HUD 为原版贴图状态机；BGA/歌词/口型按歌曲时间或 30Hz 场景 tick。
- 音符尺寸、层序、歌词条等视觉细节见 `specs/05`、`specs/20`。

---

## 3. 输入路径与扫描

### 3.1 原版

```text
物理按键 → DirectInput 事件缓冲（时间戳存而不用）
  → 30Hz 逻辑 tick（deltaTicks>0）扫描
  → 当前 raw words 的 10ms 量化 cached now / 窗口 [nowLo, now]
  → 0x451870 扫描窗口内 Note → 每个 keydown 调 0x452000(lane)
```

- 输入到判定实测中位约 15ms（等待下一次 30Hz 更新消费）；
- 一次扫描内每个 lane 只消费第一次 keydown（`laneConsumed`）；
  不同 lane 独立；同 tick 多键按到达顺序处理；
- 空按/没有匹配候选 Note 的 keydown 仍进入 Miss 路径（气槽 -1、连击清零、
  分数不变），不会“无事发生”。

### 3.2 clone legacy（`--clock original`）

- 真实 SDL 输入进入 `pendingLanes`；在 `deltaTicks==0` 的扫描帧**保留**，
  到下一次 `deltaTicks>0` 帧才消费，按累计窗口 `[loWords, hiWords]` 判定。
  该行为对齐 retail 扫描语义；fixture 回放保持原语义（D-2026-12-24-05）。
- `loWords` = 上次提交 tick，`hiWords` = 当前 raw words；窗口实测宽度以
  30ms（59%）/ 40ms（41%）为主，均值 34.12ms（std 4.93ms），少量
  20/50/60ms。
- 距离定义：`note < lo → lo - note + 1`；`note > hi → note - hi`；
  区间内为 0。原版与 clone legacy 共用同一物理窗口/阈值模型，差异主要是
  hook cached-now 观测约 6.1ms 偏移和约 0.2ms bias（D-2026-12-24-08）。
- raw offset `note.tick - hiWords` 是相对窗口右边界的原始差值，**不是**
  等级距离；完美可以容纳很晚的输入，早侧仍受 13.333ms 限制。

### 3.3 clone precise（`--clock precise`）

- 独立 1kHz Win32 `GetAsyncKeyState` 线程用 QPC 记录按下沿（检测延迟
  约 1.17±0.59ms），取代旧 SDL 事件时间戳（旧路径 handle delay
  1.5–16.3ms/std 4.7ms，真正按下与事件泵处理混淆）；
- `AudioClock` 在音频回调发布 `(cursorFrames, steady_clock)` 锚点，
  `wordsAt(eventQpc)` 线性换算；消除 441 帧/9.19ms 回调边界锯齿；
- 判定为单点窗口 `lo=hi=wordsAt(event)`，距离
  `|note.tick - wordsAt|`，**没有窗口容差**；
- `--no-precise-input-poll` 可回退旧输入映射；`--audio-clock write|play`、
  `--output-latency-ms` 为硬件/设备补偿选项，默认 `0`。

### 3.4 启动相位锁相

- `--start-phase-ms <ms>` / `--lock-start-phase` / `--no-lock-start-phase`：
  仅在 Play 首个音频回调锚点后**一次性**重锚定 30Hz heartbeat 网格
  （偏移 `start_phase_ms`，映射到 reader monotonic 时钟域）；不做持续
  PLL/重采样；运行期只记录 `phase_trace.csv` 漂移。
- precise 默认锁相 0；clone_original 默认自由运行（retail），全册验证使用
  显式固定 `--start-phase-ms -10`；phase0 在 clone_original 的 SR02 会
  产生同 tick 2 个确定性 Great（dist 13.444ms，超阈 0.11ms）。
- 活跃播放期实测音频 cursor 相对 monotonic 漂移约 -1.4～-1.95ppm
  （整首 -0.28～-0.39ms），anchor age 约 4.9±2.9ms；启动锁相只消除可重复
  的启动相位差，不能吸收宿主逐帧调度抖动。
- 注意区分：`--start-phase-ms`（逻辑扫描相位）、`--input-offset-ms`
  （输入/谱面偏移补偿，保存于用户配置）、`--output-latency-ms`（音频输出
  延迟补偿）三者不是同一概念。

---

## 4. 关键判定准则

### 4.1 距离与等级

```text
distance(note, lo, hi) = 0              (lo <= note <= hi)
                       = note - hi      (note > hi，偏早)
                       = lo - note      (note < lo，偏晚)
（实际实现左侧偏晚使用 lo - note + 1 的离散边界约定，详见 rhythm_judge_test）

Perfect: distance <= 1176 words   (±13.333 ms)
Great:   distance <= 4704 words   (±53.333 ms)
Good:    distance <= 9408 words   (±106.667 ms)
Miss:    distance >  9408 words   （自动 Miss / 无候选 keydown）
```

- 默认阈值为 retail 常量；`RhythmJudge::setWindowConfig` 与 CLI
  `--judge-perfect-ms` / `--judge-great-ms` / `--judge-good-ms` /
  `--judge-scan-pad-ms` 可覆盖；`scanPadWords` 仅扩展 original/legacy 的
  `[lo,hi]`，precise 单 tick 不受影响。默认值不改 retail/fixture 行为。
- 边界：`distance <= threshold` 命中对应等级（相等归入该档）；
  实现与测试覆盖 `<=` 边界。

### 4.2 空按、错 lane、已判、未入窗

在当前扫描（或 precise 单点）下：

- 存在候选 Note 且距离在 Good 范围内：命中最近距离 Note，按上表给等级；
  同 lane 同扫描只消费第一次 keydown；不同 lane 独立；
- 无候选 Note（空按、早于窗口/尚未入窗、已过 Good 窗口、Note 已被判、
  Note 是 Auto）：仍进入 Miss 结果路径：
  - `gauge = max(0, gauge - 1)`，`perfect_streak = 0`，score 不变；
  - 不消费任何 Note、不写 Note timer、不播放样本；
  - 判定 trace 记录 `grade=0 / noteIdx=-1`；
  - 下次扫描 pending 重置，仍可再按（也会再次扣槽）。
- 错 lane / 难度过滤拒绝的输入：不命中该 Note、也不扣槽（过滤在入口返回）。
- 超过 Good 窗口的未判 Note：由 30Hz 自动 Miss 扫描处理（`deltaTicks>0`
  且 `committedTick - note.tick >= 9408 + grace`），气槽 -1、连击清零；
  Auto Note 仍按 `autoTick` 在任意帧触发，不受此规则影响。

### 4.3 分数 / 连击 / 气槽

```text
Perfect:
  n = min(perfect_streak + 1, 10)
  perfect_streak = n
  score += 20*n + 15
  if gauge == 59: score += 96
Great:
  score += 8
  perfect_streak = 0
  gauge 不变
Good / Miss:
  score += 0
  perfect_streak = 0
  gauge = max(0, gauge - 1)

初始 score=0，gauge=20，上限 gauge=59；score 上限 999,999,999；
单 Note 最高 311（n=10 时 215 + 满槽 96）。
```

- **Good 与 Miss 在分数/连击/气槽上同档**（都不加分、清零连击、扣 1 格），
  区别只在是否消费命中 Note/是否播放命中样本；
- 各曲目在 Hard/Normal/Easy 的理论最高分（全 Perfect + 满槽奖励顺序 +
  Easy Auto 影响）见 `specs/25-theoretical-max-score.md`，计算脚本为
  `tools/analysis/srplayer_max_score.py`；
- 气槽归零不会立即失败，可以继续打；气槽归 0 后仍可继续命中 Perfect 回升；
- 曲末只有 `gauge >= 40` 才 CLEAR（结果码 0）；`<40` 进 CONTINUE 倒计时/
  GAME OVER（结果码 1）；期间 Esc 长按 1s 或 Demo 任意键 abort（结果码 2）；
  结果画面规则见 `specs/21`。

### 4.4 Auto

- `auto` 标志（或 Easy 自动区）Note 到点自动判定：播放样本、气槽 +1；
- Auto **不加分、不增加 Perfect 连击、不触发谱号反馈**；不占用手动 lane
  的 pending 消费；
- Auto 与空按 Miss 路径互不影响。

---

## 5. 典型反直觉点与 FAQ

| 问题 | 结论 |
|---|---|
| 只调 `lead_ms` 能降低抖动峰峰值吗？ | 不能；lead 只平移分布均值。precise/legacy 的 std 由视觉/调度/时钟相位决定；SR05 lead sweep 中每 5ms 晚移均值约 5ms，std 保持 ~10ms |
| original 的 raw mean 比 clone 小，说明原版触发更准吗？ | 不是。`original.log` 的 delta 用 cached-now，clone 用 `note - hi_words`，参考系不同，raw mean 不可直接跨 target 相减 |
| 原版和 clone legacy 谁窗口更宽？ | 物理模型相同：同一 30/40ms `[lo,hi]`、同一 13.333ms Perfect 阈值；原版可观测差异主要是 cached-now 约 6.1ms 偏移与约 0.2ms bias |
| precise 为什么更“脆”？ | precise 是单点窗口 `lo=hi=wordsAt`，没有 30/40ms 窗口吸收偏晚抖动，核心误差直接暴露在 ±13.333ms 边缘；最终 h30+OLS `fit_x`+lead -22 将 clean 全册 std 降到约 1.635ms、最小余量 6.553ms（2026-12-26 回归） |
| `--input-offset-ms` / `--output-latency-ms` / `--start-phase-ms` 一样吗？ | 不一样：输入偏移补偿、音频输出延迟补偿、30Hz heartbeat 启动相位锁定，三者独立 |
| 空按扣分吗？ | 在当前实现中，无候选 keydown 进入 Miss 路径，气槽 -1、连击清零、分数不变（不是静默忽略） |
| 气槽 0 会立刻失败吗？ | 不会；只有曲末 `gauge >= 40` 才通过，期间可以继续打 |
| 30Hz tick 相位会怎样影响 legacy？ | real SDL 输入落在 `deltaTicks==0` 帧会保留到下一次 `deltaTicks>0` 才消费；最坏可多等一个 30Hz 周期。旧 profile lead -35.7 下全册最小余量仅 0.793ms；2026-12-26 回归把 lead 提前 5ms 到 -30.7 后 SR02 余量 8.22ms，但全册最小变为 SR06 的 0.431ms，且仍固定启动相位 -10 |

---

## 6. 最终实现与验证效果（摘要）

- 三套固定 profile 跨全部 11 曲 clean 矩阵（2026-12-26 回归复测，binary a8cfd27）：
  - `clone_original`（fixed `--start-phase-ms -10`, lead -30.7）：3147/3147 Perfect，
    0G/Good/Miss，late2（SR06/SR07 各1，仍 Perfect），8 次 >25ms 非致命 gap，
    最小 Perfect 余量 0.431ms（SR06；旧 lead -35.7 基线 0.793ms，SR02 回归
    曾出现 1G 13.435ms，retune 后 SR02 余量 8.22ms）；
  - `clone_precise`（默认锁相 0, lead -22）：3147/3147 Perfect，0G/Good/Miss，
    late0，6 次 >25ms 非致命 gap，offset mean+0.533/std1.635ms，最小余量 6.553ms；
  - `original`（profile lead -35.2）：3147/3147 Perfect，0G/Good/Miss，
    late1，40 次 >25ms 非致命 gap；
  - 合计 **9441/9441 Perfect**（同版本运行时，2026-12-26）。
- stall 审计口径：只有导致 non-Perfect 且有 gap/hold/trigger/phase 证据的
  run 才算 `host_stall` 并重试；全 Perfect 的非致命 host gap 接受；
  真实 non-Perfect 不静默重试。完整过程见
  `specs/24-vision-verification-summary.md`。
- release 新源（Steam）SR10 hard 254 notes 的 clone 复测：
  clone_original 254/254 Perfect（min margin 3.68ms），clone_precise
  254/254 Perfect（min margin 8.14ms），audit clean；原版目标未测。
- 剩余风险：宿主长 stall 跨过 33.3ms hold、视觉 tracker 掉帧/像素跳变、
  clone_original 全册最小余量 0.431ms（SR06；SR02 已通过 lead retune 改善
  到 8.22ms）、启动相位/lead 随硬件或调度变化（不是跨机器通用常数）、
  绝对输出/显示器延迟未纳入 vision 1:1 闭环。
