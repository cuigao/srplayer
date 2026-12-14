# D-2026-12-14-17 Legacy/Precise 时间线

- 状态：完成（核心 + 测试）
- 关联：`tasks/freeplay-flow.md` F7、`specs/21`、`specs/04`
- 上一步：`D-2026-12-14-16` 帧率回放

## Legacy

### HeartbeatClock

新增 `src/game/heartbeat_clock.{h,cpp}`：

| 模式 | tick |
|---|---|
| `legacy5` | 30 / 65 / 100 ms |
| `legacy10` | 30 / 60 / 100 ms |
| `smooth30` | 1/30 s |
| `render30` | 帧 dt 累加 |

- 默认 `sim`：单调时钟生成名义 tick；
- `--timer os`：Windows `timeSetEvent(5/10ms)`，其他平台回退 sim；
- `--fps-mode full|30`：30FPS 用 Present 后补到 33.3ms；
- Legacy 下输入 scan 随帧率变化。

### Reader

- 用 `HeartbeatClock::advance(now, dt)` 替换 `clefAccumulator`；
- `deltaTicks` 继续驱动 flow / clef / lamp / gauge；
- 30FPS 下 scan 约 30Hz，full 下保持音频量子/30Hz 门控。

## Precise

- `AudioAnchor { rawWords, monotonicSeconds }`；
- `TimelineClock::wordsAt()`：事件时间戳映射到音频 words；
- 输入事件带 `SDL_Event.key.timestamp`；
- `RhythmJudge::update(now, missGraceWords)`：
  - 默认 reorder 20ms；
  - 晚到事件仍能命中；
- 可选 `--output-latency-ms`；
- 判定时间来自音频 anchor，不来自渲染帧。

## VisualClock

- `--visual refresh`：BGA/角色/歌词按每帧时间；
- `--visual smooth30`：量化到 1/30s；
- `ReaderView.visualTimeSeconds` 只给视觉用；
- 音符位置仍用 `timeSeconds`（音频），判定不受视觉模式影响。

## 测试

```text
srheartbeat_test:
  legacy5 30/65/100
  legacy10 30/60/100
  1 秒 30 tick（30/60/144Hz、render30）
srjudge_test:
  miss grace 前不 Miss，超出后 Miss
srfreeplay_test:
  wordsAt 5ms -> 441 words，不经过 10ms 量化
all 11 tests ok
```

Smoke：

```text
legacy5 full / 30
legacy10 30
precise refresh / smooth30
--timer os（Windows）
```

## 文件

```text
src/game/heartbeat_clock.h/.cpp
src/game/timeline_clock.h/.cpp
src/game/rhythm_judge.h/.cpp
src/reader/main.cpp
src/render/reader_scene.h/.cpp
tests/heartbeat_clock_test.cpp
tests/freeplay_flow_test.cpp
tests/rhythm_judge_test.cpp
CMakeLists.txt
```
