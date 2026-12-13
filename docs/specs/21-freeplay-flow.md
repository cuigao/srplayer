# 21 Free Play 完整流程

- 状态：完成（静态）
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
