# D-2026-12-16-09 ABORT 路径变体原版逐项验证

- 状态：完成（ABORT 10/10 变体原版/reader 一致；路径矩阵 38 变体回归 0 失败）
- 关联：`tools/analysis/fixture_path_matrix.py`、
  `tools/analysis/original_fixture_run.py`、`D-2026-12-16-06`、
  `D-2026-12-16-08`

## 实现

- `original_fixture_run.py` 新增 `--wait-result`：
  - 等原版日志出现 `flow.result` 后 settle，适配追加 Fade 尾帧的短 fixture。
- `fixture_path_matrix.py` 新增：
  - `--original`：对选中变体实际启动原版并比较：
    - `judge.hit`（fixture index/lane/noteTime/grade）；
    - `flow.result` result；
    - 最后一帧 `flow.trace` 的 skip/gauge/score；
  - `--variant <name>`：单变体复跑（例如 `fps30`）。
  - results.csv 增加 `original_same` 列。

## 验证

由于 ABORT fixture 只有约 2 秒（103+8 尾帧），可以低成本跑完整变体矩阵：

```powershell
python tools\analysis\fixture_path_matrix.py --original --path abort
```

结果（10/10）：

| 变体 | reader final | 原版 result/skip/gauge/score | hits | 结果 |
|---|---|---:|---:|---|
| abort audio −40/−20/0/+20/+40 ms | Done/2/skip1/g20/s0 | 2/1/20/0 | 0 | OK |
| abort offset 4 / 8 | Done/2/skip1/g20/s0 | 2/1/20/0 | 0 | OK |
| abort fps 30 / 60 / 144 | Done/2/skip1/g20/s0 | 2/1/20/0 | 0 | OK |

说明：首次 `abort/fps30` 原版导航未进入 Play，单独复跑
`--original --path abort --variant fps30` 通过；原版日志在
`out/game-run/path_matrix_abort_<variant>.log`。

## 回归

```text
fixture_path_matrix.py（无 --original）: cases=38 failures=0
fixture_smoke.py: cases=3 failures=0
fixture_render_compare.py: cases=6 failures=0
```

## 剩余限制

- FAIL/CLEAR/RETRY fixture 约 200 秒，完整逐项原版重跑成本高；这三条路径
  目前为原版基础 fixture 对照 + 变体 reader/replay 逐帧自洽。
- ABORT 变体原版验证只看最终 result/skip/gauge/score（无输入音符）；
  逐帧相位时间仍以 reader/replay 帧对照为准。

## 复现

```powershell
python tools\analysis\fixture_path_matrix.py --original --path abort
python tools\analysis\fixture_path_matrix.py --original --path abort --variant fps30
python tools\analysis\fixture_path_matrix.py
```
