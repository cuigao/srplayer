# D-2026-12-15-06 DInput 事件时间戳 trace 与判定窗口

- 状态：完成（trace 工具 + 原版/ clone 逐 note A/B）
- 关联：`tools/win32/hook/hook.cpp`、`srreplay`、`RhythmJudge`、
  `TimelineClock`、`devlog/2026-12-15-05`
- 结论：`SRHOOK_DINPUT_TRACE=1` 可以安全记录
  `DIDEVICEOBJECTDATA.dwTimeStamp`；原版判定用的是帧时间窗
  `[nowLo, now]`，不是 `judge.hit.delta` 里的 `now`，也不是事件时间戳。

## 工具实现

旧的 `SRHOOK_DINPUT_HOOK` 替换 DirectInput 对象 vtable，导致
`CreateDevice` 返回 `E_INVALIDARG`（D-2026-12-15-05）。现在改为函数入口
5 字节 detour：

- `DirectInput8Create` 返回后，从对象 vtable 取 `CreateDevice` 地址；
- `CreateDevice` 返回后，从设备 vtable 取 `GetDeviceState`（slot 9）、
  `GetDeviceData`（10）、`Poll`（25）地址；
- 这些 MSVC x86 函数的入口都是热补丁序
  `8B FF 55 8B EC`（`mov edi,edi; push ebp; mov ebp,esp`，正好 5 字节），
  复制到 trampoline 后写 `E9`；对象 vtable 不动；
- `HookedDIGetDeviceData` 调用真实函数后记录：

```text
{"op":"dinput.event","ofs":24,"value":128,"stamp":...,"seq":1}
```

`ofs` 是 DIK，`value & 0x80` 为按下，`stamp` 是
`DIDEVICEOBJECTDATA.dwTimeStamp`（与 `tms`/`GetTickCount64` 同一毫秒基准）。

`SRHOOK_DINPUT_TRACE=1` 时才安装 detour；默认不改变输入路径。
`SRHOOK_DINPUT_HOOK` 已删除。

## 事件时间

`out/game-run/dinput_trace2.log`：75 个 lane 键按下/抬起，共 150 条事件。
用 `flow.trace` 的 `(tms, now)` 拟合音频时钟：

```text
now ≈ 88.200 words/ms
事件时间换算到 words 后，note - event = -1397 .. -133，均值 -747
```

与发送记录 `replay_send4.csv` 的 -15.7 .. -1.7 ms 一致
（88.2 words/ms × 15.7 ms ≈ 1385 words）。事件时间本身是准的。

但只用事件时间套 1176/4704/9408 阈值，75 条里只有 66 条 grade 一致，
所以 grade 不是事件时间决定的。

## 判定窗口

`0x4519E2` 的距离是到当前扫描的时间窗，不是单个 cursor：

```text
note < lo  -> dist = lo - note + 1
note > hi  -> dist = note - hi
否则       -> dist = 0
```

其中 `lo = TMusicUnit+0x1B38`（`judge.hit.nowLo`），
`hi = +0x1B30`（`judge.hit.now`）。原来的 `judge.hit.delta` 用的是
`note - now`（hi），所以看起来和 grade 阈值对不上。

用 `[nowLo, now]` 回放：

```text
retry4: 75/75 grade 一致，Perfect 57 / Great 18，score 6267
trace2: 75/75 grade 一致，Perfect 55 / Great 20，score 5541
```

`judge.hit` 现在额外记录 `deltaLo = note - nowLo` 和
`dist = window_distance(note, nowLo, now)`。

边界也由反汇编确认（`0x451BD5`）：

```text
cmp ebx, 498h  ; jg -> 下一档   => dist <= 1176 为 Perfect
cmp ebx, 1260h ; jg -> 下一档   => dist <= 4704 为 Great
cmp ebx, 24C0h ; jg -> 下一档   => dist <= 9408 为 Good
```

clone 的 `rhythm_judge_test` 覆盖了 1176/1177、4704/4705、9408/9409。

## clone 修正

> D-2026-12-16-01 已把 `TimelineClock` 改为精确的
> `needsUpdate`/`window`/`advance` 顺序；以下保留当时的实现记录。

- `TimelineClock::Sample` 新增 `loWords`：Original 模式返回
  `hi = quantize(raw)`、`lo = 上一次扫描的 hi`（窗口 0..3 个量子，
  与 trace 中 `now - nowLo` 的 0/882/1764/2646 一致）；Precise 模式
  `lo = hi = raw`。
- `RhythmJudge::handleKeyWindow(lane, lo, hi)` 按上面的窗口距离判定；
  `handleKey(lane, tick)` 保留为 `lo = hi = tick` 的 Precise/trainer 入口。
- Reader 的 Original flow 分支改用 `judgeLaneWindow(sample.loWords,
  judgeWords)`；Precise 分支不变。
- `srreplay --input` 支持可选的第三列 `lo`：
  `tick,lane,lo`，有 `lo` 时调用 `handleKeyWindow`。

## 逐 note A/B

从原版 `judge.hit` 生成 `tick,lane,lo = now,lane,nowLo`，喂给 clone：

```powershell
python tools\analysis\dinput_event_compare.py out\game-run\flow_retry4.log `
  --emit-input out\tmp-ui\replay_window_retry4.csv
build-cmake\Release\srreplay.exe --song data\songs\SR01 --input out\tmp-ui\replay_window_retry4.csv
```

结果：

```text
retry4: perfect=57 great=18 score=6267  grade mismatches=0/75
trace2: perfect=55 great=20 score=5541  grade mismatches=0/75
```

气槽在 146 s 的 24（36 个 Miss 后 23，差 1 个边界 note）也与 trace 一致。
核对 `flow.trace` 的 gauge 变化：t=145.967 为 24，t=146.834 才降到 23；
146.117 的采样点还没发生第 36 个 Miss，所以 24 是正确值，不是规则差异。

## clone 窗口推导的残余差异

> D-2026-12-16-01 已按原版 update 顺序重写 `TimelineClock`，窗口模型在
> trace2/retry4/clock_pos1 上都是 0 words 差；以下保留为当时的诊断记录。

`TimelineClock` 目前把 `lo` 定义为“上一次量子扫描的 hi”。用 `flow.trace`
逐帧回放这个公式（`tools/analysis/clock_window_compare.py`）：

```text
dinput_trace2: 75/75 命中，窗口与 judge.hit 的 nowLo/now 最大差 2 words
smoke_final  : 5/5，同样 2 words
flow_retry4  : 8/75 grade 会不一致；个别窗口 now-nowLo 达到 3528 words
```

原因：原版的 `lo` 不是“上一次量子扫描”，而是**最后一次设备/流位置采样**
（音频回调/流查询的 play position）；`hi` 是插值后的当前值。
正常运行时窗口多为 882/1764 words；遇到音频 hitch 时 `lo` 会停在旧值，
窗口扩到 2646/3528（30–40 ms）。clone 的 `loWords` 只看量子变化，
hitch 时会把窗口压窄，导致边界 hit 的 grade 差一档。

判定公式本身已经验证：用原版 `judge.hit` 的真实 `nowLo/now` 喂 clone，
两次 run 150/150。尚未闭环的是 **clone 自己生成 lo/hi 的时钟链**。
下一步应把 `AudioClock` 拆成：

- `lastPlayPositionTicks()`：最后一次回调/流查询的 play position → `lo`；
- 插值 `playPositionTicks()`：当前播放位置 → `hi`；
- `TimelineClock::sample(loRaw, hiRaw, delta)` 用两者组成窗口。

在此之前，clone 的 Legacy 窗口在无 hitch 时与 2 words 一致；有 hitch 时
可能差一档，不能宣称完全 1:1。

## 测试

- `tests/rhythm_judge_test.cpp` 新增窗口用例：note 在 lo 前 1000 words
  → Perfect（`lo - note + 1`）；单 tick 2000 words → Great；note 在
  `[lo,hi]` 内 → Perfect。
- 边界：1176/1177、4704/4705、9408/9409（原版 `cmp/jg`，等号进上一档）。
- `tests/freeplay_flow_test.cpp` 检查 `loWords`。
- 11 个测试全过。

## 后续

- D-2026-12-16-01 已用 `delta>0` 的 `lo` 折叠 + 上一帧窗口实现精确模型，
  原 8/75 的残余差异已消失；不需要 AudioClock last/interpolated 拆分；
- 用同一窗口语义复核 Precise 模式（当前保留单 tick 事件时间）；
- 若需要更多输入事件数据，可用 `SRHOOK_DINPUT_TRACE=1` 重跑。
