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
- 实测 `now-nowLo` 窗口宽度：均值 17.54 ms，分布
  `0/10/20/30/40 ms`，标准差 6.76 ms。
- 实测 Perfect 的 `dist` 最大约 25 ms（缓存 `now` 锚点与真实判定 hi
  存在偏差），Great 样本 `dist` 37.6 ms；模型中用有效 Perfect 阈值
  26 ms 拟合该窗口外的判定。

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

### 2.4 视觉演奏器（srvision）自身

```text
V_k = k*T_v + φ_v (T_v=16.67ms)
  │
  ├─ d_cap(抓屏/呈现延迟) ─► t_cap
  ├─ d_inf(推理 7.11ms ±) ─► 检测 x_k = round(x_true(t_cap) + ε_x)  (1px≈3.28ms @305px/s)
  ├─ 速度回归 v（12 帧）+ fps 估计
  ├─ 触发：
  │   legacy: x < high || x_pre < pre  (双分支，间隔约 1 帧)
  │   scheduled: line=77; due = frame.qpc + (line-x)/v - lead_ms
  │              horizon 限制预测锁定距离；worker 在 due 唤醒
  ├─ worker 注入：实际发送与 due 差 <0.01ms（TIME_CRITICAL）
  └─ Interception → OS/游戏输入轮询 d_os
```

- 实测整体共享视觉误差 `e` 的标称 std 约 3.45 ms（核心），叠加
  4 ms 有界相位残差、6 ms clone precise 时钟相位残差、0.15% 概率的
  15 ms 长尾后，精确复现实测判定率（见第 4 节）。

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
| 原版 10ms 量化 | `floor(raw/882)*882+2` | `now-nowLo` 0–40ms，均值 17.5ms | 窗口吸收偏晚；缓存 now 使 delta 不等价于等级距离 |
| clone legacy 窗口 | `[lo,hi]` | 30/40ms 为主，均值 34.1ms | 偏晚容差被放大，偏早仍严格 ±13.33ms |
| clone precise 时钟 | `wordsAt(eventTs)` | 额外 `U(±6ms)+σ=0.8ms` 相位 | 无窗口吸收，直接暴露为 raw offset |
| 原版/clone 10ms 音频量化 | `A(t)` 采样桶 | 882 words | 窗口相位/边界效应 |

---

## 4. 仿真参数、扫描结果与实测对拍

仿真器：`tools/analysis/srvision_timing_sim.py`（numpy，Monte Carlo
200,000 样本/点，seed=20261224）。模型参数来自实测推理/帧间隔、原版
窗口分布、clone legacy 窗口采样和控制参数；未逐帧拟合具体歌曲。

### 4.1 标称点（scale=1.0）仿真 vs 实测

| 目标 | 实测 Perfect / Great | 仿真 Perfect / Great | 实测 error 均值/std (ms) | 仿真 (ms) |
|---|---:|---:|---:|---:|
| clone precise | 99.59% / 0.413% | 99.58% / 0.424% | 0.87 / 5.54 | 0.88 / 4.96 |
| clone legacy | 99.94% / 0.064% | 99.93% / 0.067% | -10.76 / 11.04 | -10.75 / 10.81 |
| original | 99.97% / 0.032% (3146/3147) | 100.00% / 0.004% (199991/200000) | delta -4.60 / 10.86 | error -4.81 / 7.26 |

说明：

- precise 与 legacy 的 Perfect/Great 比例和 raw offset 均值/标准差
  在仿真误差内吻合；original 的单一 -57.6 ms Great 是长尾宿主停顿，
  稳态仿真只给出 0.004% 的尾部（约每 2.5 万 note 1 次），与实测 1/3147
  的抽样不确定性一致但略低。
- original 的实测 `delta` 是相对 cached `now` 的差值（含 10ms 量化），
  仿真列出的是相对窗口 hi 的理论 error，二者不能逐值对比；原版误差
  范围以实测 `delta` 10.86ms 为准（仿真未包含 cached now 的量化展宽）。

### 4.2 从 0 逐步放大抖动（所有随机 sigma × scale）

| scale | vision Perfect% | precise Perfect/Great% | legacy Perfect/Great% | original Perfect/Great% |
|---:|---:|---:|---:|---:|
| 0.0 | 100.00 | 100.00 / 0.000 | 100.00 / 0.000 | 100.00 / 0.000 |
| 0.5 | 99.99 | 99.99 / 0.013 | 100.00 / 0.003 | 100.00 / 0.000 |
| 1.0 | 99.94 | 99.58 / 0.424 | 99.93 / 0.067 | 100.00 / 0.005 |
| 1.5 | 99.37 | 92.97 / 7.023 | 99.45 / 0.548 | 99.98 / 0.021 |
| 2.0 | 95.49 | 81.42 / 18.56 | 98.37 / 1.624 | 99.95 / 0.040 |
| 3.0 | 80.33 | 61.40 / 38.55 | 95.21 / 4.763 | 99.64 / 0.325 |

- precise 最敏感：scale=1.5 时 Perfect 已降到 93%，而 legacy 仍有 99.45%；
  scale=2 时 precise 18.6% Great vs legacy 1.6%。
- 原版在校准后窗口最宽容（scale=3 仍 99.64% Perfect），但仍有 0.15%
  长尾导致的偶发 Great 风险。

### 4.3 单因素敏感度（固定其他参数，分量取 0/0.5/1/2/4 ms 或 px）

| 来源（取 4ms 或 4px） | precise Perfect% | legacy Perfect% | original Perfect% |
|---|---:|---:|---:|
| x 整像素（4px） | 85.4 | 97.3 | 100.0 |
| 预测/速度误差（4ms） | 96.9 | 99.4 | 100.0 |
| 抓屏/合成（4ms） | 97.0 | 99.4 | 100.0 |
| 输入/OS（4ms） | 96.8 | 99.4 | 100.0 |
| 推理抖动（4ms） | 96.5 | 99.3 | 100.0 |
| scheduler（4ms） | 96.4 | 99.3 | 100.0 |

排序：对 precise 影响最大的是 `x` 整像素量化和调度/推理尾长；对 legacy
和原版由于窗口容差，单因素 4ms 抖动几乎都被吸收，只有超出窗口+13.33ms
或叠加长尾/窄窗口时才产生 Great。

### 4.4 最优 / 平均 / 最差

- **最优情况**：所有随机项为 0（scale=0），相位对齐、窗口足够；
  三个模型均 100% Perfect。可见 Great 不是判定规则固有，而是链路抖动
  与窗口宽度比较的结果。
- **平均情况（Monte Carlo scale=1）**：如 4.1；precise 99.58% Perfect、
  legacy 99.93%、original 100%（稳态）。
- **最差情况（确定性上界）**：`x` 量化 ±1.64ms + 各高斯 3σ（相位 4ms
  上界、tail 长尾）累计，视觉误差无 tail 上界约 **18.45 ms**，叠加 3σ
  长尾（45ms）约 **63.45 ms**。该量级超过 precise 的 13.33ms 半径，
  也超出 legacy 窗口 + 13.33ms 的部分边界，因此任何模型都存在最坏
  Great/Good 甚至 Miss 的可能；只有缩短时延/降低尾长或扩大窗口（但
  legacy 窗口是真实判定语义不能改）才能降低最坏风险。

---

## 5. 结论

1. 多时钟离散相位（60Hz 帧、30Hz 逻辑窗口、10ms 原版量化桶、整数像素
   量化）是抖动的主体；单看视觉触发误差 std 约 3.4ms，但 precise 无窗口
   容差，加上 clone 事件时间戳/锚点相位后 std 达 5.5ms，峰峰值接近/超过
   26.7ms，因此出现 0.4% 级别的 Great。
2. legacy/original 的“更稳”来自窗口容差对偏晚误差的吸收，不是触发链路
   本身更精确；raw offset 在 legacy 下不能作为真实误差解读。
3. 仿真的 scale 扫描复现了实测排序：precise 最敏感、legacy 其次、
   original（有效窗口最大）最稳；标称点 Perfect/Great 比例与实测吻合。
4. 若目标是稳定 11 曲全 Perfect：仅改视觉提前量无法消除随机尾部和
   precise 的事件时间戳相位；应优先处理 precise 时钟锚点/事件时间戳
   抖动、宿主调度长尾，或使用固定可复现时钟测试模式；仅调固定
   `lead_ms` 只能移动平均值，不能降低峰峰值。
