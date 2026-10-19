# D-2026-10-20-04 Headless Replay

- 状态：完成（初版）
- 关联阶段：Phase 1
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-20-03

## 目标

提供一个不依赖窗口/音频的确定性判定回放工具，用于验证谱面、判定、Auto 和难度折叠。

## CLI

```text
srreplay --song <dir> [--difficulty hard|normal|easy] [--input <csv>]
```

输入 CSV：

```text
tick,key
604799,p
718199,o
```

`key` 使用 US 键盘字符；也支持数字 lane。

## 行为

- 加载标准歌曲包；
- `RhythmJudge` 按难度加载；
- 按 tick 排序输入事件；
- 每个事件先处理自动 Miss/Auto，再执行 key-down；
- 曲末处理剩余自动 Miss；
- 输出每个成功判定的 tick/lane/grade/sample；
- 最后输出：

```text
notes=... judged=... score=... gauge=... streak=...
auto=... perfect=... great=... good=... miss=...
```

## 验证

SR03 Hard，输入前 5 个 Note：

```text
604799,17,Perfect,pian1001
718199,16,Perfect,pian1002
755999,15,Perfect,pian1003
831599,10,Perfect,pian1004
850499,13,Perfect,pian1005
notes=276 judged=276 score=375 gauge=0 streak=0 auto=0 perfect=5 great=0 good=0 miss=271
```

Easy 无输入：

```text
notes=276 judged=276 score=0 gauge=0 streak=0 auto=57 perfect=0 great=0 good=0 miss=219
```

## 未决

- 输入 CSV 还没有正式 schema/校验器；
- 未支持时间偏移和样本播放；
- 可作为后续测试向量的基础。
