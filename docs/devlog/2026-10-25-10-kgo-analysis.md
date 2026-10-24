# D-2026-10-25-10 KGO 符号化与栈效应

- 状态：完成（节点 3/5）
- 关联阶段：Phase 4 前置（KGO 静态解析）
- 关联规格：`specs/11-kgo-mnemonics.md`
- 关联记录：D-2026-10-25-09
- 关联决策：`adr/0006-kgo-parser-scope.md`

## 目标

让反汇编从"能读"变成"能懂"：

1. 用参数栈模拟校验 `args` / `repush`；
2. 把字符串偏移、消息索引解析成实际文本；
3. 输出跳转标签；
4. 提供结构化 JSON，供后续流程复刻和差分使用。

## 栈效应模型

文档的 `Repush` 列不含"指令自己新压入的值"，因此：

```text
PUSH        净 +1
其他指令     净 = repush - args
```

模拟时检查三个不变量：

1. 不下溢（栈深 >= args）；
2. 跳转**目标**入口栈深为 0；
3. 函数结束栈为空。

第 2 条起初写错成"跳转指令执行时栈深为 0"，结果报出 94 处"错误"。实际上 `JF`/`JT` 必须先压入条件，跳转时栈深必然 >= 1。改成"检查目标入口"后归零。

## 关键发现：`INCVARALT` 会压回自增后的值

按文档（`Repush 0`）实现，全库 65 处下溢：

```text
PUSHSWAPTWOTHREE  27
PUSHCMPEQ         22
PUSHCMPLE         11
PUSHCMPGT          2
PUSHCMPGE          2
PUSHAND            1
```

下溢集中在"需要 2~3 个操作数但栈上只有 1~2 个"的位置。逐项试改：

| 改动 | 下溢 | 跳转目标栈非空 | 函数结束栈非空 |
|---|---|---|---|
| 文档原样 | 65 | 0 | 0 |
| `INCVARALT` 改 `(1,1)` | **0** | **0** | **0** |
| `PUSHSWAPTWOTHREE` 改 `(2,2)` | 65 | 0 | 0 |
| 6 条比较指令改 `args=1` | 15 | 783 | 86 |
| 前两者一起 | 0 | 0 | 0 |
| `INCVARALT` + 比较指令 | 0 | 822 | 93 |

只有 `INCVARALT` 单点修改能让三个不变量同时归零。典型上下文：

```text
PUSH 0
PUSH <index>
INCVARALT      ; 自增，并把新值留在栈上
PUSH 1
PUSHADD
PUSHEVAL
```

`DECVARALT` 在本语料中未出现，按同族暂记 `(1,1)`（`[推测]`）。

## 符号化

`analyseKgoFunction` 在栈模拟时保留 `PUSH` 的常量值，于是消费指令能拿到实际参数：

```text
  132  40 00   AVGMSG   ; msg[1] "库里斯。你那边现在也正下着雨吗？"
  9820 30 00   AVGSCENE ; scene "a03" at +0
  1662 06 00   JMPPLUS  ; call SCR0183::Func_GrandEnd
```

规则：

| 指令 | 注解 |
|---|---|
| `AVGMSG` | `msg[N] "…"`（1 基索引） |
| `AVGSCENE` | `scene "名字" at +偏移` |
| `JMPPLUS` | `call SCR####::Func_xxx` |
| `AVGBGM` | `NN.bgm` |
| `AVGSE` | `NNN.wav (se)` |
| `AVGVOICE` | `NNNNNN.wav (voice)` |

其余指令暂时只显示原始操作数。

`AVGSCENE` / `JMPPLUS` 的参数是**特殊字符串区内的字节偏移**，所以解析器现在同时保存每条特殊字符串的 `offset` 与 `size`（`KgoSpecialString::offset/size`）。

## 修掉一个自己引入的 bug：UTF-8 截断

第一版按 **字节** 截断消息文本（40 字节），把中文字符切成半个，产出非法 UTF-8，`json.load` 直接报错。改成按 UTF-8 字符边界截断后正常。

## JSON

```text
srkgo dump-json <script.kgo|pak> [entry] [-o file]
```

结构：

```text
format        "srkgo/v1"
header        tag / fileSize / scriptNumber / buildTime(Iso) / headerSize / counts
scenes[]      name scriptNumber handle sceneId sceneGroup sceneIdAlt sceneExtra
specialStrings[] kind kindName offset text
messages[]    index(1 基) text
functions[]   name codeOffset codeSize blockSize instructionCount complete
              jumpTargets[] problems[]
              instructions[] offset size opcode name args repush depth
                             operand target label note
```

`scr0001` 实测：1013 条指令、0 problems，`json.load` 通过。

## 工具

```text
srkgo disasm    ... 增加 L<offset>: 标签、栈深无关的行内注解
srkgo dump-json ... 新增
srkgo verify    ... 增加 underflow / jump stack 两项统计
```

## 测试

```text
srkgo_test
  - PUSH + AVGMSG 解出 msg[1] "hello"
  - PUSH + AVGSCENE 解出 scene "s02"
  - PUSH/INCVARALT/PUSH/PUSHCMPGT/POP 不下溢且栈平衡
  - 空栈 AVGMSG 必须报下溢
srkgo verify
  - 全库：下溢 0、跳转目标栈非空 0、NOP 0、未定义 0
```

## 遗留问题

- 除 `AVGSCENE`/`JMPPLUS` 外，多数指令的参数含义仍只有文档来源；
- `AVGSONG` 的 `EventNum*100 + SongNum` 编码还没验证；
- `Scene.tbl` 头部 16 字节、场景记录 `handle`/`0x12`/`0x14` 仍未解；
- JSON 体量较大（含全部消息与指令），后续可能需要 `--no-messages` 之类的裁剪选项。
