# 22 多时钟时序模型与抖动分析

- 状态：核心模型与仿真完成；**2026-12-26 更新**了当前最终 profile、
  startup phase lock、configurable judge windows、全册 clean 实测与
  lead sweep；§4.1–4.5 保留为 matrix_v2/D-2026-12-24 历史模型对拍，最终
  结果见 §1.2、§2.5、§4.6
- 关联：`tools/analysis/srvision_timing_sim.py`、
  `tools/analysis/srvision_error_budget.py`、
  `tools/analysis/srvision_phase_report.py`、
  `docs/specs/24-vision-verification-summary.md`、
  `docs/diagrams/timing-model.svg`、`tools/vision/README.md`
- 历史实测数据：`out/srv/matrix_v2`（11 曲 × 3 profile，D-2026-12-24）
  与 `out/srv/timing_clone_*_probe`（窗口宽度采样）；
  最终 clean 数据：`out/srv/clean_matrix_cloneorig_m10`、
  `out/srv/clean_matrix_precise_lock0`、`out/srv/clean_matrix_original`
  与 `docs/evidence/logs/2026-12-26-clean-full-suite.txt`

## 1. 单位、时钟与符号

| 符号 | 含义 | 说明 |
|---|---|---|
| `t` | QPC/真实单调时间 | 日志单位为 ms |
| `A(t)` | 音频流位置 | words；88200 words/s，882 words=10 ms |
| `V_k` | 第 k 个显示/渲染帧时间 | 约 16.67 ms 周期（60Hz） |
| `t_cap` | DXGI `AcquireNextFrame` 返回后的 QPC | vision `frame.qpc` |
| `d_cap` | 抓屏延迟 | 画面呈现 → 被抓到 |
| `d_inf` | 预处理+CUDA 推理+解码 | 实测平均 7.11 ms，p95 7.29 ms |
| `e` | 视觉按键时间误差 | **正=偏早**（`note - press`），单位 ms |
| `T_p` | 视觉触发目标时刻 | 由触发线/预测过线/lead/horizon 决定 |
| `d_inj` | worker→Interception→系统输入延迟 | 实测 worker 实际发送与 due 差 <0.01 ms |
| `lo,hi` | 判定时使用的音频 words 窗口 | 见各程序模型 |
| `T_pf` | Perfect 半径 | 1176 words = 13.333 ms |
| `T_gr` | Great 半径 | 4704 words = 53.333 ms |
| `T_gd` | Good 半径 | 9408 words = 106.667 ms |

Grading 是 note 到判定区间的距离：

```text
distance(note, lo, hi) = 0                    (lo <= note <= hi)
                         note - hi            (note > hi, 偏早)
                         lo - note            (note < lo, 偏晚)
Perfect: distance <= 1176 words
Great:   distance <= 4704 words
Good:    distance <= 9408 words
```

**窗口容差**：`lo<hi` 时区间内距离为 0；只有落在区间外才累计距离。
`clone precise` 取 `lo=hi=按键对应 words`，退化为单点判定
`|note - keyWords|`。

### 1.2 当前最终口径与 clean 全册结果（2026-12-26）

> 本节是当前单一事实源；下文 §2.1–2.4、§4.1–4.5 中的旧数字仅用于说明
> 模型演进与历史对照。验证方法/证据索引见
> `specs/24-vision-verification-summary.md`。

**最终固定参数（跨所有曲目不按曲调参）**

| target / profile | 时钟与输入路径 | 固定 profile / 启动参数 | 全册结果（2026-12-26 回归复测，clone_original lead -30.7） |
|---|---|---|---|
| `original`（`srvision_original.json`） | 原版 `SR.exe` 10ms cached-now + 30Hz 扫描 `[lo,hi]` | `lead=-35.2`, `horizon=30`, OLS `fit_x`, `use_present_qpc=true` | **3147/3147 Perfect**，0G/0M，late1，40 次 >25ms gap（SR05/07/09 为 clean_with_nonfatal_host_gap）；offset mean/std -4.79/10.40ms，range -37.32..+24.98ms |
| `clone_original`（`srvision_clone_original.json`） | clone `--clock original`（legacy）：real SDL 输入、`delta==0` 保留 pending，下次 `delta>0` 按 `[lo,hi]` 判定 | `lead=-30.7`（2026-12-26 由 -35.7 微调）, `horizon=30`, OLS `fit_x`；固定 `--start-phase-ms -10` | **3147/3147 Perfect**，0G/0M，late2（SR06/SR07 各1，仍 Perfect），8 次 >25ms 非致命 gap（SR04/06/08 为 clean_with_nonfatal_host_gap）；offset mean/std -20.922/11.44ms，range -70.75..+2.04ms；最坏窗口距离 12.902ms（SR06），最小余量 **0.431ms** |
| `clone_precise`（`srvision_clone_precise.json`） | clone `--clock precise`：1kHz Win32 QPC poll + `AudioClock` 回调锚点 `wordsAt(event)`，单点窗口 | `lead=-22`, `horizon=30`, OLS `fit_x`；默认启动锁相 0 | **3147/3147 Perfect**，0G/0M，late0，6 次 >25ms gap（SR01/04/09 为 clean_with_nonfatal_host_gap）；offset mean/std +0.533/1.635ms，range -6.27..+6.78ms；最坏窗口距离 6.78ms（SR01），最小余量 **6.553ms** |

三 profile 合计 **9441/9441 Perfect**。上表为 2026-12-26 视频后回归复测
（binary a8cfd27；`clone_original` lead -30.7；`clone_precise` 第一轮
`out/srv/regression_showcase`，`clone_original` / `original` 第二轮
`out/srv/regression_showcase2`）。此前 b99188b / lead -35.7 的 clean 基线
（min margin 0.793 / 5.68ms）保留在 `docs/evidence/logs/2026-12-26-clean-full-suite.txt`。

回归过程：旧 lead -35.7 下 `clone_original` SR02 出现 1 个 late 侧 Great
（tick 14369244 lane 15，窗口 30ms，窗口距离 13.435ms，超出阈值
0.102ms；audit `real_nonperfect`，无 host overlap 证据，run 保留在
`out/srv/regression_showcase/`）。旧全册 3147 notes 的 early raw max 为
-2.51ms、偏晚侧余量最小 0.793ms，因此把按键整体提前；候选 lead -30.7
（提前 5ms）在 SR02 得到 247/247 Perfect、余量 8.22ms，lead -28.7
（提前 7ms）余量 10.05ms 但触发 late=1。最终固定 lead -30.7；SR04 先行
复测中一次 host_stall 后重跑 clean（margin 4.55ms），全册复测 11/11
3147/3147 Perfect。全部结果见
`docs/evidence/logs/2026-12-26-regression-lead-retune.txt`。
数据口径为**性能口径 stall 审计**：全 Perfect run 即使含非致命 host gap 也
接受（`clean_with_nonfatal_host_gap`）；仅当 non-Perfect 且存在
gap/key-hold/trigger/phase 异常证据时才判 `host_stall` 并重试；无证据的
non-Perfect 判 `real_nonperfect`；外部中断判 `incomplete`。

**启动相位锁相**

- 仅在 Play 首次音频回调锚点后执行**一次** `heartbeat.reset()` 到
  `anchor_time + start_phase_ms`（映射到 reader monotonic 时钟域）；不做
  持续 PLL/重采样；运行期只记录漂移。
- precise 默认锁相 0；clone_original 默认保持 retail 自由运行，全册验证
  采用显式固定 `--start-phase-ms -10`（启动参数，不是按曲调优）。
- 实测 phase0 下 clone_original 的 SR01 为 235P，但 SR02 出现 2 个同一
  tick lane16/18 的确定性 Great（窗口距离 13.444ms，超阈值 0.11ms）；
  phase -10 下 SR01/SR02/SR10 全 Perfect（SR02 247P，maxdist 8.617ms，
  余量 4.717ms），因此全册固定 -10。
- 活跃播放期音频 cursor 相对 monotonic 漂移约 -1.4～-1.95ppm（整首约
  -0.28～-0.39ms）；anchor age mean≈4.9ms/std≈2.9ms/max≈10.3ms；
  deltaTicks 以 0/1 交替为主；扫描窗口以 30/40ms 为主（少量 20/50/60ms）。
  启动锁相只消除可重复的启动相位差，逐帧调度/宿主机抖动仍使单轮余量变化，
  不能把某次最优 offset 当成跨机器通用常数。

**判定窗口可配置**

`RhythmJudge::setWindowConfig(perfectWords, greatWords, goodWords,
scanPadWords)` 与 reader CLI `--judge-perfect-ms` / `--judge-great-ms` /
`--judge-good-ms` / `--judge-scan-pad-ms`；默认仍为 1176/4704/9408 words、
pad 0，fixture/retail 行为不变。`scanPadWords` 只扩展 original/legacy 的
`handleKeyWindow`，precise 单 tick 不受影响（D-2026-12-25-06）。

**与 latency 参数的区别**：`--start-phase-ms` 只决定 30Hz heartbeat/扫描
网格的启动相位；`--input-offset-ms` 是输入/谱面偏移补偿，
`--output-latency-ms` 是音频输出延迟补偿（主要 precise），三者不可互相替代。

**误差分解（clean precise）**

`-offset_ms = plan_err_ms + key_err_ms + poll_lat_ms`（恒等残差 <0.006ms）。
最终 h30+OLS `fit_x`+lead -22 后（SR01/SR10）：
`plan_err std 1.59/1.36ms`、`key_err std 0.052/0.078ms`、
`poll_lat std 0.524/0.502ms`、总 `std 1.68/1.48ms`；相对 h22/raw-x 的
`plan_err 2.95ms`、`key_err 3.35ms`（late clamp 111/235）显著收敛。
`srvision_error_budget.py` 可离线复算。

---

## 2. 四个程序/模式的多时钟事件时序图

### 2.1 原版 `SR.exe`（窗口化 1:1）

```text
真实时间 t ──────────────────────────────────────────────────────────────►
音频流 A(t)  [DirectSound 播放位置] ──► raw words
                                  │
                                  ├─ 30Hz 逻辑扫描：now = floor(raw/882)*882+2 (10ms 桶)
                                  │                 nowLo = 上一次提交 tick
                                  │                 判定窗口 [nowLo, now]
                                  └─ 渲染帧 V_k（约 16.7ms）：note x = f(视觉时间)
                                          │ D3D9 Present + DWM 合成
                                          ▼
vision：显示帧 V_k ──► t_cap = V_k + d_cap ──► 推理 d_inf ──► x_k(整像素)
        ──► 触发策略（legacy 双分支 / scheduled 预测）──► worker 注入 due
        ──► Interception ──► DirectInput 轮询/下一 update 采样
        ──► 原版 0x452000(lane)：note 对 [lo,hi] 的距离 → grade
```

- 原版每帧扫描按逻辑更新（hook `judge.hit` 记录 `now/nowLo/noteTime/
  delta/dist`）；`now` 为 10 ms 量化缓存值，`delta = noteTime - now`
  不是等级距离。
- 实测 `now-nowLo`（cached 10ms 量化值之差）：均值 17.54ms，分布
  `0/10/20/30/40 ms`，标准差 6.76ms。它是 hook 观测锚点，不是实际判定
  窗口 `[lo, 当前 raw hi]` 的宽度。
- 实测 Perfect 的 `dist` 最大约 25ms，是相对 cached `now` 计算的偏差；
  hook `delta/dist` 都带 cached-now 滞后。统一物理模型对原版和 clone
  legacy 使用同一 `[lo,hi]` 窗口和 1176 words 阈值，再把“实际 raw 误差 +
  cached-now 滞后（约 6.1ms）”换算为 hook `delta` 与实测对拍。

### 2.2 clone `--clock original`（legacy）

```text
音频流 A(t) ──► 渲染帧 V_k（60Hz） ──► 逻辑 tick deltaTicks（30Hz 交替 0/1）
                                      │
SDL keydown（Interception 注入）      │ 在任何帧进入 pendingLanes（real SDL：
      │                               │ delta==0 帧保留，下一 delta>0 帧消费）
      └──────────► t_press ──► wait ──┘
                                      ▼
                       at delta>0 scan:
                       loWords = 上次提交 tick（clockWindow.loWords）
                       hiWords = 当前 raw frame words
                       judge.handleKeyWindow(lane, lo, hi)
                       raw offset = note.tick - hiWords
                       distance = dist(note.tick, [lo, hi]) → grade
```

- 判定区间 `[lo,hi]` 是两次更新之间累计的音频范围；实测短采样
  （SR01，58 notes）窗口宽度只有 30 ms（59%）和 40 ms（41%），均值
  34.12 ms，std 4.93 ms；`matrix_v2` 中 raw offset 范围
  `-74.01..+12.61 ms`，均值 -10.76 ms，std 11.04 ms。
- raw offset 是相对 hi 的原始差值，**不是等级距离**；Perfect 可以
  吸收很强的偏晚样本，Great 只在早期超出 `+13.33 ms` 或晚期超出
  `窗口宽度 + 13.33 ms` 时发生（或遇到极窄窗口/时钟异常）。

### 2.3 clone `--clock precise`

```text
音频流 A(t) ──► 最近锚点 (t_a, W_a) ──┐
                                       ├─ wordsAt = W_a + (t_event - t_a)*88200
SDL keydown 事件 timestamp t_event ────┘
      │
      ▼
pendingLanes 记录 words；在判定时：
judge.handleKey(lane, words)  ==  handleKeyWindow(lane, words, words)
distance = |note.tick - words|
raw offset = note.tick - words  （正=偏早，负=偏晚；原始误差）
```

- 窗口宽度恒为 0，Perfect 严格是 `|error| <= 13.333 ms`。
- 误差源除了共享视觉触发误差，还直接包含 SDL 事件时间戳映射与音频锚点
  `wordsAt` 的抖动；窗口无法吸收。`matrix_v2` 中 mean 0.87 ms、std
  5.54 ms、范围 -34.60..+19.98 ms，13 个 Great 全部是 |error|>13.33 ms。
- 映射链路实测（D-2026-12-24-09，65 notes 短前缀）：
  - `event.key.timestamp` 与 handle 时刻只差 0–1 ms（mean 0, std 0.27）：
    在 Windows/SDL 上它基本是**事件泵处理时刻**，不是硬件注入时刻；
  - `handleKeyDown` 调用 `currentRawWords()` 会把 anchor 刷新到 handle 时刻，
    event timestamp ≤ anchor 使 `wordsAt` clamp 到 anchorWords；precise 实际
    使用 handle 时刻的音频位置；
  - `handle_qpc - srvision 注入 qpc`：mean 7.61 ms、std 4.67 ms、范围
    1.48–16.32 ms（60Hz 主循环泵延迟），这正是 precise std≈5.5 ms 的主要
    来源之一；
  - 尝试用旧锚点外推/插值事件 timestamp 的实验实现未能降低抖动（handle delay
    仍 std 4.59 ms、offset std 5.45 ms），已回退；修复需高频输入时间戳
    来源（Raw Input/独立线程 QPC）。
- **D-2026-12-24-10 修复后（当前默认）**：独立 1kHz Win32
  `GetAsyncKeyState` 线程以 QPC 记录按下沿（实测检测延迟 mean ~1.17ms、
  std ~0.59ms），`AudioClock` 在音频回调更新 cursor 时发布
  `(cursorFrames, steady_clock)` 锚点（消除 441 帧/9.19ms 回调边界被
  60Hz 帧观察时刻标记的锯齿）；`--no-precise-input-poll` 可回退旧路径。
  - SR01 全曲 235/235 Perfect：offset mean +1.96ms、std 3.32ms、
    max |error| 10.02ms；
  - SR08 全曲 310/310 Perfect（matrix_v2 中曾失败）：mean +1.88ms、
    std 3.59ms、max 9.60ms；
  - 两首合计 545/545 Perfect，mean ~1.90ms、std ~3.46ms；固定
    `lead_ms=-19` 无需重调（回调锚点带来的均值移动恰与旧 profile 对齐）。
  - 仅提高 poll 频率而不修锚点时仍有 +5.37ms 早偏、2 个 +16ms Great，
    offset std 3.79ms；说明事件时间戳与锚点时间两者都需要修。

### 2.4 视觉演奏器（srvision）自身

```text
V_k = k*T_v + φ_v (T_v=16.67ms)
  │
  ├─ d_cap(抓屏/呈现延迟) ─► t_cap
  ├─ d_inf(推理 7.11ms ±) ─► 检测 x_k = round(x_true(t_cap) + ε_x)  (1px≈3.28ms @305px/s)
  ├─ 速度回归 v（12 帧）+ fps 估计
  ├─ 触发：
  │   legacy: x < high || x_pre < pre  (双分支，间隔约 1 帧)
  │   scheduled: line=77; fit_x/v 来自同一 OLS 12帧直线
  │              due = frame.qpc + (line-fit_x)/v - lead_ms
  │              horizon 判断的是 due - now（到计划触发时刻的余量），
  │              不是到过线的距离；须覆盖一帧捕获+推理延迟
  ├─ worker 注入：实际发送与 due 差 <0.01ms（TIME_CRITICAL）
  └─ Interception → OS/游戏输入轮询 d_os
```

- 轨迹预测使用同一 12 帧 OLS 直线：正常帧关联仍按一帧外推，仅在实际
  帧间隔 >1.5 帧时用拟合线按经过时间预测位置，避免丢帧位移把轨迹拆成新的
  `x0<start_min_x` 轨迹（D-2026-12-25-04）；scheduled 触发使用该 OLS 在当前
  帧的 `fit_x` 与同一斜率 `v`，消除原始整像素 `x` 量化（D-2026-12-25-05）。
  LMS/Theil-Sen 等单独改变速度/裁剪样本的稳健回归造成精确模式速度尾部
  与早向 Great 增多，已回退；仅保留同一 OLS 模型的 shift 不变性。
- clean precise 误差分解（235 notes）：`-offset = plan_err + key_err +
  poll_lat` 恒等误差<0.006ms；h22/raw-x 时 plan_err std2.95ms、key_err
  std3.35ms（late clamp）、poll_lat std0.57ms。h30+fit_x+lead-22 后
  plan_err std1.59ms、key_err std0.05ms、poll_lat std0.52ms、总 std1.68ms。
- `horizon=22ms` 小于一帧约16.7ms加推理约7.1ms，约四成触发在提交时
  已过期并 clamp 到 now；`horizon=30ms` 消除 late commit。注意 `dueRel`
  本就相对计划触发时刻，`lead_ms` 不会缩短这个 horizon。精确模式最终
  固定 `lead=-22,horizon=30`，全11曲实测 3147/3147 Perfect、0 late、
  offset mean0.493/std1.675/max|5.82|ms，约8倍窗口余量。
- 实测整体共享视觉误差 `e` 的标称 std 约 3.45 ms（核心），叠加
  4 ms 有界相位残差、0.15% 概率的 15 ms 长尾后……（原 precise 额外
  6 ms 相位残差已由 D-10 高频输入时间戳 + 音频回调锚点消除；D-11 起
  harness 以 DXGI `LastPresentTime` 作为帧内容时钟，从 tracker/`dueQpc`
  剔除 acquire-present 滞后，原版实测 mean 0.98ms/std 1.65ms/max 12ms）。

### 2.5 当前最终多时钟协同（2026-12-26 核定）

> 图形版见 `docs/diagrams/timing-model.svg`（源 `docs/diagrams/timing-model.mmd`）；
> 本节给出最终实现/验证口径，取代 §2.1–2.4 中“中间版本”的表述。

```text
音频流 A(t) ──► 10ms 量化桶（882 words） / 原版 cached-now（floor + 2）
   │
   ├─ clone precise：AudioClock 在音频回调发布 (cursorFrames, steady_clock)
   │      └─ wordsAt(eventQpc) 线性换算；1kHz Win32 GetAsyncKeyState QPC poll
   │         记录按下沿（检测延迟 1.17±0.59ms）
   ├─ clone legacy：60Hz 渲染帧 + 30Hz 逻辑心跳 deltaTicks 0/1 交替
   │      └─ Play 首次回调锚点后一次性锁相 heartbeat(+start_phase_ms)
   │         real SDL keydown 在 delta==0 帧保留 pending，下一 delta>0 帧消费
   │         lo=上次提交 tick(words)，hi=当前 raw words → [lo,hi] 窗口
   └─ original：30Hz 扫描，now=10ms 量化 cached 值；窗口 [nowLo, now]
          （hook delta 带约 6.1ms cached-now 滞后；物理窗口同为 30/40ms 级）

视觉/推理链（srvision harness，全部 target 共享）：
  D3D9 Present（DXGI LastPresentTime 作为帧内容时钟）
    → 抓屏/合成 d_cap（原版实测 acquire-present 0.98±1.65，max 12.09ms）
    → CUDA 推理/预处理 d_inf≈7.1ms（p95≈7.3）→ 检测 x_k（整像素量化）
    → tracker 12 帧同一 OLS 直线：v 与 fit_x（scheduled 用 fit_x 而非 raw x）
    → due = presentQpc + (line-fit_x)/v - lead_ms；horizon 判断距计划时刻余量
    → worker QPC 定时（实际发送误差<0.01ms）→ Interception → 输入路径
         ├─ 原版：DInput 事件缓冲，下一次 30Hz 扫描消费
         ├─ clone legacy：real SDL 事件进入 pending，按 deltaTicks 消费
         └─ clone precise：1kHz poll 记录 QPC，wordsAt(event) 单点判定

判定（三路径统一距离定义，见 §1）：
  dist(note.tick, [lo,hi]) ≤ 1176/4704/9408 words → Perfect/Great/Good
  否则 Miss；空按/无候选 keydown → Miss 后果（气槽-1、连击清零、分数不变）
  最终 profile：precise lead -22 / legacy lead -30.7 / original lead -35.2，
  三者 horizon=30ms、use_present_qpc=true；clone_original 固定 phase -10。
```

实测效果（2026-12-26 回归复测，见 §4.6）：precise 3147/3147 Perfect，offset
mean+0.533/std1.635ms、最小 Perfect 余量 6.553ms；clone_original 固定 phase -10
3147/3147 Perfect、最小余量 0.431ms（SR06）；original 3147/3147 Perfect。

---

## 3. 抖动/延迟来源分类

| 环节 | 符号/模型 | 实测/参数 | 主要影响 |
|---|---|---:|---|
| 显示帧周期 | `T_v` | 16.67 ms（p95 17.07） | 未定时触发的帧量化；scheduled 时被预测消除大部分 |
| 抓屏/合成延迟抖动 | `σ_capture` | 1.44 ms（模型拟合） | 所有目标共享 |
| 速度/预测误差 | `σ_predict` | 1.44 ms | scheduled 过线时刻误差 |
| `x` 整像素量化 | `U(-0.5,0.5)px / v` | ±1.64 ms @305px/s | 触发线过零点时间误差 |
| 推理耗时抖动 | `σ_infer` | 平均 7.11 ms，p95 7.29 ms | 主要影响处理完成到 due 的调度余量 |
| scheduler 唤醒 | `σ_scheduler` | 0.15 ms（实际注入误差<0.01ms） | 极小 |
| OS/Interception/输入轮询 | `σ_input` | 1.04 ms 模型 | 所有目标共享 |
| 有界多时钟相位拍频 | `U(±4.0ms)` | 由帧/音频/量化相位差产生 | 视觉误差主体之一 |
| 长尾调度/GPU 停顿 | `p=0.15%`, `σ=15ms` | 实测 `dt_ms` 偶发 33–96ms | 异常 Great 的来源 |
| 原版 10ms 量化/cached now | `floor(raw/882)*882+2` | `now-nowLo` 观测 0–40ms；cached 滞后约 6.1ms | hook `delta/dist` 锚点偏移；实际判定窗口与 legacy 同规则 |
| clone legacy 窗口 | `[lo,hi]` | 30/40ms 为主，均值 34.1ms | 偏晚容差被放大，偏早仍严格 ±13.33ms |
| clone precise 时钟 | `wordsAt(eventTs)` | 额外 `U(±6ms)+σ=0.8ms` 相位 | 无窗口吸收，直接暴露为 raw offset |
| 原版/clone 10ms 音频量化 | `A(t)` 采样桶 | 882 words | 窗口相位/边界效应 |

> 实测更新（统一口径修正）：原版与 clone legacy 的物理判定模型相同
> （同一 30/40ms `[lo,hi]` 窗口、同一 13.333ms Perfect 阈值）。原版
> `bias≈6.1ms`、legacy `bias≈6.3ms`；原版 hook `delta` = 理论 raw 误差 +
> cached-now 滞后（均值约 6.1ms）。原版 `now-nowLo` 只是 cached 量化差，
> 不再作为物理窗口宽度使用。

---

## 4. 仿真参数、扫描结果与实测对拍

仿真器：`tools/analysis/srvision_timing_sim.py`（numpy，Monte Carlo
200,000 样本/点，seed=20261224）。模型参数来自实测推理/帧间隔、原版
窗口分布、clone legacy 窗口采样和控制参数；未逐帧拟合具体歌曲。

> **历史口径说明**：§4.1–4.5 的“实测”列来自 `matrix_v2` 与
> D-2026-12-24 的模型（D-10 修复前/后、旧 precise 映射与 profile），用于
> 校准与解释抖动来源，**不是当前最终基线**。当前最终 clean 全册结果与
> lead sweep 见 §4.6。

### 4.1 标称点（scale=1.0）仿真 vs 实测（matrix_v2，D-10 修复前）

| 目标 | 实测 Perfect / Great | 仿真 Perfect / Great | 实测误差均值/std (ms) | 仿真 (ms) |
|---|---:|---:|---:|---:|
| clone precise（旧映射） | 99.59% / 0.413% | 99.58% / 0.424% | 0.87 / 5.54 | 0.88 / 4.96 |
| clone legacy | 99.94% / 0.064% | 99.93% / 0.067% | -10.76 / 11.04 | -10.75 / 10.81 |
| original | 99.97% / 0.032% (3146/3147) | 99.94% / 0.057% (199886/200000) | delta -4.60 / 10.86 | delta -4.90 / 10.86；理论 raw -11.00 / 10.82 |

说明（D-10 修复后的默认 precise 另见 2.3）：

- D-10 默认精确模型（`bias_precise_fixed=1.9`,
  `precise_fixed_sigma=0.5`）仿真 per-note Perfect 99.924% / Great
  0.076%，444-note 整曲全 Perfect 约 71.4%；与 SR01+SR08 实测
  545/545 Perfect 一致（高于 matrix_v2 旧映射的 99.58%/0.424%）。
- 统一口径修正：original 与 legacy 使用相同的 30/40ms `[lo,hi]` 窗口、
  `wait~U(0,W)` 和 1176 words Perfect 阈值；区别只有 profile bias
  （original 6.1ms、legacy 6.3ms）和 hook 观测换算。两者标称
  Perfect/Great 比例与实测在抽样误差内吻合（original 仿真期望约
  1.8/3147 个 Great，实测 1 个；legacy 期望约 2.3 个，实测 2 个）。
- 原版 hook `delta` 实测均值/std 为 -4.60 / 10.86ms；仿真理论 raw 误差
  -11.00 / 10.82ms，叠加 cached-now 滞后 +6.1ms（σ≈1ms）后得到
  -4.90 / 10.86ms，与实测一致；`now-nowLo`（17.5ms）不作为实际窗口宽度。
- 原版修正前曾误用 26ms 有效 Perfect 阈值和 cached 窗口宽度，导致
  高 scale 下原版虚高；现已删除该口径。

### 4.2 从 0 逐步放大抖动（所有随机 sigma × scale）

| scale | vision Perfect% | precise Perfect/Great% | legacy Perfect/Great% | original Perfect/Great% |
|---:|---:|---:|---:|---:|
| 0.0 | 100.00 | 100.00 / 0.000 | 100.00 / 0.000 | 100.00 / 0.000 |
| 0.5 | 99.99 | 99.99 / 0.013 | 100.00 / 0.003 | 100.00 / 0.005 |
| 1.0 | 99.94 | 99.58 / 0.424 | 99.93 / 0.067 | 99.94 / 0.057 |
| 1.5 | 99.37 | 92.97 / 7.023 | 99.45 / 0.548 | 99.46 / 0.543 |
| 2.0 | 95.49 | 81.42 / 18.56 | 98.37 / 1.624 | 98.52 / 1.474 |
| 3.0 | 80.33 | 61.40 / 38.55 | 95.21 / 4.763 | 95.31 / 4.667 |

- precise 最敏感：scale=1.5 时 Perfect 已降到 93%，而 legacy/original 仍有
  99.45%/99.46%；scale=2 时 precise 18.56% Great vs legacy 1.62%、
  original 1.47%。
- legacy 与 original 在统一物理模型后几乎一致（scale=2: 98.37% vs
  98.52%；scale=3: 95.21% vs 95.31%）；差异只来自 bias 0.2ms 和抽样。
- 修正前“original scale=2 仍 99.95%”的结论来自 26ms 有效阈值等错误
  口径，已撤回。

### 4.3 单因素敏感度（固定其他参数，分量取 0/0.5/1/2/4 ms 或 px）

| 来源（取 4ms 或 4px） | precise Perfect% | legacy Perfect% | original Perfect% |
|---|---:|---:|---:|
| x 整像素（4px） | 85.4 | 97.3 | 97.5 |
| 预测/速度误差（4ms） | 96.9 | 99.4 | 99.5 |
| 抓屏/合成（4ms） | 97.0 | 99.4 | 99.5 |
| 输入/OS（4ms） | 96.8 | 99.4 | 99.4 |
| 推理抖动（4ms） | 96.5 | 99.3 | 99.4 |
| scheduler（4ms） | 96.4 | 99.3 | 99.4 |

排序：对 precise 影响最大的是 `x` 整像素量化和调度/推理尾长；legacy 与
original 在统一模型后几乎完全相同，单因素 4ms 下约 99.3–99.5% Perfect，
只有 `x` 整像素 4px 时降到约 97.3–97.5%。

### 4.4 最优 / 平均 / 最差

- **最优情况**：所有随机项为 0（scale=0），相位对齐、窗口足够；
  三个模型均 100% Perfect。可见 Great 不是判定规则固有，而是链路抖动
  与窗口宽度比较的结果。
- **平均情况（Monte Carlo scale=1）**：如 4.1；precise 99.58% Perfect、
  legacy 99.93%、original 99.94%（两者仅差 0.01 个百分点，在抽样误差内）。
- **最差情况（确定性上界）**：`x` 量化 ±1.64ms + 各高斯 3σ（相位 4ms
  上界、tail 长尾）累计，视觉误差无 tail 上界约 **18.45 ms**，叠加 3σ
  长尾（45ms）约 **63.45 ms**。该量级超过 precise 的 13.33ms 半径，
  也超出 legacy 窗口 + 13.33ms 的部分边界，因此任何模型都存在最坏
  Great/Good 甚至 Miss 的可能；只有缩短时延/降低尾长或扩大窗口（但
  legacy 窗口是真实判定语义不能改）才能降低最坏风险。

### 4.5 audio-trigger key 模型（替换视频触发）

`srvision_timing_sim.py` 增加 audio-trigger 仿真（n=100k；444-note 整曲）：

| σ_audio | ideal precise Perfect% | ideal 444-note 全 Perfect% | 旧映射外部 Perfect% | 旧映射 444 全 Perfect% | D-10 固定映射外部 Perfect% | D-10 固定映射 444 全 Perfect% |
|---:|---:|---:|---:|---:|---:|---:|
| 0 ms | 100.000 | 100.000 | 99.938 | 75.93 | 99.943 | 77.63 |
| 1 ms | 100.000 | 100.000 | 99.947 | 79.03 | 99.950 | 80.09 |
| 2 ms | 100.000 | 100.000 | 99.949 | 79.73 | 99.955 | 81.89 |
| 3 ms | 100.000 | 100.000 | 99.771 | 36.13 | 99.928 | 72.63 |
| 4 ms | 99.913 | 67.95 | 98.963 | 0.98 | 99.840 | 49.12 |
| 6 ms | 97.385 | 0.00078 | 94.552 | ~0 | 97.267 | 0.00045 |
| 8 ms | 90.567 | ~0 | 87.299 | ~0 | 90.431 | ~0 |

- 理想机器音频时钟触发（无 video/pump 映射、σ≤2–3ms）可以稳定全 Perfect；
  外部 harness 即使使用 D-10 固定映射（消除了 ±6ms 相位惩罚），仍受
  0.15% 长尾和视觉/推理链限制，σ_audio=0 时 444-note 全 Perfect 约 78%；
  要进一步提高外部 harness 的整曲全 Perfect 概率需降低长尾率而非继续调偏置；
- 人耳-动作同步随机抖动通常 >6ms，precise 下整曲全 Perfect 不现实；听觉
  玩家更依赖 legacy/original 窗口容差。D-10 后机器/高频输入路径的精确
  时钟抖动已降到与共享视觉链同量级（std ~3.46ms）。

### 4.6 最终 clean 全册、stall 口径与 lead sweep（2026-12-25/26）

**最终全册矩阵**（2026-12-26 回归复测，binary a8cfd27，性能口径 stall 审计）：

| profile | 启动锁相 / lead | Perfect | Great/Good/Miss | late | >25ms 非致命 gap | offset mean/std | 最小 Perfect 余量 |
|---|---:|---:|---:|---:|---:|---:|---:|
| clone_original | `-10ms` 固定 / lead -30.7 | 3147/3147 | 0/0/0 | 2 | 8 | -20.922 / 11.44ms | 0.431ms（SR06，maxdist 12.90） |
| clone_precise | 默认锁相 0 / lead -22 | 3147/3147 | 0/0/0 | 0 | 6 | +0.533 / 1.635ms | 6.553ms（SR01，maxdist 6.78） |
| original | n/a / lead -35.2 | 3147/3147 | 0/0/0 | 1 | 40 | -4.79 / 10.40ms | —（原版扫描窗口，见 §1.2） |

合计 9441/9441 Perfect。更早的 b99188b/lead -35.7 基线（clone_original min margin 0.793ms）与 D-2026-12-26-01 记录保留在原 evidence 日志中；本轮
回归因旧 lead -35.7 在 SR02 出现 1G（13.435ms）而微调为 -30.7（详见 §1.2 与
`docs/evidence/logs/2026-12-26-regression-lead-retune.txt`）。历史对照：matrix_v2（D-2026-12-24）precise 5/11
全 Perfect、3134/3147（13G），clone_original 9/11、3145/3147（2G），
original 10/11、3146/3147（1G）；matrix_v3（D-2026-12-25-01/02）precise
10/11、3146/3147（1G），original 10/11、3146/3147（1G），
clone_original 5/11、3129/3147（17G/1M，宿主掉帧期）；D-2026-12-25-05
first clean: precise 11/11 3147/3147（std1.675/max5.82ms），original
11/11 3147/3147，clone_original 10/11 3146/3147（1G 为 legacy tick 边界）。
最终 2026-12-26 修正 clone_original 固定 phase -10 后三 profile 全册均
3147/3147；视频后回归再把 clone_original lead 从 -35.7 微调到 -30.7
（旧 profile SR02 出现 1G），三 profile 复测仍为 9441/9441 Perfect。

**stall 审计判定（性能口径）**：

- 全 Perfect run 含非致命 host gap → 接受，标记
  `clean_with_nonfatal_host_gap`；
- non-Perfect 且有 gap/key-hold/trigger/audio/phase 异常证据 →
  `host_stall`（重试）；
- non-Perfect 且无 host 证据 → `real_nonperfect`（不重试，记录真实失败）；
- judged < expected/chart 对应完整曲目 → `incomplete`；
- 典型风险：宿主长 stall 跨过 33.3ms key hold（如 SR06 历史 39.3ms
  present gap 覆盖 hold 导致 1G+1M，重跑 444/444 Perfect）。

**克隆/原版 lead sweep 细化（SR05，414 notes，单曲单次晚侧）**

| lead_ms | clone_original（phase -10） | original |
|---:|---|---|
| -25 | 414P，mean -16.90ms，maxdist5.59，余量7.74ms | 414P，mean +4.79ms |
| -35 | 414P，mean -23.57ms，maxdist9.05，余量4.29ms | 414P，mean -4.82ms |
| -40 | 413P/1G，mean -28.71ms，maxdist16.25，余量-2.91ms | 414P，mean -9.87ms |
| -45 | 356P/58G，mean -37.34ms，maxdist20.03，余量-6.70ms | 389P/25G，mean -14.80ms |
| -50 | 292P/122G，mean -41.56ms，maxdist23.36，余量-10.02ms | 330P/84G，mean -19.82ms |

- 到 -50ms 仍只有 Perfect/Great，无 Good/Miss；劣化先表现为 Great；
- clone_original 比 original 更早、更陡地劣化（-40 起 1G vs 0G；-45
  58G vs 25G；-50 122G vs 84G）；双方 std 维持约 10ms（clone 部分点约
  12.9–13.6ms），lead 每晚 5ms 均值约同步晚移 5ms，仅平移分布不压抖；
- 注意 original 的 mean 使用 `original.log` 的 cached-now/hook 口径，
  clone 使用 `note_tick - hi_words` 口径，两者 raw mean 不可直接相减比较，
  可比较的是同 target 随 lead 的趋势、std 与等级失分曲线。

**release 新源 SR10（Steam 资源，254 hard notes）clone 复测**

- 2026-12-26 对比发现 release/new source SR10 比仓库旧包少 1 个 hard
  音符（tick 3735525 `flut1002/e`，255→254）；使用 release 歌曲副本
  （只替换测试 song_dir）：
  - clone_original phase -10：254/254 Perfect，0G/G/M，late0，
    mean -23.43/std 9.65ms，maxdist 9.65ms，min margin 3.68ms；
  - clone_precise phase 0：254/254 Perfect，0G/G/M，late0，
    mean +0.03/std 1.62ms，maxdist 5.19ms，min margin 8.14ms；
  - 两者 audit 均 `clean`（各 1 次非致命 gap，key_overlaps=0，
    trigger_near=0）。原版目标未测（该版本存档未通关 SR10）。
- 旧 255-note SR10 的对应基线：clone_original min margin 3.84ms、
  clone_precise 8.22ms；新源结果与旧基线接近。

---

## 5. 结论

> 1–5 为 D-2026-12-24 到 D-2026-12-25-05 前的阶段结论（解释模型与历史
> 失败）；6–10 为 2026-12-25/26 最终状态。最终基线以 §1.2/§2.5/§4.6 为准。

1. 多时钟离散相位（60Hz 帧、30Hz 逻辑窗口、10ms 原版量化桶、整数像素
   量化）是抖动的主体；单看视觉触发误差 std 约 3.4ms，但 precise 无窗口
   容差，加上 clone 事件时间戳/锚点相位后 std 达 5.5ms，峰峰值接近/超过
   26.7ms，因此出现 0.4% 级别的 Great。
2. legacy/original 的“更稳”来自窗口容差对偏晚误差的吸收，不是触发链路
   本身更精确；raw offset 在 legacy 下不能作为真实误差解读。
3. 仿真的 scale 扫描复现了实测排序：precise 最敏感；legacy 与 original
   在统一物理模型（同一 30/40ms 窗口、同一 13.333ms Perfect 阈值）下
   几乎一致（scale=2.0：legacy 98.37% vs original 98.52%；scale=3.0：
   95.21% vs 95.31%）。原版与 legacy 的可观测差异主要来自 hook
   cached-now 锚点和约 0.2ms bias，而不是机制差距。
4. 若目标是稳定 11 曲全 Perfect：D-10 已消除 precise 的事件泵延迟与帧
   观察锚点锯齿（默认 precise 两首整曲 545/545 Perfect、std 3.46ms），
   剩余瓶颈回到共享视觉链、整像素量化和 0.15% 长尾；继续仅调固定
   `lead_ms` 只能移动均值，不能降低峰峰值。
5. D-09 定位旧 precise 映射的 SDL event timestamp/锚点 clamp/主循环泵延迟
   （mean 7.6ms/std 4.7ms）；D-10 用独立 1kHz QPC 输入线程（检测延迟
   mean 1.17ms/std 0.59ms）+ 音频回调 cursor 锚点替代，并将 precise 默认
   误差 std 从 ~5.5ms 降至 ~3.46ms。audio-trigger 仿真表明理想音频触发
   σ≤2–3ms 可全 Perfect；外部 harness 在 D-10 映射下仍主要受 0.15% 长尾
   限制（444-note 全 Perfect 约 78%）。
6. D-2026-12-25-05 后续在 clean 宿主完成误差分解与 h30+OLS fit_x 优化：
   precise 全 11 曲 3147/3147 Perfect，核心 std1.675ms；original 3147/3147
   Perfect；clone_original 3146/3147 + 1 个 legacy tick 相位边界 Great。
7. D-2026-12-25-06 增加了 startup phase 诊断与可选锁相：Play 首个音频
   回调锚点处一次性重锚定 30Hz heartbeat（`--start-phase-ms` /
   `--lock-start-phase` / `--no-lock-start-phase`），不做持续 PLL。
   clone_original SR01 从旧 1G 变为锁相后全 Perfect；活跃播放期音频 cursor
   相对 monotonic 漂移约 -1.4～-1.95ppm（整首约 -0.3ms），anchor age
   约4.9±2.9ms，逐帧调度抖动仍会使单轮最坏窗口余量变化。判定窗口阈值
   与 original scan pad 已可配置（`--judge-*-ms` / `--judge-scan-pad-ms`），
   默认值保持原常量。
8. D-2026-12-26-01 同版本全册 clean 矩阵（性能口径 stall 审计）：
   clone_original（固定 phase -10）、clone_precise（默认锁相 0）、original
   均 11/11 曲 3147/3147 Perfect，合计 9441/9441；旧 profile（lead -35.7）
   min margin 0.793ms / 5.68ms / 原版扫描窗口。2026-12-26 视频后回归
   将 clone_original lead 微调为 -30.7（旧 lead SR02 1G：13.435ms），
   三 profile 复测仍 9441/9441；新 min margin 0.431ms（SR06）/6.553ms /
   原版扫描窗口。详见 §4.6 与 `docs/specs/24-vision-verification-summary.md`。
9. clone_original 的 phase0 会在 SR02 产生 2 个同 tick 确定性 Great
   （dist 13.444ms，超阈 0.11ms）；phase 是**跨曲固定的启动参数**而非
   按曲调优。SR05 lead sweep 细化（-25..-50）显示到 -50 仍只有
   Perfect/Great（无 Good/Miss），clone_original 比 original 更早/更陡
   劣化，lead 只平移均值、std 保持 ~10ms。
10. release 新源（Steam）SR10 hard 为 254 notes（旧 archive 源 255，
    少 tick 3735525 `flut1002/e`）；新源 SR10 上 clone_original 与
    clone_precise 均 254/254 Perfect（min margin 3.68 / 8.14ms，
    audit clean）；原版目标未测。该差异属游戏源版本差异，不是时序模型
    变化。
