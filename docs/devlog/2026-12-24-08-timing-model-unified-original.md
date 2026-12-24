# D-2026-12-24-08 原版/legacy 统一判定模型修正（supersedes 部分 D-07）

- 状态：完成（修正仿真口径与文档结论；不改变游戏逻辑）
- 关联：`supersedes: D-2026-12-24-07`（原版 effective 26ms 口径部分）、
  `specs/22-timing-model.md`、`tools/analysis/srvision_timing_sim.py`、
  `docs/evidence/logs/2026-12-24-srvision-timing-sim.txt/.json`
- 触发：原版与 clone legacy 规则相同的条件下，旧仿真在 scale=2 给出
  original 99.95% vs legacy 98.37% Perfect，差异不合理，复核发现是口径错误。

## 1. 旧模型的问题

- 旧参数给 original 用了 `original_perfect_ms=26.0`（命中阈值 13.333ms 的
  两倍），legacy 用真实 13.333ms；
- 旧参数把原版 hook 的 cached 量化对 `now-nowLo`（0/10/20/30/40ms，均值
  17.5ms）当成实际判定窗口宽度，legacy 用实际 raw `[lo,hi]`（30/40ms，
  均值 34.1ms）；
- 这两个差异不是物理机制差异：原版 hook 的 `now` 是缓存 10ms 量化值，
  `delta/dist` 都以它为锚点；原版实际判定窗口与 clone legacy 同为
  `[lo, 当前 raw hi]`，阈值同为 1176/4704/9408 words。
- 旧口径下 original 的偏早容差被放大到 26ms，导致高 scale 时 original
  被人为抬高（scale=2 99.95%），与 legacy 出现明显不一致。

## 2. 统一物理模型

- original 与 legacy 共用：`W ~ {30ms(59%), 40ms(41%)}`，`wait ~ U(0,W)`，
  `raw = e + bias - wait`，窗口 `[-W,0]` 相对 raw hi，距离阈值
  `13.333 / 53.333 / 106.667 ms`；
- 差别只有 profile bias：`bias_original=6.1ms`，`bias_legacy=6.3ms`；
- 原版 hook 观测换算：`hook delta = raw + L`，`L ~ N(6.1ms, 1.0ms)`，
  对应 cached-now 滞后；不再用于判定，只用于与 `judge.hit.delta` 对拍；
- 旧 `original_perfect_ms=26`、`original_windows_ms=[0,10,20,30,40]`
  已从仿真代码中移除。

## 3. 修正后结果（200k 样本/点）

标称 scale=1.0：

| 目标 | 实测 Perfect/Great | 修正后仿真 Perfect/Great | 实测均值/std | 仿真均值/std |
|---|---:|---:|---:|---:|
| clone precise | 99.59% / 0.413% | 99.58% / 0.424% | 0.87 / 5.54 | 0.88 / 4.96 |
| clone legacy | 99.94% / 0.064% | 99.93% / 0.067% | -10.76 / 11.04 | -10.75 / 10.81 |
| original | 99.97% / 0.032%（1/3147） | 99.94% / 0.057% | delta -4.60 / 10.86 | delta -4.90 / 10.86（理论 raw -11.00 / 10.82 + cached lag 6.1） |

抖动放大（一致模型）：

| scale | precise Perfect/Great% | legacy Perfect/Great% | original Perfect/Great% |
|---:|---:|---:|---:|
| 1.0 | 99.58 / 0.424 | 99.93 / 0.067 | 99.94 / 0.057 |
| 1.5 | 92.97 / 7.023 | 99.45 / 0.548 | 99.46 / 0.543 |
| 2.0 | 81.42 / 18.56 | 98.37 / 1.624 | 98.52 / 1.474 |
| 3.0 | 61.40 / 38.55 | 95.21 / 4.763 | 95.31 / 4.667 |

- legacy 与 original 在统一模型后几乎完全一致（scale=2 差 0.15 个百分点，
  scale=3 差 0.10 个百分点，均在抽样误差内）；单因素 4ms 敏感度表也
  一致（两者约 99.3–99.5%，仅 x 整像素 4px 时约 97.3–97.5%）。
- 原版实测 1 个 Great 与仿真期望 1.8 个/3147 在 Poisson 抽样内相容；
  legacy 实测 2 个 vs 期望 2.1 个。
- precise 仍是最敏感（无窗口容差 ±13.333ms，且含事件时间戳/锚点相位），
  scale=2 时 18.56% Great。

## 4. 决定

- 撤回 D-07 中“original 在 scale=2/.3 仍 99.95%/99.64%、明显比 legacy 稳”
  的结论；以统一口径的重跑结果（`2026-12-24-srvision-timing-sim.txt`）
  为准。
- 保留“窗口容差解释原版/legacy 比 precise 稳”的结论；原版与 legacy
  之间不存在由判定机制带来的系统性稳定性差异。
- 若后续需要唯一确定原版实际窗口宽度，可在 32 位 hook 中额外记录判定
  时实际 raw hi 与 committed lo（当前 hook 只记录 cached now/nowLo）。
