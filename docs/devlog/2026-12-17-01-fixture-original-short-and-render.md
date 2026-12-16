# D-2026-12-17-01 原版短矩阵、导航修复与 render trace 扩展

- 状态：完成（28 短变体原版一致；render 12 用例 0 失败；整曲 144 FPS 43 hits/score 2165；统一 verify 全过）
- 关联：`tools/analysis/original_fixture_run.py`、`fixture_path_matrix.py`、
  `fixture_render_compare.py`、`fixture_smoke.py`、`fixture_verify.py`、
  `src/game/freeplay_flow.cpp`、`tools/win32/hook/hook.cpp`、
  `D-2026-12-16-11`

## 原版自动导航修复

- 点击按住时间由 60 ms 加长到 200–250 ms；点击后恢复用户原光标位置。
- 标题 → FreePlay → PLAY：标题后等 2.2 s，FreePlay 后等 3.0 s 再点 PLAY
  （FreePlay 有短暂转场），无响应时补一次 PLAY 点击。
- 导航期间将游戏窗口临时置顶并恢复前台；每次运行结束 taskkill 清理。
- 修复不可杀 zombie `SR.exe` 造成的 `find_window` 失败：
  - 启动前 kill 残留 live 进程；
  - 记录已有 PID，启动后只等待/使用新 PID；
  - `fixture_jitter_matrix.py` 也改为优先取最新 PID。
- Hook 在 fixture 模式下 `fixture.input` 记录实际服务的 DIEvent 注入次数/索引。
- 根因实测：旧运行留下一个 20 KB 的 terminating `SR.exe`（PID 16784，
  taskkill 报拒绝访问），`tasklist` 第一条始终是它；`sr_pid()` 取第一条
  导致 `find_window(pid)=0`，实际新游戏进程被忽略。改为按新 PID 定位后
  导航恢复稳定。

## 原版短 fixture 矩阵

`make_fixture.py` 的 `play_tail_frames` + `fixture_path_matrix.py
--short-play 60 --skip-rate --original`：

- FAIL 短：954 帧；CLEAR 短：111 帧；RETRY 短：118 帧；ABORT：111 帧。
- 28 个变体原版逐项通过（hits/result/skip/gauge/score/phase）：

```text
fail   5/5   a-40/-20/0/+20/+40ms      phases 945/945
clear  5/5   a-40/-20/0/+20/+40ms      phases 102/102
retry 10/10  audio 5 + retry2/4/10/16 + combo_a+20ms_r4
             phases 117/117
abort  8/8   audio 5 + offset4/8 + combo_a+20ms_o4
             phases 103/103, 105/105, 107/107
```

（clear/a+20ms 首次 nav 失败后单变体复跑通过。）

## 新发现并修正的 flow 差异

短 RETRY 原版对照发现：原版 Track3 完成与 stream-end 一样，也可在
`delta==0` 的 update 发生；clone 原来只在 `delta>0` 的 step 循环里处理
Track3→Fade/RetryWait，导致 retry 后相位晚一帧。

修正 `FreePlayFlow::tick`：
- Play `delta==0 && streamEnded` -> Track3（不在同一 update 继续处理 Track3）；
- 下一个 `delta==0` update 且已在 Track3 -> 按 gauge 进入 Fade/RetryWait。
- `srfreeplay_test` 新增 zero-delta Track3 回归；short retry 相位 117/117。

Hook stream-end 虚拟化同步修正：actual state==3 且非 lookahead 结束帧时
无条件把 `[stream+4]` 置 1，避免 retry 后残留 0 导致立刻再次进入 Track3。

## Render trace 扩展

`fixture_render_compare.py` 默认用例扩展到 12 个，全部通过：

```text
base                OK frames=11792 ops=478112
fail                OK frames=12884 ops=515058
clear               OK frames=12019 ops=497424
retry               OK frames=12059 ops=486619
abort_render        OK orig_bg=1/1 orig_sheet=1/1 orig_fade=20
jitter_render       OK orig_notes=4895/4895 orig_bg=4/4
short_fail_render   OK frames=953  orig_bg=2/2 orig_fade=20 orig_text=4
short_clear_render  OK frames=110  orig_bg=2/2 orig_fade=15 orig_text=4
short_retry_render  OK frames=117  orig_bg=3/3
rate30_render       OK frames=301  orig_notes=225/225 orig_bg=2/2
rate60_render       OK frames=601  orig_notes=692/692 orig_bg=2/2
rate144_render      OK frames=1441 orig_notes=909/909 orig_bg=2/2
render cases=12 failures=0
```

- short FAIL / CLEAR / RETRY 原版 `render.blit` 日志；
- 10 秒 rate 30/60/144 fixture 原版 `render.blit`（no-present 精确定速）；
- Fade curtain 逐帧 bottom 对齐；cursor/text 只统计不硬比较。

## 整曲 144 FPS

使用 60 s、8641 帧 144 fixture 完整消费：

```powershell
python tools\analysis\original_fixture_run.py out\fixture_fps144 `
  out\game-run\flow_fixture_fps144_full_nopresent.log --fps 144 --no-present `
  --wait-index 8640 --settle 1
python tools\analysis\fixture_144_check.py out\fixture_fps144 `
  out\game-run\flow_fixture_fps144_full_nopresent.log
```

```text
fps=144.00 max_idx=8640 orig_hits=43 clone_hits=43
orig_score=2165 clone_score=2165 mismatch=0 score_match=1
```

## 统一回归入口

`python tools/analysis/fixture_verify.py`：

```text
smoke            OK (cases=9 failures=0)
reader_compare   OK (cases=24 failures=0)
render_compare   OK (render cases=12 failures=0)
path_matrix      OK (cases=40 failures=0)
jitter_offline   OK
fps144           OK
overall: OK
```

`--with-original` 追加 ABORT 全变体原版与 FAIL/CLEAR/RETRY 短矩阵原版。

## 工具

新增 `tools/analysis/fixture_verify.py`：

- 默认顺序跑 smoke、reader_compare、render_compare、path_matrix、
  jitter_offline、可选 144 检查；
- `--with-original` 追加 ABORT 全变体原版与 FAIL/CLEAR/RETRY 短矩阵原版。
