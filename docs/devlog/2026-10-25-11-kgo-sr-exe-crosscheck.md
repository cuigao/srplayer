# D-2026-10-25-11 KGO 与 SR.exe 派发交叉验证

- 状态：完成（节点 4/5）
- 关联阶段：Phase 4 前置（KGO 静态解析）
- 关联规格：`specs/11-kgo-mnemonics.md`
- 关联记录：D-2026-10-25-09、D-2026-10-25-10
- 关联决策：`adr/0006-kgo-parser-scope.md`

## 目标

节点 2/3 的 opcode 表主要来自 TLWiki 文档，只做过语料自洽验证。这一步要从 `SR.exe` 里直接读出 VM 的派发逻辑，确认：

1. 内联操作数（read-ahead）集合；
2. 实际实现的操作码范围；
3. 与文档的差异。

## 定位过程

文档给的旧地址（`0x424804`）在 Steam 版不存在。逐个尝试：

| 尝试 | 结果 |
|---|---|
| 搜 `66 83 F8 10` / `66 3D xx xx`（cmp ax, imm） | 0 命中 |
| 搜 ASCII `SR10` | 1 处，是 .rdata 里的字符串名表，不是加载器 |
| 搜 .rdata 里连续 ≥100 个 `.text` 地址的表 | 命中 `0x637A44`（189 项），但整个文件没有任何代码引用它 → 死数据 |
| 搜 `BA 02 00 00 00`（`mov edx, 2`，文档片段里出现过） | 第 1 处命中 `0x427A51`，即 VM 循环 |

## 派发循环

```text
00427a4b  mov edi, [0x6D4FBC]              ; ip
00427a51  mov edx, 2                       ; 默认操作数长度
00427a56  movzx ecx, ax                    ; 上一指令的返回值 = opcode
00427a59  mov eax, [esi + 0x64]            ; 字节码基址
00427a5c  movzx eax, word ptr [edi + eax]  ; opcode = u16[ip]
00427a60  cmp eax, 0x10
00427a63  jae 0x427a76
00427a65  cmp eax, 1
00427a68  je 0x427a71
00427a6a  add eax, -3
00427a6d  cmp eax, edx
00427a6f  ja 0x427a76
00427a71  mov edx, 6
00427a76  mov dword ptr [ebp - 4], 0
00427a7d  lea eax, [edi + edx]
00427a80  mov [esi + 0x78], eax            ; next ip
00427a83  cmp ecx, 0x40
00427a86  jae 0x427a91
00427a88  mov eax, [ecx*4 + 0x670908]
00427a8f  jmp 0x427a98
00427a91  mov eax, [ecx*4 + 0x670608]
00427a98  test eax, eax
00427a9a  jne 0x427ab2                     ; 调用 handler
```

`0x427B10` 是 `PeekOpcode(ip)`：`mov ax, word ptr [esi + eax]`，边界检查 `ip + 1 < [ecx + 0x44]`。确认操作码是 **16 位字**。

## 结论 1：read-ahead 集合

长度判定等价于：

```text
len = 2
if opcode == 0x01: len = 6
elif opcode - 3 <= 2: len = 6      # 0x03, 0x04, 0x05
```

即 `{0x01, 0x03, 0x04, 0x05}`。`0x06 JMPPLUS` 不在其中，与节点 2 用 258607 条指令反推的结论完全一致。

这一条把"语料自洽"升级为"二进制确认"。

## 结论 2：实现的操作码是 0x00–0x98，共 133 个

两张 handler 表：

```text
0x670908 + op*4   opcode 0x00–0x3F
0x670608 + op*4   opcode 0x40–0xBF     ; opcode 0x40 落在 0x670708
```

注意第二张表的**基址不是表头**：代码用 `[ecx*4 + 0x670608]` 直接索引 opcode，所以 opcode 0x40 的槽位在 `0x670708`。`0x670608–0x670708` 这 64 个 dword 是表前的无关数据。

两张表在文件里都是**明文**，可以直接读出每个 handler 地址：

```text
0x670908 的 64 项中非空 44 个   -> opcode 0x00–0x3F
0x670708 起的 128 项中非空 89 个 -> opcode 0x40–0xBF
44 + 89 = 133
```

133 个 handler 全部落在 `.text`（`0x401000–0x637000`），与 `srkgo opcodes` 的定义数一致。完整映射见 `evidence/logs/2026-10-25-kgo-handlers.txt`。

> 记录一次自查错误：第一次 dump 时我把基址当成了表头，读到 `0x670608` 处的无关数据，误判为"表被加密"，还试图用重定位表反推。后来重新核对 `opcode 0x40 -> 0x670708` 才发现表是明文。教训：`[reg*4 + base]` 的 base 不等于表的第一个元素，当索引不从 0 开始时必须换算。

## 结论 3：与 TLWiki 表的三处差异

| opcode | TLWiki | SR.exe | 处理 |
|---|---|---|---|
| `0x07 CALLFUNC` | 有 | **无 handler** | 从表中删除；跨脚本调用实际走 `0x06 JMPPLUS` |
| `0x2C` `0x2D` `0x2E` `0x3F` | 缺 | **有 handler** | 补进表中，标 `semanticsUnknown` |
| `0x99–0xA4` | 有（标 `[SRTE:Unsupported]`） | **无 handler** | 从表中删除 |

修正后 `srkgo opcodes`：133 项，语料出现 100 项，未出现的 33 项。

## 代码变更

- `kgo_opcode.cpp`：表按 SR.exe 修正（-13 / +4）；
- `KgoOpcode` 新增 `semanticsUnknown`；
- `KgoInstruction::argsKnown` 与 `KgoAnalysis::unknownSemantics` 联动：遇到语义未知的 opcode 时跳过该函数的栈平衡判定，避免误报；
- `srkgo verify` 结果不变（258607 条、0 NOP、0 下溢、0 跳转栈异常）。

## 附带观察

读表顺带看到几个 handler 的明文代码，可直接确认参数语义：

```text
0x76 AVGBGEFFECT   0x42A040
   cmp eax, 5 ; cmovbe ecx, eax ; mov [0x6D56C8], ecx
   -> 模式参数被限制在 0..5，与文档的 6 种效果一致

0x62 AVGBGFADE     0x42AF50
   两次出栈后 call 0x42B720
   -> 确认是两个参数（fade mask、目标背景）

0x7C AVGSONG       0x429D70
   mov [0x6EBB04], eax，随后在 [esi+1] == 0 时操作
   [0x6D0430]/[0x6D0440] 结构
```

## 工具说明

本次分析用 Python + capstone（仅分析用，不进最终栈）：

```text
out/pe_probe.py         PE 头/段表、字节模式搜索
out/pe_disasm.py        capstone 反汇编任意 VA 区间
out/pe_handler_map.py   opcode -> handler 全表 + 关键 handler 反汇编
```

## 遗留问题

- `0x2C/0x2D/0x2E/0x3F` 的语义未知（语料未使用，不影响当前流程复刻）；
- 每个 handler 的具体行为（尤其 `AVGBGEFFECT` 的 6 个模式、`AVGBGFADEINTO` 的配合）仍需逐个阅读 handler 才能确认；
- 部分 handler 会调用 `0x40D510`（`[推测]` 为"从参数栈取一个值"）等 helper，helper 语义尚未整理；
