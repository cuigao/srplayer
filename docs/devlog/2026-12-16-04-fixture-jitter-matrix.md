# D-2026-12-16-04 Fixture jitter 矩阵

- 状态：完成（30 s / 60 FPS，13 个变体，原版 vs clone 0 mismatch）
- 关联：`tools/analysis/fixture_jitter_matrix.py`、
  `make_fixture_fps.py`、`D-2026-12-16-03`
- 结论：audio ±1/2/5/10 ms 和 input ±1/2 帧下，原版的 hits/grade/score
  与 clone 完全一致。input 帧偏移显著改变命中数/分数，仍 0 mismatch。

## 方法

- 基准：`dinput_trace2` 的 state 3，30 s，60 FPS；
- `SRHOOK_FIXTURE_FPS=60`，Present wall-time 60.0 FPS；
- 每个变体重新生成 fixture；
- clone 用 `srreplay --frames`，原版用 launcher + fixture；
- 比较逐 hit `lane/noteTime/grade` 和 score。

变体：

```text
audio: -10, -5, -2, -1, 0, +1, +2, +5, +10 ms
input: -2, -1, +1, +2 frames（0 为 audio 基线）
```

## 结果

`out/fixture_jitter/results.csv`：

| 变体 | orig hits | clone hits | orig score | clone score | mismatch |
|---|---:|---:|---:|---:|---:|
| a-10ms | 18 | 18 | 1530 | 1530 | 0 |
| a-5ms | 18 | 18 | 1530 | 1530 | 0 |
| a-2ms | 18 | 18 | 1530 | 1530 | 0 |
| a-1ms | 18 | 18 | 1530 | 1530 | 0 |
| a+0ms | 18 | 18 | 1530 | 1530 | 0 |
| a+1ms | 18 | 18 | 1530 | 1530 | 0 |
| a+2ms | 18 | 18 | 1530 | 1530 | 0 |
| a+5ms | 18 | 18 | 1530 | 1530 | 0 |
| a+10ms | 18 | 18 | 1530 | 1530 | 0 |
| i-2f | 16 | 16 | 290 | 290 | 0 |
| i-1f | 3 | 3 | 105 | 105 | 0 |
| i+1f | 8 | 8 | 313 | 313 | 0 |
| i+2f | 5 | 5 | 94 | 94 | 0 |

## 观察

- audio ±10 ms 在这 30 s/18 hit 子集上没有改变 hit 数/分数：这些 hit
  的 grade 窗口足够宽，偏移仍落在同一档；不是 fixture 未生效（原版
  `now`/窗口日志和 clone 使用同一份音频偏移）。
- input ±1/2 帧显著改变命中：-1 帧只剩 3 hits，+1 帧 8 hits；原版与
  clone 在每种输入相位下仍然逐 hit 完全一致。
- 导航脚本每个变体前两次点击可能停在 title/menu，第三次进入 state 3；
  harness 会验证日志并重试。

## 复现

```powershell
python tools\analysis\fixture_jitter_matrix.py
# 单变体
python tools\analysis\fixture_jitter_matrix.py a+0ms_i+0f
```

结果：`out/fixture_jitter/results.csv`；日志
`out/game-run/fixture_jitter_<variant>.log`。

## 下一步

- 把 audio shift 扩大到会跨 grade 边界的范围（如 ±20/40 ms），验证
  audio 相位敏感区间；
- 扩展 jitter 矩阵到 FAIL/CLEAR/RETRY/ABORT；
- 144 FPS 需要 144 Hz/DWM-off 环境。
