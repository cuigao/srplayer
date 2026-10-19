# D-2026-10-20-05 Reader 难度切换

- 状态：完成
- 关联阶段：Phase 1
- 关联规格：`specs/06-difficulty-and-input.md`
- 关联记录：D-2026-10-20-04

## 目标

让 Reader 面板直接切换 Hard/Normal/Easy，而不是只能重启并用 CLI。

## 实现

Reader 面板增加 Difficulty 下拉框。

切换时：

- 更新 `ReaderView.difficulty`；
- 重新加载 `RhythmJudge`；
- 分数/气槽回到初始值；
- `skipBefore(currentTick())` 跳过当前时间之前的 Note；
- 清空谱号/Lamp 状态；
- 保存用户配置。

## 验证

```text
srreader --difficulty normal ... --screenshot ...  正常
srjudge_test: ok
```

## 未决

- 切换难度会重置分数/气槽；
- UI pack 切换尚未做运行时热加载；
- 难度切换后的当前音频位置是保留的，不是从曲首重新开始。
