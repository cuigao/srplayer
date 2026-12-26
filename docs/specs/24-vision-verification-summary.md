---
status: verified
confidence: high
evidence: [D-2026-12-24-05, D-2026-12-24-10, D-2026-12-24-11, D-2026-12-25-05, D-2026-12-25-06, D-2026-12-26-01]
---

# 24 Vision 验证问题与修正摘要

本文把 `tools/vision` 闭环视觉演奏器（`srvision_player`）从首次移植到
同版本三 profile 全册 clean 的验证过程收敛为一份“问题 → 根因 → 修正 →
最终效果”的索引。逐条原始记录仍在 `docs/devlog/`、`docs/evidence/logs/`
与 git 提交中；本文与 `specs/22-timing-model.md`、`specs/07-validation-and-debugging.md`
互为补充。

## 1. 验证方法与口径

- **工具**：`tools/vision` 为独立 C++ 子工程（LibTorch/CUDA 推理、DXGI
  抓屏、Interception 30 键注入；模型/LibTorch/Interception 外部提供，不入
  `srplayer` 构建）。`srvision_player` 只根据实时画面检测下落音符并注入
  键盘，不读取游戏内部状态；因此它验证的是**可见画面→输入→判定**的端到端
  一致性，而不是内部调参。
- **采集**：`tools/analysis/srvision_verify.py collect-clone|collect-original`
  启动 clone（`--renderer gl`，1:1 1280×720 窗口，`--ui assets/ui/original`）
  或原版 `SR.exe`（窗口化 1:1），每局写入 `vision.jsonl`、`clone_flow.csv`、
  `clone_judge.csv`/`clone_live_judge.csv`、`phase_trace.csv`、`run.json`。
- **矩阵**：`srvision_matrix.py` / `srvision_clean_matrix.py` 按固定 profile
  跨全 11 可玩槽位（SR01–SR10、SR12；每 profile 3147 notes，早期仓库源）
  运行；profile 不按曲目覆盖。
- **追踪指标**：
  - 判定计数 `Perfect/Great/Good/Miss`、`judged/expected`、`triggers`、
    `late_commits`、score/gauge/result；
  - `offset_ms = offset_words / 88.2`、均值/标准差、范围；clone 窗口距离
    使用 `clone_live_judge.csv` 的 `[lo_words, hi_words]` 按
    `RhythmJudge::handleKeyWindow` 同规则计算，`Perfect 余量 = 13.333ms - max dist`；
  - 视觉帧间隔 `gap >25ms`、`gaps`、`late_commits`；
  - `phase_trace.csv`：present/audio 回调锚点、anchor age、deltaTicks、
    扫描窗口宽度、活跃期线性漂移 ppm/整首漂移；
  - 误差分解恒等式：`-offset_ms = plan_err_ms + key_err_ms + poll_lat_ms`
    （`tools/analysis/srvision_error_budget.py`，恒等残差 <0.006ms）；
  - stall 审计（`tools/analysis/srvision_stall_audit.py`）：
    `clean` / `clean_with_nonfatal_host_gap`（全 Perfect 接受非致命 gap）/
    `host_stall`（non-Perfect 且有 gap/hold/trigger/audio/phase 证据，重试）/
    `real_nonperfect`（无 host 证据，不重试）/ `incomplete`（judged 少于谱面）。
- **环境/局限**：闭环依赖本机 GPU/显示/系统负载；仅覆盖 1:1 窗口化原版 UI，
  不包含缩放全屏、default 重绘主题、声卡到耳朵的绝对输出延迟与 DWM/扫描
  显示延迟；vision player 自身有推理/抓屏/调度误差，需要独立归因。

## 2. 问题与修正总览

| # | 发现的问题/现象 | 根因 | 修正/决策 | 复测效果 | 记录/提交 |
|---:|---|---|---|---|---|
| 1 | clone legacy 实时 SDL 输入约一半丢失，短测 123P/113M（同条件原版 235/235） | `reader/main.cpp` 在 `clockMode=Original` 每个 60fps 扫描帧（含 `deltaTicks==0`）无条件清空 `pendingLanes`；真实按键 33ms 注入落在 delta==0 帧即丢 | real SDL 输入在 `deltaTicks==0` 帧保留 pending，下一 `deltaTicks>0` 帧再消费；`fixtureMode` 保持原回放语义 | clone legacy 235/235 命中、235 Perfect score 68441；原版 baseline 233–224 Perfect（宿主抖动） | D-2026-12-24-05，`fdeeb03` |
| 2 | matrix_v2 无单一 profile 跨全 11 曲全 Perfect；original 10/11（1G），clone_original 9/11（2G），clone_precise 5/11（13G），0 Miss | 视觉触发在帧量化/抓屏延迟/整像素量化下存在尾部；不同时钟路径对剩余误差敏感度不同；固定 profile 跨曲边界 | 关闭 `x_pre` 双分支 `pre_loookahead=false`；`scheduled_trigger` 用 12 帧 OLS 速度预测触发线时刻，worker 高优先级在 QPC due 时刻注入；三 profile 固定不按曲调参 | 33 局整曲 9441 notes 0 Miss / clear；失败归因为 1–4 note 尾部，不靠逐曲调 lead 掩盖 | D-2026-12-24-06，`4ded650` |
| 3 | precise 旧路径 raw offset std≈5.5ms，13 Great 全部 \|error\|>13.33ms；仿真显示旧映射显著放大事件延迟 | 实测 SDL `event.timestamp` 基本是事件泵处理时刻（handle 比注入晚 1.5–16.3ms/std4.7ms），且 `handleKeyDown` 刷新 anchor 后 `wordsAt` clamp 到 handle 时刻；60Hz 主循环泵延迟是主因 | 默认 precise 启用 1kHz Win32 `GetAsyncKeyState` QPC poll 线程记录按下沿（检测延迟 1.17±0.59ms）；`AudioClock` 音频回调发布 `(cursorFrames, steady_clock)` 锚点（seqlock）消除 441 帧/9.19ms 回调锯齿；`--no-precise-input-poll` 可回退 | SR01 235/235 + SR08 310/310 Perfect（545/545，mean+1.90/std3.46/max10.02ms）；matrix_v3 precise 10/11、3146/3147、1G | D-2026-12-24-09/10，`ede96f4`、`6a3acff` |
| 4 | 原版闭环采集前面曾出现 234/235（1 Great）；acquire/present 时间差抖动 | vision 用抓屏 acquire 时刻作为帧时钟，混入 acquire→present 延迟（原版 mean0.98/std1.65/max12.09ms） | `trigger.use_present_qpc=true`：用 DXGI `LastPresentTime` 作为帧内容时钟喂 tracker/`dueQpc`，无效时回退 acquire | 原版整曲 SR01 235/235 Perfect；三 profile 短前缀均 66/66 Perfect | D-2026-12-24-11，`4b97221` |
| 5 | 动态重排（长程 horizon 自适应）实验退化；clone_original 偶发错误判定 | v4 动态重排 3085/62G；v5 xFit+max_update8ms 3133/12G/2M，掉帧/像素跳变下不稳定；verify 抓取窗口焦点未切 IME 导致输入语言/焦点异常 | 回退动态调度，保留静态 D-10/D-11；`focus_window` 发送 `WM_INPUTLANGCHANGEREQUEST` en-US；固定 profile | matrix_v3 precise 10/11、3146/3147、1G、0 Miss；clone_original 短测 66/66 恢复 | D-2026-12-25-01，`fad6628` |
| 6 | clone_original 离线 lead 扫描 +12..16ms 看似可降到 1G，但实测 `lead=-36.7` 整曲 3131/16G 且 Great 全为晚向 | 离线只看 raw 分布，忽略 legacy 30Hz tick 相位：调 lead 跨过 SDL pending→delta1 扫描边界，Great 由 early 翻成 late；30Hz tick 量化不是 lead 能消除的 | 回退 lead 到 -35.7，不盲调；定位根因是 legacy tick 相位/输入消费语义，固定 profile；写入文档/摘要 | 后续通过启动相位锁相与 profile 修复，全册 phase -10 全 Perfect | D-2026-12-25-02，`4e80247` |
| 7 | clone_original 全册偶发大量掉帧导致 Great/Miss；SR08 单曲视觉 gap 15 次 vs 前一版 2 次 | `drawBackground` 首次 `TextureCache::get` 同步 PNG 解码 + GL 上传发生在 bgpic cue 当帧，阻塞渲染线程 | 启动时预热全部 backgroundBase、BGPIC、BGANIM 帧、角色 mouth 纹理；提供 `--no-preload-bga` A/B；profile 更新固定 `lead=-35.7` | 全册掉帧 71→6，SR08 15→1；matrix_v7 8/11 全 Perfect、3144/3147、2G/1M（旧 5/11）；original 不受影响 | D-2026-12-25-03，`5850c05` |
| 8 | SR03 出现 Miss；掉帧后轨迹被拆成新轨迹且永不触发 | 50ms 掉帧使旧 `nextX()` 仅一帧外推失效，`x0=56 < start_min_x=60` 的新轨迹不会被触发 | 正常相邻帧仍用 `nextX()`；仅实际帧间隔 >1.5 帧时用 OLS 拟合线按经过时间 `predictX(t)` 续轨；horizon 22→30ms（`dueRel` 本就是相对计划时刻）；LMS/Theil-Sen 等稳健回归因早向尾部/均值偏移全部回退 | SR03 掉帧续轨恢复；horizon30 消除 late clamp；记录 late_commits 诊断 | D-2026-12-25-04，`f942ce7` |
| 9 | precise 在 h22/raw-x 下 late_commits=111/235、std3.85ms；`plan_err`/`key_err` 方差大 | h22 小于一帧 16.7ms+推理 7.1ms 导致 111 次 late clamp；raw `x` 整像素量化使 plan_err std2.95ms | 用同一 OLS 直线的 `fit_x`（不另换速度模型）；horizon 22→30、lead -19→-22；建立误差恒等式与 `srvision_error_budget.py` 复算 | late 111→0；SR01 std3.85→1.68ms、plan_err2.95→1.59、key_err3.35→0.05；SR10 std1.48；clean precise 全11曲 3147/3147 Perfect、std1.675/max5.82 | D-2026-12-25-05，`89acfd8` |
| 10 | clone_original SR01 唯一 1G（-43.59ms，窗口距离超阈 0.3ms）来自 30Hz legacy tick 相位；precise/legacy 全册仍受宿主 stall 长尾影响 | legacy 输入消费只在 delta>0 帧；启动 30Hz heartbeat 相位不固定；precise 矩阵曾遇 SR06 单次 39.3ms present gap 覆盖 33.3ms hold 导致 1G+1M | 新增 `--start-phase-ms`/`--lock-start-phase`/`--no-lock-start-phase`：Play 首个回调一次重锚 heartbeat（无持续 PLL）；`--phase-trace`/phase report；precise 默认锁 0，clone_original 全册固定 -10（phase0 SR02 2 确定性 Great dist13.444ms/超0.11ms）；判定阈值/scan pad 可配置；stall 审计按性能口径只重试影响 Perfect 的 stall | SR01 锁相后 235/235 Perfect；phase -10 全册三 profile 3147/3147（见下）；SR06 39ms stall 重跑 444/444 Perfect；phase 漂移 -1.4..-1.95ppm | D-2026-12-25-06，`b99188b` |
| 11 | 需要跨全部曲目、同版本、可审计且不静默掩盖失败的最终基线 | 旧矩阵混有中间态/宿主干扰/失焦/仅怪 profile；性能口径与严格口径需区分 | `srvision_clean_matrix.py` 逐曲驱动 + `srvision_stall_audit.py` 性能口径审计（全 Perfect 的非致命 gap 接受；non-Perfect 带 gap/hold/trigger/phase 证据才 host_stall 重试；真实 non-Perfect 记录为 real_nonperfect）；保留失败/重试/崩溃记录 | clone_original(phase-10) / clone_precise(phase0) / original 均 11/11、3147/3147 Perfect，总 **9441/9441**；min margin 0.793 / 5.68ms | D-2026-12-26-01，`46affbe` |
| 12 | release 用另一来源（Steam）导入 UI/songs 后 SR10 谱面不同；需确认新源表现 | Steam `Song.pak` 比 archive 源新：每曲 +21 个 ko/ru/vi 本地化文件、zh/cn 译文更新；UI 41/41 文件完全一致；SR10 hard 少 tick 3735525 `flut1002/e` 音符（255→254）；`Key.pak`/Game.pak 相同 | 不改仓库源；用 release SR10（254 notes）副本单独复测 clone 两 profile，original 因该版本存档未通关不测 | clone_original(phase-10) 254/254 Perfect，min margin3.68ms；clone_precise(phase0) 254/254 Perfect，min margin8.14ms；两者 audit clean（各1非致命gap） | D-2026-12-26-08 / 后续摘要 |
| 13 | 视频后全量回归：旧 profile lead -35.7 下 clone_original SR02 出现 1 个 late 侧 Great（tick 14369244 lane 15，窗口 30ms，距离 13.435ms，超出 0.102ms；audit real_nonperfect） | 旧全册 3147 notes 全在窗口中/偏晚侧，early raw max -2.51ms、最小余量 0.793ms；SR02 失败音符 early raw max -9.73ms；lead 提前可同时降低偏晚距离且不触及偏早边界 | 候选 lead -30.7（提前5ms，SR02 247P margin8.22ms clean late0）与 -28.7（提前7ms，247P margin10.05ms 但 late1）；采用 lead -30.7；SR04 先行复测一次 host_stall 后 clean；全册复测 11/11 3147/3147 Perfect（min margin 0.431ms SR06），original 复测 11/11 3147/3147 Perfect（gaps40），clone_precise 11/11 3147/3147 Perfect，合计 9441/9441 | D-2026-12-26-13，`a8cfd27`；`docs/evidence/logs/2026-12-26-regression-lead-retune.txt` |

## 3. 最终实现效果（2026-12-26 基线）

### 3.1 三 profile clean 全册矩阵（2026-12-26 回归复测）

| profile | 启动相位 / lead | Perfect | Great/Good/Miss | late | >25ms 非致命 gap | offset mean/std (ms) | min Perfect 余量 |
|---|---:|---:|---:|---:|---:|---:|---:|
| clone_original | `--start-phase-ms -10` / lead -30.7 | **3147/3147** | 0/0/0 | 2 | 8 | -20.922 / 11.44 | **0.431ms**（SR06） |
| clone_precise | 默认锁相 0 / lead -22 | **3147/3147** | 0/0/0 | 0 | 6 | +0.533 / 1.635 | **6.553ms**（SR01） |
| original | n/a / lead -35.2 | **3147/3147** | 0/0/0 | 1 | 40 | -4.79 / 10.40 | 原版扫描窗口 |

合计 **9441/9441 Perfect**。本轮为视频完成后对 binary a8cfd27 的回归：
`clone_precise` 第一轮 11/11 通过；`clone_original` 使用旧 profile
lead -35.7 时 SR01 clean，但 SR02 出现 246P/1G（窗口距离 13.435ms，
超 0.102ms；audit `real_nonperfect`），按数据分析把 lead 提前 5ms 到
-30.7 后 SR02 247P（余量 8.22ms）并完成全册 11/11。SR04 先行复测中
一次 host_stall（39ms present gap 覆盖按键，211P/1G）后重跑 clean。
原 `b99188b` / lead -35.7 的旧 clean 基线（min margin 0.793 / 5.68ms）仍见
`docs/evidence/logs/2026-12-26-clean-full-suite.txt`；本轮结果见
`docs/evidence/logs/2026-12-26-regression-lead-retune.txt`。
`clone_original` 全册最小余量现为 SR06 的 0.431ms（maxdist 12.902ms），
SR02 已从失败变为 8.22ms 余量。

### 3.2 SR05 lead sweep（414 notes，单曲单次晚侧，细化）

| lead_ms | clone_original（phase -10） | original |
|---:|---|---|
| -25 | 414P，mean -16.90ms，maxdist5.59，margin7.74ms | 414P，mean +4.79ms |
| -35 | 414P，mean -23.57ms，maxdist9.05，margin4.29ms | 414P，mean -4.82ms |
| -40 | 413P/1G，mean -28.71ms，maxdist16.25，margin-2.91ms | 414P，mean -9.87ms |
| -45 | 356P/58G，mean -37.34ms，maxdist20.03，margin-6.70ms | 389P/25G，mean -14.80ms |
| -50 | 292P/122G，mean -41.56ms，maxdist23.36，margin-10.02ms | 330P/84G，mean -19.82ms |

- 到 -50ms 仍只有 Perfect→Great，无 Good/Miss；劣化先表现为 Great；
- clone_original 更早/更陡（-40 起 1G vs 0G；-45 58G vs 25G；-50 122G vs 84G），
  符合其 30Hz tick/窄扫描量化机制；
- 均值约每 5ms lead 晚移 5ms，std 维持 ~10ms（部分点 12.9–13.6ms），lead
  只平移分布不降低抖动；
- original 的 mean 来自 cached-now 口径，clone 来自 `note - hi_words`，raw
  mean 不可直接跨 target 相减，只比较各自随 lead 的趋势/std/失分曲线。

### 3.3 release 新源 SR10 复测（254 notes）

- clone_original（phase -10）：**254/254 Perfect**，0G/G/M，late0，
  mean -23.43ms/std9.65，maxdist9.65ms，min margin **3.68ms**；
- clone_precise（默认 phase0）：**254/254 Perfect**，0G/G/M，late0，
  mean +0.03ms/std1.62，maxdist5.19ms，min margin **8.14ms**；
- 两者审计均 `clean`（各 1 次非致命 gap，key_overlaps=0，trigger_near=0）；
  original 目标未测。

## 4. 剩余风险与未覆盖

1. **宿主 stall 长尾**：单次 39.3ms present gap 跨过 33.3ms key hold 即可让
   precise 少一次 down 边沿并产生 Good/Miss；这是环境/硬件相关风险，stall
   审计会记录并在带证据时重试，但无法从算法上根除。
2. **clone_original 仍受边界与宿主抖动影响**：旧 profile（lead -35.7）
   全册最小余量 0.793ms（SR04），且 2026-12-26 回归中 SR02 曾出现 1 个
   late 侧 Great（13.435ms，超阈 0.102ms）；微调 lead 到 -30.7 后 SR02
   余量 8.22ms、全册仍 3147/3147 Perfect，但全册最小余量变为 SR06 的
   0.431ms（maxdist 12.902ms）。phase0 在 SR02 另有 2 个确定性 Great
   （13.444ms，超阈 0.11ms），因此仍固定 `--start-phase-ms -10`；lead 与
   启动相位均是固定全局参数，不是跨机器通用常数。
3. **视觉 tracker/掉帧**：50ms 级掉帧会触发轨迹断连/像素跳变；已加
   gap>1.5 帧 OLS 续轨与 BGA 预热，但极端掉帧仍可能产生不可触发轨迹或
   长尾。
4. **范围限制**：1:1 1280×720 窗口化 + 原版 UI 的闭环；不覆盖缩放全屏
   /桌面全屏、default 重绘 UI、声卡到耳朵的绝对输出延迟、DWM/显示器扫描
   输出延迟；`srvision_player` 自身推理/抓屏噪声需与目标误差区分。
5. **源版本差异**：release 使用 Steam 新源歌曲包，SR10 hard 为 254 notes；
   旧仓库 `data/songs` 为 255 notes。两者各自通过校验/测试，但跨源比较时
   不得混用期望 note 数（例如旧全册 3147 vs 新源单曲 254）。

## 5. 证据与复现索引

| 主题 | devlog | evidence log | 代码/工具 |
|---|---|---|---|
| C++ 基线/legacy delta0 | `2026-12-24-05-srvision-player-baseline.md` | `2026-12-24-srvision-baseline.txt` | `tools/vision/`、`svrision_verify.py` |
| 全 SR 矩阵 v2 | `2026-12-24-06-srvision-all-songs-matrix.md` | `2026-12-24-srvision-all-songs-matrix.txt` | `srvision_matrix.py`、profiles |
| 多时钟仿真/统一模型 | `2026-12-24-07/08-timing-model*.md` | `2026-12-24-srvision-timing-sim.txt/.json` | `srvision_timing_sim.py` |
| precise 映射/1kHz poll/锚点 | `2026-12-24-09/10-precise-*.md` | `2026-12-24-precise-mapping-probe.txt`、`...-precise-input-poll-fix.txt` | `src/audio`、`src/reader` |
| LastPresentTime 帧时钟 | `2026-12-24-11-vision-present-qpc.md` | `2026-12-24-vision-present-qpc.txt` | `tools/vision/src` |
| matrix_v3/动态重排回退 | `2026-12-25-01/02-*.md` | `2026-12-24-matrix-v3-and-dynamic-experiment.txt`、`2026-12-25-matrix-v3-full-and-clone-original-lead.txt` | profiles、`srvision_lead_sweep.py` |
| BGA 预热 | `2026-12-25-03-bga-preload-and-clone-original-profile.md` | `2026-12-25-bga-preload.txt` | `src/reader` |
| 掉帧续轨/horizon | `2026-12-25-04-robust-tracker-and-horizon.md` | `2026-12-25-robust-tracker-horizon.txt` | `tools/vision/src/tracker.*` |
| clean probe/误差预算/fit_x | `2026-12-25-05-clean-probe-and-fitx.md` | `2026-12-25-clean-probe-and-fitx.txt` | `srvision_error_budget.py` |
| 启动相位/可配置窗口/lead pilot | `2026-12-25-06-start-phase-and-judge-windows.md` | `2026-12-25-start-phase-and-judge-windows.txt` | `src/reader`、`src/game/rhythm_judge.*`、`srvision_phase_report.py` |
| 全册 clean/性能 stall 审计 | `2026-12-26-01-clean-full-suite.md` | `2026-12-26-clean-full-suite.txt` | `srvision_clean_matrix.py`、`srvision_stall_audit.py` |
| release 源差异/SR10 复测 | `2026-12-26-08-release-source-compare-and-timing-docs.md` | `2026-12-26-release-source-compare-and-sr10-clone.txt` | 本摘要 §2 #12、§3.3 |

相关提交：`fdeeb03`（基线移植）、`4ded650`（矩阵）、`6b31229`→`a087ae8`
（仿真/统一模型）、`ede96f4`→`6a3acff`（precise 修复）、`4b97221`
（Present 时钟）、`fad6628`/`4e80247`（matrix_v3/回退/lead 实验）、
`5850c05`（BGA 预热）、`f942ce7`（续轨/horizon）、`89acfd8`（h30+fit_x+误差
预算）、`b99188b`（锁相/phase trace/可配置窗口）、`46affbe`/`410ea75`
（clean 审计与细化 sweep）。

> 备注：`docs/evidence/logs` 文件名与 devlog 日期一致；历史中间数字
> （matrix_v2/v3、matrix_v7、旧 precise 映射）保留用于追溯，不作为当前
> 基线。当前基线以 §3 与 `specs/22-timing-model.md` §1.2/§4.6 为准。
