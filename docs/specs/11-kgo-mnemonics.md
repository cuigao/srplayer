---
status: verified
confidence: high
evidence: [D-2026-10-25-09]
---

# 11 KGO 指令编码

适用范围：Steam `SR.exe` 1.0.0.3，`<GAME_DIR>/Script_Cn.pak` 的 185 个脚本、187 个函数块、258607 条指令。

来源分层：

- **名称 / 参数个数 / Repush**：来自 TLWiki `.kgo` mnemonics 表（`[文档]`）；
- **内联操作数长度 / 跳转语义**：由真实语料重新推导并交叉验证（`[实测]`）；
- **操作数含义**：只有 `AVGSCENE`、`JMPPLUS` 已由语料确认（`[实测]`），其余仍是 `[文档]`。

## 编码

```text
每条指令：
  u16 opcode（小端）
  [可选] 4 字节小端有符号内联操作数
```

只有 4 条指令带内联操作数：

| opcode | 指令 | 操作数 |
|---|---|---|
| `0x01` | `PUSH` | 有符号立即数 |
| `0x03` | `JMP` | 相对偏移 |
| `0x04` | `JF` | 相对偏移 |
| `0x05` | `JT` | 相对偏移 |

### 与文档的差异：`0x06 JMPPLUS` 没有内联操作数

TLWiki 把 `JMPPLUS` 列为 read-ahead DWORD。实测**否**：它在 Steam 版里从参数栈取值，指令本体只有 2 字节。

判定依据（三种候选逐一跑全库）：

| JMPPLUS 操作数 | 未定义操作码 | 越界跳转 | 跳转未落在指令边界 | NOP 数 |
|---|---|---|---|---|
| 0 字节 | 0 | 0 | 0 | 0 |
| 2 字节 | 0 | 15 | 0 | 337 |
| 4 字节 | 3 | 17 | 3 | — |

只有 0 字节版本完全自洽。

### 跳转语义

```text
target = 指令起始偏移 + 有符号操作数
```

实测 825 条跳转（JMP/JF/JT）全部落在函数内的指令边界上，0 例外。

注意这与"跳到下一条指令"的写法一致：

```text
03 00 06 00 00 00    JMP +6   ; 指令长度 6，等价于 no-op
```

## 验证方法

正确性判据不是"能读完"，而是以下四条同时成立：

1. 每个函数块的线性反汇编**恰好**消耗 `codeSize` 字节；
2. 所有跳转目标落在指令边界；
3. 不出现未定义操作码；
4. 不出现 `NOP`（编译器从不生成 `NOP`）。

第 4 条是最强的判据。对操作数长度做变异测试：

```text
基准（PUSH/JMP/JF/JT=4, JMPPLUS=0）   258607 条指令   0 NOP   0 未定义   0 越界
JF 改为 2 字节                        258944 条       337 NOP
JMP 改为 2 字节                       259095 条       485 NOP   3 个未定义
PUSH 改为 2 字节                      349824 条       88738 NOP
```

`JF` 改为 2 字节时产生的 337 个 NOP 正好等于 `JF` 的出现次数（337）——因为其操作数高 2 字节是全 0，被误读成 `NOP`。这解释了为什么"字节消耗恰好"本身不足以验证编码，必须同时检查 NOP 与跳转边界。

## 语料覆盖

```text
定义操作码 142 个（0x00–0xA4 中除去 23 个空洞）
语料实际出现 100 个
未定义空洞 0x0C 0x0D 0x11 0x12 0x2C–0x2F 0x31–0x3F，语料中未出现
```

高频指令：

```text
PUSH        93927
AVGMSG      50890
AVGNEXT     29277
AVGCLR      27876
AVGCRLF     23077
AVGVOICE     8706
AVGCHARONE   6437
AVGPAUSE     3326
```

自洽性交叉检查：

- `ENDSCRIPT` 出现 187 次，等于函数块数 187；
- `AVGSCENE` 出现 300 次，等于 `kind=3` 特殊字符串条数 300；
- `JMPPLUS` 出现 15 次，等于 `kind=2` 特殊字符串条数 15；
- `JT`（`0x05`）在本语料中从未出现，其编码仍未实测。

## 栈效应

文档的 `Repush` 列不包含"指令自己新压入的值"，因此栈效应要按指令区分：

```text
PUSH          净 +1（压入操作数）
其他指令       净 = repush - args
```

用这个模型做线性栈模拟，并检查三个不变量：

1. 任何指令执行前，栈深不小于 `args`（不下溢）；
2. 任何跳转**目标**入口的栈深为 0（编译器不跨越基本块携带栈值）；
3. 函数结束栈为空。

全库结果：

```text
下溢            0
跳转目标栈非空    0
函数结束栈非空    0
```

### 修正：`INCVARALT`（`0x25`）会压回自增后的值

文档标 `Repush 0`。按文档实现时全库出现 65 处下溢，集中在 6 条指令：

```text
PUSHSWAPTWOTHREE 27   PUSHCMPEQ 22   PUSHCMPLE 11
PUSHCMPGT 2           PUSHCMPGE 2    PUSHAND 1
```

把 `INCVARALT` 改成 `(args=1, repush=1)` 后，三个不变量同时归零，且其余任何单项改动（`PUSHSWAPTWOTHREE` 改 2、比较指令改 1）都会破坏跳转目标的栈平衡。

典型上下文：

```text
PUSH 0
PUSH <index>
INCVARALT      ; 自增并留下值
PUSH 1
PUSHADD        ; 两个操作数都在
PUSHEVAL
```

`DECVARALT`（`0x26`）在本语料中未出现，按同族处理为 `(1,1)`，标记 `[推测]`。

## 已确认的操作数含义

### `AVGSCENE`

```text
PUSH <offset>
AVGSCENE
```

`offset` 不是索引，而是**特殊字符串区内的字节偏移**，且必须指向 `kind=3`（场景名）的块。

验证：300/300 全部命中 `kind=3` 块起始偏移；0 例外。例如 `scr0002` 的特殊字符串区为 4 个 11 字节块，`AVGSCENE` 的参数正好是 `0/11/22/33`。

### `JMPPLUS`

```text
PUSH <offset>
JMPPLUS
POP
```

`offset` 是特殊字符串区内的字节偏移，指向 `kind=2`（函数引用，如 `SCR0183::Func_GrandEnd`）的块。指令从栈上取目标，并把返回值压回栈（文档 `Repush 1`），随后编译器生成 `POP` 丢弃返回值。

验证：15/15 全部命中 `kind=2` 块起始偏移。

`CALLFUNC`（`0x07`）在本语料中一次都没出现，跨脚本调用实际走 `JMPPLUS`。

## 指令表

`args` = 从参数栈弹出的个数；`repush` = 压回个数；`operand` = 内联操作数字节数；`count` = 当前语料出现次数。

| opcode | 名称 | args | repush | operand | count |
|---|---|---|---|---|---|
| `0x00` | NOP | 0 | 0 | 0 | 0 |
| `0x01` | PUSH | 0 | 0 | 4 | 93927 |
| `0x02` | POP | 1 | 0 | 0 | 307 |
| `0x03` | JMP | 0 | 0 | 4 | 488 |
| `0x04` | JF | 1 | 0 | 4 | 337 |
| `0x05` | JT | 1 | 0 | 4 | 0 |
| `0x06` | JMPPLUS | 1 | 1 | 0 | 15 |
| `0x07` | CALLFUNC | 1 | 1 | 0 | 0 |
| `0x08` | PUSHEVAL | 0 | 1 | 0 | 291 |
| `0x09` | PUSHSWAPTWO | 2 | 2 | 0 | 0 |
| `0x0a` | PUSHEVALTWO | 1 | 2 | 0 | 0 |
| `0x0b` | PUSHSWAPTWOTHREE | 3 | 3 | 0 | 173 |
| `0x0e` | ENDSCRIPT | 1 | 0 | 0 | 187 |
| `0x0f` | ENDSCRIPT2 | 0 | 0 | 0 | 0 |
| `0x10` | PUSHNOT | 1 | 1 | 0 | 178 |
| `0x13` | PUSHMUL | 2 | 1 | 0 | 0 |
| `0x14` | PUSHIDIVZ | 2 | 1 | 0 | 0 |
| `0x15` | PUSHIDIV | 2 | 1 | 0 | 0 |
| `0x16` | PUSHADD | 2 | 1 | 0 | 28 |
| `0x17` | PUSHSUB | 2 | 1 | 0 | 56 |
| `0x18` | PUSHCMPGT | 2 | 1 | 0 | 2 |
| `0x19` | PUSHCMPGE | 2 | 1 | 0 | 3 |
| `0x1a` | PUSHCMPLT | 2 | 1 | 0 | 0 |
| `0x1b` | PUSHCMPLE | 2 | 1 | 0 | 50 |
| `0x1c` | PUSHCMPEQ | 2 | 1 | 0 | 347 |
| `0x1d` | PUSHCMPNE | 2 | 1 | 0 | 8 |
| `0x1e` | PUSHAND | 2 | 1 | 0 | 75 |
| `0x1f` | PUSHOR | 2 | 1 | 0 | 6 |
| `0x20` | SETFLAGVAR | 2 | 0 | 0 | 108 |
| `0x21` | PUSHFLAGVAR | 1 | 1 | 0 | 180 |
| `0x22` | SETFLAGALT | 2 | 0 | 0 | 38 |
| `0x23` | PUSHFLAGALT | 1 | 1 | 0 | 195 |
| `0x24` | SETVARALT | 2 | 0 | 0 | 27 |
| `0x25` | INCVARALT | 1 | 1 | 0 | 65 |
| `0x26` | DECVARALT | 1 | 0 | 0 | 0 |
| `0x27` | PUSHVARALT | 1 | 1 | 0 | 0 |
| `0x28` | OPCODE40 | 2 | 0 | 0 | 0 |
| `0x29` | PUSHSIGNBIT | 1 | 1 | 0 | 0 |
| `0x2a` | ASSIGNEVAL | 1 | 0 | 0 | 118 |
| `0x2b` | PUSHASSIGNEDEVAL | 0 | 1 | 0 | 225 |
| `0x30` | AVGSCENE | 1 | 0 | 0 | 300 |
| `0x40` | AVGMSG | 1 | 0 | 0 | 50890 |
| `0x41` | AVGCRLF | 0 | 0 | 0 | 23077 |
| `0x42` | AVGCLR | 0 | 0 | 0 | 27876 |
| `0x43` | AVGOPEN | 0 | 0 | 0 | 2 |
| `0x44` | AVGCLOSE | 0 | 0 | 0 | 1786 |
| `0x45` | AVGFORCESPD | 1 | 0 | 0 | 79 |
| `0x46` | AVGVNMODE | 1 | 0 | 0 | 329 |
| `0x47` | AVGVNPOS | 2 | 0 | 0 | 155 |
| `0x48` | AVGPAUSE | 1 | 0 | 0 | 3326 |
| `0x49` | AVGNEXT | 0 | 0 | 0 | 29277 |
| `0x4a` | AVGFORCENOSKIP | 1 | 0 | 0 | 478 |
| `0x4b` | AVGVOICE | 1 | 0 | 0 | 8706 |
| `0x4c` | AVGVOLUME | 1 | 0 | 0 | 46 |
| `0x4d` | AVGVOICEPOS | 2 | 0 | 0 | 47 |
| `0x4e` | UNK_78 | 2 | 0 | 0 | 0 |
| `0x4f` | UNK_79 | 1 | 0 | 0 | 0 |
| `0x50` | UNK_80 | 1 | 0 | 0 | 90 |
| `0x51` | UNK_81 | 2 | 0 | 0 | 0 |
| `0x52` | UNK_82 | 1 | 0 | 0 | 0 |
| `0x53` | UNK_83 | 1 | 0 | 0 | 4 |
| `0x54` | AVGSE | 1 | 0 | 0 | 573 |
| `0x55` | AVGSESTOP | 0 | 0 | 0 | 7 |
| `0x56` | AVGSEVOLUME | 1 | 0 | 0 | 6 |
| `0x57` | AVGSEPOS | 2 | 0 | 0 | 18 |
| `0x58` | UNK_88 | 2 | 0 | 0 | 0 |
| `0x59` | UNK_89 | 1 | 0 | 0 | 0 |
| `0x5a` | OPCODE90 | 1 | 0 | 0 | 47 |
| `0x5b` | OPCODE91 | 2 | 0 | 0 | 1 |
| `0x5c` | UNK_92 | 1 | 0 | 0 | 4 |
| `0x5d` | UNK_93 | 0 | 0 | 0 | 0 |
| `0x5e` | UNK_94 | 0 | 0 | 0 | 1 |
| `0x5f` | UNK_95 | 2 | 0 | 0 | 47 |
| `0x60` | UNK_96 | 1 | 0 | 0 | 0 |
| `0x61` | AVGFADE | 1 | 0 | 0 | 26 |
| `0x62` | AVGBGFADE | 2 | 0 | 0 | 1547 |
| `0x63` | AVGFADEWHITE | 1 | 0 | 0 | 20 |
| `0x64` | AVGFADEBLACK | 1 | 0 | 0 | 805 |
| `0x65` | AVGCHARONE | 3 | 0 | 0 | 6437 |
| `0x66` | UNK102 | 2 | 0 | 0 | 501 |
| `0x67` | OPCODE103 | 0 | 0 | 0 | 8 |
| `0x68` | UNK104 | 0 | 0 | 0 | 869 |
| `0x69` | OPCODE105 | 1 | 0 | 0 | 7 |
| `0x6a` | OPCODE106 | 0 | 0 | 0 | 1 |
| `0x6b` | OPCODE107 | 0 | 0 | 0 | 1 |
| `0x6c` | AVGPLACE | 1 | 0 | 0 | 39 |
| `0x6d` | OPCODE109 | 1 | 0 | 0 | 2 |
| `0x6e` | OPCODE110 | 0 | 1 | 0 | 13 |
| `0x6f` | OPCODE111 | 0 | 1 | 0 | 0 |
| `0x70` | OPCODE112 | 0 | 1 | 0 | 0 |
| `0x71` | OPCODE113 | 0 | 1 | 0 | 15 |
| `0x72` | AVGBGFADEINTO | 1 | 0 | 0 | 321 |
| `0x73` | OPCODE115 | 0 | 1 | 0 | 0 |
| `0x74` | OPCODE116 | 0 | 1 | 0 | 0 |
| `0x75` | OPCODE117 | 0 | 1 | 0 | 0 |
| `0x76` | AVGBGEFFECT | 1 | 0 | 0 | 205 |
| `0x77` | OPCODE119 | 0 | 1 | 0 | 0 |
| `0x78` | AVGCHOICE | 4 | 1 | 0 | 31 |
| `0x79` | AVGNOTIFYLOADING | 0 | 0 | 0 | 2 |
| `0x7a` | OPCODE122 | 1 | 0 | 0 | 5 |
| `0x7b` | OPCODE123 | 0 | 0 | 0 | 11 |
| `0x7c` | AVGSONG | 1 | 1 | 0 | 36 |
| `0x7d` | OPCODE125 | 0 | 0 | 0 | 19 |
| `0x7e` | OPCODE126 | 0 | 0 | 0 | 0 |
| `0x7f` | OPCODE127 | 2 | 0 | 0 | 59 |
| `0x80` | AVGPLACESELECT | 0 | 1 | 0 | 19 |
| `0x81` | OPCODE129 | 1 | 0 | 0 | 1 |
| `0x82` | OPCODE130 | 1 | 0 | 0 | 352 |
| `0x83` | OPCODE131 | 1 | 0 | 0 | 195 |
| `0x84` | OPCODE132 | 0 | 0 | 0 | 8 |
| `0x85` | OPCODE133 | 0 | 0 | 0 | 21 |
| `0x86` | UNK134 | 1 | 0 | 0 | 155 |
| `0x87` | AVGMSGPANELVIS | 1 | 0 | 0 | 158 |
| `0x88` | UNK136 | 1 | 0 | 0 | 168 |
| `0x89` | AVGMSGPANELTWOVIS | 1 | 0 | 0 | 173 |
| `0x8a` | AVGBGM | 1 | 0 | 0 | 813 |
| `0x8b` | UNK139 | 0 | 0 | 0 | 699 |
| `0x8c` | UNK140 | 1 | 0 | 0 | 15 |
| `0x8d` | OPCODE141 | 0 | 0 | 0 | 8 |
| `0x8e` | AVGLOOPSE | 1 | 0 | 0 | 46 |
| `0x8f` | UNK143 | 0 | 0 | 0 | 40 |
| `0x90` | UNK144 | 1 | 0 | 0 | 11 |
| `0x91` | AVGMSGPANELX | 1 | 0 | 0 | 43 |
| `0x92` | UNK146 | 0 | 1 | 0 | 34 |
| `0x93` | OPCODE147 | 1 | 0 | 0 | 4 |
| `0x94` | OPCODE148 | 0 | 1 | 0 | 0 |
| `0x95` | OPCODE149 | 1 | 0 | 0 | 45 |
| `0x96` | OPCODE150 | 1 | 0 | 0 | 10 |
| `0x97` | OPCODE151 | 1 | 0 | 0 | 1 |
| `0x98` | OPCODE152 | 1 | 0 | 0 | 2 |
| `0x99` | OPCODE153 | 1 | 0 | 0 | 0 |
| `0x9a` | OPCODE154 | 1 | 0 | 0 | 0 |
| `0x9b` | OPCODE155 | 0 | 0 | 0 | 0 |
| `0x9c` | OPCODE156 | 0 | 0 | 0 | 0 |
| `0x9d` | OPCODE157 | 1 | 0 | 0 | 0 |
| `0x9e` | OPCODE158 | 0 | 0 | 0 | 0 |
| `0x9f` | OPCODE159 | 1 | 0 | 0 | 0 |
| `0xa0` | OPCODE160 | 1 | 0 | 0 | 0 |
| `0xa1` | OPCODE161 | 1 | 1 | 0 | 0 |
| `0xa2` | OPCODE162 | 1 | 0 | 0 | 0 |
| `0xa3` | OPCODE163 | 1 | 0 | 0 | 0 |
| `0xa4` | OPCODE164 | 0 | 0 | 0 | 0 |


## 未验证

- 除 `AVGSCENE` / `JMPPLUS` 外，所有指令的操作数**含义**仍只有文档来源，没有语料或 SR.exe 交叉验证；
- `args` / `repush` 已通过栈平衡校验（唯一例外是 `DECVARALT`，未出现）；
- `JT`（`0x05`）没有样本；
- 文档里 15 条以上 "Unresolved/Unreviewed" 指令的实际作用未知。

## 后续验证

节点 4 会把本表与 `SR.exe` 的 VM dispatch（文档给出的旧版位置在 `0x424804` 附近，Steam 版需重新定位）逐项比对，确认操作码上限与 read-ahead 集合。
