# D-2026-12-09-12 动态 trace：判定用当前时间窗 [lo,hi]

- 状态：完成（动态）
- 关联：`specs/03-rhythm-rules.md`、`reference/addresses.md`、D-2026-12-09-10
- 结论标记：`[实测]` 为动态日志

## 工具

`SRHOOK_JUDGE_WATCH=1` 时，在第一个 note blit（kind==2）后对
`SR.exe+0x52000`（判定入口 `0x452000`）设 **执行断点**（Dr0，RW=00）。
命中时记录：

```text
self, lane, grade, noteIdx, [self+0x1B30], [self+0x1B38],
noteTime, delta, noteLane, auto
```

注意：执行断点在 VEH 里必须置 `EFlags |= 0x10000`（RF），否则同一指令会
反复触发（第一次跑就踩到了）。

## 实测命中

一次 20s 乱按（30 键轮询）里，真正落在音符上的 3 条：

```text
lane 15  noteTime 755999  now 761168  nowLo 760286  grade 2 (Great)
lane 15  noteTime 888299  now 884648  nowLo 883766  grade 2 (Great)
lane 15  noteTime 1511998 now 1510868 nowLo 1509986 grade 3 (Perfect)
```

按“到当前时间窗最近边界”重算：

```text
case1: note < lo  -> dist = lo - note + 1 = 4288   <= 4704  -> Great ✓
case2: note > hi  -> dist = note - hi    = 3651    <= 4704  -> Great ✓
case3: note > hi  -> dist = note - hi    = 1130    <= 1176  -> Perfect ✓
```

结论：

- `TMusicUnit+0x1B38` 是 **时间窗下界 lo**；
- `TMusicUnit+0x1B30` 是 **时间窗上界 hi**；
- 窗口宽度约 `761168-760286 = 882 words = 10 ms`；
- 判定距离是到 `[lo,hi]` 最近边界的距离，不是到某个单点 `now`。

## 输入延迟

键盘事件是 DirectInput 缓冲事件，在 update tick 里成批处理；判定用的是
这个 tick 的 `[lo,hi]`，**不用**事件自带的 `[edi+8]` 时间戳。

所以：

- 没有“按事件时间回算”的固定补偿；
- 判定被量化到 update tick / 10ms 时间窗；
- 训练器若要 1:1，键输入应按 tick（或 `[lo,hi]`）量化后再判。

这与 D-2026-12-09-10 的静态结论一致。

## 逐帧扫描 trace（更密的证据）

`SRHOOK_JUDGE_WATCH=1` 还会在 `Present` 时读
`[TMusicUnit+lane*4+0x2bd0]`（grade）和 `+0x2b58`（noteIdx），
grade/noteIdx 变化时记 `judge.trace`。

样例（lane 13, noteTime 850499）：

```text
grade 1  dist 8187  (early)     Good
grade 1  dist 5541  (early)
grade 2  dist 2895  (early)     Great   <- 4704 边界
grade 3  dist  633  (early)     Perfect <- 1176 边界
grade 3  dist 3279  (late)
grade 2  dist 5925  (late)      Great
grade 1  dist 9453  (late)      Good    <- 9408 边界
```

其它 lane 的序列同型：

```text
lane 14: 6801/4155/627/2019/4665/8193/10839
lane 15: 8061/5415/1887/759/3405/6933/9579
lane 12: 7934/4406/1760/886/4414/7060/9706
```

结论：

- grade 顺序就是 Good → Great → Perfect → Great → Good；
- 转折点落在 9408 / 4704 / 1176 附近（受 ~33ms 扫描步长限制，
  不能精确到个位）；
- Present 时 `[+0x1B38]` 已被更新为 `[+0x1B30]`（宽度 0），所以
  `judge.trace` 的 dist 比扫描时的真实距离滞后约一步；判定本身仍用
  扫描时的 `[lo,hi]`。

这再次说明 **10ms 是时间切片，不是判定容差**；玩家实际的 Perfect
半宽是 1176 words + 切片/扫描步长，远大于 10ms。

## 备注

- 327 条 `judge.hit` 里 324 条是 `grade=0, noteIdx=-1`（按键时该 lane
  没有音符，函数直接返回），属正常；
- 8 键轮询路径没有被触发（键盘路径已覆盖）。
