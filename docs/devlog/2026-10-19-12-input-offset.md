# D-2026-10-19-12 输入延迟补偿参数

- 状态：完成（初版）
- 关联阶段：Phase 1
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-19-11

## 目标

先提供输入延迟补偿的运行时参数，便于后续实测后校准。

## 语义

```text
input_offset_ms > 0
```

表示玩家/设备输入**偏晚**，判定时从当前音频 tick 中减去该偏移：

```text
judge_tick = audio_tick - input_offset_ms * 88200 / 1000
```

负值表示输入偏早，等效于加回时间。

## 实现

- `srreader` 新增：

```text
--input-offset-ms <ms>
```

- 默认 0；
- ImGui 面板增加 `Input offset (ms)` 滑块，范围 -100..100；
- 只影响 key-down 判定，不影响音频时钟、自动 Miss 或谱面渲染。

## 验证

```text
srreader --input-offset-ms 20 --screenshot ...  构建/运行正常
srjudge_test: ok
```

## 未决

- 实际输入延迟尚未测量；
- 音频输出延迟、键盘/显示器延迟需要一起校准；
- 是否应区分早/晚输入分别补偿，待原版行为确认。

## 下一步

做一个可重复的延迟测量流程，例如固定节拍点击 + 判定分布统计。
