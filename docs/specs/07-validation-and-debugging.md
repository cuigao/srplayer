---
status: draft
confidence: medium
evidence: [D-2026-10-18-04, D-2026-10-18-05]
---

# 07 动态验证与调试

## 目标

> **2026-12-26 入口**：vision 闭环验证的问题/根因/修正/最终效果总汇见
> `docs/specs/24-vision-verification-summary.md`；当前多时钟/判定最终
> 口径见 `docs/specs/22-timing-model.md` §1.2/§2.5/§4.6 与
> `docs/specs/23-core-rhythm-mechanics.md`。下文保留按时间追加的原始
> 调试记录与证据索引。

用原版做差分验证，确认静态分析无法确定的细节：

- 音频缓冲/输入延迟；
- 气槽归零、Continue；
- Auto 计分；
- 结算/最高分；
- 视觉动画与转场。

## 免费工具

| 工具 | 用途 |
|---|---|
| x32dbg | 32 位断点、内存断点、日志、脚本 |
| Cheat Engine | 扫描/修改 `TMusicUnit` 字段，Lua 脚本 |
| Ghidra | 反编译剩余函数 |
| API Monitor | DirectInput/DirectSound/文件 API |
| Process Monitor | 配置文件/存档路径 |
| OBS Studio | 录制画面 |
| Audacity | 音频延迟/音量分析 |

均无需付费。

x32dbg 的 GUI 附加、断点日志和安全 detach 步骤见
`reference/x32dbg-attach.md`。

## 关键字段（本 build）

```text
TMusicUnit:
+0x138  状态机
+0x268  难度 (0=Normal, 1=Hard, 2=Easy)
+0x26C  Auto 标志
+0x274  自动播放/音效相关
+0x1B20 Note 数组指针
+0x1B24 Note 数量
+0x1B2C 音频流对象
+0x1B30 当前时间（words）
+0x2B44 显示列表数量
+0x2D58 气槽
+0x2D5C 分数
+0x2D60 Perfect 连击
```

## 关键函数（本 build）

```text
0x44BF70  谱面加载
0x44C2E0  谱面解析循环
0x451870  每帧更新/判定
0x451730  加分
0x452000  按键命中
0x451670  气槽/分数面板刷新
0x451570  读取 8 个键状态
0x44AB00  开局初始化（气槽=20 等）
0x44EB6C  曲末气槽>=40 判断
```

地址以 `SR.exe` SHA-256 为基线；换 build 需重新核对。

## 建议断点

```text
0x451730  记录每次加分（Perfect/Great）
0x452000  记录按键命中、轨道、判定
0x451870  记录每帧 t_now、Note 状态
0x44EB6C  记录曲末气槽
```

## 测试用例

1. **判定边界**：脚本化输入，在 ±1176/±4704/±9408 words 附近按键，记录判定。
2. **Perfect 分数**：连续 Perfect 10 次，核对 35/55/.../215 与 +96。
3. **Great**：插入一个 Great，确认 +8、Perfect 连击清零、气槽不变。
4. **Good/Miss**：确认气槽 -1、连击清零、分数不变。
5. **气槽**：从 20 开始连续 Miss，观察 0 时行为。
6. **曲末**：气槽 39/40 两种情况，确认通过/重试。
7. **Auto**：Easy 下大量 auto，确认分数是否增加。
8. **帧率**：60/120/144Hz 下同一输入时间，比较判定分布。
9. **延迟**：录制音频输出与原版画面，测输入到声音的延迟。

## 视觉对比

- 在固定 `t_now` 截图，对比：
  - 音符 x/y；
  - HitLamp 位置/帧；
  - 气槽点亮数量；
  - 分数数字；
  - 背景帧/转场；
  - 歌词位置/字体。
- 记录窗口分辨率、缩放方式、纹理过滤。

## 闭环视觉演奏基线（srvision，D-2026-12-24-05）

- 测试专用 C++ 工具 `tools/vision`（不入 `srplayer` 构建）：TorchScript/CUDA
  推理 + DXGI 抓屏 + 30 键 Interception 注入，依赖（LibTorch、模型、拦截
  DLL）全部外部可配置；客户区 ROI `(352,472,128,224)` 与 srplay 合成数据
  坐标闭合，不依赖窗口边框。
- `tools/analysis/srvision_verify.py collect-clone|collect-original` 运行原版
  窗口化 1:1 或 clone（`--ui original`、1:1）并收集 JSONL/`judge`/`flow`；
  `compare/baseline/check` 与 `tools/vision/baselines/sr01_baseline.json`
  作为回归基线。SR01 实测：原版 235/235 命中 0 Miss（`baseline.json` 下
  233–224 Perfect，score 66095/56228），clone 235 Perfect score 68441；
  `legacy` 下原版 14 Great score 54419。基线依赖本机 GPU/显示，换环境重采。
- clone legacy 实时输入：`deltaTicks==0` 的扫描帧不再清空真实 SDL 的
  `pendingLanes`（保留到下一 delta>0 帧判定）；fixtureMode 语义不变。
- 仅覆盖 1:1 1280×720 窗口化 + 原版 UI；不包含缩放全屏、default UI 重绘
  差异或声卡/显示器绝对延迟。

## 跨曲目视觉演奏矩阵（srvision，D-2026-12-24-06）

- 全部 11 个可玩槽位 `SR01–SR10、SR12` 已导入并整曲验证；三套 profile
  分别用于原版、clone original/legacy、clone precise，每套 profile 跨曲目
  固定不按曲目修改。
- `trigger.pre_lookahead=false` 关闭 `x_pre` 双分支；`scheduled_trigger`
  用回归速度预测触发线时刻并由高优先级线程在 QPC 时刻注入，`lead_ms`
  调毫秒级提前量，`schedule_horizon_ms` 调预测锁定 horizon。
- 2026-12-24 全矩阵（33 局整曲、9441 notes）：original 10/11 曲全 Perfect、
  全矩阵 1 Great；clone_original 9/11 曲、2 Great；clone_precise 5/11 曲、
  13 Great；全部 0 Miss / clear。没有任何单套跨曲目 profile 达到 11 曲
  全 Perfect；失败为孤立 1–4 note 的时钟/调度/离散采样尾部，不按曲目
  调参，详见 `docs/devlog/2026-12-24-06-srvision-all-songs-matrix.md` 与
  `tools/vision/baselines/sr_all_v2_matrix.json`。

## 多时钟时序模型与抖动仿真（D-2026-12-24-07 / D-2026-12-24-08 修正）

- `docs/specs/22-timing-model.md`：原版、clone legacy、clone precise、
  srvision 视觉演奏器的多时钟事件时序图、抖动/延迟来源分类、最优/平均/
  最差分析；clone precise 单点 ±13.33ms 判定最敏感的原因。
- `tools/analysis/srvision_timing_sim.py`：读取 matrix_v2 实测日志，做
  0–3× 抖动放大、单因素敏感度、确定性上下界和实测对拍。D-08 修正为
  原版/legacy 共用同一 30/40ms 窗口与 13.333ms 阈值，原版 hook delta
  通过 cached-now 滞后（约 6.1ms）换算；原版 26ms 有效阈值旧口径已撤回。
- 修正后标称点仿真与实测：precise 99.58%/0.424% vs 99.59%/0.413%；
  legacy 99.93%/0.067% vs 99.94%/0.064%；original 99.94%/0.057% vs
  99.97%/0.032%。legacy 与 original 在 scale=2 为 98.37% vs 98.52%，
  scale=3 为 95.21% vs 95.31%，不存在原版明显更稳的机制差异。
- 结论：离散多时钟相位是抖动主体；窗口容差解释 legacy/original 比
  precise 稳，精确模式无窗口吸收；仅调 lead_ms 只能移动均值，不能降低
  峰峰值。
- **D-2026-12-24-09**：precise 映射实测（`2026-12-24-precise-mapping-probe.txt`）
  发现 SDL event timestamp≈事件泵时刻，handle 比实际注入晚 1.5–16.3ms
  （std4.7ms），且 `handleKeyDown` 刷新 anchor 后被 clamp；这是 precise
  额外抖动的主要来源。高精度锚点外推实验未能降抖已回退；修复需高频输入
  时间戳来源。audio-trigger 仿真：理想音频触发 σ≤2–3ms 可全 Perfect，
  但外部 harness 经当前 precise 映射的 444-note 全 Perfect 仍仅约 78%。
- **D-2026-12-24-10**：precise 高频输入时间戳 + 音频回调锚点修复
  （`2026-12-24-precise-input-poll-fix.txt`）：1kHz Win32
  `GetAsyncKeyState` 线程 QPC 记录按下沿（检测延迟 mean 1.17ms/std
  0.59ms）；`AudioClock` 在 audio callback 发布 cursor+steady_clock
  锚点（seqlock），消除 441 帧/9.19ms 回调边界被 60Hz 帧观察时刻标记的
  0..9.2ms 锯齿。SR01 235/235 + SR08 310/310 全 Perfect（545/545，
  mean 1.90ms/std3.46ms/max10.02ms）；`--no-precise-input-poll` 可回退。
  仿真新增 D-10 精确模型（99.924% Perfect、444-note 全 Perfect ~71.4%），
  旧矩阵模型保留用于复现历史。
- **D-2026-12-24-11**：vision harness 使用 DXGI `LastPresentTime` 作为帧
  内容时钟（`trigger.use_present_qpc`，默认 true；非法则回退 acquire QPC），
  从 tracker 速度和 `dueQpc` 中剔除抓屏/获取时间戳滞后（原版实测
  acquire-present mean 0.98ms/std1.65ms/max12.09ms；clone 0.10/0.11ms）。
  原版整曲 SR01 235/235 Perfect（matrix_v2 修复前 234/235），clone
  precise/original 短前缀 66/66、66/66 Perfect。证据
  `docs/evidence/logs/2026-12-24-vision-present-qpc.txt`。
- **D-2026-12-25-01**：`matrix_v3_precise` 全 11 曲实测 **10/11 全 Perfect、
  3146/3147 Perfect、1 Great、0 Miss**（修复前 matrix_v2 5/11、3134/3147、
  13 Great）；长程动态重排实验 v4（3085/62G）、v5（xFit+max_update8ms，
  3133/12G/2Miss）在掉帧/像素跳变下显著退化，已回退，保留 D-10/D-11 静态
  配置。附带修复测试焦点 IME：`focus_window` 发送
  `WM_INPUTLANGCHANGEREQUEST` en-US，clone original 恢复 66/66。证据
  `docs/evidence/logs/2026-12-24-matrix-v3-and-dynamic-experiment.txt`。
- **D-2026-12-25-02**：全 profile matrix_v3 完成：precise 10/11
  （3146/3147 Perfect、1 Great）、original 10/11（3146/3147、1 Great）、
  clone_original 5/11（3129/3147、17 Great、1 Miss，宿主 SR08 掉帧 15 次
  vs matrix_v2 2 次，多早按）。clone_original 离线 lead 扫描看似 +12–16ms
  可降至 1 Great，但实测 `lead_ms=-36.7` 全曲 3131/16G，Great 全转为
  -43..-66ms 晚向（跨 SDL pending→delta 扫描边界），已回退保持 -22.7。
  证据 `docs/evidence/logs/2026-12-25-matrix-v3-full-and-clone-original-lead.txt`。
- **D-2026-12-25-03**：clone BGA 纹理预热修复与 clone_original profile
  更新：`drawBackground` 首次 `TextureCache::get` 同步 PNG 解码+GL 上传
  导致 bgpic cue 掉帧（86/92 对齐）；启动预热 backgroundBase/全部 BGPIC/
  BGANIM 帧/角色 mouth（`--no-preload-bga` 可关）。clone_original 掉帧
  71→6；固定 `lead_ms=-35.7` 后 matrix_v7 **8/11 曲全 Perfect、3144/3147
  Perfect、2 Great（晚向边界）、1 Miss**（修前 5/11、3129/17G/1M）。
  precise 预热短测正常，但 matrix_v8 宿主时序退化期 142 Great 不作
  clean baseline，待安静宿主复测。证据
  `docs/evidence/logs/2026-12-25-bga-preload.txt`。
- **D-2026-12-25-04**：SR03 Miss 根因是 50ms 掉帧后旧 `nextX()`（仅一帧
  外推）关联失败，创建 `x0=56<start_min_x=60` 的新轨迹永不触发；最终仅在
  实际帧间隔>1.5 帧时用 OLS 线按经过时间续轨，正常路径保持旧 OLS/raw x。
  稳健回归/LMS/Theil-Sen/fit_x 实验虽降低 precise std，但造成均值前移与
  早向尾部增多（短轨迹速度尾部 -333/-360px/s），全部回退。修正 horizon
  语义：`dueRel` 本就相对计划触发时刻，lead 不会缩短 horizon；真正问题是
  horizon=22ms 小于一帧+推理，SR03 实验期 111/276 次 late，horizon=30
  时 0，故 clone_original 固定改为30（precise 保持22；临时30退化）。日志
  新增 planned_due_qpc/late_commit_ms/拟合诊断/summary late_commits。
  当前宿主时序退化，最终纯 OLS 版 precise SR01 227P/8G（历史 clean 235P，
  同机旧等价逻辑亦波动），全矩阵待安静宿主复测。证据
  `docs/evidence/logs/2026-12-25-robust-tracker-horizon.txt`。
- **D-2026-12-25-05**：重启后 clean probe 恢复（precise SR01 235/235、
  std3.85ms）。误差恒等式 `-offset=plan_err+key_err+poll_lat` 实测残差
  <0.01ms；h22 时 late clamp 贡献 key_err std3.35ms、raw x 造成 plan_err
  std2.95ms。改为同一 OLS 的 `fit_x`（速度不变）并把 precise horizon
  22→30、lead -19→-22 后，clean 全矩阵：precise **11/11 曲全 Perfect、
  3147/3147、0G/0M、0 late**，mean+0.493/std1.675/max|5.82|ms；
  original **11/11、3147/3147 Perfect**（46次>25ms间隙仍全 Perfect）；
  clone_original 有效全矩阵 **10/11、3146/3147、1G、0M、0 late**（SR01
  唯一 -43.59ms Great 为 legacy 30Hz delta tick 相位边界，窗口超阈值0.3ms；
  SR06 首次运行因外部失焦无效，单独重跑444/444 Perfect）。新增
  `tools/analysis/srvision_error_budget.py` 可复算误差分解。证据
  `docs/evidence/logs/2026-12-25-clean-probe-and-fitx.txt`。
- **D-2026-12-25-06**：启动相位锁相/诊断与可配置判定窗口。clone 新增
  `--start-phase-ms`/`--lock-start-phase`/`--no-lock-start-phase`，Play 首个
  音频回调锚点处一次性重锚定 30Hz heartbeat（不做持续 PLL）；`--phase-trace`
  逐帧记录 present/audio/anchor/deltaTicks/扫描窗口，summary 输出活跃期漂移
  ppm/最大偏差/delta 直方图/窗口宽度；`srvision_phase_report.py` 离线汇总。
  SR01 旧 1G(-43.59ms) 经锁相为 235/235 Perfect；phase 0/-10/+10 与 SR10 -10
  均全 Perfect；活跃漂移约 -1.4～-1.95ppm/整首 -0.28～-0.39ms。precise 默认
  锁相（偏移0），SR01/SR10 仍全 Perfect；全矩阵10/11曲全Perfect，SR06一次
  39ms宿主stall覆盖33ms hold导致1G+1M，单独重跑444/444 Perfect（非锁相/映射
  回归，属于剩余宿主stall风险）。`RhythmJudge` 阈值与 original scan pad
  可配置（CLI `--judge-*-ms`/`--judge-scan-pad-ms`，默认不变），单测通过。
  新增 `srvision_lead_sweep.py`，lead sweep pilot 进行中。证据
  `docs/evidence/logs/2026-12-25-start-phase-and-judge-windows.txt`。

- D-2026-12-25-06 之后，2026-12-26 同版本全册验证（性能口径 stall 审计，
  只重试影响 Perfect 的 stall）：
  - clone_original（固定 `--start-phase-ms -10`）：11/11、3147/3147
    Perfect、0G/Good/Miss、late0；13 次非致命 >25ms gap 均未失分，
    最坏余量 SR04=0.79ms；运行中经历一次系统崩溃，SR01–SR03 与重启后
    SR04–SR12 同一 binary/profile/phase 有效轮次合并。
  - clone_precise（默认锁相0）：11/11、3147/3147 Perfect、late0；
    mean+0.608、std1.694、max|7.65|ms、最小余量5.68ms；5 次非致命 gap。
  - original：11/11、3147/3147 Perfect、late0；35 次 gap 未失分；
    SR07 首次 SR.exe 启动崩溃（0xC0000005）后重试，其余有效轮次合并。
  - 三 profile 合计 **9441/9441 Perfect**；证据
    `docs/evidence/logs/2026-12-26-clean-full-suite.txt`、
    `docs/devlog/2026-12-26-01-clean-full-suite.md`。
  - 注意：phase0 对 clone_original 会在 SR02 产生 2 个同一 tick 的
    deterministic Great（dist13.44ms），必须选固定 phase -10；启动相位
    是跨曲固定启动参数，不是按曲调优。

- 2026-12-26 视频后回归（binary a8cfd27，11 曲 × 3 profile 复测）：
  - clone_precise 11/11 曲 3147/3147 Perfect；clone_original 旧 profile
    lead -35.7 在 SR02 出现 1 个 late 侧 Great（窗口距离 13.435ms，超
    0.102ms，audit real_nonperfect，无 host overlap 证据）。
  - 数据分析后把 clone_original lead 提前 5ms 到 -30.7：候选 SR02
    247/247 Perfect（margin 8.22ms，clean，late0）；SR04 首次 host_stall
    后重跑 clean（margin 4.55ms）；全册 11/11 曲 3147/3147 Perfect
    （min margin 0.431ms SR06，8 次 >25ms gap，late2 均仍 Perfect）。
  - original（lead -35.2）11/11 曲 3147/3147 Perfect（40 次 gap，late1）；
    与 clone_precise 合计三 profile **9441/9441 Perfect**。证据
    `docs/evidence/logs/2026-12-26-regression-lead-retune.txt`、
    `docs/devlog/2026-12-26-13-lead-retune-and-full-regression.md`。

## 证据保存

- `evidence/logs/`：CSV/文本日志；
- `evidence/screenshots/`：小尺寸对比图；
- 大视频只记录路径/说明，不纳入版本库。
