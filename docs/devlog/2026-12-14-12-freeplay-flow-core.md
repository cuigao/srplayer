# D-2026-12-14-12 Free Play 状态机 F0/F1

- 状态：完成（核心 + 测试）
- 关联：`tasks/freeplay-flow.md`、`specs/21`
- 下一步：F2 reader 接入

## F0 时钟抽象

新增 `src/game/timeline_clock.{h,cpp}`：

```cpp
enum class ClockMode { Original, Precise };
TimelineClock::sample(rawWords, deltaTicks) -> { judgeWords, scanNow }
```

- `Original`：`judgeWords = (raw / 882) * 882`；
  `scanNow = words 变化 || deltaTicks > 0`；
- `Precise`：`judgeWords = raw`，`scanNow = true`。

这样默认模式不会因为 144Hz 每帧轮询而比原版更准。

## F1 状态机

新增 `src/game/freeplay_flow.{h,cpp}`：

```text
Idle → Intro → Track1 → Play → Track3 → Fade → Done
                     ↘ RetryWait ↗
```

- Intro：60 关闭 + 21 开幕 = 81 tick；
- Track1：v1 空实现，下一 tick 进入 Play 并发出 `playbackStart`；
- Play：`streamEnded` → Track3；
- Track3：气槽 >= 40 → Fade，否则 RetryWait；
- Fade：21 tick → Done，结果码 0/1/2；
- RetryWait：60/30/…/60 tick 帧 0..11，420 tick 超时；
- Esc：每次 host tick 累计，30 tick abort；
- Demo（`autoFree==2`）：任意键 abort；
- 重试/继续：队列事件，帧 11 后忽略，最后一次动作生效；
- 结果码：abort=2，clear=0，其余=1。

接口是一次性请求：

```cpp
takePlaybackStart()
takeRetryRequested()
takeContinueRequested()
takeAbortRequested()
```

## 测试

新增 `tests/freeplay_flow_test.cpp`，覆盖：

- 882 words 量化与 scan 门控；
- Precise 原始 words；
- 81 tick 开场；
- CLEAR / FAIL / ABORT 结果码；
- 帧 0/1/2/10/11 时刻；
- 帧 11 输入忽略；
- 重试/继续；
- Esc 29/30 tick 与松键重置；
- Demo 任意键、AutoFree 不中止；
- 大 delta 不跳过 Track1。

10 个测试全过（`srfreeplay_test` + 原有 9 个）。

## 文件

```text
src/game/timeline_clock.h/.cpp
src/game/freeplay_flow.h/.cpp
tests/freeplay_flow_test.cpp
CMakeLists.txt
docs/tasks/freeplay-flow.md
docs/roadmap.md
```

## 下一步

F2：把 `srreader` 的 `ended/passed + R 重试` 换成
`TimelineClock + FreePlayFlow`，并接音频 seek/重置。
