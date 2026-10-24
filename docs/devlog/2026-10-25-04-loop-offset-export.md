# D-2026-10-25-04 A-B 循环偏移明细导出

- 状态：完成
- 关联阶段：Phase 5
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-25-03

## 实现

`LoopSnapshot` 保存该轮的 HitRecord 列表。

Reader 新增：

```text
Export loop offsets CSV
```

输出：

```text
out/loop_offsets.csv
```

列：

```text
loop,tick,lane,grade,offset_ms,sample,auto
```

这样可以比较不同循环轮次的偏移分布。

## 验证

```text
srreader --no-audio --time 1.0 --screenshot ...
构建/截图正常
```

## 未决

- 文件路径固定；
- 未做图表；
- 每轮记录受 20 轮历史上限影响。
