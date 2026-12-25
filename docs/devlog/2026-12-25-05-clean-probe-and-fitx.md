# D-2026-12-25-05 干净探针、误差预算与 h30+OLS fit_x 优化

- 状态：完成。precise **11/11 曲全 Perfect（3147/3147）**；
  original **11/11 曲全 Perfect（3147/3147）**；
  clone_original 有效全矩阵 **10/11 曲全 Perfect、3146/3147、1 Great、
  0 Miss、0 late**（唯一 SR01 Great 为 legacy 30Hz tick 相位边界 0.3ms）。
  优化后不再使用独立稳健速度估计，仅换用同一 OLS 模型的 `fit_x`。
- 关联：`docs/evidence/logs/2026-12-25-clean-probe-and-fitx.txt`
- 上游：`D-2026-12-25-04`（掉帧续轨、omit/late 诊断、clone_original h30）

## 1. 重启后的干净探针

`out/srv/probe_clean_precise_sr01`（clone_precise 旧 profile h22/lead-19/raw x）：
235/235 Perfect，off mean +1.79ms、std 3.85ms、range -5.83…+9.89ms，
late_commits=111/235，drops>25ms=2，max dt=41.9ms。宿主已恢复到历史干净
水平，可用于 A/B。

## 2. 误差分解（clean precise SR01）

用 `tools/analysis/srvision_error_budget.py` 与 clone 的 live-judge 元数据
（每个 judge row 的 event_ts/handle/anchor/raw/handle_qpc）验证：

```text
-offset_ms = plan_err_ms + key_err_ms + poll_lat_ms
identity max residual = 0.006ms
```

h22/raw-x 基线（235 notes）：

| 分量 | mean | std | 说明 |
|---|---:|---:|---|
| offset | +1.79ms | 3.85ms | 最终 raw offset |
| key_err (actual keydown - planned due) | +2.50ms | 3.35ms | late clamp 导致，非调度本身 |
| poll_lat (poller QPC - keydown) | 1.18ms | 0.57ms | 实测高频 poller 检测延迟 |
| plan_err (planned due - ideal note) | -5.47ms | 2.95ms | 视觉预估/触发规划误差 |
| anchor zero jitter | — | 0.20ms | 音频锚点换算误差 |

关键定量结论：

- 旧 h22 的 late clamp 在 111/235 notes 上贡献大量误差（late 子集 key_err
  mean +5.28ms、std3.02ms）；这不是 lead 能消除的，而是 horizon 小于
  帧间隔+推理延迟造成的。
- 调度线程本身很精确：H30 clean SR01 key_err mean+0.019/std0.084ms。
- poll latency 约 1.1ms±0.5ms，是输入端的固有残差。
- plan_err 主要来自使用原始整像素 `x` 过线；同一 OLS 拟合线的 `fit_x`
  与该帧 `x` 的差异解释了 plan_err 的主要方差。继续用同一 OLS 的 `fit_x`
  而不是另做稳健回归，避免破坏速度一致性。

## 3. 优化实现

`tools/vision/src/tracker.*`：

- 保留原 OLS 速度/斜率与 `fit_x`（同一拟合直线）；
- 丢帧关联：正常相邻帧仍用 `nextX()`，仅 `dt > 1.5/fps` 用 `predictX(t)`；
- `evaluateScheduledTrigger` 的当前位置从 raw `x` 改为 OLS `fit_x`，
  速度仍为同一模型的 `v`；fallback 无 fit 时保留 raw x；
- 不引入 LMS/Theil-Sen 等独立稳健速度估计（D-04 已证会偏）。

`profiles/srvision_clone_precise.json`：

- `schedule_horizon_ms` 22→30（clean 验证 late 111→0/1）；
- `lead_ms` -19→-22（h30+fit_x 下分布均值约 +3.1~+3.4ms，后移3ms 居中）。

新增 `tools/analysis/srvision_error_budget.py`，可从任意 precise run 的
vision.jsonl/clone_judge.csv/clone_live_judge.csv 离线复算上述分解。

## 4. 实测

### 4.1 precise（clean 宿主）

- SR01 h22/raw x（探针）：235/235，mean +1.79/std 3.85，late111。
- SR01 h30/raw x：235/235，mean +4.21/std 2.70，late1。
- SR01 h30/OLS fit_x/lead-19：235/235，mean +3.38/std 1.95，range -1.95…+7.74。
- SR10 h30/OLS fit_x/lead-19：255/255，mean +3.08/std 1.62，range -1.26…+6.96。
- SR10 h30/OLS fit_x/lead-22：255/255，mean +0.15/std 1.48，range -3.34…+4.68，late0。
- SR01 最终 profile h30/OLS fit_x/lead-22：235/235，mean +0.27/std 1.68，
  range -4.20…+8.56，late0，drops>25ms=2（最大49.7ms，仍全 Perfect）。

误差分解（lead-22 最终）：
- SR01 plan_err std1.59ms、key_err0.052ms、poll_lat0.524ms、offset std1.68ms；
- SR10 plan_err std1.36ms、key_err0.078ms、poll_lat0.502ms、offset std1.48ms。
相对 precise 窗口 ±13.333ms，核心分布约 8–9σ。

### 4.2 legacy / original（clean 宿主，h30，OLS fit_x）

- clone_original SR10（lead -35.7）：255/255 Perfect，mean -25.64ms、
  std12.64ms、late0、drops>25ms=0。
- clone_original SR05（lead -35.7）：414/414 Perfect，mean -23.91ms、
  std10.11ms、late0、drops>25ms=0。
- original SR01（lead -35.2）：235/235 Perfect，mean -3.51ms、std10.44ms、late0。
- original SR08（lead -35.2）：310/310 Perfect，mean -4.79ms、std9.71ms、late0，
  即使视觉记录中仍有2次>25ms（max100ms）帧间隔也全 Perfect。

### 4.2b clone_original 全 11 曲矩阵

根 `out/srv/final_matrix_cloneorig_h30_fitx`（profile h30/lead-35.7 + OLS fit_x）：

- SR01: 234 Perfect + 1 Great(-43.59ms lane5 note11321035)，late0
- SR02 247P、SR03 276P、SR04 212P、SR05 414P（414/414 亦为早期单独
  clean 复测结果）、SR07 203P、SR08 310P、SR09 304P、SR10 255P、
  SR12 247P：全部 Perfect、late0。
- SR06 首次全矩阵中只到 216/444 就 `foreground_lost`（当时用户切换
  窗口/蓝牙设备事件，score0 result-1），该 run 无效；单独重跑
  `out/srv/final_rerun_cloneorig_sr06` 得到 **444/444 Perfect、late0**。
- 合并有效结果：**10/11 曲全 Perfect、3146/3147 Perfect、1 Great、
  0 Miss、0 Good、0 late**；历史最佳 matrix_v2 为 9/11、3145/3147、
  2G、0M，matrix_v7 为 8/11、3144/3147、2G、1M（当前已超历史最佳）。
- 唯一 SR01 Great 根因：keydown=130.0464s 落在 30Hz logic delta1 tick
  (130.031s) 之后、下一个 delta0 帧(130.047s)之前；clone_original 按
  retail 语义只在 delta>0 帧消费 pending，故等到 130.064s 的下一个
  delta1 tick。窗口 lo-note=13.62ms（距离1202 words）超过
  Perfect 阈值13.333ms 约0.3ms；属于 legacy tick 相位/输入消费语义，
  不是视觉预测、horizon 或调度误差。要消除需专门改 clone 的 delta0
  消费语义（会偏离 retail）或选用 precise 输入时间戳，不能靠盲调 lead。

### 4.2c original 全 11 曲矩阵

根 `out/srv/final_matrix_original_h30_fitx`（profile h30/lead-35.2 + OLS fit_x）：

- **11/11 曲全 Perfect、3147/3147 Perfect、0 Great/Good/Miss**；
  全矩阵仅 2 次 late_commit（SR01、SR05 各1，均仍 Perfect）。
- 虽然记录到 46 次 >25ms 视觉帧间隔（单曲最多10次，最大118.6ms），
  宽窗口下仍全 Perfect，说明 original 路径的剩余风险主要在长 hitch
  落点/Miss，不是核心分布。
- 逐曲 offset mean/std：SR01 -3.87/10.06、SR02 -5.91/9.60、
  SR03 -4.72/10.09、SR04 -3.79/10.11、SR05 -4.61/10.38、
  SR06 -4.41/10.29、SR07 -4.37/10.25、SR08 -5.53/9.77、
  SR09 -4.25/9.36、SR10 -5.19/10.10、SR12 -3.04/11.65ms。
- 历史 matrix_v3 original 最佳为 10/11、3146/3147、1G；当前为新的
  clean 最佳 11/11、3147/3147。

- 三 profile 定向复测在 clean 宿主上均全 Perfect（见 4.2）。
- 全 11 曲 precise 矩阵 `out/srv/final_matrix_precise_h30_fitx`：
  **3147/3147 Perfect、0 Great/Good/Miss、0 late_commits**；
  全曲 offset mean +0.493ms、std1.675ms、min -5.62ms、max +5.82ms，
  最坏偏移距精确模式 ±13.333ms 边界仍有 7.51ms 余量；3 次>25ms 帧间隔
  未影响判定。逐曲（n/mean/std/min/max）：
  SR01 235/+0.12/1.59/-3.70/+5.29；SR02 247/+1.42/1.37/-3.33/+5.82；
  SR03 276/+0.75/1.70/-3.84/+4.91；SR04 212/-0.21/1.55/-5.00/+4.24；
  SR05 414/+0.36/1.62/-3.06/+4.55；SR06 444/+0.38/1.74/-3.96/+3.97；
  SR07 203/+0.44/1.50/-2.88/+4.59；SR08 310/+0.26/1.64/-5.62/+4.61；
  SR09 304/-0.25/1.40/-4.29/+4.52；SR10 255/+0.63/1.68/-4.44/+4.83；
  SR12 247/+1.79/1.33/-3.65/+4.50。所有曲目 late=0。

### 4.3 历史对比

- matrix_v3 precise 历史 clean：10/11 曲全 Perfect、3146/3147 Perfect、
  1 Great、0 Miss、std 约3–4ms。
- 当前 h30+fit_x+lead-22：**11/11 曲全 Perfect、3147/3147 Perfect、
  0 Great、0 Miss、std1.675ms、max|offset|5.82ms**。这是首次在 clean
  宿主上全曲全 Perfect，且核心误差显著小于窗口（约8σ）而非靠边缘命中。

## 5. 理论可行全 Perfect 路径

在 precise 下，总误差近似：

```text
σ_total² ≈ σ_plan² + σ_poll² + σ_key² + σ_anchor²
```

优化后每次实测 σ_plan≈1.4–1.6ms、σ_poll≈0.52ms、σ_key≈0.05–0.08ms、
σ_anchor≈0.18ms，合计 σ≈1.5–1.7ms；距 ±13.333ms 约 8–9σ，
理论上可覆盖绝大多数普通帧。剩余理论风险只剩：

- 短轨迹/单帧跳变导致 plan_err 偶发 >10ms；
- 宿主长 hitch 落在按键消费窗内（该情况任何静态 lead/horizon 都无法修）；
- 丢失/重叠检测导致没有进入触发决策的 Miss。

因此全 Perfect 路线 = 当前 h30+fit_x+居中 precise（已实测全部 Perfect 的
定向曲目）→ 全 11 曲矩阵确认尾部 → 如有残余 outlier，仅针对
plan_err 分布做离线建模（全局速度先验/拟合窗等，先在日志回放验证，不改
正常路径均值）→ legacy/original 靠宽窗口吸收核心抖动，重点监控 hitch/Miss。

## 6. 验证状态

- `srvision_tracker_test`：新增 scheduled 使用 OLS fit_x 测试，通过；
- 16 个既有 C++ 测试全部通过；
- py_compile（含新增 error_budget 脚本）通过；
- precise 全 11 曲矩阵已完成且 3147/3147 Perfect；
- clone_original 有效全矩阵 10/11 曲全 Perfect、3146/3147、1G、
  0M、0 late；SR06 首次运行因外部失焦无效，单独重跑 444/444 Perfect；
  SR01 唯一 Great 为 30Hz tick 相位边界 0.3ms；
- original 全 11 曲矩阵已完成：3147/3147 Perfect、0 G/G/M、11/11 全 Perfect；
- fixture `--pixel` 回归：smoke/reader/render/path/jitter/fullscreen/pixel/
  default_menu/backend/continuous/mask/ui_pack/song_import/no_imgui/fps144
  均通过；仅 `menu_transition title_press_hold`（SDL+GL）报
  “action fired while mouse held”，本次提交未改 src/app、src/ui、src/reader
  或 srplayer 构建，属于该测试/本机环境的独立问题，不是本优化引入。
