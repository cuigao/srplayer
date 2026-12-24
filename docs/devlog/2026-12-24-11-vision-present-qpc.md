# D-2026-12-24-11 vision harness 使用 LastPresentTime 作为帧内容时钟

- 状态：完成（默认启用；profile 显式 `use_present_qpc: true`）
- 关联：`docs/evidence/logs/2026-12-24-vision-present-qpc.txt`、
  `tools/vision/src/main.cpp`、`tools/vision/src/profile.*`
- 上游：`D-2026-12-24-06`（scheduled trigger）、`D-2026-12-24-10`

## 改动

`FrameView.presentQpc` 原先已从 `DXGI_OUTDUPL_FRAME_INFO.LastPresentTime`
读取但未参与计时。D-11 起新增 `trigger.use_present_qpc`（默认 true，并在
`legacy/baseline/srvision_*` profile 中显式写出）：

- 合法条件：`presentQpc > 0 && presentQpc <= acquireQpc &&
  acquireQpc - presentQpc < 100ms`，否则回退 acquire QPC；
- tracker feed 的 frame time、`dueQpc` 预测与 frame 日志内容时钟使用
  `presentQpc`；`getForegroundWindow`/worker 注入仍按真实 QPC；
- 帧日志增加 `present_qpc`、`acquire_qpc`（`qpc` 为实际内容时钟）；
- 不改判定规则、不改 profile 的 timing 参数（`lead_ms`/horizon 不变）。

## 测量

`acquireQpc - presentQpc`：

| 目标 | 帧数 | mean | std | p95 | max |
|---|---:|---:|---:|---:|---:|
| clone precise 短前缀 | 3265 | 0.10 ms | 0.11 ms | 0.19 ms | 5.80 ms |
| 原版 短前缀 | 4198 | 0.98 ms | 1.65 ms | 4.72 ms | 12.09 ms |

原版显示路径的抓屏时间戳相对实际呈现帧可滞后约 1ms（尾部 12ms），新时钟
将其从 tracker 速度和 `due_qpc` 中剔除。

运行结果（固定 profile，不按曲目覆写）：

- clone precise 短前缀 SR01：66/66 Perfect，offset mean +0.85ms、
  std 2.79ms、max |err| 6.38ms（同条件无 present 时钟短测为 66/66、
  mean +1.05ms、std 3.09ms、max 8.10ms）；
- 原版短前缀 SR01：67/67 Perfect，mean +0.65ms；
- 原版整曲 SR01（`lead_ms=-35.2`, `horizon=30`）：**235/235 Perfect**，
  score 68441、gauge 59、result 0（matrix_v2 修复前为 234/235、1 Great）；
- clone original 短前缀 SR01：66/66 Perfect，mean -11.69ms（legacy 原始
  offset 口径，符合窗口模型）。

## 限制/下一步

- 尚未用 D-10/D-11 重跑全部 11 曲矩阵；`matrix_v2` 仍作为历史基线；
- 更长程预测/动态重排、推理流水线解耦（异步/预分配/CUDA Graph）尚未实施；
  本轮只完成了 present 时间戳这一项无判定语义变化的 harness 优化。
