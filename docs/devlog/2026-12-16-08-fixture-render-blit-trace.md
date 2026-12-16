# D-2026-12-16-08 原版 fixture 帧完整 blit render trace

- 状态：完成（`SRHOOK_FIXTURE_RENDER=1`；jitter 30 s fixture 原版 4895/4895 note blit 匹配；render 6 用例 0 失败）
- 关联：`tools/win32/hook/hook.cpp`、`tools/analysis/original_fixture_run.py`、
  `tools/analysis/fixture_render_compare.py`、`D-2026-12-16-07`

## 实现

### 1. Hook：fixture 帧完整 blit 日志

新增环境变量 `SRHOOK_FIXTURE_RENDER=1`：

- `HookedBlit` 在 fixture active 期间直接写 JSONL：
  ```text
  {"frame":..., "op":"render.blit", "fixture":<index>, "kind":...,
   "caller":"...", "self":"...", "a":[dstX,dstY,w,h,srcBits,srcPitch,0,0],
   "idx":..., "special":..., "dest":"...", "pitch":...}
  ```
- 不再依赖 `blit.ring` 的每 30 帧采样/自动 dump；
- `original_fixture_run.py` 增加 `--render-trace`，设置该环境变量。

### 2. Comparator：原版动态 blit 对照

`fixture_render_compare.py` 新增解析 `render.blit`：

- 按 `fixture` index 聚合并按 `(kind, x, y, w, h)` 去重（同一 blit 会写
  scene/framebuffer 两个 dest）；
- 对照 reader `--draw-trace`：
  - `kind==2` note blit：与 reader `note.png` op 按 y 行容差 12、
    x 区间重叠匹配；
  - `kind==3` 全屏背景 `[0,0,1280,454]`：要求 reader `background` dst
    完全一致；
  - `kind==3` sheet `[267,450,1013,270]`：要求 reader `sheet` dst
    完全一致；
  - `kind==1` cursor / `kind==0` 幕布条 / `kind==4` 歌词条不做硬比较
    （cursor、fixture 从 Play 直接开始没有菜单幕布、歌词走 ImGui）。

## 原版重跑

- abort（103 帧）：
  `out/game-run/flow_fixture_abort_render.log`
  - `render.blit` 230 条；
  - `orig_bg=1/1`、`orig_sheet=1/1`。
- 30 s jitter baseline（1801 帧）：
  `out/game-run/flow_fixture_jitter_render.log`
  - `render.blit` 14296 条（kind2 note 10599 条）；
  - 去重后 note blit 4895 条，reader `note.png` 匹配 **4895/4895**；
  - 全屏背景 `4/4` 匹配；
  - reader/render trace 两次运行逐字节一致。

## 验证结果

```text
fixture_render_compare.py:
  base           OK frames=11792 ops=478112
  fail           OK frames=12884 ops=514696
  clear          OK frames=12019 ops=497063
  retry          OK frames=12059 ops=486617
  abort_render   OK frames=103   ops=3296   orig_bg=1/1 orig_sheet=1/1
  jitter_render  OK frames=1801  ops=68571  orig_notes=4895/4895 orig_bg=4/4
render cases=6 failures=0

fixture_smoke.py: cases=3 failures=0
fixture_reader_compare.py: cases=24 failures=0
```

## 复现

```powershell
python tools\analysis\original_fixture_run.py out\fixture_abort `
  out\game-run\flow_fixture_abort_render.log --render-trace --wait-index 102 --settle 1

python tools\analysis\original_fixture_run.py out\fixture_jitter\a+0ms_i+0f `
  out\game-run\flow_fixture_jitter_render.log --fps 60 --render-trace `
  --wait-index 1800 --settle 1

python tools\analysis\fixture_render_compare.py
```

## 剩余限制

- 原版是脏矩形 blit：note blit 矩形可能包含旧位置/裁剪后的合并区域，
  因此 note 对照使用 y 容差与 x 区间重叠，而不是逐字段相等；
- cursor、歌词 GDI、菜单幕布条未纳入 drawReader headless 对比；
- 若要逐像素/逐字段对齐，需要模拟原版脏矩形合并状态或直接比较 framebuffer。
