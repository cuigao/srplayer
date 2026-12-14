# 时钟链待办与验收（Clock Chain Tasks）

- 关联：`D-2026-12-09-15`、`specs/04`、`specs/17`、`specs/18`
- 状态：进行中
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
- [ ] `MusicTimingMode` 读取/分支
- [x] 游戏不直接调 DSound `GetCurrentPosition`（hook 无 `dsound.pos`，走流对象）
- [x] DInput 路径：`0x451CEB` 缓冲事件 + `0x451570` 8 键边沿（静态）
- [ ] 判定/Auto 采样 `Play` 的精确调用点
- [x] 5ms 下 `+A4` 触发点 13 = 66.7ms 的 5ms 取整（30/65/100 均分 100ms） — D-2026-12-14-03

### A3 动态相关性

- [x] `now` 斜率 `88.2 words/ms`（hit/trace）
- [x] `now` 量子 `882 words = 10ms`
- [x] `timeGetTime` 每帧（中位 17ms），caller `0x41B81B`
- [x] 曲目流 4.0s、菜单流 1.0s
- [x] C2 驱动：心跳 5/10ms + 主循环 `delta = +318 - +31C`；扫描约 10ms、反馈约 30Hz — D-2026-12-09-16
- [~] `now` vs `streamPos` 逐帧对齐（阻塞：需一次有效按键设置 `TMusicUnit`）
- [~] DSound play/write 直接对比（阻塞：`PRIOLEVELNEEDED 0x88780046`）
- [~] 输入事件 → 判定延迟（输入排空 5ms 已静态确认，动态分布未测）
- [~] tick 间隔直方图（Present vs timer；`clock.tick` 在定时器线程上未命中）

### A4 交叉验证

- [ ] 30 / 60 / 144Hz 各跑一段
- [ ] 每个动画标 `clock = song | tick30 | render`
- [ ] `MusicTimingMode` WAVE/TIMER 行为差异
- [ ] 水波/Halo/雪/雨归属（AVG vs 节奏画面）

### A5 验收标准

- [x] C1–C8 总览表 + `timeline-overview` 图 — D-2026-12-14-05
- [ ] 能回答 `now` 来源、tick 周期、输入映射、输出延迟
- [ ] 同一谱面原版 vs 复刻的 `now - noteTime` 分布可比
- [ ] `specs/04` 不再有「待实现：时钟来源」

## B. 运行时实现（复刻）

### B1 时钟接口

- [~] `AudioClock` 暴露 `submittedSeconds`；audible/anchor 在 reader
- [x] 判定/音符/视觉分层：音频 words + `visualTimeSeconds`
- [x] `--timing` 决定 legacy/precise，`--visual` 决定 refresh/smooth30
- [x] 输出延迟默认 0；precise 下可选

### B2 输入时间

- [x] 事件时间戳：`SDL_KEYDOWN` 的 timestamp 映射到音频 words
- [x] 输入偏移与输出延迟分离（`--input-offset-ms` vs `--output-latency-ms`）
- [~] 多键/和弦同 tick：按到达顺序入队

### B3 动画

- [x] 灯/谱号/气槽/分数：heartbeat tick
- [~] 气槽 7 帧爆闪、分数跳字：仍按既有实现
- [x] BGA/角色/歌词：`--visual refresh|smooth30`
- [ ] 水波/Halo/雪：若在范围，接进 `reader_scene` 并按 `timeSeconds` 驱动
- [ ] 雨：确认只做视频层，不做粒子

### B4 调试与测试

- [ ] 面板：submitted/audible、buffer、输入延迟、tick 抖动、`now-lastJudgment`
- [x] 时钟映射单测（heartbeat / wordsAt / miss grace）
- [~] 回放对比测试（clone CSV + flow_compare.py 已就绪，原版实跑待做）
- [x] 30/60/144Hz 回放回归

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
