# D-2026-12-16-10 真实 144 FPS fixture（跳过 Present 阻塞）

- 状态：完成（原版实测 144.00 FPS；30 s 144 fixture 14 hits/score 830 与 reader 0 mismatch）
- 关联：`tools/win32/hook/hook.cpp`、`tools/analysis/original_fixture_run.py`、
  `tools/analysis/fixture_144_check.py`、`D-2026-12-16-03`

## 根因与方案

之前 `SRHOOK_FIXTURE_FPS=144` 实测只有 ~60 FPS：即使 device 的
`PresentationInterval=IMMEDIATE`，`HookedPresent` 仍调用真实
`IDirect3DDevice9::Present`，窗口化 DWM/vsync 把主循环压在 ~60 FPS，
QPC gate 根本轮不到限速。

新增 `SRHOOK_FIXTURE_NOPRESENT=1`：

- `HookedPresent` 保留 QPC gate / frame 计数 / sampler / trace；
- 直接返回 `D3D_OK`，不调用 `realPresent`（不交换 backbuffer）；
- 主循环由 hook 的 QPC gate 精确节拍，不受 DWM vsync 限制；
- `original_fixture_run.py` 增加 `--no-present` 设置该环境变量。

这只用于 fixture 行为验证，不用于正常渲染/截图。

## 实测

### 60 s 144 fixture（wait index 1800）

```powershell
python tools\analysis\original_fixture_run.py out\fixture_fps144 `
  out\game-run\flow_fixture_fps144_nopresent.log --fps 144 --no-present `
  --wait-index 1800 --settle 1
python tools\analysis\fixture_144_check.py out\fixture_fps144 `
  out\game-run\flow_fixture_fps144_nopresent.log
```

```text
fps=143.98 max_idx=2027 orig_hits=4 clone_hits=4
orig_score=160 clone_score=160 mismatch=0 score_match=1
```

### 30 s 144 fixture（完整消费 4321 帧）

```powershell
python tools\analysis\make_fixture_fps.py out\game-run\dinput_trace2.log `
  out\fixture_fps144_30 144 30
python tools\analysis\original_fixture_run.py out\fixture_fps144_30 `
  out\game-run\flow_fixture_fps144_30_nopresent.log --fps 144 --no-present `
  --wait-index 4320 --settle 0.5
python tools\analysis\fixture_144_check.py out\fixture_fps144_30 `
  out\game-run\flow_fixture_fps144_30_nopresent.log
```

```text
fps=144.00 max_idx=4320 orig_hits=14 clone_hits=14
orig_score=830 clone_score=830 mismatch=0 score_match=1
```

## 新工具

`fixture_144_check.py <fixture> <hook.log>`：

- 从 `fixture.frame` / `flow.trace(tms)` 计算实际消费 FPS；
- 解析原版 `judge.hit` 与 score；
- 跑 headless `srreader` 同 fixture，按 max_idx 比较 hits 和 score。

## 限制

- `--no-present` 跳过真实 Present，只用于验证主循环/fixture 时序与判定，
  不能用来截屏或验证最终画面；
- 30 s / 60 s 两个 144 fixture 都是 144 FPS 实测；更长整曲 144 尚未跑；
- 真 144 FPS 环境下的窗口显示/渲染仍受 DWM 影响，不在本任务范围。
