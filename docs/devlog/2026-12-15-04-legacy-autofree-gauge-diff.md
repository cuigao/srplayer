# D-2026-12-15-04 AutoFree gauge 动态对比：legacy vs 原版

- 状态：完成（首轮动态对比）
- 目标：用同一首歌、同一 AutoFree 输入，动态比较 legacy 与原版的
  auto-note 时序 / 气槽变化，而不是只比最终结果。
- 关联：`tools/analysis/auto_gauge_compare.py`、`srreader --judge-trace`

## 方法

1. 导入原版 SR01：

```powershell
.\build-cmake\Release\srimport.exe --game "archive\Symphonic Rain" `
  --song SR01 --out data\songs\SR01 --language en
```

2. 原版：AutoFree + flow detour（不开 tick watch，`DSOUND_POS=0`）：

```powershell
$env:SRHOOK_FLOW_WATCH='1'
$env:SRHOOK_FLOW_DETOUR='1'
$env:SRHOOK_AUTOFREE='1'
$env:SRHOOK_JUDGE_WATCH='1'
$env:SRHOOK_JUDGE_ARM='1'
```

3. Clone：同一首、同难度、AutoFree：

```powershell
.\build-cmake\Release\srreader.exe --song data\songs\SR01 `
  --no-audio --play --auto-free 1 --difficulty hard --quit-on-end `
  --flow-trace out\traces\clone_sr01_clear.csv `
  --judge-trace out\traces\clone_sr01_judge.csv
```

4. 对齐两侧第一个 Play 帧，提取每次气槽变化的相对时间：

```powershell
python tools\analysis\auto_gauge_compare.py `
  out\game-run\flow_sr01_judge.log out\traces\clone_sr01_clear.csv
```

## 结果

```text
original_play=28.225s  clone_play=2.976s
gauge_steps original=40  clone=40
first_change_ms original=0  clone=0
phase_diff_ms mean=-21.9  abs_mean=21.9  max=25  min=0
interval_diff_ms abs_mean=1.92  max=18  min=0
verdict: interval max 18 ms vs one logic tick 33 ms -> OK
```

前几个 step：

```text
step 1  original= 9882  clone= 9875  diff= -7
step 2  original=10116  clone=10091  diff=-25
step 3  original=10316  clone=10292  diff=-24
step 4  original=10966  clone=10942  diff=-24
```

- auto-note 的**间隔/顺序**与原版一致：40 次气槽变化，间隔最大差 18 ms，
  小于一个 30 Hz tick（33 ms）；
- 第一条 auto note 的出现时间几乎相同（9.882 s vs 9.875 s）；
- 但整体存在约 **-22 ms 的固定相位差**：clone 的气槽更新比原版早约
  2/3 个 logic tick；
- 最终 `gauge=59 / score=0 / result=0`（AutoFree 不加分，气槽封顶）；
  原版 state `1→2→3→4→5`，clone `Intro→Track1→Play→Track3→Fade→Done`。

## 追加：带音频 vs `--no-audio`

用同一 SR01 AutoFree，去掉 `--no-audio` 再跑一次（miniaudio 44.1 kHz，
199.396 s）：

```text
audio:    phase_diff mean=-32.2 ms  interval abs_mean=10.72 ms max=22 ms
no-audio: phase_diff mean=-21.9 ms  interval abs_mean=1.92 ms  max=18 ms
```

带音频后相位差没有缩小，反而又多早 ~10 ms，间隔也更抖。

## Judge clock 对比（严格）

原版 flow trace 现在记录 `now`（`music+0x1B30`）。按气槽 step 对齐，
比较原版 `now` 与 clone `judge_words`：

```powershell
python tools\analysis\auto_gauge_compare.py `
  out\game-run\flow_sr01_now.log out\traces\clone_sr01_clear.csv --clock judge
```

结果：

```text
gauge_steps original=40 clone=40
judge_clock_diff_words mean=+42.1 abs_mean=45.9 max=880 min=0
37/40: diff = -2 words  (0.023 ms)
 2/40: diff = +880 words (10 ms, one quantum)
verdict: max 880 words vs one 10 ms quantum 882 words -> OK
```

原版 `now = 882*k + 2`，clone `judge_words = 882*k`，所以 37/40 只差已知的
2-word 相位；2 个 step 是晚了一个 10 ms bucket。

结论：**判定时钟本身基本逐 step 对齐；22 ms 是墙钟/播放缓冲，不是
legacy 判定时钟差异。**

## play-position 模式

`srreader --audio-clock play` 使用：

```text
play cursor = miniaudio write cursor - (periodSize * periods)
            = cursor - 1323 frames (30 ms)
```

同一 SR01 AutoFree 重跑：

```text
wall phase_diff_ms: mean=-2.0  abs_mean=6.7  max=95
wall interval_diff_ms: abs_mean=11.05  max=93
judge_clock_diff_words: max=884 (one 10 ms quantum + 2-word phase)
verdict: OK
```

- 墙钟气槽时刻从 no-audio 的 -22 ms 缩到 **-2.0 ms**，确认之前的 22 ms
  就是输出缓冲；
- `judge_words` 残留 ±1 个 10 ms quantum，是桶边界/回调相位造成的；
- audio callback period（441 frames = 10 ms）让间隔抖动比 no-audio 大
  （11 ms vs 1.9 ms）；
- no-audio 的 `judge_words` 恰好差 2 words，是因为它的帧时钟相对播放位置
  偏早、跨桶更早，不代表更“正确”的时钟源。

严格按“事件发生时刻”对齐，用 play-position；严格按“10 ms bucket 数值”
对齐，还需要再对齐量化桶相位，或接受一个 quantum。

## 重复性（3 次原版 + 3 次 clone play）

三次 SR01 AutoFree：

| pair | wall phase mean | judge-clock mean | judge max | ≤1 quantum |
|---|---:|---:|---:|---:|
| run1 | -2.0 ms | -1.5 ms | 10 ms | 40/40 |
| run2 | -5.6 ms | +1.5 ms | 40 ms | 39/40（1 个 hitch） |
| run3 | -5.7 ms | +2.7 ms | 10 ms | 40/40 |

跨运行比较（40 个气槽 step）：

```text
原版 now run1/run2/run3:
  39–40/40 step 在 ±1 个 10ms quantum 内
  mean -0.5 .. -1.5 ms
  一次 run2 出现 +3528 words (40ms) 的 hitch

clone play2/3/4:
  40/40 step 在 ±1 quantum 内
  mean +0.75 .. +2.75 ms
```

墙钟：

```text
phase mean: -2.0 / -5.6 / -5.7 ms
interval abs_mean: 11.0 / 12.9 / 11.5 ms
偶发 60–90 ms 的 audio callback/frame hitch
```

结论：

- **bias 稳定**：play-position 后墙钟平均在 -2 ~ -6 ms，run-to-run 约 ±4 ms；
- **逐 step 不是 bit-exact**：原版和 clone 都在 ±1 个 10 ms quantum 内波动，
  原版也有一次 40 ms hitch；
- 这是 OS 定时器 / DSound / miniaudio callback / frame 相位的底噪，
  不是谱面或 legacy 判定逻辑差异；
- 若需要 bit-exact，只能使用确定性 replay，而不是实时 OS 时钟。

## 解释（修正）

- 这不是 note 时间/谱面差异；40 次气槽变化的间隔最大差 18/22 ms，
  小于一个 30 Hz tick；
- 原版 `now` 是 **DSound play cursor**（播放位置）；
- clone `--no-audio` 用 **墙钟/帧累加**；
- clone 带音频用 **miniaudio write cursor**（写入位置，领先播放位置约
  一个设备缓冲）；
- 因此 ~22 ms 主要来自 **播放位置 vs 写入/墙钟的缓冲延迟**，
  带音频多出的 ~10 ms 是 miniaudio 的 write-ahead；
- 但按 `judge_words` 对齐后，判定时钟只差 2 words（37/40）或一个
  10 ms quantum（2/40），说明 legacy 判定逻辑与音轨时间一致。

如果要严格对齐原版的“墙钟显示/视觉”时刻，legacy 也应使用
**play-position**（write cursor 减去设备延迟），或增加输出延迟补偿。
`--audio-clock play` 已加入；`--output-latency-ms` 目前只在 Precise 生效。

## 未能对比的部分

原版 `SRHOOK_JUDGE_WATCH` 的 `0x452000` 在 AutoFree 下 **0 次命中**
（`flow_sr01_judge.log` 只有 `judge.arm`），说明 AutoFree 不走普通
note judge 路径，无法用这个 hook 抓逐 note 的 grade/delta。

Clone 侧 `--judge-trace` 可用：

```text
rows=235  all Perfect  auto=1  offset=0
```

所以本轮能对比的是：

- auto-note 出现顺序/间隔；
- 气槽变化曲线；
- 最终 result/gauge/score。

逐 note 的 `now/noteTime/delta/grade` 原版对比，需要手动输入或
DInput 事件级注入，当前仍不可用。

## 下一步

1. ✅ 原版 flow trace 已记录 `now`；`auto_gauge_compare --clock judge` 已可用。
2. ✅ clone 已加入 `--audio-clock play`（write cursor - period*periods）；
   墙钟平均 -2 ~ -6 ms，逐 step 在一个 10 ms quantum 内。
3. 如果要求 **bit-exact bucket 数值**：还需要对齐 10 ms 量化桶相位，
   或用实际 queued frames 代替固定 buffer 减法；剩余底噪是一个 quantum。
4. 手动输入路径：用物理按键抓一组 `judge.hit`，clone 用同一输入回放，
   比较 grade/delta。
5. 或者接受“judge clock ≤1 quantum、墙钟 bias 几 ms、偶发 hitch”，
   进入其他 P1/C8 工作。
