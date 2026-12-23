# 21 Free Play 完整流程

- 状态：完成（静态）；结果码消费方已闭合
- 关联：`specs/19`、`specs/20`、`reference/addresses.md`
- 实现契约：`tasks/freeplay-flow.md`
- 证据标记：`[静态]` / `[实测]` / `[推导]` / `[未决]`

## 0. 实现常量快查

| 常量 | 值 | 说明 |
|---|---:|---|
| 逻辑 tick | 1/30 s | 状态/开场/倒计时/演出 |
| 开场 | 60 + 21 tick = 81 tick = 2.7 s | 60 关闭 + 21 开幕 |
| 结果淡出 | 21 tick = 0.7 s | state 5 |
| 倒计时 | 60 + 10×30 + 60 = 420 tick = 14 s | CONTINUE + 9..0 + GAME OVER |
| CLEAR 阈值 | 气槽 ≥ 40 | |
| 气槽上限 | 59（`0x3B`） | |
| 分数上限 | 999,999,999（`0x3B9AC9FF`） | |
| 结果码 | 0=clear / 1=fail / 2=abort | 只影响最高分更新 |
| 分数位 | 9 位，无滚动动画 | 前导零隐藏 |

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
| 1 | `0x44E8A5` | 开场：先等 `[+140]>=0x3C`（60 tick），再 21 tick 幕布/`+A0` 动画 → 2 |
| 2 | `0x44E9F5` | `0x452380` 跑 track 1；返回 0 继续，返回 1 → 3，音频 `play`，清键/时间/气槽 |
| 3 | `0x44EA9A` | 演奏：`delta>0` → `0x44F250`；`0x451870`；流结束 → 4 |
| 4 | `0x44EB5C` | `0x452410` 跑 track 3；完成后：气槽 ≥ `0x28` → 5；否则显示失败文本 → 6 |
| 5 | `0x44EBF4` | 结算/歌词淡出 → 交还菜单 |
| 6 | `0x44ECF2` | `0x4524A0` 倒计时/输入：1=重开（回 3 + seek(0)+play），0=继续（到 5） |
| 7 | `0x44EDBD` | 等 SE 结束→重装 `SongCount`/`(Y/N)`→state 6；本版无 `state=7` 写入 |

转换条件：

```text
1 → 2 : [+140] 到 0x15（21 tick）
2 → 3 : track 1 结束，音频 play
3 → 4 : 音频流结束
4 → 5 : 气槽 >= 0x28
4 → 6 : 气槽 < 0x28
5 → 0 : [+140] 到 0x15（21 tick），写结果码
6 → 3 : 重试键
6 → 5 : 继续键 / 14 s 超时
```

- state 3 的 `0x451870` 自动 Miss 只在 `delta>0` 更新执行；阈值比较上一
  提交时间线窗口 `committedTick`（`loWords`），Auto 音符仍按 `autoTick`
  在任意帧触发（见 `specs/03`、`D-2026-12-19-02`）。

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

tick 是逻辑 tick：1/30 s（state 1 的 81 tick = 2.7 s 可交叉验证）。

```text
drain DInput
for each event:
    if event.pressed:
        0x15 / 0x39 / 0x1C -> retry = 1
        0x31 / 0x01        -> continue = 0
（重复 drain，处理同一帧内多个事件；最后一个匹配生效）
if retry: return 1
if cont : return 0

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
        show [+128] frame [+13C]
        return -1
if [+140] >= 0x3C and !0x420FB0:
    return 0
return -1
```

关键点：

- 输入只在 `[+13C] < 0x0B` 时扫描；到 GAME OVER（帧 11）后按键无效；
- `0x420FB0` = “还有 SE 在播”，倒计时推进要等它结束；
- 帧号就是 `[+13C]`，直接作为 `[+128]` 的 frame；
- 返回 1/0 时立即跳过后面的倒计时。

倒计时时间表（30 Hz）：

| 帧 | 画面 | tick | 秒 |
|---:|---|---:|---:|
| 0 | CONTINUE | 0 | 0.0 |
| 1 | 9 | 60 | 2.0 |
| 2 | 8 | 90 | 3.0 |
| 3 | 7 | 120 | 4.0 |
| 4 | 6 | 150 | 5.0 |
| 5 | 5 | 180 | 6.0 |
| 6 | 4 | 210 | 7.0 |
| 7 | 3 | 240 | 8.0 |
| 8 | 2 | 270 | 9.0 |
| 9 | 1 | 300 | 10.0 |
| 10 | 0 | 330 | 11.0 |
| 11 | GAME OVER | 360 | 12.0 |
| — | 返回 0 → state 5 | 420 | 14.0 |

即 **2 s CONTINUE + 9..0 每秒一个 + 2 s GAME OVER = 14 s**，不是“10 秒”。

按键：

| 键 | DIK | 结果 |
|---|---:|---|
| Y / Space / Enter | `0x15` / `0x39` / `0x1C` | 重试（返回 1） |
| N / Esc | `0x31` / `0x01` | 继续（返回 0） |

重试：`0x4525E0` 重置 notes/HUD/气槽/分数/时间，state=3，
`0x408770(stream, 0)` 从 0 重开流。
继续：隐藏覆盖层 → state 5 → 结果码 1（fail）。

## 5. 结果判定

state 4 完成后：

```text
if 气槽 >= 0x28 (40):
    state = 5
else:
    show fail text ([+128] frame 0)
    state = 6
```

气槽 `[+2D58]` 在演奏中 Perfect++ / Miss--，范围 0..59（上限 `0x3B`）；
分数 `[+2D5C]` 上限 `999,999,999`（`0x3B9AC9FF`）。

## 6. 暂停/中止 `[静态]`

本版**没有暂停菜单**。演奏中的“中止”是**长按 Esc 1 秒**：

```text
[+2D68] = Esc 长按计数
键盘状态数组基址 = 输入对象 +0x18（256 字节 DIK 状态）
Esc = DIK 0x01 -> [对象+0x19]
if [对象+0x19] & 0x80:
    [+2D68] += delta
    if [+2D68] > 0x1E (30 tick = 1 s): abort = true
else:
    [+2D68] = 0

if [+26C] == 2 (Demo):
    任意键 -> abort = true

if abort and [+2D64] == 0:
    [+2D64] = 1
    if state != 3: skip = true
    else:          skip = false
    0x44E6D0()              ; 停流 + 停 SE + state=0
    hide [+124]             ; 歌词
    clef 回 2
    if skip:
        [0x6D0440+1C] = 2   ; abort 结果码
        [form+88] = 1
        [0x6D0440+20] = 1
    else:
        state = 5
```

- `[+2D68]` 在加载时初始化为 1，松键清 0；
- Esc 短按无效，必须持续 ≥1 s；重试画面里 Esc = 继续（单次按下即生效）；
- `[form+88]` 是冻结/交还控制标志，不是暂停 UI；
- `[+274]/[+275]` = Anime 开关（`[0x6C3D08]`）的副本；Anime OFF 时，
  演奏中跳过 `0x450320`/`0x4505B0` 的动画更新，非演奏状态仍执行。

### 6.1 语义小结

- 无暂停菜单；
- 演奏中：**长按 Esc 1 s** → abort；Demo（`+26C==2`）任意键 → abort；
- 开场/启动阶段同样长按 Esc / Demo 任意键 → skip + 立即 abort；
- 重试画面里 Esc（单击）= 继续；
- `[form+88]` 是冻结/交还控制标志。

## 7. 结果 UI `[静态]`

失败时（state 4 末尾）：

```text
0x420D20(1)                  ; SysSEOK
[+128] = SongCount.png       ; 12 帧
[+12C] = SongCountYN.png     ; 单图
[+128] 显示 frame 0
```

覆盖层内容（逐帧截图确认）：

| 帧 | 内容 |
|---:|---|
| 0 | `CONTINUE` |
| 1..10 | `9 8 7 6 5 4 3 2 1 0` |
| 11 | `GAME OVER` |

- `[+12C]` = `(Y/N)`，静态不切帧；
- 覆盖层在游戏画面上方，HUD/分数/气槽保持显示；
- CLEAR 路径不显示覆盖层，直接 state 5 淡出；
- 重试/继续时隐藏 `[+128]`/`[+12C]`。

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

失败倒计时时间轴见 `diagrams/continue-countdown.mmd` / `.svg`。

## 9. 入口/返回契约

`0x4032F0` 是 7 参数函数（`ret 1Ch`）：

| 参数 | 含义 | 证据 |
|---|---|---|
| `[ebp+08]` | 歌曲 id/路径 | 传给 `0x447480` |
| `[ebp+0C]` | 难度 | 写 `+268` |
| `[ebp+10]` | Auto 标志 | 写 `+26C` |
| `[ebp+14]` | 附加参数 | 写 `+284` |
| `[ebp+18]` | out1：分数 `[+2D5C]` | 仅 `[ebx+1C]==0` |
| `[ebp+1C]` | out2：`[+2D6C]` 分数位数变化掩码 | 仅 `[ebx+1C]==0` |
| `[ebp+20]` | out3：气槽 `[+2D58]` | `[ebx+1C]` 为 0/1 时写；>1 时 `auto?59:0` |

返回：

- `0x447480` 失败 → `[ebx+1Ch]=1`，跳过主循环；
- `[ebx+1Ch]==0` → 写分数、`+2D6C`、气槽；
- `[ebx+1Ch]==1` → 只写气槽；
- `[ebx+1Ch]>1`（其他退出）→ 气槽写 `auto ? 59 : 0`，分数/`+2D6C` 清零；
- 调用方 `0x4680F1` 传 `difficulty=[0x6C3CFC]`、`auto=[0x6C3D00]`（AutoFree）、
  `+284=0`、out3=NULL。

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

### 10.1 消费方

`[0x6D0440]` 是 `TGameThread` 单例（vtable `0x6845FC`）：

| 偏移 | 含义 |
|---:|---|
| `+0x1C` | 屏幕状态 / 音乐结果码 |
| `+0x20` | 消息循环结束标志 |

播放函数 `0x467F10` 在音乐返回后：

```text
0x432A40()                    ; 音乐消息循环
if [thread+1C] != 0:          ; fail / abort
    停止并释放歌曲，直接返回
else:                         ; clear
    if [0x6C3D00] == 0:       ; 非 AutoFree
        0x468200(score, mask, song)   ; 更新最高分/存档
    进入 0x468023 的选曲循环
```

结论：

- **没有独立的外层 CLEAR/FAIL 画面**；CLEAR/FAIL 只在音乐画面里由
  CONTINUE / GAME OVER 覆盖层表现。
- 结果码的**唯一行为差异**：`0` 才更新最高分，`1/2` 不更新；
  AutoFree 同样不更新。
- 之后统一回到选曲（`[推导]`）：`0x467040` 把线程状态置 0，state 0 的
  委托是 `0x477AF0`（8 键选曲菜单）；`0x4683F0`（state 8）是独立的
  SongScore/Rank 菜单，需要从选曲界面主动进入，不是结算自动跳转。

`0x4032F0` 的 out 指针只返回分数/`+2D6C`/气槽，不直接返回结果码。

`+2D6C` 不是结果码，而是**分数位数变化掩码**：
`0x4517A7` / `0x45214E` 用进位传播求出本次加分改变了哪些十进制位，
初值 `0xFFFFFF`；本模块内没有读取点。

## 11. state 1/5/6/7 细节

### state 1 开场 `0x44E8A5`

```text
[+13C]==0: 等 [+140] >= 0x3C (60 tick)
[+13C]==1: [+140] < 0x15 (21 tick)
    edi = 18 - [+140]
    strip[edi]   frame 1
    strip[edi+1] frame 2
    strip[edi+2] hide
    [+0A0] y = 0x71 - 24*[+140]   ; [+140]>=16 后隐藏
[+140]>=0x15 -> state=2，[+2D74]=[+2D78]（track 1 起点）
```

81 tick = 2.7 s，与复刻程序 `--intro` 默认一致。

### state 5 淡出 `0x44EBF4`

- 每 tick 淡出 `[+150h..]` 的 19 条歌词/UI；
- `[+284] > 0` 时跳过逐条动画（每 tick `[+140]++`）；
- `[+140]` 到 `0x15` 后按 `+2D64`（abort）/气槽设置结果码；
- 置 `[form+88]=1`、`[0x6D0440+20]=1` 交还外层；
- 返回 Song Select 时外层 `0x467F10` 的 `0x46802F` 以 style `0x1B`
  启动 `Windmill` 全屏遮罩过场（见第 15 节，独立于本 state-5 幕布）。

### state 6 重试 `0x4524A0`

见第 4 节。

### state 7 `0x44EDBD`

- 等 SE 播完；
- 重新加载 `SongCount.png`/`SongCountYN.png`，显示 frame 0；
- 设置 state=6；
- **本版没有任何写入 `state=7` 的路径**，属死代码/预留。

## 12. 结果 UI 资源 `[静态]`

```text
[+128] = SongCount.png      240, 60, 800×227    12 帧
[+12C] = SongCountYN.png    232, 240, 816×426   单图
```

| 元素 | rect | 尺寸/帧 |
|---|---|---|
| `continue_count` | `240, 60, 800, 227` | `SongCount.png` 800×2724 = 12 × 800×227 |
| `continue_info` | `232, 240, 816, 426` | `SongCountYN.png` 816×426 |

帧内容：0=`CONTINUE`，1..10=`9..0`，11=`GAME OVER`；
`SongCountYN` = `(Y/N)`。

音效：

```text
0x420D20(1) = SysSEOK     失败时
0x420D20(4) = SysSEErr    倒计时开始（帧 1）
0x420FB0    = 有 SE 在播；倒计时推进前要等它结束
```

SE 表 `0x6704E0`：1 `SysSEOK`、2 `SysSEPage`、3 `SysSEAttention`、
4 `SysSEErr`、5..10 `SysSEClick01..06`、11..14 `SysSERain01..04`。

## 13. 字段/资源映射

| 字段 | 含义 | 状态 |
|---|---|---|
| `+268` | 难度：0=Normal、1=Hard、2=Easy（来自 `[0x6C3CFC]`） | `[静态]` |
| `+26C` | 0=普通、1=Auto、2=Demo（任意键中止）；来自 `[0x6C3D00]`（AutoFree） | `[静态]` |
| `+270` | Word 模式：0=WordOFF、1=WordNormal、2=WordHiQuality | `[静态]` |
| `+274/+275` | Anime 开关 `[0x6C3D08]` 的副本；分别 gate `0x450320`/`0x4505B0` | `[静态]` |
| `+284` | 结果动画快进标志 | `[静态]` |
| `+130` | `SongCapAuto.png` / `SongCapDemo.png` 说明牌 | `[静态]` |
| `+2D58` | 气槽 0..59 | `[静态]` |
| `+2D5C` | 分数 0..999,999,999 | `[静态]` |
| `+2D60` | Perfect 连击（<=10，用于计分） | `[静态]` |
| `+2D64` | skip/abort 标志 | `[静态]` |
| `+2D68` | Esc 长按计数（30 tick） | `[静态]` |
| `+2D6C` | 分数位数变化掩码（初值 `0xFFFFFF`；只写不读） | `[静态]` |

Auto/Demo 说明牌：

- `[+26C]==1` → 载入 `SongCapAuto.png`，显示 `[+130]`；
- `[+26C]==2` → 载入 `SongCapDemo.png`，显示 `[+130]`；
- `[+26C]==0` → 隐藏 `[+130]`；
- 位置 `caption`：`512, 60, 256, 72`，2 帧；
- 非 0 时每 15 tick（0.5 s）切换一次帧 → **闪烁**。
- 相位延续：fixture 进入 state 3 前 state 1 累计 82 delta ticks（state 2
  为 0），故 `captionBlinkTicks=7`、`captionFrame=1`；完整运行翻转点为
  fixture 16/46/76（`D-2026-12-19-02`）。

### 配置全局（CONFIGMENU）

按钮名与全局的对应关系（DFM + 0x43B5xx 创建表 + 点击处理）：

| 全局 | 按钮 | 值 |
|---|---|---|
| `0x6C3CD4` | `AutoAdvON` / `AutoAdvOFF` | 1 / 0 |
| `0x6C3D00` | `AutoFreeON` / `AutoFreeOFF` | 1 / 0 |
| `0x6C3CFC` | `RankEasy` / `RankNormal` / `RankHard` | 2 / 0 / 1 |
| `0x6C3D04` | `WordNormal` / `WordHiQuality` / `WordOFF` | 1 / 2 / 0 |
| `0x6C3D08` | `AnimeON` / `AnimeOFF` | 1 / 0 |

`+26C` 的 Auto 参数来自 `[0x6C3D00]`（AutoFree）；
`+270` = `[0x6C3D04]`；`+274/+275` = `[0x6C3D08]`。

Word 模式进一步影响歌词字号：`WordHiQuality(2)` → 72px/4 行，
其余 → 36px/3 行；`WordOFF(0)` 直接不绘制歌词。

#### Option / ConfigMenu 配置界面（已实现，D-2026-12-20-09）

原版界面由 `CfgBack.png`（背景标签/滑轨）与 `CfgParts.png`（按钮/数字/knob/
箭头 atlas）组成，布局与默认值已实测（证据
`docs/evidence/logs/2026-12-20-option-config.txt`）：

| 配置 | 出厂默认 | 原版按钮/控件 | `config.json` `option` 字段 / Reader 参数 |
|---|---:|---|---|
| 难度 | Normal | `RankEasy/RankNormal/RankHard` | `input.difficulty`；菜单启动 `--difficulty`；仅 hard 包由 hard 派生 Normal/Easy |
| Word | Normal(1) | `WordNormal(1)/WordHiQuality(2)/WordOFF(0)` | `word_mode`；菜单启动 `--word hq|normal|off` |
| Anime | ON | `AnimeON/AnimeOFF` | `anime`；菜单启动 `--anime on|off` |
| AutoFree | OFF | `AutoFreeON/AutoFreeOFF` | `auto_free`；菜单启动 `--auto-free 0|1` |
| AutoAdv | OFF | `AutoAdvON/AutoAdvOFF` | `auto_adv`（本版 Reader 无消费点，持久化） |
| 音量 | BGM 70 / VOICE 100 / SE 100 / REAR 90 / Main 100 / Key 100 | 6 个滑块 + 左右箭头 | `bgm_volume`…`key_volume`；Main→`musicVolume`、Key→`sampleVolume`（/100）；BGM/VOICE/SE/REAR 当前无音源，持久化 |
| 显示 | Window | `DispFull/DispWindow` | `window_mode`；`AppSession::setWindowMode` 执行真实窗口/桌面全屏切换（交互态；截图/fixture 保持固定画布） |
| 讯息速度 | 100（saved SR.ini 示例 34） | `SpeedSlider`（慢/快，无数字；反转 `100-value`） | `text_speed` |
| 系统透明度 | 25（saved SR.ini 示例 65） | `MesBoxSlider` + 值 + `CfgMesBox.png` 预览块 | `window_transparency` |
| 自动播放 | 2000（saved SR.ini 示例 1500） | `APlaySlider` + 值 | `auto_play_wait` |
| 画面效果 | Normal | `EffectNormal/EffectSimple` | `effect_mode` |
| 显示位置 | OFF | `PlaceON/PlaceOFF` | `show_place_name` |
| 标准设置 | — | `标准设置` ×3 | 重置 System / Music Action / Adventure 默认值 |

持久化：`loadUserConfig/saveUserConfig` 读写 `option` 块（旧配置无该块时补默认值）；
`saveUserConfig` 合并已有合法 JSON，保留未知顶层/嵌套字段，损坏 JSON 载入回退
出厂默认并在保存时重建，越界/错误类型按字段钳制或回退（`srconfig_test` 边界用例，
D-2026-12-20-16）。菜单中每次修改即时保存，下一次进入 Reader 生效；选择 PLAY 时
`makeReaderArgs` 追加 Word/Anime/AutoFree 参数（`--reader-arg` 在菜单参数之后解析，
可覆盖）。Reader `saveCurrentConfig` 保留未知/option 字段。

难度：原版歌曲包只提供 `charts.hard` 时，Normal/Easy 没有独立 CSV 仍由 hard
按原版 lane 折叠 / Easy 自动规则派生，因此均视为可用；菜单 Rank、Song Select
可用性、`--play` 一次性启动与 Reader 配置难度都保留请求的 Normal/Easy，不再
强制回退到 Hard。Reader 仍只载入 hard 谱面 notes 并施加难度规则；显式
`--difficulty` 保持请求映射（D-2026-12-23-01）。

音量：`Main Sound`（`main_volume`）同步到歌曲流增益 `musicVolume`，
`KeyBoard`（`key_volume`）同步到命中/按键样本增益 `sampleVolume`（均 /100）。
`loadUserConfig` 对带数值 `option.main_volume` / `option.key_volume` 的配置优先
派生有效增益（全量 option 块以 Main/Key 为准），旧配置缺少对应字段时继续使用
`audio.music_volume` / `audio.sample_volume`。`BGM/VOICE/SE/REAR` 属于当前
Free Play 没有声源的菜单/ADV/后置声道，仅持久化；`AutoAdv`、讯息速度、自动播放、
画面效果、显示位置与 Window Alpha（仅 Option 预览块）同样只保存无消费点。
`window_mode` 由 `AppSession::setWindowMode` 在交互会话中执行 1280×720 窗口 /
`SDL_WINDOW_FULLSCREEN_DESKTOP` 切换，Option 修改即时应用并持久化
（D-2026-12-23-01）。

默认 UI pack 含自有 `cfg_back/cfg_parts/cfg_mesbox`；
渲染对照见 `out/config_fresh_orig.png`（无 SR.ini 出厂默认）与
`out/config_orig2.png`（saved SR.ini 配置）对 clone Option 渲染，按钮/滑块/数字/
预览块全部 ≤2 LSB（D-2026-12-20-16）。滑块统一公式 `trackX-1 + floor(position*163/range)`，
速度滑块 position=100-UserTextSpeed（反转）；透明预览块为
`CfgMesBox * (100-t)/100 + paper * t/100`。

连续应用（D-2026-12-20-18）：`srplayer_main` 创建并持有 `AppSession`（SDL 窗口 +
SDL/GL 后端 + Canvas + ImGui），`runSelectApp`/`runReaderApp` 通过参数复用；
Title/Select/Option 与 Reader 之间不再销毁重建窗口或反复 `SDL_Init/SDL_Quit`。
`--renderer sdl|gl` 同时作用于菜单与 Reader；独立直达 Reader/菜单调用仍自动创建
临时会话，`--fixture` 无头路径不创建窗口。`--app-trace <file>` 为测试钩子。交互规则（D-2026-12-20-19）：Title 菜单项
单击触发（`--menu-click` 模拟）；Song Select `EXIT` 返回 Title 主菜单，Title
`Quit` 才退出应用；菜单有 `ui.cursor` 时隐藏系统鼠标指针、Reader 恢复。
无 ImGui 纯游戏路径（D-2026-12-21-01/02）：`--no-imgui` 关闭调试/训练面板，菜单
输入、菜单/Reader 回退文字（`TextRenderer`）与 Reader 全部流程只走 SDL/GL
Canvas；`music-volume/sample-volume/show-notes/draw-score` 等面板控制可由
CLI 传入；`ensureImGui()` 仅在交互调试面板需要时懒创建并记录 `imgui.init`。

## 14. 分数显示 `[静态]`

`0x4517D0` 在每次加分后按当前总分重算 9 位：

```text
for i = 0..8:
    q = score / 10^i
    if i > 0 and q == 0:
        hide digit[i]
    else:
        show digit[i]
        frame = q % 10
```

- **没有逐位滚动/缓动**：数字直接切到新值；
- 前导零隐藏，个位始终显示（score=0 显示 `0`）；
- `+2D6C` 变化位掩码只写不读：本模块内没有动画消费者，
  仅作为 out2 传给 `0x468200`，最终写入存档表 `0x6D0D78`（也无读取点）。

## 15. Free Play 全屏遮罩与加载卡过场 `[静态+实测]`（D-2026-12-23-03/04）

| 方向 | 调用点/行为 | style / 资源 | 旧画面 → 新画面 |
|---|---|---|---|
| 进入 Reader | `0x4032F0` → `0x40352E` `push 0x14; call 0x433340` | `0x14` → `FadeMask07_Swirl.bmp` | 黑屏 → Reader |
| Reader 返回 Song Select | `0x467F10` → `0x46802F` `push 0x1B; call 0x433340` | `0x1B` → `FadeMask14_Windmill.bmp` | Reader 最终关闭幕布帧 → Song Select |
| Title → Song Select | 点击 Free Play 后的菜单加载过场 | `Wait.bmp` 加载卡 → Windmill | Title（crossfade Wait 卡）→ 黑 → Windmill 揭示 Song Select |
| Song Select → Title | EXIT / Esc 返回主菜单 | `Wait.bmp` 加载卡 → Windmill | Song Select（crossfade Wait 卡）→ 黑 → Windmill 揭示 Title |

- `0x433010` 跳表 `0x4332F4` 将 style `0x0D..0x1F` 映射到
  `FadeMask00..18` 共 19 张 BMP；`0x433340` 经 `0x414240`/`0x422AA0`/
  `0x422C00`/`0x497E90`/`0x4998F0` → `0x433010` → `0x422D30`/`0x4230F0`。
- 算法（`0x4231B0` 控制器，duration/speed=100，30Hz tick）：
  `p=0..31` 时 `threshold=p*8`，新画面像素条件 `mask > 255 - threshold`；
  `p>=32` 全显示新画面（约 1.07 s，详见 `specs/20` §12）。
- 加载卡 `Wait.bmp` 由 `0x41cb70` 初始化载入 `[app+0x138]`；目标帧是黑底
  1280×720 上 `(1024,632)` 处的 240×72 卡（原版 BMP 顶部，含 `Now Loading`
  白字、吉祥物、下划线），交叉淡变 `out=(1-f)*old+f*WaitFrame`。
- 实测 tick（本地原版捕获 `out/fade_probe*`、`out/probe_title_exit*`）：
  - Title→Song Select：fade32 + 黑4 + Windmill32；
  - Song Select→Title：fade16 + 黑3 + Windmill16（返回路径进度 2×）；
  - Song Select→Reader：fade32 + 黑19 + Swirl32；
  - Reader→Song Select：关闭幕布后 Windmill32（无加载卡）。
- 遮罩为 1280×720 8-bit grayscale BMP：Swirl 54..255 中心亮；
  Windmill 0..255、水平中线全 255、八叶径向锯齿；`Wait.BMP` 为 240×352
  24-bit RGB，仅顶部 240×72 卡参与加载目标帧。`default` 包使用项目自有公式
  生成的等价 PNG 与自有 240×72 加载卡；`original` 包仅本地导入原版 BMP。
- Title 菜单按下特效：`TitlePressState` 独立于悬停焦点；按下项持续画 frame2
  绿色到松开（拖出仍保持绿色），同项松开才触发动作并清除绿色，别处松开取消；
  `loading.start` 在松开后（D-2026-12-23-05）。
- 复刻契约：交互式菜单/Reader 共用 `AppSession` 的遮罩/加载纹理；Title→
  SongSelect、SongSelect→Title 与 SongSelect→Reader 先做 Wait 卡 crossfade、
  黑场，再以 Windmill/Swirl 揭示目标；Reader 入口 Swirl 从黑底揭示；flow
  Done/Esc 返回在 present 前捕获最终关闭幕布/Reader 帧，present 后以 Windmill
  揭示 resumed Song Select。`--fixture`/`--screenshot`/`--calibrate`/
  `--menu-shot`/`--menu-auto-quit`/`--menu-tick` 跳过或禁用过场保持确定性。
  证据：`docs/devlog/2026-12-23-03-freeplay-fade-masks.md`、
  `docs/devlog/2026-12-23-04-freeplay-loading-transitions.md`。

## 16. 音频流时长与 EOF 安全（D-2026-12-24-01）

- 有真实音频流时，Reader 的逻辑曲长 `duration` 以 `audio.durationSeconds()`
  为准；`max(10, 最后音符 time + 2)` 仅用于无音频 `--no-audio`/未加载音频
  的回退路径（fixture 仍按 fixture 帧/状态驱动）。
- `AudioClock` 的 44100Hz/16-bit WAV 在 EOF 时 `cursor == frameCount` 且
  `playing=false`；Reader 不得在 EOF 反复调用 `audio.play()`：若
  `positionSeconds >= duration - 0.001` 或 `>= audio.durationSeconds()-0.001`
  则结束播放，随后 `view.timeSeconds >= duration` 将时间钳制到曲长并触发
  `streamEnded`，进入 Track3/Fade/Done。
- 示例曲 `data/songs/demo`：原 `audio/song.wav` 仅 8.0 秒而谱面最后音符在
  9.999989 秒，旧逻辑 `duration=max(11.999989, 8.0)` 导致 8.0 秒 EOF 处无限
  重播卡死；已将音频补到 12.0 秒（44100Hz mono 16-bit，529200 帧，尾段重复
  稳定秒段）并加入 EOF 防护。回归脚本 `tools/analysis/demo_audio_verify.py`
  用真实音频跑 demo 至 `flow: done, result 0`。

## 17. 全屏/放大呈现过滤（D-2026-12-24-02）

- 原版曲目画面是固定 1280×720 软件 framebuffer → 1280×720 `tex1` →
  D3D9 单个 quad；clone 同样按 1280×720 逻辑画布合成，因此全屏必然是
  1280×720 画面源放大。D-2026-12-24-03 动态确认原版 Full 为 D3D9
  `Reset(Windowed=0)` 独占 1280×720 显示模式（初始 CreateDevice 仍窗口化
  1280×720；显示模式/桌面从 1920×1080 变为 1280×720），游戏侧仅以点采样
  1:1 输出 1280×720，最终放大由 GPU/显示器 scaler 完成且无法软件截屏。
  clone 决定保留桌面原生全屏 + 显式双线性算法放大，不切换系统显示模式。
- GL 后端放大的可替换软缩放（D-2026-12-24-04）：`--scale-filter
  bilinear|sharp|fsr1|bicubic`（默认 `bilinear`，保持原直绘路径与跨后端
  parity）。非 bilinear 时先画到 1280×720 FBO，再由单 pass shader 输出到
  输出分辨率（保留 1:1 窗口不变）：`sharp` 为 sharp-bilinear-simple 整数
  prescale（分数倍等同整帧双线性，2×/3× 最近邻清晰，成本≈bilinear）、
  `fsr1` 为 EASU 12-tap 边缘自适应（画质最高但 Iris Xe 1080p 开销约 2×）、
  `bicubic` 为 Catmull-Rom 4×4（16 taps）。性能/画质数据见
  `docs/devlog/2026-12-24-04-scale-filter-pipeline.md`。
- 输出尺寸恰好 1280×720（默认窗口态、`--screenshot`/`--menu-shot` 像素基线）
  保持最近邻采样，不改谱号等内部最近邻缩放与像素对照。
- 输出尺寸不是 1280×720（`SDL_WINDOW_FULLSCREEN_DESKTOP` 或缩放窗口）时：
  - SDL 后端每帧由 `AppSession::beginFrame` 读取 `SDL_GetRendererOutputSize`，
    设置 `SdlCanvas::setLinearScaling(true)`；`SdlCanvas::copy` 与
    `drawLyricOverlay` 对所有纹理（UI/遮罩/加载卡/歌词 overlay）调用
    `SDL_SetTextureScaleMode(..., SDL_ScaleModeLinear)`；
  - GL 后端纹理本身使用 `GL_LINEAR`，`GlCanvas::drawLyricOverlay` 在
    viewport scale != 1 时把歌词 overlay 纹理由 `GL_NEAREST` 切到 `GL_LINEAR`；
  - 尺寸或过滤变化时 `--app-trace` 写入
    `window.scale output=<W>x<H> filter=linear|nearest`（只在变化时写一次）。
- 测试钩子 `--window-size <W>x<H>`（`srplayer` 菜单与 Reader）覆盖初始窗口/
  backbuffer 尺寸，仅用于截屏验证；正常 Window/Full 切换与逻辑不变。
- 回归 `tools/analysis/fullscreen_scale_verify.py`（接入
  `fixture_verify.py --pixel`）：Reader 1280×720/1600×900 双后端截图与
  trace、SDL/GL 放大 parity（max=1）、放大帧与双线性/最近邻上采样对比、
  以及真实持久化 `window_mode=false` 桌面全屏 trace
  （1920×1080 -> `window.scale output=1920x1080 filter=linear`）。
