# D-2026-12-16-06 Fixture 尾帧、四路径矩阵与 headless smoke

- 状态：完成（fixture 尾帧 + 17 变体 jitter 原版对齐 + 38 变体四路径矩阵 + 3 用例 smoke）
- 关联：`tools/analysis/make_fixture.py`、`fixture_jitter_matrix.py`、
  `fixture_path_matrix.py`、`fixture_reader_compare.py`、
  `fixture_smoke.py`、`original_fixture_run.py`、`D-2026-12-16-05`
- 目标：补齐 FAIL/CLEAR/ABORT 的 Fade 尾部，让 result 发生在 fixture
  窗口内；把 clone 主对比切到 headless `srreader`；扩展四路径 jitter/rate
  矩阵和无外部依赖 smoke。

## 实现

### 1. Fixture Fade 尾部

`make_fixture.py` 新增第 7 个可选参数 `tail_frames`（默认 8）：
当录制的最后一个 state 是 5（FAIL/CLEAR/ABORT）时，追加确定性的
`delta=1, state=5` 尾帧，使 `Fade > 21` 后的 Done/result 落在 fixture
窗口内。ABORT 也追加尾部（此前 offset 0 恰好在最后一帧进入 Done，
偏移后的变体会越过 fixture 末尾）。

`make_fixture_fps.py` 等速率 fixture 也由新脚本的整段重采样生成四路径
30/60/144 变体（state 3/4/6/5 全段，自动附加 Fade 尾帧和 Retry/Abort
输入）。

### 2. 四路径 jitter/rate 矩阵

新增 `tools/analysis/fixture_path_matrix.py`：

- FAIL / CLEAR / RETRY / ABORT 四路径；
- jitter：audio −40/−20/0/+20/+40 ms；RETRY 增加 state 6 输入偏移
  2/4/10/16 帧；ABORT 增加 Esc 偏移 4/8 帧；
- rate：30/60/144 FPS 全段重采样；
- 每个变体同时跑 `srreader --fixture` 与 `srreplay --frames`，逐帧比对
  frame / hit / final 行，并断言最终 phase/result/gauge/score/skip。

当前本地结果：

```text
fixture_path_matrix.py: cases=38 failures=0
```

覆盖：FAIL 8、CLEAR 8、RETRY 12、ABORT 10 个变体。全部最终状态：
FAIL `Done/1/g0/s0`、CLEAR `Done/0/g59/s0`、RETRY `Play/g20/s0`、
ABORT `Done/2/skip1/g20/s0`。

### 3. Jitter 矩阵切到 headless reader

`fixture_jitter_matrix.py`：

- clone 侧改为 `srreader --fixture`，同时跑 `srreplay` 交叉校验，
  两者 hit/score 不一致直接报错；
- audio 偏移扩展到 −40/−20/−10/−5/−2/−1/0/+1/+2/+5/+10/+20/+40 ms，
  保留 input ±1/2 帧；
- 新增 `--offline` 复用已保存原版日志，不启动游戏。

完整 17 变体（audio −40/−20/−10/−5/−2/−1/0/+1/+2/+5/+10/+20/+40 ms、
input ±1/2 帧）离线回放全部逐 hit 0 mismatch：

| 变体 | orig hits | reader hits | score | mismatch |
|---|---:|---:|---:|---:|
| audio −40 ms | 18 | 18 | 279 | 0 |
| audio −20 ms | 18 | 18 | 1530 | 0 |
| audio ±1/2/5/10 ms / 0 | 18 | 18 | 1530 | 0 |
| audio +20 ms | 18 | 18 | 601 | 0 |
| audio +40 ms | 18 | 18 | 279 | 0 |
| input −2 / −1 / +1 / +2 帧 | 16 / 3 / 8 / 5 | 同左 | 290 / 105 / 313 / 94 | 0 |

±20/±40 ms 已实际跨过 grade 边界（score 从 1530 变到 601/279），原版与
headless reader 仍逐 hit、score 完全一致；新增 4 个变体的原版日志在
`out/game-run/fixture_jitter_a±20/40ms_i+0f.log`。

### 4. 无外部依赖 smoke

新增 `tools/analysis/fixture_smoke.py`：

- 基于仓库自带 `data/songs/demo` 谱面生成 3 个短 fixture：
  play_fail（4 lane hits + miss → fail）、retry（RetryWait Enter → Play）、
  abort（Esc >30 tick → Fade → Done）；
- 不需要原版日志/游戏，只依赖构建出的 `srreader` 与 `srreplay`；
- 逐行比对两者 frame/hit/final，并断言结果。

```text
fixture_smoke.py: cases=3 failures=0
play_fail: Done/1 gauge23 score260 hits4
retry:     Play/gauge20/score0
abort:     Done/2 skip1/gauge20/score0
```

### 5. 尾部原版验证

新增 `tools/analysis/original_fixture_run.py` 作为单次原版 fixture 捕获器
（支持 `--auto-free 1` 与 `--wait-index`）。新 `fixture_fail`
（12876+8 帧）原版重跑日志 `out/game-run/flow_fixture_fail_tail.log`：

```text
fixture.load frames=12884
原版消费到 index 12879，result=1 在 fixture 窗口内
```

`fixture_reader_compare.py` 已去掉“result 必须在窗口内才比较”的例外，
改为比较 reader final 与预期最终状态；`fail` 尾部 fixture 原版/reader
一致：`Done/1/skip0/gauge0/score0`。

CLEAR 的 result 0 是初始值，原版 hook 不会发出 `flow.result` 变化事件，
因此 CLEAR 仍用既有 `flow_fixture_clear.log` 验证 `3→4→5`/gauge 59/score 0；
尾部 fixture 的 `Done/0/gauge59/score0` 由 headless reader 与 `srreplay`
及四路径矩阵（含 AutoFree）共同验证。

## 复现

```powershell
python tools\analysis\make_fixture.py out\game-run\flow_retry2.log out\fixture_fail
python tools\analysis\make_fixture.py out\game-run\flow_clear1.log out\fixture_clear
python tools\analysis\fixture_reader_compare.py   # 24 用例 0 失败
python tools\analysis\fixture_jitter_matrix.py --offline   # 17 变体 0 mismatch
python tools\analysis\fixture_path_matrix.py      # 38 变体 0 失败
python tools\analysis\fixture_smoke.py            # 3 用例 0 失败
```

新增/更新的本地证据：

- `out/game-run/flow_fixture_fail_tail.log`（fail 尾部原版，result 1 在窗口内）；
- `out/fixture_jitter/results.csv`（17 变体完整结果）；
- `out/fixture_path_matrix/results.csv`（四路径 38 变体）；
- `out/fixture_smoke/`（demo 合成 fixture）。
