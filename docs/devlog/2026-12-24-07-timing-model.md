# D-2026-12-24-07 多时钟时序模型、抖动仿真与实测对拍

- 状态：完成（建模文档 + Monte Carlo 仿真器 + 实测对拍；未改变游戏逻辑）
- 关联：`specs/22-timing-model.md`、`tools/analysis/srvision_timing_sim.py`、
  `docs/evidence/logs/2026-12-24-srvision-timing-sim.txt/.json`、
  `docs/evidence/logs/2026-12-24-srvision-all-songs-matrix.txt`
- 上游：`D-2026-12-24-06`（全曲矩阵）

## 1. 交付

- 新增 `specs/22-timing-model.md`：
  - 原版 / clone legacy / clone precise / srvision 视觉演奏器的多时钟
    事件时序图（QPC、音频流、30Hz 逻辑窗口、10ms 量化桶、60Hz 帧、
    DXGI/推理/触发/注入/判定链）；
  - 全部抖动来源、公式、最优/平均/最差分析；
  - 实测 vs 仿真对拍和敏感度排序。
- 新增 `tools/analysis/srvision_timing_sim.py`：Python/numpy 分层仿真器，
  读取 `matrix_v2` 实测日志，执行 `0..3×` 抖动放大扫描、单因素敏感度、
  确定性边界和对拍表。
- clone reader 测试日志补充 `lo_words/hi_words`（仅 `--live-judge-trace`
  额外列，不改默认判定和旧 trace 格式）；短采样测得：
  - clone legacy 窗口宽度 30 ms / 40 ms，均值 34.12 ms；
  - clone precise 窗口宽度恒为 0。
- 原版 hook 实测窗口 `now-nowLo`：均值 17.54 ms，0/10/20/30/40 ms 分布。

## 2. 关键结果

- 标称仿真 vs 实测：
  - clone precise：实测 Perfect 99.59% / Great 0.413%，仿真
    99.58% / 0.424%；实测 offset 均值 0.87ms、std 5.54ms，仿真
    0.88ms、4.96ms；
  - clone legacy：实测 99.94% / 0.064%，仿真 99.93% / 0.067%；
    实测 raw 均值 -10.76ms、std 11.04ms，仿真 -10.75ms、10.81ms；
  - original：实测 99.97% / 0.032%（3146/3147），稳态仿真 100%/0.004%；
    实测唯一 Great 是 -57.6ms 孤立宿主停顿尾部，仿真长尾未完全覆盖。
- 抖动 scale 扫描（所有随机 sigma ×scale）：
  - scale=1.0：precise 99.58% Perfect；legacy 99.93%；original 100%；
  - scale=1.5：precise 92.97% / 7.02% Great，legacy 99.45% / 0.55%；
  - scale=2.0：precise 81.42% / 18.56% Great，legacy 98.37% / 1.62%；
  - original 在 scale=3.0 仍 99.64% Perfect（窗口吸收 + 分离长尾）。
- 敏感度：对 precise 影响最大的是 `x` 整像素量化（4px→85.4% Perfect），
  其次 scheduler/infer/输入/预测/抓屏各 4ms 约 96.4–97%；legacy/original
  在 4ms 单因素下仍 >99.3% Perfect（窗口吸收）。
- 理论边界：无长尾时视觉误差上界约 18.45ms，叠加 3σ 15ms 长尾约
  63.45ms；可超出 precise ±13.33ms 与 legacy 窗口+容差，解释随机尾部。
- 结论：多时钟离散相位（帧/逻辑窗口/10ms 量化/整像素）是抖动主体；
  legacy/original 的“更稳”来自窗口容差吸收偏晚；precise 无窗口且包含
  事件时间戳/锚点相位，最敏感。仅调 `lead_ms` 只能移动均值，无法降低
  峰峰值；要稳定全 Perfect 需处理 precise 时钟锚点/事件时间戳与宿主
  长尾，或使用固定可复现时钟测试模式。

## 3. 验证

- 仿真器零抖动 scale=0 三个模型均 100% Perfect，与解析公式一致；
- 标称点与 matrix_v2 实测的三个核心判定率和 raw offset 均值/std 对拍；
- `srvision_timing_sim.py` 200k 样本运行成功，输出 txt/json 证据；
- 既有 16 个 C++ 测试、srvision_tracker_test、`fixture_verify.py --pixel`
  已在前一轮通过；本轮仅新增测试日志列与分析脚本。
