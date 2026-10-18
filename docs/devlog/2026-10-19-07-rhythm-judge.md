# D-2026-10-19-07 输入与判定内核初版

- 状态：完成（初版）
- 关联阶段：Phase 1
- 关联规格：`specs/03-rhythm-rules.md`、`specs/06-difficulty-and-input.md`
- 关联记录：D-2026-10-19-06

## 目标

把音频时钟接到实际的输入和判定上：key-down → lane → Note 消费 → 判定 →
分数/气槽/谱号。

## 实现

新增：

```text
src/game/rhythm_judge.h
src/game/rhythm_judge.cpp
tests/rhythm_judge_test.cpp
```

判定：

```text
abs(note_tick - now_tick) <= 1176  -> Perfect
abs(...) <= 4704                  -> Great
abs(...) <= 9408                  -> Good
超过 9408                         -> 自动 Miss
```

分数/气槽按 `specs/03`：

```text
Perfect: n = min(streak + 1, 10); score += 20*n + 15; gauge += 1
Great:   score += 8; streak = 0
Good/Miss: score += 0; streak = 0; gauge -= 1
gauge 满 59 时 Perfect 额外 +96
```

输入：

- 使用 SDL scancode 映射 US 物理键位；
- 只处理 key-down，忽略 repeat；
- Hard 支持完整 0..29 lane；
- 同 tick 的和弦按不同 lane 独立消费；
- 自动 Miss 和 Auto Note 在 `RhythmJudge::update()` 中处理。

读谱器：

- 音频时钟提供当前 tick；
- 命中后触发谱号 Perfect/Great/Miss；
- 分数、气槽、Perfect 连击显示到 UI；
- `--screenshot` 不初始化判定状态，仍可手动指定分数/气槽。

## 验证

```text
srjudge_test: ok
```

测试覆盖：

- 同 tick 两个 Perfect；
- Perfect 分数/气槽/连击；
- Great 分数、气槽不变、连击清零；
- 超过 Good 窗口自动 Miss、气槽 -1。

## 未决

- 样本播放/混音尚未接入；
- Normal/Easy 折叠和 Auto 规则尚未在 UI 中暴露；
- 输入延迟补偿未测；
- 自动 Miss/判定更新仍是每渲染帧调用，原版可能是 30Hz update；
- 气槽归零后的失败流程未接入；
- 长按/手柄/鼠标输入未处理。

## 下一步

1. 把判定更新固定到 30Hz tick；
2. 接入 `samples/` 的音频播放；
3. 增加难度选择与 Auto 模式；
4. 再做失败/结算流程。
