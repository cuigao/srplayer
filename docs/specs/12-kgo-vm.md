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
- 参数按**右到左**压栈（`ArgN` 先压、`Arg1` 最后压），所以 `Pop()` 先返回 `Arg1`；
- `Push` / `Pop` 各有异常路径（栈溢出 / 栈空）。

### 参数顺序的证据

`PUSHSUB`（`0x17`）handler `0x4291E0`：

```text
call Pop        ; -> esi
call Pop        ; -> eax
sub eax, esi    ; eax = second - first
call Push
```

文档公式是 `Arg2 - Arg1`，所以 `second = Arg2`、`first = Arg1`，即**第一次 `Pop` 得到 `Arg1`**。

`PUSHCMPGT`（`0x18`）handler `0x429210` 同样：`cmp eax, esi; setl` ⇒ `Arg2 < Arg1` ⇒ `Arg1 > Arg2`，与文档一致。

因此 TLWiki 正文的 "Arguments are pushed Left-To-Right" 不适用于本 build：实际是右到左压栈。这条修正也影响了注解代码（取栈顶 = `Arg1`）。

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

`0x3F` 是**释放/清理**：handler `0x429910` 对 4 个对象做 `dec [obj+0x1C]`，计数降到 0 时从映射表里删除（`call 0x47C4A0` / `0x47C240` / `0x47D910`），最后销毁一个字符串对象（`call [0x63748C]`）。它不取参数、不压值（`0/0`），语料未使用。

## 相关全局数组

| 地址 | 大小 | 用途 | 访问指令 |
|---|---|---|---|
| `0x6D3E2C` | 64 × u32 | `var64` | `0x24` 写 / `0x25` 读 |
| `0x6D3E24` | 8 字节 | 64 个标志位 | `0x2C` 读 |
| `0x6D0938` | 8 × u32 | `var8` #1 | `0x26` 写 / `0x27` 读 |
| `0x6D3F2C` | 8 × u32 | `var8` #2 | `0x2D` 读 |
| `0x6D4B50` | u32 | 全局值 | `0x2E` 读 |

## AVG 系列 handler 语义

### `AVGSCENE`（`0x30`，handler `0x429810`）

```text
Pop -> edx                          ; 参数 = 特殊字符串区字节偏移
if ([esi+2] != 0) { [0x6D4FC0] = 1; return; }   ; 中止标志
ecx = [esi+0x68]                    ; 特殊字符串区基址
if (word [ecx + edx + 2] != 3) [0x6D4FC0] = 1   ; kind != 3 视为错误
eax = [esi+0x68] + 4 + edx          ; 名字字符串
push eax; call 0x479980             ; 构造字符串对象
call 0x47C4A0                       ; 按名字查场景
if (场景对象) inc dword [obj + 0x1C]
call 0x426FF0                       ; 进入场景，失败则置 0x6D4FC0 = 1
if ([esi+1] == 0) call 0x4351D0
[esi+0x78] = [0x6D4FBC]             ; next ip
```

`[实测]` 直接确认了三件事：

1. 参数是**字节偏移**（`base + offset`）；
2. 块头 `+2` 是 `kind`，且必须是 `3`；
3. 名字从 `+4` 开始，NUL 结尾。

这与 `srkgo` 的解析模型完全一致。

### `AVGBGM`（`0x8A`，handler `0x42A4C0`）

```text
Pop -> edi                          ; 曲目号
if ([esi+1] == 0) { ... call 0x41A1B0(track) ... }   ; 启动 BGM
[0x6EBAB0] = (edi >= 0 ? edi : -1)
```

`[实测]` 曲目号存在 `0x6EBAB0`，负数记为 `-1`。

### `AVGBGEFFECT`（`0x76`，handler `0x42A040`）

```text
Pop -> eax
cmp eax, 5
cmovbe ecx, eax
[0x6D56C8] = ecx
```

`[实测]` 模式被限制在 `0..5`，与文档的 6 种效果一致，结果存 `0x6D56C8`。

### `AVGFADE` / `AVGBGFADE`（`0x61` / `0x62`）

```text
AVGFADE   0x42AF30: Pop(Arg1) -> push -> call 0x42B720
AVGBGFADE 0x42AF50: Pop(Arg1, mask) -> push -> call 0x42B720
                    Pop(Arg2, 目标背景) -> [0x6D56D0]
```

`[实测]` 两者都汇聚到 `0x42B720`，且都把 `Arg1` 作为参数传入；`AVGBGFADE` 额外把 `Arg2` 写入 `0x6D56D0`，由 `0x42B720` 从全局读取。这与文档 "Arg1=FadeMask, Arg2=目标背景" 一致。

`0x42B720(arg)` 的实际动作：

```text
[0x6D56D4] = [0x6D56E0]      ; 保存当前背景状态
[0x6D56D8] = [0x6D56E4]
[0x6D56CC] = [0x6D56D0]      ; 淡入淡出掩码
[0x6D56DC] = [0x6D56E8]
if ([esi+2] == 0) {
    ecx = arg % 1000
    if ((ecx - 500) <= 0x7F) 置位 [0x6D0958] 里的某一位
}
if ([esi+1] == 0) call 0x4375A0(arg)
[0x6D56EC] = 0
call 0x42B8B0()             ; 启动过渡
[esi+0x74] = 1
```

`[推测]` `arg % 1000` 与 `500` 的比较说明掩码里编码了时长（毫秒），`0x4375A0` 是真正的过渡启动函数。`0x6D56E0/E4/E8` → `0x6D56D4/D8/DC` 的复制是"当前背景 → 上一张背景"，供交叉淡入使用。

### `AVGSONG`（`0x7C`，handler `0x429D70`）

```text
Pop -> eax
[0x6EBB04] = eax                    ; 记录曲目/事件号
if ([esi+1] == 0) {
    [edx+0x1C] = 2
    [eax+0x88] = 1
    [edx+0x20] = 1
    [ecx+0x78] = 0
}
[0x6D3DE0] = 4                      ; VM 状态 = 4
[0x6D4FC1] = 1
[esi+0x74] = 1
```

`[实测]` 这条指令会让 VM 进入状态 `4` 并置两个全局标志，是"脚本切换到音游"的入口。`0x6D3DE0` 既是 VM 上下文地址、也在这里被写成 `4`，说明它是"当前 VM 状态"的一部分（`[推测]`）。

## 未决

- `+0x68` 到底指向什么表（`JMPPLUS` 在 `offset+2` 处读一个 16 位值并与 1 比较）；
- `+0x11CC` 的初值语义；
- `0x42B720` 中 `arg % 1000` 与 `500` 的确切含义（时长编码方式）；
- `AVGBGFADEINTO`、`AVGPLACE`、`AVGCHARONE` 尚未逐行读完；
- 其余 120 个 handler 的副作用（写哪些全局/字段）还没逐个整理。
