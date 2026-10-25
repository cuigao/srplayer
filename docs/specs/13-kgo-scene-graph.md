---
status: verified
confidence: medium
evidence: [D-2026-10-25-14, D-2026-10-25-15]
---

# 13 KGO 场景图

把每个脚本的 `AVGSCENE` / `JMPPLUS` 目标解析出来，就得到剧情场景之间的有向图。这是 Phase 4 流程复刻的静态依据。

## 边

| 指令 | 边类型 | 目标 |
|---|---|---|
| `AVGSCENE`（`0x30`） | `goto` | 特殊字符串区里 `kind=3` 的场景名 |
| `JMPPLUS`（`0x06`） | `call` | 特殊字符串区里 `kind=2` 的函数引用，如 `SCR0183::Func_GrandEnd` |

目标解析由 `specs/12` 的 handler 语义支持：`AVGSCENE` 的参数是字节偏移，`base+offset+2` 是 `kind`，`base+offset+4` 是名字。

## 条件（guard）

每条边尽量附带"执行到这条转移时成立的条件"，由 `JF` / `JT` 重建。

### 表达式重建

分析器在栈模拟时顺带记录每个栈值对应的表达式：

| 指令 | 表达式 |
|---|---|
| `PUSH n` | `#n` |
| `PUSHFLAGVAR i` | `flag[i]` |
| `PUSHFLAGALT i` | `flagalt[i]` |
| `INCVARALT i`（读取 `var64`） | `var64[i]` |
| `PUSHVARALT i`（读取 `var8`） | `var8[i]` |
| `0x2C / 0x2D / 0x2E` | `bit[i]` / `var8b[i]` / `global` |
| `PUSHEVAL` / `PUSHASSIGNEDEVAL` | `eval` / `assignedEval` |
| 算术、比较、`PUSHNOT`、`PUSHAND/OR` | 组合表达式 |

比较指令按 `Arg1 op Arg2` 输出；`PUSHSUB` 按 `Arg2 - Arg1` 输出（参数是右到左压栈，见 `specs/12`）。

### 分支条件

```text
JF：条件为假时跳转  -> 落空（fall through）时条件成立
JT：条件为真时跳转  -> 落空时条件取反
```

对某条 `AVGSCENE` / `JMPPLUS`，guard 由两部分合成：

1. **入口条件**：如果所在基本块的起始地址是某个 `JF`/`JT` 的目标，取该分支"跳转侧"的条件；多个前驱用 `||` 连接；
2. **块内条件**：块内位于它之前、目标位于它之后的 `JF`/`JT`（即"跳过它"的提前退出），取落空侧条件，用 `&&` 连接。

无法重建的表达式记为 `?`，不做猜测。

### 例子

```text
a02  goto af01_1   (#8 == assignedEval)
a02  goto al01_1   !(#8 == assignedEval) && (#9 == assignedEval)
a02  goto at01_1   !(#1 == assignedEval)
a02  goto ax02_1   !(#9 == assignedEval) && (#3 == assignedEval)
```

读法：`a02` 在 `assignedEval == 8` 时进入 `af01_1`，不是 8 而是 9 时进入 `al01_1`，等等。`assignedEval` 是上一次演奏的评价（`0x2B`）。

## 节点归属

场景属于哪个函数：场景名去掉尾部 `_N` 后对应 `Func_<base>`；找不到时退回该脚本的第一个函数。

一个函数可能被多个场景共用，所以边会按场景复制。没有任何场景映射到该函数时（例如被别的脚本调用的导出函数），用函数名作源节点。

## 工具

```text
srkgo graph <pak> [entry] [--from <scene>] [--dot] [-o file]
```

- 文本格式：`from <TAB> kind <TAB> to`；
- `--dot`：Graphviz DOT，`goto` 实线、`call` 虚线；
- `--from`：只保留从该场景出发可达的子图。

## 语料结果

```text
边           539   （goto 502 / call 37）
带 guard     422
guard 为 ?   0
源节点       228   （正好等于 Scene.tbl 的场景数）
无出边的场景 2     （LCTEST、SETest，两个测试脚本）
最长 guard   96 字符
```

边数比无 guard 版本（529）多 10 条：条件不同但首尾相同的转移不再被去重。

## 两条主线

从两个入口做可达性分析：

```text
a01（Al Fine）  195 个节点 / 193 个场景
t01（Da Capo）   34 个节点 /  33 个场景
```

`a01` 不可达的 35 个场景是：

```text
ba01 bl01
t01 t02 t03 t04 t05 t06 t07 t08 t09 t10 t11 t12 t13 t14 t15 t16 t17 t18
t19 t20 t21 t22 t24 t25 t26 t27 t28 t29 t30 t31 Ttbend
LCTEST SETest
```

这与 TLWiki 的说法一致：故事模式有两条起始路线，`a01`（Al Fine）与 `t01`（Da Capo）。`ba01`/`bl01` 只被 `Func_b05_2` 引用，属于分支剧情。

## 能做什么

- 确认某段剧情在脚本里存在、前后顺序如何；
- 找出某个场景的所有前驱/后继，缩小动态验证范围；
- 用 guard 判断"进入某个分支需要满足什么"（例如某次演奏评价等于 8）；
- 给 Phase 4 的流程复刻提供骨架，不必逐个录屏猜测。

## 不能做什么

- guard 是**静态重建**的，不做实际求值：`assignedEval`、`flag[i]` 的运行时值仍需存档/调试确认；
- 只处理单层的"块起始 = 跳转目标"和"块内前向跳过"，更复杂的控制流（循环、多个前驱汇合后再次分支）可能给出过强或过弱的条件；
- 不区分同一函数内不同分支的先后顺序；
- `JMPPLUS` 的调用约定（参数、返回值）尚未完全确认，`call` 边只表示"调用关系"。

## 未决

- 循环结构（`JMP` 回跳）目前不产生 guard，是否需要在图里标注；
- `assignedEval` 的取值范围与游戏内评价等级的对应关系；
- `flag[i]` 各下标的含义。
