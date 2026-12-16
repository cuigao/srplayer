# D-2026-12-16-05 Reader headless fixture：真主循环接入 fixture

- 状态：完成（20 个 fixture 用例 0 失败；顺带修正 Esc/Fade off-by-one）
- 关联：`src/reader/main.cpp`、`src/core/fixture.h`、`src/cli/replay_main.cpp`、
  `src/game/freeplay_flow.cpp`、`tools/analysis/fixture_reader_compare.py`、
  `D-2026-12-16-02/03/04`
- 结论：`srreader` 新增 `--fixture` 模式，用 fixture 帧驱动真正的
  reader 主循环（不创建 SDL 窗口、不启动 miniaudio、不做 ImGui/绘制），
  走同一套 `TimelineClock` / `RhythmJudge` / `FreePlayFlow` /
  `pendingLanes` / retry / resetTo / lamp / clef 逻辑；原版与 headless
  reader 在 base/rate/jitter/四路径 fixture 上逐 hit、score、状态一致。

## 实现

新增/复用：

- `src/core/fixture.h`：`frames.csv` / `inputs.csv` 解析和 DIK→lane 映射，
  `srreader` 与 `srreplay` 共用同一份解析（旧 fixture 没有 state 列时默认 3）。
- `srreader --fixture <frames.csv> [--fixture-inputs <inputs.csv>]`：
  - 每个主循环迭代消费一帧：`audio` 作为当前 stream position，`delta` 作为
    logic delta，`state==4` 作为 Play→Track3 的 stream end 信号；
  - fixture 输入注入走与 SDL_KEYDOWN 相同的 `handleKeyDown` 路径：
    DIK 映射为 SDL sym/scancode，RetryWait 的 Enter/Y/Space/N/Esc、
    Play 的 lane 键、Esc 按住电平都进入 reader 原有分支；
  - 仅跳过窗口/SDL/音频/ImGui/渲染和 Present；flow/judge/重试/自动
    pending 清理/trace 都在原主循环里执行；
  - 不启动 SDL video 时 `--renderer` 被强制为 headless，退出也不调用
    `SDL_Quit`/销毁窗口。
- 输出：
  - stdout 与 `srreplay --frames` 同 schema：`index,phase,overlay,result,
    gauge,score,now,delta,skip`、`hit,index,lane,noteTick,grade`、
    `final,...`、`summary,...`；`--fixture-trace <csv>` 同时落盘；
  - `--flow-trace` 输出 reader 原生 flow CSV（`t_ms` 用 fixture 合成时钟
    `index/fixtureFps`）；
  - `--judge-trace` 输出 reader 原生 judge CSV；
  - `--render-trace <csv>` 输出每帧 headless 视图状态（overlay/caption/
    lamp/time/visual time/score/gauge/clef），覆盖 render 入口前的状态；
  - `--fixture-fps <hz>` 控制合成时钟（默认 60）。

## 验证

```powershell
python tools\analysis\fixture_reader_compare.py
# 单用例
python tools\analysis\fixture_reader_compare.py abort
```

结果（`cases=20 failures=0`）：

| 用例 | 原版 hits | reader hits | score | 状态/结果 |
|---|---:|---:|---:|---|
| base | 75 | 75 | 5541 | Play |
| fps30 | 64 | 64 | 5022 | Play |
| fps60 | 58 | 58 | 3609 | Play |
| fail | 0 | 0 | 0 | Fade |
| clear（AutoFree） | 0 | 0 | 0 | Fade |
| retry（Enter） | 0 | 0 | 0 | Play |
| abort（Esc） | 0 | 0 | 0 | Fade，result 2，skip 1 |
| jitter 13 变体 | 与原版一致 | 与原版一致 | 与原版一致 | 逐 hit 0 mismatch |

说明：

- 原版 `flow_fixture_fail.log` 的 result 1 发生在 fixture 帧耗尽后的额外
  主循环帧（fixture 只到 state 5 count 20）；比较器只在原版 result 落在
  fixture 窗口内时比较 result（abort 的 result 2 在窗口内，已比）。
- 同时把 headless reader 输出与 `srreplay --frames` 逐行对比：frame 行、
  hit 行、final 行完全一致；仅 retry 的 `summary miss` 不同（`srreplay`
  的 `counts` 未在 retry 时清零，reader 直接取 `judge.gradeCount`，以
  judge 当前状态为准）。
- render trace 只记录 `ReaderView`/clef 状态，不执行实际 `drawReader`
  绘制（无 SDL 纹理/画布）。

## 顺带发现并修正的两个 off-by-one

`flow_abort5` fixture 在对比末帧 phase 时暴露：

1. Esc 长按判定原版为 `+2D68 > 0x1E`（严格大于 30，第 31 个累计 tick
   才 abort），clone 原为 `>= 30`。修正后 abort fixture 的
   `Play→Fade` 从 +59 帧对齐到原版 +60 帧更新 / +61 帧记录。
2. state 5 淡出结束原版条件为 `+140 > 0x15`（严格大于 21，第 22 个
   fade tick 才结束），clone 原为 `>= 21`。修正后 abort fixture 的
   `Fade→Done` 与原版 result 帧对齐。

两处与 `specs/21-freeplay-flow.md` 的条件一致；`srfreeplay_test` 已更新
为 30 tick 不 abort / 31 tick abort、21 tick 不结束 / 22 tick 结束。
这解释了 `D-2026-12-16-02` 中原版 +1.017 s 与 clone +59 帧的旧差异。

## 测试

- `srreader`、`srreplay` 全量构建通过；
- 11 个既有测试程序全部通过（含更新后的 `srfreeplay_test`）；
- 无 SDL 窗口/音频设备下 headless fixture 可独立运行，可作为回归/CI 入口。

## 限制与下一步

- render trace 是状态快照，不比较像素/draw call；
- fail fixture 在 Done 前耗尽帧，后续可把 fixture 尾部多保留若干帧；
- 真实 144 FPS 仍受本机 ~60 FPS cap 限制。
