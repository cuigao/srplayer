# D-2026-10-25-15 KGO 场景图条件边

- 状态：完成（B 阶段续）
- 关联阶段：Phase 4 前置
- 关联规格：`specs/13-kgo-scene-graph.md`
- 关联记录：D-2026-10-25-14

## 目标

上一版场景图只画"可能路径"，分不清"哪条分支在什么条件下走"。这一步把条件重建出来，让边带上 guard。

## 表达式重建

分析器原来只记栈值的**数值**，现在同时记**表达式**：

```text
PUSH n          -> #n
PUSHFLAGVAR i   -> flag[i]
INCVARALT i     -> var64[i]      （读）
PUSHVARALT i    -> var8[i]       （读）
0x2C/0x2D/0x2E  -> bit[i] / var8b[i] / global
PUSHEVAL        -> eval
PUSHASSIGNEDEVAL-> assignedEval
比较/算术/NOT/AND/OR -> 组合
```

顺序按 `specs/12` 的结论：参数右到左压栈，`args[0]` 是 `ArgN`、`args[1]` 是 `Arg1`；所以比较输出 `Arg1 op Arg2`，`PUSHSUB` 输出 `Arg2 - Arg1`。

## guard 合成

```text
JF 条件为假时跳转 -> 落空时条件成立
JT 条件为真时跳转 -> 落空时条件取反
```

对每条 `AVGSCENE` / `JMPPLUS`：

1. 找所在基本块的起点（`analysis.labels` 里 <= 它的最后一个）；
2. **入口条件**：目标等于块起点的 `JF/JT`，取"跳转侧"条件；多个前驱用 `||`；
3. **块内条件**：块内位于它之前、目标位于它之后的 `JF/JT`，取落空侧条件；用 `&&`；
4. 表达式为空时输出 `?`，不猜。

## 结果

```text
边           539   （goto 502 / call 37）
带 guard     422
guard ?      0
源节点       228
最长 guard   96 字符
```

比无 guard 版多 10 条边：首尾相同但条件不同的转移不再被去重。

例子：

```text
a02  goto af01_1   (#8 == assignedEval)
a02  goto al01_1   !(#8 == assignedEval) && (#9 == assignedEval)
a02  goto at01_1   !(#1 == assignedEval)
a02  goto ax02_1   !(#9 == assignedEval) && (#3 == assignedEval)
```

对应到反汇编：

```text
19580  2b 00              PUSHASSIGNEDEVAL
19582  01 00 08 00 00 00  PUSH  #8
19588  1c 00              PUSHCMPEQ
19590  04 00 16 00 00 00  JF    @22 -> 19612   ; fallthrough if (#8 == assignedEval)
19604  30 00              AVGSCENE               ; scene "af01_1"
```

`assignedEval` 是上一次演奏的评价，所以这四行就是"按演奏评价选路线"的分派表——Phase 4 直接可用。

`srkgo disasm` 也顺带加了 `; fallthrough if ...` 注解。

## 局限

- 不做运行时求值，`assignedEval` / `flag[i]` 的具体取值仍需存档或调试确认；
- 只处理"块起点 = 跳转目标"和"块内前向跳过"两种形态，循环与多前驱汇合后再分支可能不准；
- 循环（`JMP` 回跳）暂不产生 guard。

## 验证

```text
srkgo_test    ok
srkgo verify  185 脚本 / 258607 指令 / 0 错误
srkgo graph   539 边，422 带 guard，0 个 ?
```
