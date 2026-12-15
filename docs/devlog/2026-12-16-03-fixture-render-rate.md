# D-2026-12-16-03 Fixture render-rate 扫描与两个 judge 修正

- 状态：完成（30/60/144 采样率，原版 vs clone 逐 hit 0 mismatch）
- 关联：`D-2026-12-16-02`、`tools/analysis/make_fixture_fps.py`、
  `src/reader/main.cpp`、`src/cli/replay_main.cpp`
- 结论：fixture 的 rate 扫描暴露了两个真实行为差异：judge 的 hi 是
  **当前 stream position**，以及 DInput 事件在 `delta==0` 的 update 也会被
  drain；修正后 30/60/144 三种采样下原版与 clone 逐 hit 完全一致。

## Rate fixture

`make_fixture_fps.py <log> <out> <fps> [seconds]`：

- 用录制 `flow.trace` 的 `(tms, now)` 重采样音频时间线；
- 每帧 audio = 目标墙钟时刻对应的 recorded now；
- delta = 30 Hz 逻辑 tick 差；
- DInput 事件按录制墙钟放到第一个 `t >= event` 的采样帧。

生成：

```powershell
python tools\analysis\make_fixture_fps.py out\game-run\dinput_trace2.log out\fixture_fps30 30 60
python tools\analysis\make_fixture_fps.py out\game-run\dinput_trace2.log out\fixture_fps60 60 60
python tools\analysis\make_fixture_fps.py out\game-run\dinput_trace2.log out\fixture_fps144 144 60
```

当前 POC 仍是“采样率 fixture”：原版以真实主循环频率消费 fixture 帧；
Present/timer 的实际 wall-time 接管还未做。它测试的是同一音频/输入墙钟
时间线在不同 update 采样下的行为。

## 发现 1：judge hi 是当前 stream position

fps30 第一个 hit：

```text
judge.hit: now=867890, nowLo=865244, note=869395
原版 grade = 3 (Perfect)
```

用 `[nowLo, now] = [865244, 867890]` 算 distance = 1505，应该是 Great；
但原版 Perfect。实际 judge 的 hi 是本次 update 读到的 stream position
`[esp+0xC]` = 870536，note 落在 `[865244, 870536]` 内 → distance 0。

修正：

```text
clone judge hi = frameRawWords（当前 raw）
            不是 clockWindow.nowWords（上一帧存下的 now）
```

`judge.hit.now` 只记录 `TMusicUnit+0x1B30` 的缓存值，不是判定用的 hi。

## 发现 2：delta==0 的 update 也会 drain DInput

fps30 的输入事件落在部分 `delta==0` 的 update。原版在这些 update 仍然
drain DInput，但不在 delta=0 判定，事件被丢弃；clone 原来把 pending 跨
delta=0 保留，导致多命中 10 个 note。

修正：

```text
每个实际执行的 update 都清 pending；
只有 delta>0 的 update 才 judge。
```

（如果 update 被 `delta==0 && now==current` 的早退跳过，pending 才保留。）

## 结果

修正前后 base fixture 仍是：

```text
base 60FPS 录制: 75 hits，Perfect 55 / Great 20，score 5541
```

rate 扫描（原版以真实主循环消费同一条 fixture；clone 用同一帧序列）：

| 采样率 | 原版 hits | clone hits | 逐 hit mismatch | score |
|---:|---:|---:|---:|---:|
| 30 | 58（原版窗口到 index 1673） | 58（同窗口） | 0/58 | 4032 |
| 60 | 58 | 58 | 0/58 | 3609（两边） |
| 144 | 43 | 43 | 0/43 | 2165（两边） |

- fps30 clone 完整 1801 帧有 64 hits / score 5022；原版那次只消费到
  index 1673（29 s 窗口），前 58 hits 完全一致；其余 6 个在窗口之后。
- 采样率改变了 hit 数（58/58/43），说明 update 采样/输入 drain 确实影响
  判定；clone 与之一致。

## 结论

Fixture 现在能作为 rate 扫描的证据：

- 同一音频/输入墙钟线，30/60/144 采样；
- 原版与 clone 逐 hit、逐 grade 0 mismatch；
- 暴露并修正了 judge hi 和 delta=0 DInput drain 两个行为差异。

## 下一步

- Present/主循环 wall-time 接管，使原版真的以 30/60/144 FPS 运行；
- 扩展 rate 扫描到 FAIL/CLEAR/RETRY/ABORT；
- 更多 audio/input 相位抖动矩阵。
