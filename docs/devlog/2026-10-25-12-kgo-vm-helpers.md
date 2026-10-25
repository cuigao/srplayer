# D-2026-10-25-12 KGO VM 参数栈与 handler 参数个数

- 状态：完成（A 阶段第 1 步）
- 关联阶段：Phase 4 前置（KGO 静态解析）
- 关联规格：`specs/12-kgo-vm.md`、`specs/11-kgo-mnemonics.md`
- 关联记录：D-2026-10-25-11
- 关联决策：`adr/0006-kgo-parser-scope.md`

## 目标

节点 4 已经拿到 133 个 handler 地址，但 `args` / `repush` 仍主要来自 TLWiki。这一步要从 handler 代码里直接确认参数栈机制，并用代码校验参数个数。

## 找到 Push / Pop

派发循环里没有直接的栈操作，栈操作在 handler 内部。从 `AVGBGFADE` 的 handler 看到两次 `call 0x40D510`，顺着读下去确认：

```text
Push(value) = 0x40D450
    mov edx, [ecx + 0x11D0]        ; sp
    cmp edx, 0x100                 ; 最多 256 项
    mov [ecx + edx*4 + 0xDCC], eax ; stack[sp] = value
    inc dword ptr [ecx + 0x11D0]

Pop() = 0x40D510
    mov eax, [ecx + 0x11D0]
    dec eax
    mov [ecx + 0x11D0], eax
    mov eax, [ecx + eax*4 + 0xDCC]
```

结论：

- 参数栈向上增长，容量 256；
- 左到右压栈，所以 `Pop()` 先返回最后一个参数；
- 两者都有异常路径（溢出 / 空栈）。

`[推测]` `+0x68` 是字符串/场景表基址（`JMPPLUS` 用它读 `offset+2` 的类型字段），`+0x11CC` 是 `Pop` 的下溢阈值。

## 用 Pop 调用点校验 args

方法：`args` = handler 内 `call 0x40D510` 的不同调用点个数。

结果：133 个 handler 里 120 个与 TLWiki 一致；13 个差异中，2 个是结构性的（`PUSH` 的内联值、`POP` 直接改 sp），其余是文档错误或语料未使用的 opcode。

### 不能这样推 repush

一开始也想用 `call 0x40D450` 的个数推 `repush`，结果出现 20 处"多 1"。原因是 handler 在**错误路径**也会压值（例如 `PUSHIDIV` 除零时压 0），成功路径和错误路径各有一个 `Push` 调用点。

所以 `repush` 继续以 D-2026-10-25-10 的栈平衡判据为准（全库 187 个函数末尾栈为空，0 例外），代码计数只作参考。

## 逐条读出后修正的语义

TLWiki 的 `0x24–0x27` 名称与实际行为不符：

| opcode | 文档名 | 实际行为 |
|---|---|---|
| `0x24` | SETVARALT | `var64[index] = value`（`0x6D3E2C`，64 项） |
| `0x25` | INCVARALT | **读取** `var64[index]` 并压栈，不是自增 |
| `0x26` | DECVARALT | **写** `var8[index] = value`（`0x6D0938`，8 项），**两个参数** |
| `0x27` | PUSHVARALT | 读取 `var8[index]` 并压栈 |

TLWiki 缺的三个 opcode 也读出来了：

| opcode | 行为 |
|---|---|
| `0x2C` | 取 64 位标志位并压 0/1 |
| `0x2D` | 读取第二组 `var8`（`0x6D3F2C`） |
| `0x2E` | 压入全局值 `[0x6D4B50]` |

`0x26` 的 `args` 在代码里改成 2；`0x2C/0x2D/0x2E` 补齐 `args/repush` 并去掉 `semanticsUnknown`。

## 代码变更

- `kgo_opcode.cpp`：`0x26` 改 `(2,0)`；`0x2C` `(1,1)`、`0x2D` `(1,1)`、`0x2E` `(0,1)`；
- 备注里写清 `0x25` 是 getter、`0x27` 读的是另一组数组；
- `srkgo verify` 不变：258607 条指令、0 NOP、0 下溢、0 跳转栈异常、Scene.tbl 228/228。

## 遗留问题

- `0x3F`（`0x429910`，480 字节、16 个调用）语义未解，语料未使用；
- `+0x68` 指向的表、`+0x11CC` 的初值；
- 其余 120 个 handler 的副作用（写哪些全局/字段）还没逐个整理——下一步只挑 Phase 4 需要的那批。
