# 时钟链待办与验收（Clock Chain Tasks）

- 关联：`D-2026-12-09-15`、`D-2026-12-20-03`、`D-2026-12-20-04`、`specs/04`、`specs/17`、`specs/18`
- 状态：核心时钟链完成（D-2026-12-20-03）；硬件绝对输出延迟单列，MusicTimingMode/AVG 特效归属已闭合（D-2026-12-20-04/05），训练器自检 D-2026-12-20-06
- 图例：`[x]` 完成 / `[~]` 部分或阻塞 / `[ ]` 待办
- 证据：`D-YYYY-MM-DD-NN`、`specs/xx`、`SR.exe+RVA`

## A. 分析（工具与证据）

### A0 基线

- [x] `timeSetEvent 5ms/5ms` — D-2026-12-09-01
- [x] DSound `192000B@48k` / `705600B@44.1k` — D-2026-12-09-15
- [x] `judge.hit` / `judge.trace` 记录 `now/lo/noteTime`
- [x] 30Hz 谱号 — D-2026-10-18-14
- [x] Present QPC 时间戳

### A1 Hook 扩展（`SRHOOK_CLOCK_WATCH=1`）

- [x] `clock.sample`（now/lo + streamPos + play/write）
- [x] `dsound.pos`（游戏调用 GetCurrentPosition）
- [x] `winmm.timegettime`（value + caller）
- [x] `dinput.event` / `dinput.state`
- [x] `judge.unit`（首次键按下捕获 `TMusicUnit`）
- [x] `tms` / QPC 字段统一
- [~] 限流：clock 40000 / timegettime 4000 / dinput 20000
- [x] 文档：`tools/win32/README.md`

### A2 静态定位

- [x] 音频时钟 `0x451870` / `0x4518A7`，`+0x1B2C` 流对象，vtable+0x18，`shr 1` — D-2026-10-18-05
- [x] `+0x1B30/+0x1B38` 写入点：流位置 / 时间窗 — D-2026-12-09-12/16
- [x] `timeSetEvent`：`0x4856F4`，5ms/10ms periodic，callback `0x485660` — D-2026-12-09-16
- [x] 心跳 `0x41E3D0`：`+A4` 子计数；10ms 触发 3/6/10、5ms 触发 6/13/20；仅 10/20 回零；`+318++`、`PulseEvent`
- [x] 主循环 `0x41E970`：`delta = +318 - +31C`；`0x41E550(delta)` — D-2026-12-09-16
- [x] C2 更新委托：`0x423BC0 -> 0x4042B0 -> 0x44E730(delta, device)`；`delta>0` 才调谱号
- [x] `0x451870` 早退：`delta==0` 且音频时间未变 → 返回 — D-2026-12-09-16
- [x] `0x41E550` step 全序：事件泵 → 场景 tick → 输入 → music update → 视图 update → 平滑（2 参：`delta, device`） — D-2026-12-14-03
- [x] Free Play 入口 `0x4032F0`：装 music 委托、`0x422860` → 全局 mode 4、跑主循环 — D-2026-12-14-03
- [x] 委托方向：`[form+2E4]`=视图（`0x432E00`，Free Play 空）；`[form+2E8]`=music（`0x432E50`） — D-2026-12-14-03
- [x] `0x44E730` 状态机 1..7；仅状态 3（演奏）调 `0x451870` — D-2026-12-14-03
- [x] `0x451870` 音符结构（28B）、1176/4704/9408 距离、视觉生成、歌词、两路输入 — D-2026-12-14-03
- [x] `0x452000` 等级跳表 `[Miss,Miss,Good,Perfect]` 与 `0x451730` 计分 — D-2026-12-14-03
- [x] HUD：`0x451670` 气槽数字、`0x4517D0` 分数数字、`0x451F64` 灯 — D-2026-12-14-03
- [x] 重绘：`0x49A6A0` 每帧追加矩形；`[music+0x50]` BGA 层、`[music+0xA4]` 音符层 — D-2026-12-14-03
- [x] `MusicTimingMode` 读取/分支：默认 `[0x6C3D0C]=1` WAVE；配置
  `0x40F296..0x40F31E` 写 1/0，`0x4033E5` 复制到 `[music+0x25C]`；
  `0x45187E` WAVE 读流位置、TIMER 用 `[app+0x328]*88.2`（D-2026-12-20-04）
- [x] 游戏不直接调 DSound `GetCurrentPosition`（hook 无 `dsound.pos`，走流对象）
- [x] DInput 路径：`0x451CEB` 缓冲事件 + `0x451570` 8 键边沿（静态）
- [x] 判定/Auto 采样 `Play` 调用点：均 `0x451310`；Auto `0x451A4E`、
  手动命中 `0x452045`、空候选复用旧 `[1B18]` `0x45206F`
  （D-2026-12-20-04）
- [x] 5ms 下 `+A4` 触发点 13 = 66.7ms 的 5ms 取整（30/65/100 均分 100ms） — D-2026-12-14-03

### A3 动态相关性

- [x] `now` 斜率 `88.2 words/ms`（hit/trace）
- [x] `now` 量子 `882 words = 10ms`
- [x] `timeGetTime` 每帧（中位 17ms），caller `0x41B81B`
- [x] 曲目流 4.0s、菜单流 1.0s
- [x] C2 驱动：心跳 5/10ms + 主循环 `delta = +318 - +31C`；扫描约 10ms、反馈约 30Hz — D-2026-12-09-16
- [x] `now` vs `streamPos` 逐帧对齐：`clock_pos1.log` 1404 个活跃 sample，
  `now-streamPos/2` 1276×0、82×-882、43×-3528、2×-1764、1×-2646；`now` 全部
  `882k+2`，差异为 Present 采样与上次缓存窗口的量子滞后（D-2026-12-20-03）
- [x] SDL2 vs DirectInput 驱动→API 可读延时探针（D-2026-12-21-03）：
  Interception 注入 + 最小 SDL/DInput probe；spin N=300 中位 SDL 744us /
  DInput 691us；30/60/144Hz 轮询分布两路径一致；A+S 100/100 顺序保持；
  30 键 sweep 全匹配。探针不包含物理键盘/声卡绝对延迟。
- [~] DSound play/write 直接对比（阻塞：`PRIOLEVELNEEDED 0x88780046`）
- [x] 输入事件 → 判定延迟：`clock_pos1.log` 23 次 0/15/16/32ms，中位 15ms；
  `dinput_trace2.log` 75 次 0/15/16/31ms，中位 15ms、p95 31ms
  （DInput 缓冲事件下一次 30Hz 更新消费；D-2026-12-20-03）
- [~] tick 间隔直方图：`clock_pos1.log` Present gap 中位 16ms p95 31ms max32，
  `flow.trace` state3 delta 0/1（各约半）+1 次2；timer 线程 `clock.tick` 仍未命中

### A4 交叉验证

- [x] 30 / 60 / 144Hz 各跑一段：fixture 30/60/144 原版 log 与 clone judge
  逐 hit 0 差异（64/58/14），offset 分布一致（D-2026-12-20-03）
- [x] 每个动画标 `clock = song | tick30 | render`（BGA/角色/歌词/灯/谱号
  分层的 D-2026-12-19/20 捕获与 `specs/18`）
- [x] `MusicTimingMode` WAVE/TIMER 行为差异：WAVE=音频流 vtable+0x18
  `>>1`；TIMER=timer-ms 累加器 `[app+0x328]`（5ms 回调累加、进 Play
  清零）×88.2；clone 默认 WAVE，`--music-timing timer` 可切换并单测（D-2026-12-20-04）
- [x] 水波/Halo/雪/雨归属：AVG `TStageUnit` 场景 tick/绘制，`AVGBGEFFECT` 仅
  AVG 背景；`TMusicUnit` 无引用；雨为消息条贴图/音频/预渲染背景，无粒子
  （D-2026-12-20-05）

### A5 验收标准

- [x] C1–C8 总览表 + `timeline-overview` 图 — D-2026-12-14-05
- [~] 能回答 `now` 来源、tick 周期、输入映射、输出延迟：前三项 + TIMING 模式已闭合；
  原版绝对输出延迟本机无回环信号（见 D-2026-12-20-04），保留环境依赖
- [x] 同一谱面原版 vs 复刻的 `now - noteTime` 分布可比：30/60/144 fixture
  的 key hit offset 逐项 0 words 差（D-2026-12-20-03）
- [x] `specs/04` 不再有「待实现：时钟来源」

## B. 运行时实现（复刻）

### B1 时钟接口

- [x] `AudioClock` 暴露 `submittedSeconds` / `audibleSeconds` /
  `bufferLatencySeconds`（并保留 `position`/`playPosition` 兼容）
- [x] 判定/音符/视觉分层：音频 words + `visualTimeSeconds`
- [x] `--timing` 决定 legacy/precise，`--visual` 决定 refresh/smooth30
- [x] 输出延迟默认 0；precise 下可选；现提供 `--audio-clock write|play`

### B2 输入时间

- [x] 事件时间戳：`SDL_KEYDOWN` 的 timestamp 映射到音频 words
- [x] 输入偏移与输出延迟分离（`--input-offset-ms` vs `--output-latency-ms`）
- [x] 多键/和弦同 tick：按到达顺序入队；同扫描同 lane 只消费一次、不同 lane
  独立（`pendingLanes` + `RhythmJudge::laneConsumed_`；`fixture_smoke` 新增
  `play_fail_same_lane_dup` / `play_fail_multi_lane_dup`，D-2026-12-20-13）

### B3 动画

- [x] 灯/谱号/气槽/分数：heartbeat tick
- [x] 气槽 7 帧爆闪、分数跳字：复核闭合（D-2026-12-20-13）
  - 气槽 ≥40 时 `[+2B54]` 每更新 +1，8 次进 `[+2B50]`，0..3 循环、3 映射 1；
    大段帧 `(i>=3?1:0)+1+mapped*2`，5 大段×7 帧、10 小段×2 帧；
  - 分数 `0x4517D0` 9 位直接重算（`(score/10^i)%10`），无滚动动画；
    前导零隐藏、个位始终显示；
  - 与 `reader_scene.cpp` 实现逐项一致；原版捕获 0 差异
- [x] BGA/角色/歌词：`--visual refresh|smooth30`
- [x] 水波/Halo/雪：归属 AVG/TStageUnit，不接入 `reader_scene`（D-2026-12-20-05）
- [x] 雨：确认只是 `MesRain.png` 消息条/音频/预渲染背景，无粒子特效

### B4 调试与测试

- [x] 面板：submitted/audible、buffer、输入事件年龄、输入/输出偏移、frame dt、
  tick jitter、last judgment（实时/音频时间）
- [x] 时钟映射单测（heartbeat / wordsAt / miss grace）
- [x] 回放对比测试：clone CSV + `flow_compare.py` vs 原版 `flow_detour2.log`
  （FAIL/Continue；D-2026-12-15-01）、AutoFree CLEAR 与 ABORT（D-2026-12-15-03）、
  `fixture_path_matrix.py` 40 变体（D-2026-12-17-01）均通过（D-2026-12-20-15）
- [x] 30/60/144Hz 回放回归
- [x] 训练器/FIXED60 非交互自检：`--loop-a/--loop-b/--max-loops`、fixture 回绕、
  `trainer_selftest.py` 30/60/144 × write/play × fixed60 12 组合、`sraudio_test`
  （D-2026-12-20-06）

## C. 过时/已改道

- [x] ~~`clock.sample` 直接问 DSound `GetCurrentPosition`~~ → 改读流对象
- [x] ~~DInput8 未接~~ → hook 已装，待实测
- [x] 「HitLamp/气槽按帧计数」→ 已改为 30Hz（`specs/04`）

## D. 复现

```powershell
$env:SRHOOK_CLOCK_WATCH = '1'
$env:SRHOOK_JUDGE_WATCH = '1'
.\build-win32\Release\srhook_launcher.exe `
  --log "$PWD\out\game-run\clock.log" `
  --cwd "$PWD\out\game-run" --seconds 160 "$PWD\out\game-run\SR.exe"
python tools/analysis/clock_chain.py out\game-run\clock.log
```
