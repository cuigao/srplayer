# Free Play 运行时状态机（实现任务）

- 状态：主流程/时间线已接入；剩余见 I
- 关联：`specs/21-freeplay-flow.md`、`specs/19-main-loop-map.md`、`diagrams/freeplay-flow.svg`
- 图例：`[x]` 完成 / `[~]` 部分 / `[ ]` 待办
- 原则：原版事实只写在 `specs/`；本文件只写“复刻怎么实现”

## A. 原版契约摘要

```text
逻辑 tick     1/30 s
开场          60 tick 关闭 + 21 tick 开幕 = 81 tick = 2.7 s
结果淡出      21 tick = 0.7 s
失败倒计时    60 + 10×30 + 60 = 420 tick = 14 s
CLEAR 阈值    气槽 >= 40
气槽上限      59
分数上限      999,999,999
结果码        0=clear / 1=fail / 2=abort
```

状态：

| 原版 | 地址 | 运行时含义 |
|---:|---|---|
| 1 | `0x44E8A5` | 开场/幕布 |
| 2 | `0x44E9F5` | track 1（v1 空实现） |
| 3 | `0x44EA9A` | 演奏 |
| 4 | `0x44EB5C` | track 3（v1 空实现） |
| 5 | `0x44EBF4` | 淡出 + 结果码 |
| 6 | `0x44ECF2` | 失败倒计时/重试 |
| 7 | `0x44EDBD` | 预留；本版无写入 |

输入：

| 场景 | 键 | 行为 |
|---|---|---|
| 演奏 | 长按 Esc ≥30 tick | abort |
| 演奏（Demo `+26C==2`） | 任意键 | abort |
| 倒计时帧 0..10 | Y / Space / Enter | 重试 |
| 倒计时帧 0..10 | N / Esc | 继续 |
| 倒计时帧 11 | 任意键 | 无效 |

## B. 范围

做：

- 开场 → 演奏 → 结果 → 重试/继续/返回；
- 结果码 0/1/2；
- Continue/GAME OVER 帧与 14 s 计时；
- Esc 长按、Demo 任意键；
- AutoFree/Anime/Word 选项的行为位；
- 30 Hz 流程时钟。

不做：

- 输出延迟补偿默认不做；precise 下可选；
- 视频/AVG 时间线；
- 最高分持久化（先只输出结果码）；
- 像素级歌词字号校准。

## C. 数据模型

新增 `src/game/freeplay_flow.{h,cpp}`：

```cpp
enum class FreePlayPhase {
    Idle,
    Intro,       // 原版 1
    Track1,      // 原版 2，v1 空
    Play,        // 原版 3
    Track3,      // 原版 4，v1 空
    Fade,        // 原版 5
    RetryWait,   // 原版 6
    Done,
};

struct FreePlayConfig {
    sr::Difficulty difficulty = sr::Difficulty::Hard;
    int autoFree = 0;   // 0=off, 1=Auto, 2=Demo
    bool anime = true;
    int wordMode = 1;   // 0=off, 1=normal, 2=high
};

struct FreePlayInput {
    bool retryPressed = false;    // Y / Space / Enter
    bool continuePressed = false; // N / Esc
    bool anyKeyPressed = false;
    bool escHeld = false;
};

struct FreePlayResult {
    int code = -1;        // -1=未结束；0/1/2
    bool overlayVisible = false;
    int overlayFrame = -1; // 0..11
    bool clear = false;
    bool failed = false;
    bool aborted = false;
};
```

## D. 状态机

```text
Idle
  └─ start() → Intro
Intro
  ├─ 60 tick 关闭
  ├─ 21 tick 开幕
  └─ → Track1
Track1
  └─ v1 立即 → Play（音频 play）
Play
  ├─ 音符/判定/气槽/分数
  ├─ 流结束 → Track3
  └─ abort → Fade
Track3
  └─ v1 立即：
       气槽 >= 40 → Fade
       否则       → RetryWait(frame 0)
Fade
  └─ 21 tick → Done(result)
RetryWait
  ├─ 重试 → Play（重置 + seek 0）
  ├─ 继续 → Fade
  └─ 420 tick → Fade
Done
  └─ result.code = 0/1/2
```

规则：

- 流程 tick 用独立的 30 Hz 累加器，不用渲染 `dt`，也不受音频暂停影响；
- 音符/判定仍用音频 cursor；
- `abort` 只置标志，统一在 `Fade` 结束时算结果码。

## E. 与现有代码接线

| 位置 | 改动 |
|---|---|
| `src/game/freeplay_flow.*` | 新增状态机 |
| `src/reader/main.cpp` | 用 flow 替换 `ended/passed` 与 `R` 重试 |
| `src/render/reader_scene.h` | 增加 overlay/caption/result 字段 |
| `src/render/reader_scene.cpp` | 绘制 `continue_count` / `continue_info` / `caption` |
| `src/ui/ui_pack.*` | 复用已有 `continue_count`/`continue_info`/`caption` |
| `tests/freeplay_flow_test.cpp` | 纯状态机测试 |
| `CMakeLists.txt` | `srfreeplay_test` |

时钟：

- 现有 `clefAccumulator` 已是 30 Hz；flow tick 单独一个累加器；
- `--intro` 秒数换算成 tick，内部用 tick；
- 开场结束调用 `audio.seekSeconds(0); audio.play()`；
- 重试同样 `seek(0)+play`。

输入：

- SDL keydown：判断重试/继续/任意键；
- `SDL_GetKeyboardState` 或自维护 keydown/keyup：Esc 长按计数；
- 演奏中 lane keydown：`autoFree == 0` 才交给 `RhythmJudge::handleKey`；
- `autoFree != 0` 时仍跑 `RhythmJudge::update`（自动音符/自动 Miss）。

结果：

```text
abort            → 2
gauge >= 40      → 0
否则              → 1
```

外层：

- `0` 更新最高分（本轮只打日志/回调，不落盘）；
- `1/2` 不更新；
- 三者都回选曲。

## F. 实现步骤

### F1 状态机核心

- [x] `FreePlayPhase` + `start/tick/queueAction/result`
- [x] 81 tick 开场（81 tick → Track1，下一 tick → Play）
- [x] 14 s 倒计时帧
- [x] Esc 长按 >30 tick（第 31 个累计 tick abort）
- [x] 结果码
- [x] 单元测试

实现：

```text
src/game/timeline_clock.{h,cpp}   Original/Precise 时钟 + scanNow
src/game/freeplay_flow.{h,cpp}    状态机
tests/freeplay_flow_test.cpp      F0/F1 测试
```

### F2 接入 reader

- [x] 30 Hz flow tick
- [x] 删除旧 `ended/passed` 与 `R` 重试
- [x] 重试 = 重置 + seek 0 + play
- [x] 继续 = Fade → Done
- [x] `--time`/seek/A-B 用 `startAtPlay`
- [x] `--clock original|precise`
- [x] `--auto-free 0|1|2`
- [x] Original 输入按 scan 排队，Precise 即时判定
- [x] Original 判定用 `[loWords, judgeWords]` 窗口距离
  （`handleKeyWindow`，2026-12-15-06）

实现说明：

- `--intro` 正数统一走原版 81 tick；`0` 直接进入 Play；
- Intro/Track1 只在 `playing` 时推进；`--play` 或 Space 启动；
- 演奏中 Esc 长按由 flow 读取键盘状态，不再立即退出；
- RetryWait 里 Esc/N = 继续，Y/Space/Enter = 重试；
- `--quit-on-end` 现在等 Fade/Done 后退出。

### F3 结果 UI

- [x] `ReaderView.overlayVisible / overlayFrame`
- [x] `continue_count` 帧 0..11
- [x] `continue_info`
- [x] Auto/Demo caption 0.5 s 闪烁
- [x] 帧 11 后输入失效（flow 已保证）
- [x] default UI pack 生成 `continue_count.png` / `continue_info.png`

### F4 选项

- [x] `--auto-free 0|1|2`；1 现在把所有音符设为 auto Perfect
      （对齐原版 AutoFree：气槽升，分数不加）
- [x] Auto/Demo caption 闪烁
- [x] `--anime on|off`：关闭时 BGA/口型动画冻结在第一帧
- [x] `--word off|normal|hq`：off 不画歌词，normal 36px，hq 72px；
      `--lyric-size` 可覆盖；原版单行 WordP 无多行/无淡入淡出（N/A，
      D-2026-12-20-05）；`song.txt` 内嵌逗号长句解析已修复并单测

### F5 清理/文档

- [x] roadmap / specs 状态同步
- [x] devlog
- [x] 11 个测试保持通过

### F6 帧率回放验证

- [x] 144/60/30 Hz Original scan 频率：约 109/60/30 Hz
- [x] 倒计时帧切换 tick 与帧率无关：60,90,…,360
- [x] `srplayer` 打印 `flow: state ...` 转换日志
- [x] 原版 Free Play trace 与 clone 状态/结果码对照
  - 2026-12-15 实跑失败路径：原版 `1→2→3→4→6→5`，result=1；
    clone 对齐后 `3→4→6→5`，倒计时帧 0..11 与 14 s 总长在容差内。见
    `devlog/2026-12-15-01-p0-flow-trace-fail.md`。

### F7 时间线 profile

- [x] `HeartbeatClock`：legacy5/legacy10/smooth30/render30
- [x] Legacy `--timer sim|os`；默认 sim，os 仅 Windows
- [x] Legacy `--fps-mode full|30`
- [x] Precise：音频 anchor + 事件时间戳 + 20ms reorder
- [x] `RhythmJudge::update(now, missGraceWords)`
- [x] `--visual refresh|smooth30`
- [x] `srheartbeat_test`

### F8 原版 trace 对照（P0）

- [x] clone `--flow-trace <csv>`
- [x] hook `SRHOOK_FLOW_WATCH=1` + `SRHOOK_FLOW_DETOUR=1`
- [x] `flow_compare.py`
- [x] 原版 Free Play 实跑 trace（需一次完整失败/重试流程）
  - detour 用 5 字节代码跳转记录 `0x44E730`，覆盖 state 4/5/6；
    `SRHOOK_FLOW_POLL=1` 保留为 4 ms 轮询备选；
  - **不需要** `SRHOOK_TICK_WATCH`；时钟 trace 用
    `SRHOOK_DSOUND_POS=0`（默认），否则旧版单全局
    `GetCurrentPosition` hook 会把歌曲时钟卡在 0（见
    `devlog/2026-12-15-02-dsound-pos-hook-fix.md`）；
  - 干净失败 trace：`out/game-run/flow_nopos1.log`，result=1，
    Continue 0..11，跨度 13.972 s。
  - Retry trace：`out/game-run/flow_retry4.log`，
    `1→2→3→4→6→3`，state 6 内注入 Enter 后 0.913 s 回 state 3，
    gauge 20 / score 0 / `now` 从 0 重开；
    见 `devlog/2026-12-15-05-dinput-hook-and-driver-input.md`。
  - 注意：旧的 `SRHOOK_DINPUT_HOOK` 已删除。它的 vtable patch 会让原版
    `CreateDevice(GUID_SysKeyboard)` 返回 `0x80070057`，演奏输入完全
    失效；修复与驱动注入实测见同一 devlog。
  - DInput 时间戳：`SRHOOK_DINPUT_TRACE=1` 对 `CreateDevice` /
    `GetDeviceData` 等做 5 字节入口 detour，记录 `dinput.event` 的
    `stamp/seq`；判定窗口 `[nowLo,now]` 的 A/B 见
    `devlog/2026-12-15-06-dinput-event-trace-and-judge-window.md`。

## G. 测试矩阵

| 用例 | 操作 | 期望 |
|---|---|---|
| 开场 | start | 81 tick 后进入 Track1，下一 tick 进入 Play |
| CLEAR | 气槽 40，流结束 | result 0，无覆盖层 |
| FAIL | 气槽 <40，流结束 | 帧 0 → 60 → 9..0 → 11 → 420 tick → result 1 |
| 重试 | 帧 0/5 按 Y | 回 Play，计数清零 |
| 继续 | 帧 0/5 按 N | Fade >21 tick（22 tick）→ result 1 |
| GAME OVER 后按键 | 帧 11 按 Y | 无效，继续倒计时 |
| Esc 长按 | 演奏中 >30 tick（第 31 tick） | abort → result 2 |
| Esc 短按 | 演奏中 29 tick 松开 | 不 abort |
| Demo | `+26C==2` 任意键 | abort |
| AutoFree | 演奏中按 lane | 不判定 |
| 分数 | 加分 | 9 位直接切帧，无滚动 |
| 最高分 | result 0/1/2 | 仅 0 回调 |

## H. 验收

- [x] `srfreeplay_test` 全过；
- [x] 11 个既有/新增测试全过；
- [x] `srplayer` 能构建并进入 Intro→Play→结果（无音频 smoke）；
- [x] 无音频 smoke：`--no-audio --play --quit-on-end --intro 0 --time 7.9` 的 CLEAR/FAIL 都退出并打印结果码；
- [x] CLEAR/FAIL/ABORT 三条路径结果码正确；
  - FAIL：`flow_nopos1.log`，`3→4→6→5`，result 1；
  - ABORT：`flow_abort5.log`，`3→5`，result 2，State 5 21 tick；
  - CLEAR：`flow_clear1.log`，AutoFree，`3→4→5`，gauge 59/score 0，result 0；
    clone `--auto-free 1` 同结果。见 `devlog/2026-12-15-03`。
- [x] 重试从 0 重开，分数/气槽/连击清零；
  - clone：`srfreeplay_test` 已覆盖 `6→3` 与清零；
  - 原版：`flow_retry4.log` 实测 `6→3`（Enter，0.913 s），
    gauge 20 / score 0，音频 `now` 重置到 0。
- [x] 演奏输入可由驱动层注入；
  - `test_input1.log`：Esc 1.5 s → `3→5`，skip 1，result 2；
  - `flow_retry4.log`：按谱面前 60 s 注入 75 个 lane 键，
    75 条 `judge.hit`，score 6267，gauge 峰值 59（146 s 降到 24），
    grade 2/3。
- [x] 手动输入 grade A/B：
  - 原版 75 条：Perfect 57 / Great 18，score 6267；
  - clone 用 `[nowLo,now]` 窗口回放（`srreplay`，输入列 `tick,lane,lo`）
    得到 Perfect 57 / Great 18，score 6267，逐 note grade **75/75**；
  - 另一次 run（55 Perfect / 20 Great，score 5541）同样 75/75；
  - `judge.hit.delta = note - now` 不是判定时间；窗口距离才对，
    `deltaLo`/`dist` 已加入 hook 日志。见 `devlog/2026-12-15-06`。
  - clone 自己的 `TimelineClock` 已按原版 update 顺序重写：update gate
    `delta>0 || position changed`，judge 用上一帧 `[lo,now]`，输入只在
    `delta>0` 消费，末尾 `now=current`、`delta>0` 时 `lo=now`。
    模型窗口在 trace2/retry4/clock_pos1 上 **0 words 差**；用模型生成的
    窗口喂 `srreplay` 仍是 75/75、score 6267/5541。见
    `devlog/2026-12-16-01-legacy-lo-window-model.md`。
- [x] Fixture POC（state 3）：
  - `make_fixture.py` 从原版 trace 生成 audio/delta/input；
  - 原版 hook 用 `SRHOOK_FIXTURE_*` 接管流位置、delta、DInput；
  - clone `srreplay --frames/--fixture-inputs` 回放；
  - 原版与 clone 都是 75 条 hit、55 Perfect / 20 Great、score 5541，
    逐 hit lane/noteTime/grade 0 mismatch；
  - audio +882 words（10 ms）抖动：两边都是 34 Perfect / 41 Great、
    score 1718，仍 0 mismatch；
  - `flow_retry2` 失败 fixture：原版 `3→4→6→5`、result 1；
    clone `Play→Track3→RetryWait→Fade→Done`、overlay 0..11、result 1；
  - `flow_retry4` + synthetic Enter：原版 `6→3`（+0.208 s），
    clone `RetryWait→Play`（+10 帧），两边 gauge 20 / score 0；
  - `flow_clear1` AutoFree fixture：原版 `3→4→5`、gauge 59/score 0/result 0；
    clone `Play→Track3→Fade→Done`、gauge 59/score 0/result 0；
  - `flow_abort5` Esc fixture：原版 `3→5`（+1.017 s）、skip 1、result 2；
    clone `Play→Fade→Done`、skip 1、result 2、gauge 20；
  - `make_fixture_fps.py` 生成 30/60/144 采样 fixture：
    原版/clone 分别 58/58、58/58、43/43 hits，逐 hit 0 mismatch；
    fps60/144 score 3609/2165 两边一致；fps30 前 58 hits/score 4032 一致；
  - `SRHOOK_FIXTURE_FPS=30/60` wall-time：30.0/60.0 FPS，原版 64/58/6/
    score 5022 与 58/55/3/score 3609，均与 clone 一致；144 本机 cap ~60。
    见 `devlog/2026-12-16-03-fixture-render-rate.md`；
  - jitter 矩阵（30 s/60 FPS，13 变体）：audio ±1/2/5/10 ms、
    input ±1/2 帧，原版/clone 逐 hit + score 全部 0 mismatch。
    见 `devlog/2026-12-16-04-fixture-jitter-matrix.md`。
- [x] Reader headless fixture（真主循环）：
  - `srplayer --fixture <frames.csv> [--fixture-inputs <csv>]`
    跳过 SDL/音频/ImGui/绘制但走真实 reader 主循环；
  - `--fixture-trace` / `--flow-trace` / `--judge-trace` / `--render-trace` / `--draw-trace`；
  - `fixture_reader_compare.py`：base/rate/fail/clear/retry/abort + jitter
    13 变体共 20 用例 0 失败；
  - 修正 Esc >30 tick、Fade >21 tick 两处 off-by-one，abort fixture 对齐。
    见 `devlog/2026-12-16-05-reader-headless-fixture.md`。
- [x] Fixture 尾帧与四路径矩阵：
  - `make_fixture.py` 对 FAIL/CLEAR/ABORT 的 state 5 末尾追加 Fade 尾帧，
    Done/result 进入 fixture 窗口；
  - `fixture_jitter_matrix.py` clone 侧切到 headless `srplayer`，并保留
    `srreplay` 交叉校验；audio jitter 扩展 ±20/±40 ms，17 变体原版
    逐 hit 0 mismatch（±20/+40 已跨 grade 边界，score 1530→601/279）；
  - `fixture_path_matrix.py`：FAIL/CLEAR/RETRY/ABORT 的 audio jitter、
    retry/abort 偏移和 30/60/144 rate 全段重采样，reader/replay 逐帧一致，
    共 38 变体 0 失败；
  - `fixture_smoke.py`：基于 `data/songs/demo` 的无外部依赖 smoke，
    play_fail / retry / abort 3 用例 0 失败；
  - `fixture_reader_compare.py` 去掉 result 窗口外例外，改为比较 final。
    见 `devlog/2026-12-16-06-fixture-tail-and-path-matrix.md`。
- [x] Headless 渲染 / draw cue trace：
  - `Backend::Headless` 纹理元数据 + `HeadlessCanvas`（不触碰 SDL/GL）；
  - fixture 模式每帧真实执行 `drawReader`，新增 `--draw-trace <csv>`；
  - `fixture_render_compare.py`：draw/render 帧集合、overlay/caption/lamp、
    sheet/score/clef/frame 不变量与两次运行确定性，5 用例 0 失败；
  - `fixture_smoke.py` 增加 draw cue 断言，3 用例 0 失败；
  - `srheadless_test` 新增，12 个 C++ 测试全过。
    见 `devlog/2026-12-16-07-headless-draw-trace.md`。
- [x] 原版 fixture 帧完整 render trace：
  - hook `SRHOOK_FIXTURE_RENDER=1` 输出 `render.blit`（fixture index/kind/a）；
  - `fixture_render_compare.py` 对照原版 note blit（y 容差 12、x 区间重叠）
    与背景/sheet dst；
  - abort 103 帧：orig_bg 1/1、orig_sheet 1/1；
  - 30 s jitter：orig_notes 4895/4895、orig_bg 4/4；
  - render 6 用例 0 失败。见 `devlog/2026-12-16-08-fixture-render-blit-trace.md`。
- [x] 路径矩阵原版逐项验证（ABORT）：
  - `fixture_path_matrix.py --original` 支持原版 hits/result/skip/gauge/score 对照；
  - ABORT audio ±40/±20/0、offset 4/8、fps 30/60/144 共 10 变体原版
    全部 `Done/2/skip1/g20/s0`，与 reader 一致；
  - `original_fixture_run.py --wait-result` / `--variant` 单变体支持。
    见 `devlog/2026-12-16-09-abort-path-original-matrix.md`。
- [x] 真实 144 FPS fixture：
  - hook `SRHOOK_FIXTURE_NOPRESENT=1` 跳过 `realPresent`，保留 QPC gate；
  - 原版 30 s 144 fixture 实测 `144.00 FPS`，14 hits / score 830；
  - 与 headless reader 逐 hit 0 mismatch、score 830 一致；
  - 新增 `fixture_144_check.py`。见 `devlog/2026-12-16-10-true-144fps-fixture.md`。
- [x] Fixture P0–P3 收尾：
  - hook 解析 fixture state 列并虚拟化 `[stream+4]` stream-end；
  - reader/srreplay 使用 lookahead `state3→next4`，逐帧 phase 对照：
    FAIL 原版新日志 12876/12876；CLEAR 源 phase 12011/12011；RETRY 到
    合成输入前 12001/12001；
  - `make_fixture.py play_tail_frames` + `fixture_path_matrix --short-play`
    短 fixture；路径矩阵 audio ms 单位修正 + 组合变体，40 变体 0 失败；
  - Fade 幕布 `drawFadeCurtain`；abort 原版 `kind0` fade 20 帧 bottom 对齐；
  - smoke 扩展 9 用例（Hard/Normal/Easy/Auto/Demo/多键/Precise/Retry/Abort），
    `srreplay` 补齐 anyKeyPressed 与 autoFree lane 门控；
  - 12 测试、reader_compare 24、render 6、smoke 9、path 40 全过。
    见 `devlog/2026-12-16-11-p0-p3-fixture-completion.md`。
- [x] 原版短矩阵 / render trace / 整曲 144：
  - 自动导航加长点击、等待 FreePlay 转场、按新 PID 忽略 zombie SR.exe；
  - 28 短变体原版逐项一致：FAIL 5、CLEAR 5、RETRY 10、ABORT 8；
  - 修正 Track3 零 delta 完成（`FreePlayFlow::tick`）及 retry 后 stream
    flag 复位；
  - render compare 扩到 12 用例：短 FAIL/CLEAR/RETRY + rate 30/60/144；
  - 整曲 60 s 144 fixture 实测 144.00 FPS、43 hits / score 2165 一致；
  - 新增 `fixture_verify.py` 统一回归入口，默认套件 overall OK。
    见 `devlog/2026-12-17-01-fixture-original-short-and-render.md`。
- [x] 背景转场 / Caption / Continue / 自动 Miss 像素收尾（D-2026-12-19-02）：
  - transition 1..4 统一 16 步、30Hz delta tick 驱动；
  - `SRHOOK_AUTOFREE=2` Demo 捕获，fixture 进入 state 3 前 82 ticks
    （caption timer=7/frame=1），91 帧全过；
  - FAIL Continue overlay 0..11 全帧（60..783）覆盖；
  - 自动 Miss 改 `updateWithClock`（delta>0 + committed loWords）；
  - 13 个原版像素捕获、render compare 12 用例、`fixture_verify --pixel`
    与 12 个 C++ 测试全过。
- [x] 14 s 倒计时与帧号一致；
  - 干净失败 trace：帧 0..11，tick 累计 60/90/…/360/420，
    跨度 13.972 s（clone 13.984 s）。
  - 原版全 Miss 时气槽从 20 到 0；clone 合成 trace 为 17，差异来自输入，
    不是状态机/时钟（见 `devlog/2026-12-15-02`）。
- [ ] 不修改 `specs/` 中的原版结论，只更新状态/链接。

## I. 暂缓

- 最高分落盘格式；
- Track1/Track3 的 BGA/视频 cue；
- Anime/Word 的像素级效果；
- Continue 连续失败计数（原版无额外限制）。
- [x] Option / ConfigMenu 与原版配置接入（D-2026-12-20-09）：
  - `CfgBack/CfgParts` 原版 atlas 布局与默认值实测（`out/config_orig2.png`）；
  - `UserConfig` 新增 `option` 块（BGM/VOICE/SE/REAR/Main/Key、显示、速度、
    透明度、自动播放 wait、效果、显示位置、AutoAdv/AutoFree/难度/Word/Anime），
    旧配置兼容、roundtrip 单测 `srconfig_test`；
  - `src/app/option_state.*` 按钮/滑块状态机（含三组标准设置重置）；
  - `srplayer` Title → Option 模式（原版背景/atlas 渲染、鼠标交互、Esc/返回），
    `--option-shot <bmp>` 测试钩子；默认与原版 UI pack 均提供 `cfg_back/cfg_parts`；
  - 菜单启动 Reader 追加 `--word/--anime/--auto-free`，`player_selftest.py` 新增
    option-shot 与持久化配置→Reader 参数检查；15 个 C++ 测试、fixture_verify
    `--pixel` 全过。
- [x] Option 出厂默认/预览块修正（D-2026-12-20-16）：
  - 原版无 SR.ini 重跑确认出厂：speed 100、transparency 25、autoplay 2000、
    AutoAdv OFF、Rank Normal、Word Normal；已存 SR.ini 值仅作为 saved 回归；
  - `CfgMesBox.png` 139×30 预览图加入 `cfg_mesbox` sprite，透明度混合修正，
    fresh/saved 两个 Option 截屏 swatch 均 ≤2；
  - 滑块统一 163px 行程公式 + speed 反转；菜单与配置难度来源的 Reader 对仅有
    hard 的包自动回退难度（显式 `--difficulty` 保持请求值）；
  - `saveUserConfig` 合并保留未知顶层/嵌套字段；`srconfig_test` 覆盖损坏 JSON、
    未知字段保留、越界/错误类型回退、旧配置与 missing 文件；15 测试、
    `fixture_verify --pixel`、`menu_pixel_verify`、`fixture_pixel_verify
    --original --jobs 4` 全过。
- [x] Option 行为接线与派生难度（D-2026-12-23-01；supersedes 仅有 hard 包
  强制回退 Hard 与 BGM→歌曲增益）：
  - 歌曲目录/菜单/`--play` 一次性/Reader 配置难度统一把 hard-only 包的
    Normal/Easy 视为由 hard 派生可用；默认 Normal 实际传入 `--difficulty normal`；
  - Option `Main Sound`→`musicVolume`、`KeyBoard`→`sampleVolume`；完整 option
    块读取时以 Main/Key 为准，旧配置保留 `audio.music_volume/sample_volume`；
    BGM/VOICE/SE/REAR 无 Free Play 音源，仅持久化；ADV-only 选项保持仅保存；
  - Display Window/Full 通过 `AppSession::setWindowMode` 执行真实窗口/桌面全屏
    切换（截图/fixture 不改变画布）；
  - `srconfig_test`/`song_catalog_test`/`player_selftest.py`（含 Option 点击→
    配置→PLAY 参数/音量持久化）与全套 fixture 回归通过。
- [x] Title 菜单悬停焦点修正（D-2026-12-23-02）：
  - 新增 `TitleFocusState` 纯状态机；鼠标离开 Title 选项区域清空高亮，
    点击菜单项不再写入持久 `titleKeyIndex`，从 Select/Option 返回 Title 重置焦点；
  - 仅键盘 Up/Down 保留焦点，鼠标移动/悬停重新接管并清除旧键盘焦点；
  - `srconfig_test` 覆盖悬停离开/点击/模式返回/键盘与鼠标切换；菜单像素、
    `continuous_app_verify.py`、`no_imgui_verify.py` 与全套回归通过。
- [x] Free Play 全屏遮罩过场（D-2026-12-23-03）：
  - 静态确认入口 `0x40352E` style `0x14`→`FadeMask07_Swirl.bmp`、退出
    `0x46802F` style `0x1B`→`FadeMask14_Windmill.bmp`，`0x433010` 跳表
    `0x0D..0x1F`→19 BMP；算法 `p=0..31: mask > 255-p*8`、`p>=32` 全揭示
    （32×30Hz tick≈1.07s），原版 8-bit 灰度 Swirl/Windmill 亮度范围与
    水平中线已记录；
  - `src/import/ui_import.cpp` 新增 optional `fade_swirl`/`fade_windmill`；
    本地 `original` 导入 38 张纹理；`generate_default_ui.py` 生成自有公式
    等价 PNG（Swirl 54..255 / Windmill 0..255 八叶径向、中线 255），
    `assets/ui/default` 重新生成并提交；`validateUiPack` 校验存在时 1280×720；
  - 新增 `src/render/mask_transition.{h,cpp}`（SDL_image 遮罩读取 + 二值阈值
    旧帧 RGBA 叠加）与 `tests/mask_transition_test.cpp`；`AppSession` 增加
    begin/update/draw/clear/captureFrameRgba 及 `mask.start/tick/end` trace；
    `reader/main.cpp` 入口从黑底 Swirl 揭示、退出在 present 前捕获最终关闭
    幕布帧并在 resumed Song Select 上 Windmill 揭示；Esc 退出同样走 Windmill；
    `select_main.cpp` 叠加过场并补 `--play` 使菜单 PLAY 自动推进 Reader；
    fixture/screenshot/calibrate 跳过遮罩，SDL/GL 与 `--no-imgui` 均可用；
  - 范围：原版入口前约 1s Song Select 变暗/`Now Loading` 加载画面不在本条，
    Swirl 直接以黑底为旧画面；
  - 验证：16 C++ 测试、`mask_transition_verify.py`（SDL/GL 32 tick/单窗口）、
    `ui_pack_verify.py`、`fixture_verify.py --pixel` overall OK、
    `menu_pixel_verify.py`、`fixture_pixel_verify.py --original --jobs 4` 全过；
    证据 `docs/evidence/logs/2026-12-23-freeplay-fade-masks.txt`。
- [x] Title 菜单按下绿色特效（D-2026-12-23-05）：
  - 原版动态捕获：Title 项鼠标按下后整个按住期间保持 frame2 绿色（拖出选项仍
    保持，release off 取消并回到普通/悬停），在按下项上松开后 1..2 帧转蓝 hover
    才开始切页/loading；
  - 新增 `TitlePressState`（press/release/cancel/visualIndex/pressedForVisual），
    `select_main.cpp` 跟踪 SDL 左键按下/松开/焦点丢失，按下不触发，同项松开
    触发 `activateTitle`，别处松开取消；`--menu-mouse-down` 保持绿色测试态，
    `--menu-click` 一帧模拟按下+松开以保持截图/fixture 确定性；
  - `srconfig_test` 新增 press/drag-out/release/cancel 断言；`menu_pixel_verify.py`
    Title down 绿色帧原版对照通过（≤2）；`menu_transition_verify.py` 新增
    `title_press_hold` 双后端真实 SDL 鼠标按下/松开 trace 检查；
- [x] Demo 音频 EOF 卡死修复（D-2026-12-24-01）：
  - `data/songs/demo/audio/song.wav` 原 8.0s、谱面最后音符 9.999989s，旧
    `duration=max(11.999989,8.0)` 在 8.0s EOF 反复 `audio.play()` 卡死；音频
    补到 12.0s（529200 帧，尾段重复稳定秒段）；
  - `reader/main.cpp`：`audioReady` 时 `duration=audio.durationSeconds()`，
    音频 EOF（`position >= duration-0.001` 或 `>= audio.durationSeconds()-0.001`）
    不再重播并置 `playing=false`，正常进入 Track3/Fade/Done；
  - 新增 `tools/analysis/demo_audio_verify.py` 接入 `fixture_verify.py`：
    真实音频 demo `--auto-free 1 --gauge 40 --no-intro --play` 13.6s 完成
    `Play→Track3→Fade→Done` result 0；`srvalidate data/songs/demo` 0/0。
- [x] 全屏/放大呈现改双线性（D-2026-12-24-02）：
  - `AppSession::beginFrame` 读取输出尺寸，仅当不为 1280×720 时切换
    `SdlCanvas::setLinearScaling(true)`；`SdlCanvas::copy`/`drawLyricOverlay`
    对纹理设 `SDL_ScaleModeLinear`；GL 歌词 overlay 在 viewport scale != 1
    时由 `GL_NEAREST` 切到 `GL_LINEAR`；1:1 保持最近邻，不影响窗口像素基线；
  - `--app-trace` 尺寸/过滤变化时记录
    `window.scale output=<W>x<H> filter=linear|nearest`；
  - `srplayer` 菜单/Reader 新增 `--window-size <W>x<H>` 测试钩子（仅覆盖
    初始窗口/backbuffer 尺寸）；
  - 新增 `fullscreen_scale_verify.py` 并接入 `fixture_verify.py --pixel`：
    1280/1600 双后端 trace、SDL/GL 放大 parity max=1、双线性比最近邻更接近
    参考、真实 `window_mode=false` 桌面全屏 1920×1080 -> linear；
  - 证据 `docs/evidence/logs/2026-12-24-fullscreen-linear-scaling.txt`。
- [x] 原版全屏机制确认与放大评估（D-2026-12-24-03）：
  - `tools/win32/hook/hook.cpp` 新增 `IDirect3DDevice9::Reset` hook 日志
    （present 参数、backbuffer、windowed、screen、adapter_mode）；
  - 动态实测原版 `WindowMode=OFF`：初始 CreateDevice 窗口化 1280×720；
    Reset 后 `windowed=0`、screen/adapter_mode/窗口均 1280×720、无边框
    topmost；MINFILTER/MIPFILTER=POINT（1:1 输出，不参与面板缩放）；
  - 独占全屏下 GDI 截屏仅得 1280×720 空白前缓冲，面板放大由 GPU/显示器
    scaler 完成，软件无法测其像素；算法侧新增
    `tools/analysis/upscale_algorithm_compare.py` 对比 nearest/bilinear/
    bicubic/lanczos；
  - 决定保留 clone 桌面原生全屏 + 双线性（不切系统显示模式），记录于
    `docs/devlog/2026-12-24-03-original-fullscreen-compare.md` 与
    `docs/evidence/logs/2026-12-24-original-fullscreen-compare.txt`。
- [x] 软缩放滤镜管线与性能评估（D-2026-12-24-04）：
  - GL `GlCanvas` 增加 1280×720 FBO + 后缩放 shader（默认 bilinear 保持
    原直绘路径，1:1/默认全屏 parity 不变）；新增 `--scale-filter
    bilinear|sharp|fsr1|bicubic`（菜单与 Reader，trace `window.scale.filter`）
    与 Reader `--scale-bench` 测试钩子；
  - `sharp`=sharp-bilinear-simple 整数 prescale（分数倍等同整帧双线性，
    2×/3× 清晰无 wobble）；`fsr1`=AMD MIT EASU 12-tap 边缘自适应；
    `bicubic`=Catmull-Rom 4×4；
  - Iris Xe 1080p `--scale-bench 300`：bilinear 2.87ms p95 4.05、
    sharp 3.02ms p95 4.41、fsr1 5.86ms p95 7.03、bicubic 5.97ms p95 7.30
    （FSR1/bicubic 约 2× bilinear）；决定默认 bilinear，滤镜作为可选；
  - 证据 `docs/evidence/logs/2026-12-24-scale-filter-pipeline.txt`。
- [x] Free Play 加载卡与 Title↔Song Select 过场（D-2026-12-23-04）：
  - 原版动态捕获补齐 Title→Free Play、Song Select EXIT→Title，以及已有
    Song Select→Reader/Reader→Song Select：Title→Song Select 为 Wait 卡
    crossfade 32 tick + 黑 4 tick + Windmill 32 tick；Song Select→Title 为
    crossfade 16 tick + 黑 3 tick + Windmill 16 tick（返回路径 2×进度）；
    Song Select→Reader 为 crossfade 32 tick + 黑 19 tick + Swirl 32 tick；
    Reader→Song Select 关闭幕布后直接 Windmill 32 tick；
  - 原版 `Wait.bmp`（`0x681b48`，`0x41cb70` 载入 `[app+0x138]`）为 240×352
    RGB，顶部 240×72 是完整 `Now Loading` 卡（黑底、白字、右侧吉祥物、
    下划线）；目标帧黑底 1280×720 上在 `(1024,632)` 绘制卡片，crossfade
    公式 `out=(1-f)*old+f*WaitFrame`（画面拟合系数旧场景/卡/黑底和≈1）；
  - `src/import/ui_import.cpp` 新增 optional `now_loading = Wait.BMP`，本地
    `original` 导入 39 张纹理；`generate_default_ui.py::make_now_loading()`
    生成自有 240×72 PNG（黑底白字+自绘音符吉祥物+下划线），default 包与
    manifest 同步；`validateUiPack` 校验 `now_loading` 宽 240 高≥72；
  - 新增 `src/render/loading_overlay.{h,cpp}`（顶部 240×72 卡装载到黑底
    1280×720 目标帧 + `loadingFadeAlpha`）；`AppSession` 新增
    `beginLoadingOverlay/clearLoadingOverlay/drawLoadingOverlay`，遮罩支持
    `durationTicks` 参数（标准 32，返回 Title 路径 16 进度 tick）；
  - `select_main.cpp` 增加菜单 loading 状态机（FadeToLoading→Black→
    MaskReveal）：Title→Select 与 Select→Title/EXIT/Esc 使用 Wait 卡 +
    Windmill；Select→Reader 使用 Wait 卡 + 黑场后提交 Reader（随后 Reader
    Swirl/退出 Windmill）；输入在过场期间锁定；`loading.start/tick/phase/end`
    写入 `--app-trace`；`--menu-shot`/`--menu-auto-quit`/`--menu-tick`/
    `--auto-launch` 绕过/禁用保持截图与 fixture 确定性；
  - 新增 `menu_transition_verify.py`（SDL/GL 三路径：Title→Select、
    Select→Title、Select→Reader→Select，单窗口与 trace/顺序断言）并接入
    `fixture_verify.py --pixel`；`srmask_test` 覆盖 loading target/alpha；
    `ui_pack_verify.py`/`player_selftest.py`/`continuous_app_verify.py` 通过。
