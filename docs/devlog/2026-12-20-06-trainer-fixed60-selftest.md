# D-2026-12-20-06 训练器 / FIXED60 非交互自检与组合矩阵

- 状态：完成（CLI A-B 循环/自检退出 + 12 组合矩阵 + 音频时钟纯函数单测）
- 关联：`specs/04-audio-clock-and-frame-modes.md`、`tasks/clock-chain.md`、
  `tools/analysis/trainer_selftest.py`、`tools/analysis/fixture_verify.py`、
  `src/reader/main.cpp`、`src/audio/audio_clock.{h,cpp}`、`tests/audio_clock_test.cpp`
- 结论标记：`[实测]` 本地无头 fixture / 无音频 live 运行；`[静态]` 代码路径

## 1. 非交互训练器入口

`srreader` 新增（训练器用，不改原版默认行为）：

```text
--loop-a <sec>     A-B 循环起点
--loop-b <sec>     A-B 循环终点（必须 > A）
--max-loops <n>   完成 n 次循环后退出，用于非交互自检
```

校验：只给一个端点、`B <= A`、`--max-loops > 0` 但无循环端点均在选项解析阶段报错。
循环回绕时打印：

```text
trainer.loop,<n>,<a>,<b>,<score>,<gauge>
trainer: loops=<n> frames=<m> last_score=<s> last_gauge=<g> stopped=<0|1>
```

- 实时音频/无音频路径：到达 B 时 `captureLoop()` 保存 `LoopSnapshot`、`resetTo(A)`
  重载判定/归零气槽分数/重置动画相位；达到 `--max-loops` 时置 `running=false`。
- fixture 路径：把 fixture 音频时间按 `[A,B]` 回绕（cycle 递增时回绕一次），
  等价执行 `captureLoop()/resetTo(A)`，使训练器自检无需窗口/音频设备；
  默认未设置 `--loop-*` 时 fixture 行为完全不变。
- `--fixed60` 仍只设置 `frameCapHz=60` 并打印
  `fixed60: enabled (60Hz frame pacing)`；不改音频主时钟/30Hz 判定。

## 2. 音频时钟 write/play 纯函数单测

`AudioClock` 增加两个静态纯函数并在 `positionTicks/playPositionTicks` 复用：

```text
audibleFrames(cursorFrames, latencyFrames) = max(0, cursor - latency)
ticksFromFrames(frames, sampleRate, tickRate=88200)
```

- 1 s @44.1k / 48k 均为 88,200 words；
- 20 ms 缓冲（44100 Hz 下 882 帧）使 audible 比 submitted 落后 1,764 words；
- `AudioClock::loadSilence(2.0, 48000, 2)` + `seekSeconds(1.0)` 无需设备即可验证
  游标 1.0 s = 88,200 words 与 submitted 别名。
- `tests/audio_clock_test.cpp` 编为 `sraudio_test`（14 个 C++ 测试之一）。
  原版硬件输出延迟绝对值仍未测（见 D-2026-12-20-04），此处只验证时钟换算。

## 3. `trainer_selftest.py` 矩阵

无头 fixture 使用 `data/songs/demo` + `out/trainer_selftest/fixture`（360 帧 60Hz
合成音频时间），`--auto-free 1` 在 1.0s 命中 demo 音符使气槽到 21：

```text
--fixture ... --auto-free 1 --word off
  --loop-a 0.5 --loop-b 1.1 --max-loops 2
```

断言：

- `--fixed60`：启动行存在；恰好 2 条 `trainer.loop,1/2,0.5,1.1,0,21`；
  `trainer: loops=2 ... last_gauge=21 stopped=1`；
- 无 `--fixed60`：启动行不存在，循环结果逐行相同；
- `--audio-clock write` 与 `--audio-clock play`：结果逐行相同；
- 矩阵 30/60/144 Hz（`--fixture-fps`）× `write/play` × `fixed60 on/off` 共
  **12 组合**：全部与基线行一致、fixed60 行有无正确；
- 非法参数组合（缺 loop-b、B<=A、max-loops 无 loop）均非 0 退出并给出原因；
- `--live` 可选（有桌面会话时）：`srreader --no-audio --play --no-intro --fixed60
  --loop-a 0.2 --loop-b 0.4 --max-loops 1` 实测约 0.8s 内完成，
  `trainer.loop,1,0.2,0.4,0,20`，`trainer: loops=1 frames=20 ... stopped=1`。

`fixture_verify.py` 默认套件新增 `trainer_selftest` 步骤（无头、无外部依赖）。
`clock_chain_report.py fixture` 的 30/60/144 原版 offset 0 差回归保持不变；
`--fixed60` 在 fixture 回放中不改变判定 trace（只影响实时帧节拍与启动行）。

## 4. 验证输出

```text
python tools/analysis/trainer_selftest.py --live
  trainer matrix: 12 combos 30/60/144 x write/play x fixed60 -> OK
  trainer live: trainer.loop,1,0.2,0.4,0,20 | trainer: loops=1 frames=20 last_score=0 last_gauge=20 stopped=1
  trainer_selftest: ok
14 个 build-cmake/Release/*_test.exe 全 OK（含 sraudio_test / srchartparse_test）
```

涉及文件：

```text
src/reader/main.cpp
src/audio/audio_clock.h
src/audio/audio_clock.cpp
tests/audio_clock_test.cpp
tests/chart_parse_test.cpp
CMakeLists.txt
tools/analysis/trainer_selftest.py
tools/analysis/fixture_verify.py
docs/devlog/2026-12-20-06-trainer-fixed60-selftest.md
docs/devlog/INDEX.md
docs/specs/04-audio-clock-and-frame-modes.md
docs/tasks/clock-chain.md
docs/roadmap.md
```
