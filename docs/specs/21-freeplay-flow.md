# 21 Free Play 完整流程

- 状态：完成（静态）；结果 UI 图集/部分字段仍 `[未决]`
- 关联：`specs/19`、`specs/20`、`reference/addresses.md`
- 证据标记：`[静态]` / `[实测]` / `[推导]` / `[未决]`

## 1. 入口 `0x4032F0`

参数（thiscall + 栈）：

```text
[ebp+08]  歌曲 id/路径
[ebp+0C]  难度
[ebp+10]  Auto 标志
[ebp+14]  附加参数（写入 +284h）
[ebp+18]  out1（清零）
[ebp+1C]  out2（清零）
[ebp+20]  out3（清零）
```

初始化 `TMusicUnit [0x6D0458]`：

```text
+25C = [0x6C3D0C]
+260 = [0x6C3CF4]
+264 = [0x6C3CF8]
+268 = 难度
+270 = [0x6C3D04]
+274/+275 = [0x6C3D08]
+26C = 1 if [0x6D0406] else Auto 参数
+280 = [0x6D0405]
+284 = [ebp+14]
```

然后：

```text
0x447480(song, music)         ; 加载谱面/音频
0x432B70
0x432C60([app+24] = 0)        ; 清视图委托
0x432D30([app+28] = 0x44E730) ; 装 music 委托
0x422860                      ; 全局 mode = 4
0x432A40                      ; 跑主循环
读 [+2D58] 气槽 / [+2D5C] 分数 / [+2D6C]
```

## 2. music 状态机 `0x44E730`

`[music+138h]` 1..7，跳表 `0x44EEF0`：

| 状态 | 地址 | 行为/转换 |
|---:|---|---|
| 1 | `0x44E8A5` | 开场：`+140` 计数到 `0x15`（21 tick），显示 `[+150..]`，缩放 `+A0` → 2 |
| 2 | `0x44E9F5` | `0x452380` 跑 track 1；返回 0 继续，返回 1 → 3，音频 `play`，清键/时间/气槽 |
| 3 | `0x44EA9A` | 演奏：`delta>0` → `0x44F250`；`0x451870`；流结束 → 4 |
| 4 | `0x44EB5C` | `0x452410` 跑 track 3；完成后：气槽 ≥ `0x28` → 5；否则显示失败文本 → 6 |
| 5 | `0x44EBF4` | 结算/歌词淡出 → 交还菜单 |
| 6 | `0x44ECF2` | `0x4524A0` 倒计时/输入：1=重开（回 3 + seek(0)+play），0=继续（到 5） |
| 7 | `0x44EDBD` | 清理 `0x420FB0` |

## 3. 开始/结算事件轨

### `0x452380`（state 2，track 1）

```text
while [+2D74] >= 0
  and [+2D74] < [+2D7C]
  and event.time <= [+1B34]:
      0x4521F0/0x452210(1)
[+1B34] = [form+328]
[+1B30] = [form+328] * 88.1
返回 1 if [+2D74] < 0 else 0
```

即播放轨道 1 的 BGA/影片 cue，直到轨结束。

### `0x452410`（state 4，track 3）

同结构，但上界 `[+2D84]`、`0x452210(3)`。
播放轨道 3 的 cue，结束后进入结算判断。

## 4. 结算/重试 `0x4524A0`

```text
drain DInput
for each pressed key:
    0x15 / 0x39 / 0x1C -> retry = 1
    0x31 / 0x01        -> continue = 0
if input: return retry(0/1)

[+140] += delta
sub = [+13C]
if sub == 0:
    if [+140] >= 0x3C and !0x420FB0:
        [+140]=0; [+13C]=1
        show [+128] frame 1; 0x420D20(4)
        return -1
if 1 <= sub <= 0x0A:
    if [+140] >= 0x1E:
        [+140] -= 0x1E; [+13C]++
        show [+128] frame sub
        return -1
if [+140] >= 0x3C and !0x420FB0:
    return 0
return -1
```

含义：

- 无输入时约 **10 秒倒计时**（10×30 tick）；
- `0x15`/Space/Enter = 重试；
- `0x31`/Esc = 继续/退出；
- 返回 1 → state 6 重开；0 → state 5。

## 5. 结果判定

state 4 完成后：

```text
if 气槽 >= 0x28 (40):
    state = 5
else:
    show fail text ([+128] frame 0)
    state = 6
```

气槽 `[+2D58]` 在演奏中 Perfect++ / Miss--，范围 0..59。

## 6. 暂停/中止 `[静态]`

- `[form+88h]`：暂停/冻结标志，step 看到它就跳过输入/更新；
- `[music+2D64h]`：**输入/跳过标志**，不是独立暂停状态；
- `[music+138h]`：状态机。

`0x44E7B7`：

```text
if [+2D64] == 0 and 有键输入:
    [+2D64] = 1
    if state != 3: skip = true
    else:          skip = false
    0x44E6D0()              ; 停止音频/清状态
    hide [+124]             ; 歌词
    clef 回 2
    if skip:
        [0x6D0440+1C] = 2   ; abort 结果码
        [form+88] = 1
        [0x6D0440+20] = 1
    else:
        state = 5
```

`0x44EC94`（state 5）：

```text
if [+2D64] != 0: result = 2 (abort)
else if [+2D58] >= 0x28: result = 0 (clear)
else: result = 1 (fail)
```

所以：

- 开场/启动阶段按键 → 跳过并 abort；
- 演奏中按键 → `+2D64` 置 1，结束到 state 5，结果码 2；
- `[form+88]` 是冻结，不是“暂停菜单”。

## 7. 结果 UI `[静态]`

失败/重试时：

```text
0x420D20(1)
[+128] = SongCount.png
[+12C] = SongCountYN.png
显示 [+128] frame 0
0x420D20(4)
```

- `[+128]`（SongCount）显示倒计时数字帧；
- `[+12C]`（SongCountYN）显示 YES/NO 提示；
- state 6 的倒计时由 `0x4524A0` 驱动。

## 8. 流程图

```text
菜单/选曲
  → 0x4032F0(mode 4)
    → state 1 开场 21 tick
      → state 2 track1 → 完成
        → state 3 演奏
          → 流结束
            → state 4 track3 → 完成
              ├─ 气槽 >=40 → state 5 → 菜单
              └─ 失败 → state 6 倒计时
                    ├─ 重试 → state 3
                    └─ 继续 → state 5
```

## 9. 入口/返回契约

`0x4032F0` 是 7 参数函数（`ret 1Ch`）：

| 参数 | 含义 | 证据 |
|---|---|---|
| `[ebp+08]` | 歌曲 id/路径 | 传给 `0x447480` |
| `[ebp+0C]` | 难度 | 写 `+268` |
| `[ebp+10]` | Auto 标志 | 写 `+26C` |
| `[ebp+14]` | 附加参数 | 写 `+284` |
| `[ebp+18]` | out：分数 | 完成且 `[ebx+1C]==0` 时写 `+2D5C` |
| `[ebp+1C]` | out：`+2D6C` | 完成时写 |
| `[ebp+20]` | out：气槽 | 写 `+2D58`；auto/abort 分支写 `0x3B`/`0` |

返回：

- `0x447480` 失败 → `[ebx+1Ch]=1`，跳过主循环，输出清零；
- 正常完成 → `[ebx+1Ch]==0`，写分数/气槽；
- `[ebx+1Ch]` 的其他值 2/3… 来自线程状态，未完整命名。

## 10. 结果码与菜单

`[0x6D0440+1Ch]`：

```text
0 = clear
1 = fail
2 = abort/skip
```

state 5 结束时：

```text
if [+2D64] != 0: result = 2
else if [+2D58] >= 40: result = 0
else: result = 1
[form+88] = 1
[0x6D0440+20] = 1
```

消费方是外层屏幕状态机/菜单；`0x4032F0` 的 out 指针只返回
分数/气槽/`+2D6C`，不直接返回结果码。

## 11. state 5/6/7 细节

- state 5 逐条淡出 `[+150h..]` 的 19 条文本/UI；
- `[+284] > 0` 时跳过逐条动画（每 tick `[+140]++`）；
- `[+140]` 到 `0x15` 后设置结果码并交还菜单；
- state 6 重试时调用 `0x4525E0` 重置 notes/HUD/气槽/分数/时间；
- state 7 只做清理 `0x420FB0`，正常通关路径不经过。

## 12. 暂停/abort 语义

- 未发现独立“暂停菜单”；
- `[form+88]` 是冻结/交还控制标志，不是暂停 UI；
- 演奏中按键：`[+2D64]=1`，结束到 state 5，结果码 2；
- 开场/启动阶段按键：skip + abort，结果码 2；
- `Esc` 在演奏中是否单独触发 abort 仍 `[未决]`（当前证据是“任意键”路径）。

## 13. 结果 UI 资源 `[静态]`

```text
[+128] = SongCount.png      倒计时数字
[+12C] = SongCountYN.png    YES/NO 提示
```

布局（`assets/ui/original/layout.json`）：

| 元素 | rect | 帧 |
|---|---|---|
| `continue_count` | `240, 60, 800, 227` | 12 帧（`SongCount.png` 800×2724 = 12×800×227） |
| `continue_info` | `232, 240, 816, 426` | 单图 `SongCountYN.png` 816×426 |

- `[+128]` 帧 0 = 失败提示，1..10 = 倒计时数字；
- 第 11 帧用途未逐指令确认（可能是超时/结束）；
- `[+12C]` 是静态 YES/NO 图，不切帧；
- `0x420D20(1/4)` 是结果/倒计时音效或事件。

## 14. Auto/难度字段

| 字段 | 含义 | 状态 |
|---|---|---|
| `+268` | 难度 0/1/2 | `[静态]` |
| `+26C` | Auto 标志 | `[静态]` |
| `+270` | 模式（2=歌词模式） | `[部分]` |
| `+284` | 结果动画快进标志 | `[静态]` |
| `+274/+275` | Auto 子标志 | `[部分]` |

`+270` 的 0/1 语义、`+274/+275` 的差异仍未完全命名。

## 15. 未决

- `SongCount.png` 第 11 帧的用途；
- `+270` 的 0/1 语义；
- `+274/+275` 的 Auto 子类型；
- 演奏中 `Esc` 是否单独 abort；
- 结果码 0/1/2 在外层菜单的具体表现。
