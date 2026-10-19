# D-2026-10-20-07 播放速度 / 慢放

- 状态：完成（初版）
- 关联阶段：Phase 5 准备
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-20-06

## 目标

给训练器提供 0.25x~2.0x 播放速度。

## 实现

`AudioClock` 新增：

```text
setPlaybackRate(rate)
```

- 音乐回调在 rate != 1 时做线性插值重采样；
- 光标按 `frameCount * rate` 前进；
- 输出最终 clamp 到 `[-1,1]`；
- 命中样本 voice 不随速度变调，仍按原速播放。

Reader：

- Speed 滑块重新启用（之前有音频时禁用）；
- 新增 CLI：

```text
--speed <0.25..2.0>
```

- `--no-audio` 模式继续用 `dt * speed`。

## 验证

```text
srreader --no-audio --speed 2 --screenshot ...
srreader --help 显示 --speed
```

构建/截图正常。

## 未决

- 当前变速会改变音高；
- 时间伸缩保持音高（time-stretch）未实现；
- 慢放时判定窗口是否应按速度缩放，尚未确认；
- 样本音效是否也应降速/变调，待原版行为确认。
