# D-2026-10-20-11 A-B 循环历史

- 状态：完成（初版）
- 关联阶段：Phase 5
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-20-10

## 目标

保留最近多轮 A-B 循环的成绩，方便比较。

## 实现

- `LoopSnapshot` 增加 `meanOffsetMs`；
- `loopHistory` 最多保留 20 轮；
- Reader 显示：
  - 当前轮数；
  - 上一轮 score/gauge/mean offset；
  - 上一轮 P/G/G/M/A；
  - 最近 3 轮摘要；
- 重试/难度切换清空历史。

## 验证

```text
srreader --no-audio --time 1.0 --screenshot ...
构建/截图正常
srjudge_test: ok
```

## 未决

- 历史不持久化；
- 没有图表/导出；
- 只保留 20 轮。
