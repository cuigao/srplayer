# D-2026-10-20-01 标定模式：120 BPM 与按键统计

- 状态：完成（初版）
- 关联阶段：Phase 1 / Phase 5 准备
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-19-13

## 目标

在标定模式骨架上接入实际可用的节拍与按键统计。

## 实现

`srreader --calibrate` 现在：

- 生成 30 秒静音播放缓冲；
- 从 demo 的 `samples/` 加载节拍音（`click1` 等）；
- 以 120 BPM（0.5s/拍）播放节拍；
- 用户可用 Space 或任意游戏键跟拍；
- 每个节拍只记录一次按键；
- 记录 `phase` 到最近拍的时间差（毫秒）；
- 显示：
  - Taps 数量；
  - Median；
  - Suggested offset；
- `Use offset` 会把结果写入当前运行时 `inputOffsetMs`；
- `R` 清空统计，`Esc`/Exit 退出。

标定值暂不写配置文件；关闭程序后需要重新用 `--input-offset-ms` 设置。

## 语义

```text
suggested_offset > 0 -> 输入偏晚
judge_tick = audio_tick - suggested_offset * 88200 / 1000
```

## 验证

```text
calibration audio: 120 BPM, 4 samples
```

模式启动正常；节拍音来自 demo `samples/click*.wav`，需要从项目根目录运行。

## 未决

- 标定结果持久化；
- 音频输出延迟与显示器延迟分离；
- 去掉人耳/预期偏差的自动补偿；
- 节拍音是否应使用原版音源；
- 多次标定的稳定性统计。

## 下一步

保存用户配置，并做一次实际人工标定，确认 median 与游戏内手感一致。
