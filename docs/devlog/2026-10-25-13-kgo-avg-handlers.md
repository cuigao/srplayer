# D-2026-10-25-13 KGO AVG handler 语义与参数顺序

- 状态：完成（A 阶段第 2 步）
- 关联阶段：Phase 4 前置（KGO 静态解析）
- 关联规格：`specs/12-kgo-vm.md`
- supersedes: D-2026-10-25-12（其中"参数左到右压栈"的结论错误）
- 关联记录：D-2026-10-25-12、D-2026-10-25-11

## 修正：参数是右到左压栈

D-2026-10-25-12 里写的是"参数按左到右压栈，`Pop()` 先返回最后一个参数"。读 `PUSHSUB` / `PUSHCMPGT` 的 handler 后发现不对。

`PUSHSUB`（`0x17`）handler `0x4291E0`：

```text
call Pop        ; -> esi
call Pop        ; -> eax
sub eax, esi
call Push
```

文档公式是 `Arg2 - Arg1`，所以：

```text
second Pop = Arg2
first  Pop = Arg1
```

也就是说**第一个被压栈的是 `ArgN`，`Arg1` 最后压栈**，`Pop()` 先返回 `Arg1`。TLWiki 正文的 "Arguments are pushed Left-To-Right" 不适用于本 build。

`PUSHCMPGT`（`0x18`）给出同样的结论：`cmp eax, esi; setl` ⇒ `Arg2 < Arg1` ⇒ `Arg1 > Arg2`，与文档一致。

顺带修掉注解代码里的反了的那一行：栈顶（`args.back()`）才是 `Arg1`。

## 读出的 AVG 语义

### `AVGSCENE` `0x30` / handler `0x429810`

```text
Pop -> edx
if ([esi+2] != 0) { [0x6D4FC0] = 1; return; }
ecx = [esi+0x68]
if (word [ecx + edx + 2] != 3) [0x6D4FC0] = 1
push [esi+0x68] + 4 + edx
call 0x479980                     ; 字符串对象
call 0x47C4A0                     ; 按名字查场景
call 0x426FF0                     ; 进入场景
[esi+0x78] = [0x6D4FBC]           ; next ip
```

这条 handler 直接把我们的三个假设全部验证了：

1. 参数是特殊字符串区的**字节偏移**；
2. `+2` 是 `kind`，必须是 `3`；
3. 名字从 `+4` 开始。

### `AVGBGM` `0x8A` / handler `0x42A4C0`

```text
Pop -> edi
if ([esi+1] == 0) call 0x41A1B0  ; 启动 BGM
[0x6EBAB0] = edi >= 0 ? edi : -1
```

### `AVGBGEFFECT` `0x76` / handler `0x42A040`

```text
Pop -> eax
cmp eax, 5
cmovbe ecx, eax
[0x6D56C8] = ecx
```

模式 clamp 到 `0..5`，与文档的 6 种效果一致。

### `AVGSONG` `0x7C` / handler `0x429D70`

```text
Pop -> eax
[0x6EBB04] = eax
if ([esi+1] == 0) { [edx+0x1C]=2; [eax+0x88]=1; [edx+0x20]=1; [ecx+0x78]=0; }
[0x6D3DE0] = 4
[0x6D4FC1] = 1
[esi+0x74] = 1
```

这是"脚本切到音游"的入口：VM 状态置 4，两个全局标志置位。

### `AVGFADE` / `AVGBGFADE`

```text
0x61 AVGFADE   0x42AF30: Pop -> push -> call 0x42B720
0x62 AVGBGFADE 0x42AF50: Pop -> [0x6D56D0]      ; Arg1
                         Pop -> push            ; Arg2
                         call 0x42B720
```

`0x42B720` 内部对参数做 `/1000`、与 `500` 比较等运算，`[推测]` 是在把毫秒换算成淡入淡出的步数。参数具体含义还没定。

## 代码变更

- `kgo_analysis.cpp`：注解取 `args.back()`（`Arg1`），并改正注释。

## 验证

```text
srkgo_test       ok
srkgo verify     185 脚本 / 258607 指令 / 0 NOP / 0 下溢 / 0 跳转栈异常 / Scene.tbl 228 匹配
```

## 遗留问题

- `0x42B720` 参数的确切含义；
- `AVGBGFADEINTO`、`AVGPLACE`、`AVGCHARONE` 未逐行读完；
- `0x3F` 未解；
- 120 个 handler 的副作用未整理。
