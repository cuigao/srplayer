# D-2026-10-25-03 命中偏移明细导出

- 状态：完成
- 关联阶段：Phase 5
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-25-02

## 实现

`RhythmJudge` 记录每次判定：

```text
noteTick, lane, grade, offsetWords, sample, autoPlay
```

Reader 的 `Export offsets CSV` 现在输出：

```text
tick,lane,grade,offset_ms,sample,auto
```

- Auto/Miss 也会写入；
- Auto/Miss 的 offset 为 0；
- 手动命中 offset 为正表示偏晚，负表示偏早。

## 验证

```text
srreader --no-audio --time 1.0 --screenshot ...
srjudge_test: ok
```

## 未决

- 导出路径固定为 `out/offsets.csv`；
- 未加入循环编号；
- 未做 JSON 导出。
