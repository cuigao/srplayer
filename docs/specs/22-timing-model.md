# 22 多时钟时序模型与抖动分析

- 状态：完成（理论模型 + Monte Carlo 仿真 + matrix_v2 实测对拍）
- 关联：`tools/analysis/srvision_timing_sim.py`、
  `docs/evidence/logs/2026-12-24-srvision-timing-sim.txt/.json`、
  `tools/vision/README.md`、`docs/devlog/2026-12-24-07-timing-model.md`
- 实测数据：`out/srv/matrix_v2`（11 曲 × 3 profile，各 1 局完整整曲，
  每 profile 3147 notes）与 `out/srv/timing_clone_*_probe`（窗口宽度采样）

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

---

## 5. 结论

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
