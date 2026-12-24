# D-2026-12-24-09 precise 时间戳映射测量与 audio-trigger 仿真

- 状态：完成（定位 precise 映射抖动来源；仿真评估音频触发模型；未改默认判定语义）
- 关联：`specs/22-timing-model.md`、
  `docs/evidence/logs/2026-12-24-precise-mapping-probe.txt`、
  `docs/evidence/logs/2026-12-24-srvision-timing-sim.txt`
- 上游：`D-2026-12-24-08`（统一原版/legacy 模型）

## 1. precise 映射测量

给 clone 的流式 `--live-judge-trace` 增加测试列（SDL event_ts_ms、handle_now_ms、
anchor_ms、anchor_words、raw_words、handle_qpc），短前缀 SR01 precise 运行
65/66 notes：

- `handle_now - event_ts_ms` 均值 0、std 0.27ms、最大 1ms；
- 在 Windows/SDL 下 `event.key.timestamp` 实际上等于**事件泵处理时刻**（毫秒），
  不是硬件/Interception 注入时刻；
- `handle_qpc - srvision 注入 qpc` 均值 7.61ms、std 4.67ms、范围 1.48–16.32ms
  （主循环 60Hz 帧泵延迟）；
- `handleKeyDown` 在计算 precise words 前先调用 `currentRawWords()`，会把
  `(anchorWords, anchorSeconds)` 刷新到 handle 时刻；event timestamp ≤ anchor
  使 `wordsAt` 被 clamp 到 anchorWords。结果 precise 实际使用的是 handle 时刻的
  音频位置，event timestamp 未找回泵延迟；
- 这正是 precise 实测偏移 std ~5.5ms、偶发 ±20–35ms 的主要来源之一。

尝试过“先快照旧锚点 + 事件 timestamp 用旧锚点外推/插值”的实验实现：仍然使用
被 SDL 延迟到泵时刻的 event timestamp，`handle_qpc - 注入 qpc` 仍 mean 7.13ms、
std 4.59ms，judge offset std 5.45ms（无改善），仅均值偏移 +3.1ms。因此已回退
判定语义改动，只保留测试列；正确修复需要更高频率的输入时间戳来源（独立
Raw Input/消息线程在 OS 投递时取 QPC，或高优先级高频轮询），再用 bracket 锚点
映射 QPC→words。

## 2. audio-trigger 仿真

在 `srvision_timing_sim.py` 增加 audio-trigger 表（n=100k，444-note 整曲）：

| σ_audio | ideal precise Perfect% | ideal 444 全 Perfect% | 外部 harness（含当前 precise 映射）Perfect% | 外部 444 全 Perfect% |
|---:|---:|---:|---:|---:|
| 0 ms | 100.000 | 100.000 | 99.945 | 78.33 |
| 1 ms | 100.000 | 100.000 | 99.951 | 80.44 |
| 2 ms | 100.000 | 100.000 | 99.946 | 78.68 |
| 3 ms | 100.000 | 100.000 | 99.791 | 39.50 |
| 4 ms | 99.913 | 67.95 | 99.020 | 1.26 |
| 6 ms | 97.385 | 0.00078 | 94.366 | ~0 |
| 8 ms | 90.567 | ~0 | 87.317 | ~0 |

结论：

- 若音频触发能提供 ≤2–3ms 随机抖动的机器级时刻，precise 理论可全 Perfect；
- 外部按键仍经过当前 clone precise 事件时间戳/锚点映射，即使视频/推理误差
  为 0，444-note 整曲全 Perfect 也只有约 78%（映射相位+0.15%长尾造成）；
- 人耳-动作同步抖动通常 >6ms，precise 下整曲全 Perfect 不现实；对听觉玩家
  仍有必要依赖 legacy/original 的窗口容差或先修正 precise 映射；
- 因此 precise 下一步应优先做**高频输入时间戳来源**（Raw Input/独立线程 QPC），
  而不是仅调整 anchor 外推公式；harness 方向则继续按计划做长程预测、
  presentQpc 时间戳与推理流水线解耦。

## 3. 验证

- `srplayer` 重新构建；16 个 C++ 测试通过；
- 流式 judge trace 新列只作为测试扩展，默认 `--judge-trace` 格式保持 5 列；
- 仿真器输出已更新到 `docs/evidence/logs/2026-12-24-srvision-timing-sim.txt/.json`。
