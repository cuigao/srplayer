# D-2026-10-25-02 逐次命中偏移导出

- 状态：完成
- 关联阶段：Phase 5
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-25-01

## 实现

Reader 面板在偏移直方图旁新增：

```text
Export offsets CSV
```

导出到：

```text
out/offsets.csv
```

格式：

```text
index,offset_ms
1,3.25
2,-1.75
```

定义：

```text
positive = late
negative = early
```

## 验证

```text
srreader --no-audio --time 1.0 --screenshot ...
构建/截图正常
```

## 未决

- 未附带音符 tick/lane/grade；
- 导出路径不可配置；
- 未做 JSON/图表导出。
