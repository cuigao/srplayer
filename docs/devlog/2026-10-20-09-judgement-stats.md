# D-2026-10-20-09 判定统计与偏移直方图

- 状态：完成（初版）
- 关联阶段：Phase 5 准备
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-20-08

## 目标

在 Reader 中显示判定计数和按键相对音符的时间偏差，便于训练。

## 实现

`RhythmJudge` 新增：

- Perfect/Great/Good/Miss 计数；
- Auto 计数；
- 每次手动命中的 `nowTick - note.tick` 偏移；
- `meanOffsetMs()`。

Reader 面板新增：

```text
P/G/G/M: ... / ... / ... / ...
auto: ...
Mean offset: ... ms
Offset (ms) histogram  [-100, 100]
```

偏移定义：

```text
positive = 按键偏晚
negative = 按键偏早
```

统计在 `judge.load()` 时重置；A-B 循环/难度切换也会重置。

## 验证

```text
srjudge_test: ok
srreader 构建成功
```

## 未决

- 直方图还没有固定 bin/百分位；
- 统计不持久化；
- 未区分 Perfect 偏移分布与 Miss；
- 未按 A-B 循环分段统计。
