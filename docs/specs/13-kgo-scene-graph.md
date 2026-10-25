---
status: verified
confidence: medium
evidence: [D-2026-10-25-14]
---

# 13 KGO 场景图

把每个脚本的 `AVGSCENE` / `JMPPLUS` 目标解析出来，就得到剧情场景之间的有向图。这是 Phase 4 流程复刻的静态依据。

## 边

| 指令 | 边类型 | 目标 |
|---|---|---|
| `AVGSCENE`（`0x30`） | `goto` | 特殊字符串区里 `kind=3` 的场景名 |
| `JMPPLUS`（`0x06`） | `call` | 特殊字符串区里 `kind=2` 的函数引用，如 `SCR0183::Func_GrandEnd` |

目标解析由 `specs/12` 的 handler 语义支持：`AVGSCENE` 的参数是字节偏移，`base+offset+2` 是 `kind`，`base+offset+4` 是名字。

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
边           529   （goto 502 / call 27）
源节点       228   （正好等于 Scene.tbl 的场景数）
目标节点     226
无出边的场景 2     （LCTEST、SETest，两个测试脚本）
```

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
- 给 Phase 4 的流程复刻提供骨架，不必逐个录屏猜测。

## 不能做什么

- **不做条件求值**：`JF`/`PUSHFLAGVAR` 的分支一律展开为多条边，图中是"可能路径"，不是"必然路径"；
- 不区分同一函数内不同分支的先后顺序；
- `JMPPLUS` 的调用约定（参数、返回值）尚未完全确认，`call` 边只表示"调用关系"。

## 未决

- 是否需要按 `JF` 条件把图拆成"带条件标注"的边；
- `JMPPLUS` 的目标脚本/函数是否需要在图里再展开一层。
