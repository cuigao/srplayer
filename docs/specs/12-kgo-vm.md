---
status: verified
confidence: high
evidence: [D-2026-10-25-12]
---

# 12 KGO 虚拟机与 handler

适用范围：Steam `SR.exe` 1.0.0.3。

本文件记录从 handler 代码里直接读出的 VM 结构与指令语义，是 `specs/11-kgo-mnemonics.md` 的补充：11 描述**编码**，本文件描述**执行**。

## 派发与 VM 上下文

派发循环 `0x427A4B`（见 `specs/11`）。VM 上下文对象地址固定为 `0x6D3DE0`，handler 以 `thiscall` 方式接收（`ecx`）。

从 handler 代码中确认的字段：

| 偏移 | 类型 | 含义 | 证据 |
|---:|---|---|---|
| `+0x44` | u32 | 字节码长度（`PeekOpcode` 的边界检查） | `[实测]` |
| `+0x64` | ptr | 字节码基址 | `[实测]` |
| `+0x68` | ptr | 字符串/场景表基址（`JMPPLUS` 用它读 `+offset+2` 的类型字段） | `[推测]` |
| `+0x74` | u8 | 标志位，`AVGSONG` 置 1 | `[实测]` |
| `+0x78` | u32 | 下一条指令的偏移（next ip） | `[实测]` |
| `+0xDCC` | i32[0x100] | 参数栈数组 | `[实测]` |
| `+0x11CC` | u32 | `Pop()` 的下溢阈值 | `[推测]` |
| `+0x11D0` | u32 | 参数栈指针 `sp` | `[实测]` |

## 参数栈

### `Push(value)` = `0x40D450`

```text
mov edx, [ecx + 0x11D0]        ; sp
cmp edx, 0x100
jl  ok                         ; 栈最多 0x100 个值
   ... 抛异常 ...
ok:
mov eax, [ebp + 8]             ; value
mov [ecx + edx*4 + 0xDCC], eax ; stack[sp] = value
inc dword ptr [ecx + 0x11D0]   ; ++sp
```

### `Pop()` = `0x40D510`

```text
mov eax, [ecx + 0x11D0]        ; sp
cmp eax, [ecx + 0x11CC]
jg  ok
   ... 抛异常（栈空）...
ok:
dec eax
mov [ecx + 0x11D0], eax
mov eax, [ecx + eax*4 + 0xDCC] ; return stack[sp]
```

结论：

- 参数栈**向上增长**，最多 256 项；
- 参数按左到右压栈，所以 `Pop()` 先返回最后一个参数；
- `Push` / `Pop` 各有异常路径（栈溢出 / 栈空）。

## 参数个数（args）

方法：`args` 等于 handler 中 `call 0x40D510`（`Pop`）的**不同调用点个数**。

结果：133 个 handler 中，120 个与 TLWiki 的 `args` 一致；剩余 13 个已逐个人工核对，见下。

### `repush` 不能这样推导

`repush` 不能用"数 `call 0x40D450`"得到：handler 在**成功路径和错误路径**都会压值（例如 `PUSHIDIV` 除零时压 0），直接计数会多算。`repush` 仍以 `specs/11` 的栈平衡校验为准——那条判据是"全库 187 个函数末尾栈必须为空"，实测 0 例外。

## 逐条核对后修正的语义

TLWiki 的 `0x24–0x27` 一族名称与实际行为不符：

| opcode | TLWiki 名称 | 实际行为 | args/repush |
|---|---|---|---|
| `0x24` | SETVARALT | `var64[index] = value`，`index <= 0x3F`，数组 `0x6D3E2C` | 2 / 0 |
| `0x25` | INCVARALT | **`push var64[index]`**（读取，不是自增） | 1 / 1 |
| `0x26` | DECVARALT | **`var8[index] = value`**，`index <= 7`，数组 `0x6D0938` | **2** / 0 |
| `0x27` | PUSHVARALT | `push var8[index]`（`0x6D0938`） | 1 / 1 |

`0x2C` / `0x2D` / `0x2E` 在 TLWiki 中缺失，代码可直接读出：

| opcode | 行为 | args/repush |
|---|---|---|
| `0x2C` | 取 `index <= 0x3F` 的标志位（位数组 `0x6D3E24`，`(index>>3)` 字节的第 `index&7` 位），压 0/1 | 1 / 1 |
| `0x2D` | `push var8b[index]`，`index <= 7`，数组 `0x6D3F2C`（与 `0x27` 不同） | 1 / 1 |
| `0x2E` | `push [0x6D4B50]`（全局值） | 0 / 1 |

`0x3F` 未解开：handler `0x429910`，480 字节、16 个调用，语料未使用。

## 相关全局数组

| 地址 | 大小 | 用途 | 访问指令 |
|---|---|---|---|
| `0x6D3E2C` | 64 × u32 | `var64` | `0x24` 写 / `0x25` 读 |
| `0x6D3E24` | 8 字节 | 64 个标志位 | `0x2C` 读 |
| `0x6D0938` | 8 × u32 | `var8` #1 | `0x26` 写 / `0x27` 读 |
| `0x6D3F2C` | 8 × u32 | `var8` #2 | `0x2D` 读 |
| `0x6D4B50` | u32 | 全局值 | `0x2E` 读 |

## 未决

- `+0x68` 到底指向什么表（`JMPPLUS` 在 `offset+2` 处读一个 16 位值并与 1 比较）；
- `+0x11CC` 的初值语义；
- `0x3F` 的行为；
- 剩余 120 个 handler 的副作用（写哪些全局/字段）尚未逐个整理。
