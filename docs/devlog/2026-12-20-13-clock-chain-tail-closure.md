# D-2026-12-20-13 时钟链尾项：多键/和弦队列、气槽 7 帧爆闪与分数数字复核

- 状态：完成（多键/和弦队列新增同扫描重复用例；气槽/分数静态+像素复核闭合）
- 关联：`specs/03`、`specs/18`、`specs/20`、`tasks/clock-chain.md`、`roadmap.md`
- 关联记录：`D-2026-12-20-01`（空按/每扫描 lane 消费）、`D-2026-12-14-09`（分数重算）、`D-2026-12-19-02`
- 结论标记：`[静态]` 原版反汇编；`[实测]` fixture smoke / 现有原版像素

## 1. 多键/和弦同 tick 队列（闭合）

原版：

- `0x451CEB` 的 DirectInput 缓冲事件按到达顺序逐个调用 `0x452000(lane)`；
- `0x451870` 每次扫描先重置 pending grade（`beginInputFrame`），`0x452000`
  处理后把该 lane 置 `-1`，因此同一扫描内同一 lane 的后续 keydown 直接返回，
  不同 lane 仍各自判定（含空按 Miss、扣槽/清连击一次）；
- `0x451570` 8 键轮询边沿触发独立进入同一判定入口。

复刻：

- `reader/main.cpp` 的 `pendingLanes` 严格按事件到达顺序入队；Original 模式
  在本次 update 以 `[clockWindow.loWords, frameRawWords]` 逐个窗口调用，
  同帧重复 lane 由 `RhythmJudge::handleKeyWindow` 的 `laneConsumed_` 忽略，
  不同 lane 独立；`delta==0` 时排空但不判定（与原版 drain 一致）；
- Precise 模式按事件时间戳 words 逐个 `handleKey(lane, words)`；
- `RhythmJudge` 空按 Miss 规则保持 `D-2026-12-20-01`。

新增 `fixture_smoke.py` 用例（reader 与 srreplay 逐行一致、precise 确定性）：

| 用例 | 同帧输入 | 结果 |
|---|---|---|
| `play_fail_multi` | A 命中 + S 空按（两 lane） | hits=5, gauge=22, score=200 |
| `play_fail_same_lane_dup` | A ×2 同扫描 | hits=4, gauge=23, score=260（与 base 相同） |
| `play_fail_multi_lane_dup` | A + S ×2 同扫描 | hits=5, gauge=22, score=200（与 single-S 相同） |

## 2. 气槽 7 帧爆闪 / 分数数字（复核闭合）

- `0x44EF10` + `0x44F04D..0x44F0C5`：
  - `gauge >= 0x28` 时每次更新 `[+2B54]++`；到 8 归零并 `[+2B50]++`，
    `>3` 归 0；`state==3` 映射为 1；
  - 已点亮大段帧 `= (i>=3 ? 1 : 0) + 1 + mapped*2`；低于 40 时无爆闪
    `(i>=3?1:0)+1`；未点亮为 0；小段按 `gauge%10`；5 大段×7 帧、10 小段×2 帧。
- 复刻 `reader/main.cpp` 的 `gaugeAnimTick/State` 与
  `reader_scene.cpp::drawScore` 公式一致；此前原版像素捕获（`capdemo` 91 帧、
  `clear`、`fail`、`sr09_cycle` 等）中气槽 ≥40 / <40 分支全部 0 差异。
- 分数 `0x4517D0`：对 9 位数字按 `(score / 10^i) % 10` 直接重算，无滚动/
  缓动；前导零只隐藏 `i>0` 的位置，个位始终显示。复刻
  `drawScore` 按有效位数从低位绘制；`hit`/`clear`/`fail`/`fail_overlay`
  等原版像素用例 0 差异；`srjudge_test` 校验分数累积/上限。
- 结论：无代码改动；B3 两项由 [~] 改为 [x]。

## 3. 回归

```text
fixture_smoke.py: cases=11 failures=0（新增 2 用例；reader/srreplay 一致）
fixture_verify.py --pixel: overall OK
fixture_pixel_verify.py --original --jobs 4: 20 用例 diff_pixels=0
15 个 C++ 测试全过（既有 srjudge_test 已覆盖同 tick 两 lane 与同 lane 重复）
```

## 4. 输出延迟 loopback（保持环境阻塞）

- 本机 `audio_latency.py` 设备组合不合法 / 无有效回环信号（`D-2026-12-20-04`），
  原版绝对输出延迟仍无实测数值；
- 默认补偿保持 `0`（`--output-latency-ms` 可手动覆盖）；输入→判定中位 15ms、
  submitted/audible/buffer 估算、30/60/144 Hz 对齐均已闭合；
- 不为闭合条目伪造硬件绝对值；待有 loopback 设备时再实测。

证据：`docs/evidence/logs/2026-12-20-clock-chain-tail.txt`。
