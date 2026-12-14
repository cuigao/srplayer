# D-2026-12-14-13 Free Play reader 接入（F2）

- 状态：完成（无音频路径验证；结果 UI 未画）
- 关联：`tasks/freeplay-flow.md`、`specs/21`
- 上一步：`D-2026-12-14-12` F0/F1

## 改动

`src/reader/main.cpp`：

- 新增 `FreePlayFlow` + `TimelineClock`。
- 删除旧 `ended / passed / introRemaining` 与 `R` 重试。
- Intro 时间由 `flow.status().introTicks` 驱动：
  - `view.timeSeconds = -(81 - introTicks)/30`；
  - 音频暂停，81 tick 后 Track1，下一 tick Play；
  - Intro/Track1 只在 `playing` 时推进，`--play` 或 Space 启动。
- `takePlaybackStart`：`seek(0) + play`，`playing = true`；
- Track1 不再把 `playing` 置 false，避免 Intro→Track1 卡住。
- `takeRetryRequested`：`resetTo(0)` + 重新 play，清 loop 统计。
- `takeContinueRequested / takeAbortRequested`：暂停音频。
- `flow Done`：打印结果码；`--quit-on-end` 此时退出。
- 30 Hz 循环内 `TimelineClock::sample` 决定判定时间：
  - Original：882 words 量化；输入排队，`scanNow` 时消费；
  - Precise：原始 words，输入即时判定。
- 采样频率按渲染帧执行，`scanNow` 由 10ms 音频变化或 30Hz delta 触发；
  flow 仍按 30Hz delta 推进，clef/HUD 按 30Hz 更新。
- `judge.update` 只在 Play 状态运行。
- Debug 面板显示 `Flow` 阶段和结果码。

新增 CLI：

```text
--clock original|precise   默认 original
--auto-free 0|1|2          0=off, 1=Auto, 2=Demo
```

`--time` / 时间滑块 / A-B 循环使用 `startAtPlay`，不重放开场。

## 验证

无音频 smoke：

```text
--no-audio --play --quit-on-end --intro 0 --time 7.9 --gauge 59
  flow: done, result 0

--no-audio --play --quit-on-end --intro 0 --time 7.9 --gauge 20
  flow: done, result 1

--no-audio --play --quit-on-end --intro 2.7 --gauge 59
  flow: play
  flow: done, result 0

--clock precise ... --gauge 59
  flow: done, result 0
```

- `srfreeplay_test` 与原有 9 个测试全过。
- 本机音频设备 smoke 未在本轮完成；无音频路径与构建已验证。

## 下一步

F3：`ReaderView` 增加 overlay 字段，绘制
`continue_count`（0..11）、`continue_info` 与 Auto/Demo caption。
