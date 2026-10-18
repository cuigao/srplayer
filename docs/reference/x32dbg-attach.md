# x32dbg 附加调试流程

- 状态：已实测
- 基线：`SR.exe` 1.0.0.3
- 关联：`reference/addresses.md`、`devlog/2026-10-18-13-clef-animation-binary.md`、`devlog/2026-10-18-14-clef-x32dbg-confirmation.md`

本文记录用 **x32dbg GUI** 附加原版游戏、记录 `TMusicUnit` 谱号字段的操作步骤。
适用于静态分析已定位地址、但还需要动态确认调用频率、`delta`、等级和衰减计数器的场景。

> 只使用 32 位的 `x32dbg`，不要用 64 位的 `x64dbg`。
> 不要用 headless 的 stdin 自动化方式：stdin EOF 会触发 `DbgExit()`，可能连带结束游戏；
> 且 headless 在当前环境中出现过命令队列被 `GUI_PROCESS_EVENTS` 日志占满、无法可靠 `detach` 的问题。

## 1. 地址与寄存器约定

本 build 的 image base 为 `0x400000`，因此：

```text
绝对地址 = 0x400000 + RVA
0x44EAA1 = SR.exe+0x4EAA1
0x44F253 = SR.exe+0x4F253
```

如果实际加载基址不是 `0x400000`，使用 `SR.exe+<RVA>` 形式。

### 关键位置

| 位置 | 含义 | 可用表达式 |
|---|---|---|
| `0x44EAA1` | 调用 `0x44F250` 的 `call` 指令处 | `ebx=delta`，`esi=TMusicUnit*` |
| `0x44F253` | `0x44F250` 序言之后 | `ecx=TMusicUnit*`，`[ebp+8]=delta` |
| `0x44F250` | `0x44F250` 第一条指令 | `ecx=TMusicUnit*`，`[esp+4]=delta` |
| `0x44EF21` | 谱号重绘函数序言之后 | `esi=TMusicUnit*` |

### 容易写错的表达式

`0x44F250` 的入口是：

```asm
0044F250  push ebp
0044F251  mov ebp, esp
0044F253  mov eax, dword ptr [ecx + 0x218]
```

断点停在 `0x44F250` 时，`push ebp` 还没执行，因此：

- `this` 在 `ecx`，不在 `esi`；
- `delta` 在 `[esp+4]`，不在 `[ebp+8]`。

推荐直接在调用点 `0x44EAA1` 记录，或使用序言后的 `0x44F253`。

## 2. 启动与附加

1. 启动游戏，进入 SR03 演奏画面。
2. 运行 32 位 x32dbg。
3. 菜单：**File → Attach**。
4. 在进程列表中选择 `SR.exe`，点击 **Attach**。
5. 附加后游戏会暂停，通常停在 `ntdll` 的 system breakpoint。这是正常现象。

如果附加失败：

- 关闭 x32dbg，右键“以管理员身份运行”；
- 确认游戏和调试器处于相同权限级别；
- 确认使用的是 `x32dbg`，不是 `x64dbg`。

## 3. 确认地址

在 x32dbg 底部命令框输入：

```text
disasm 0x44EAA1
```

应看到类似：

```text
0044EAA1  E8 AA 07 00 00  call 0x44F250
```

如果地址不正确，说明模块基址不是 `0x400000`，改用：

```text
disasm SR.exe+0x4EAA1
```

## 4. 设置断点

在命令框输入：

```text
bp 0x44EAA1
```

或：

```text
bp SR.exe+0x4EAA1
```

打开 **Breakpoints** 标签页，找到该断点，双击或右键 **Edit breakpoint**。

### Log Text

在 **Log Text** 中填入以下内容，不加外层引号：

```text
delta={ebx} level={dword(esi+0x218)} last={dword(esi+0x21c)} counter={dword(esi+0x2b4c)} time={dword(esi+0x1b30)}
```

### Command

在 **Command** 中填入：

```text
run
```

这样每次命中后自动继续，不需要手动按 F9。

### Silent

先不要勾选 **Silent**，确保日志一定出现。
如果断点导致游戏明显卡顿，再勾选 `Silent` 重试。

## 5. 运行与采集

1. 按 **F9** 继续运行。
2. 在 SR03 中正常演奏 10–15 秒。
3. 最好包含：
   - Perfect；
   - Great；
   - 至少一次 Miss 或空拍。
4. 观察 **Log** 标签页，应出现：

```text
delta=1 level=6 last=6 counter=0 time=...
delta=1 level=6 last=6 counter=1 time=...
delta=1 level=6 last=6 counter=2 time=...
delta=1 level=6 last=6 counter=3 time=...
delta=1 level=5 last=6 counter=0 time=...
```

如果游戏每次命中都停住，说明 `Command: run` 没有生效；检查断点属性后重试。

## 6. 安全 detach

采集完成后，在命令框输入：

```text
detach
```

回车。

不要直接关闭 x32dbg，也不要选择 **Terminate**。
如果弹出询问，选择 **Detach**，让游戏继续运行。

## 7. 保存日志

在 **Log** 标签页：

- 右键 → **Save Log...** / **Save log to file**；
- 保存到项目内路径，例如：

```text
build\debug\clef-gui.log
```

如果没有保存菜单，可以：

1. 点击 Log 窗口；
2. `Ctrl+A`；
3. `Ctrl+C`；
4. 粘贴到文本文件。

## 8. 备选断点

### 8.1 函数序言之后

如果调用点断点不命中，改用：

```text
bp 0x44F253
```

Log Text：

```text
delta={dword(ebp+8)} level={dword(ecx+0x218)} last={dword(ecx+0x21c)} counter={dword(ecx+0x2b4c)} time={dword(ecx+0x1b30)}
```

Command：

```text
run
```

### 8.2 谱号重绘

需要确认重绘调用频率时，可另设：

```text
bp 0x44EF21
```

Log Text：

```text
level={dword(esi+0x218)} last={dword(esi+0x21c)} time={dword(esi+0x1b30)}
```

Command：

```text
run
```

该断点可能每帧命中，日志量较大；先只开谱号衰减断点，确认 `delta` 后再决定是否加。

## 9. 记录目标

从日志中确认：

- `delta` 是否恒为 1，还是会出现 2 或其他值；
- `counter` 是否按 `0 → 1 → 2 → 3 → 0` 循环；
- `level` 是否按 `6 → 5 → 4 → 3 → 2` 衰减；
- 一次 Perfect 到 Idle 之间实际有多少次函数调用；
- `time` 的递增与调用次数的关系。

结合 60fps 录屏中“每档约 8 帧”的结果，判断属于：

```text
60Hz 渲染 + 30Hz 谱号逻辑
```

还是其他 tick/帧率组合。

## 10. 故障排查

| 现象 | 处理 |
|---|---|
| Attach 失败 | 以管理员身份运行 x32dbg；确认 32 位目标 |
| `disasm` 地址不对 | 检查模块基址，改用 `SR.exe+<RVA>` |
| 断点完全不命中 | 确认已进入 SR03；确认地址和基址；改用 `0x44F253` |
| 每次命中游戏停住 | 断点 `Command` 未生效，填入 `run` |
| Log 没有输出 | 取消 `Silent`；检查 Log Text 的 `{}` 表达式 |
| 无法 detach | 使用命令框 `detach`；不要 Terminate 或直接关窗口 |
| detach 后游戏仍停 | 切回游戏窗口按一次键；仍无响应则重启游戏 |

## 11. 最小检查清单

```text
[ ] 使用 x32dbg（32 位）
[ ] File → Attach → SR.exe
[ ] disasm 0x44EAA1 能看到 call 0x44F250
[ ] bp 0x44EAA1
[ ] Log Text 已填
[ ] Command 填 run
[ ] F9 运行
[ ] 演奏 10–15 秒
[ ] detach
[ ] 保存 build\debug\clef-gui.log
```
