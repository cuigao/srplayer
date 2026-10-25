# D-2026-10-25-14 KGO 场景图

- 状态：完成（B 阶段）
- 关联阶段：Phase 4 前置
- 关联规格：`specs/13-kgo-scene-graph.md`、`specs/12-kgo-vm.md`
- 关联记录：D-2026-10-25-13

## 目标

把 `AVGSCENE` / `JMPPLUS` 的目标解析成有向图，为 Phase 4 的流程复刻提供骨架。

## 实现

先给 `KgoAnalysedInstruction` 增加 `symbol` 字段（裸目标名），把原来只拼字符串的注解拆成"显示文本 + 符号"两部分。这样图构建不需要再解析注解文本。

新增：

```text
srkgo graph <pak> [entry] [--from <scene>] [--dot] [-o file]
```

构建规则：

- 节点归属：场景名去掉尾部 `_N` → `Func_<base>`；找不到时退回脚本第一个函数；函数没有对应场景时用函数名；
- `AVGSCENE` → `goto` 边；
- `JMPPLUS` → `call` 边（目标形如 `SCR0183::Func_GrandEnd`）；
- `--from` 做 BFS，只保留可达子图；
- 去重后排序输出。

## 结果

```text
边           529   （goto 502 / call 27）
源节点       228   （等于 Scene.tbl 的场景数）
目标节点     226
无出边场景   2     （LCTEST、SETest）
```

从两个入口做可达性：

```text
a01（Al Fine）  195 节点 / 193 场景
t01（Da Capo）   34 节点 /  33 场景
```

`a01` 不可达的 35 个场景正好是 `t01..t31`、`Ttbend`、`ba01`、`bl01` 和两个测试场景。这与 TLWiki 记录的两条起始路线（Al Fine / Da Capo）一致，说明图的连通性没有跑偏。

## 局限

- 不做条件求值：`JF` / `PUSHFLAGVAR` 的分支全部展开成多条边，图表示"可能路径"；
- 同一函数内的顺序没有保留；
- `JMPPLUS` 的调用约定未完全确认，`call` 边只表示调用关系。

## 代码变更

- `kgo_analysis.h/.cpp`：新增 `symbol` 字段与 `ResolvedNote`；
- `kgo_main.cpp`：新增 `graph` 命令；
- `srkgo_test`：增加 `AVGSCENE → symbol == "s02"` 断言。

## 验证

```text
srkgo_test    ok
srkgo verify  185 脚本 / 228 场景 / 258607 指令 / 0 错误 / Scene.tbl 228 匹配
srkgo graph   529 边，228 源节点，a01 可达 193 场景
```
