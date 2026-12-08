# D-2026-12-09-10 输入路径与判定分级

- 状态：完成（输入/分级静态确认；动态时钟仍待 trace）
- 关联：`specs/03-rhythm-rules.md`、`specs/06-difficulty-and-input.md`、
  `reference/addresses.md`
- 结论标记：`[实测]` 为反汇编/导入表直接证据，`[推测]` 为解释

## 输入路径 `[实测]`

`SR.exe` 的导入表：

```text
DINPUT8.dll   DirectInput8Create
DSOUND.dll    DirectSoundCreate8 (ordinal 11)
WINMM.dll     timeSetEvent / timeGetTime / timeGetDevCaps
```

主输入是 **DirectInput8 缓冲事件**，不是 GetDeviceState：

```text
0x451CEB  call 0x406040        ; 取缓冲事件（GetDeviceData）
0x451D05  [edi]   = scan code
0x451D05  [edi+4] = pressed
0x451D05  [edi+8] = timestamp
0x451D1A  lane = row(col)
0x451D7F  call 0x452000        ; 判定入口（lane）
```

30 键按扫描码分三行：

```text
0x1E..0x27  A S D F G H J K L ;   +0
0x10..0x19  Q W E R T Y U I O P   +0xA
0x2C..0x35  Z X C V B N M , . /   +0x14
lane = rowBase + table[col]
table[0x670A10] = [0,1,2,3,8,9,4,5,6,7]
```

即：

```text
A=0 S=1 D=2 F=3  G=8 H=9  J=4 K=5 L=6 ;=7
Q..P = 10..19
Z../ = 20..29
```

reader 的 `laneForScancode` 与这张表完全一致。

难度折叠在判定前完成（`0x451D54`..`0x451D78`）：
Normal 把 lane>=8 丢弃，Easy 只接受 2..5。

另有一条 **8 键轮询** 路径（`0x451570`，读 `[dev+0x222..0x233]` 的高位），
边沿触发后直接 `0x452000(lane 0..7)`。`[推测]` 是手柄/第二设备。

## 判定分级 `[实测]`

`0x451BD4` 起：

```text
cmp ebx, 0x498  (1176) -> eax = 3   ; Perfect
cmp ebx, 0x1260 (4704) -> eax = 2   ; Great
cmp ebx, 0x24C0 (9408) -> eax = 1   ; Good
否则                    eax = 0     ; Miss
```

与 `specs/03` 的窗口完全一致。

## 分级后果 `[实测]`

`0x452000` 按 `[esi+lane*4+0x2bd0]`（grade 0..3）走 `0x4521D8` 跳表：

```text
[0x45208A, 0x45208A, 0x452102, 0x452174]
  grade0    grade1    grade2    grade3
  Miss      Good      Great     Perfect
  level 0   level 0   level 4   level 6
  streak--  streak--  score+8   score via 0x451730(3)
```

关键结论：

- **Good 和 Miss 在分数/气槽/谱号上完全同档**（都进 0x45208A）；
- Great 才是“正确但次一级”，加 8 分、谱号 level 4；
- Perfect 走 `0x451730(3)` 的连击计分。

## 判定时间 `[实测-静态]`

`0x4519E2` 算距离用的是当前帧的时间范围：

```text
ebx = distance(note.time, [esi+0x1b38] / [esp+0xc])
```

而不是缓冲事件的 `[edi+8]` 时间戳。事件时间戳只是存到
`[esi+0x1b18]`（视觉/记录用）。也就是说：

- 判定是**帧量化**的：先每帧扫描音符算好每 lane 的最佳 grade，
  按键事件只是消费这个 grade；
- 这与 `specs/03` 的“判定使用帧边界 now_words”倾向一致；
- 训练器若想 1:1，键按下也应量化到 update tick，而不是 SDL 事件瞬间。

## 对 reader

- `laneForScancode` 已与 `0x670A10` 一致；
- `judgeGrade` 已用 1176/4704/9408；
- 需要复核：Good/Miss 的分数/气槽是否完全同档（当前 reader 分开记
  Grade::Good/Miss，但后果应一致）；
- 帧量化：当前 reader 的 key-down 用实时 tick，原版是帧量化，训练器可
  加一个“按 tick 量化输入”的选项。

## 仍未定

- 缓冲事件时间戳是否在别处参与判定（当前看没有）；
- 8 键轮询路径的设备类型（手柄/第二键盘）；
- 动态 trace：输入事件与音频位置的对应已由 D-2026-12-09-12 完成
  （判定用时间窗 `[lo,hi]`，无事件时间补偿）。
- 气槽归零不失败、Auto 不加分已由 D-2026-12-09-11 确认。
