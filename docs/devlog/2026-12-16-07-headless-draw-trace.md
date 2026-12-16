# D-2026-12-16-07 Headless drawReader 与 draw cue trace

- 状态：完成（真实 `drawReader` 在无 SDL/GL 下执行；draw trace 确定；5 个 fixture render 用例 0 失败；smoke 3/3）
- 关联：`src/render/canvas.{h,cpp}`、`src/render/texture.{h,cpp}`、
  `src/reader/main.cpp`、`tests/headless_canvas_test.cpp`、
  `tools/analysis/fixture_render_compare.py`、`fixture_smoke.py`、
  `D-2026-12-16-06`

## 实现

### 1. Headless Texture / Canvas

- `Backend::Headless`：
  - `Texture::load` 仅读取图片尺寸（PNG/BMP/GIF 头解析），不初始化
    SDL_image/SDL video/GL；
  - `Texture` 保存 `source()` 资源路径，`operator bool()` 对 headless 纹理为真；
  - `TextureCache` 在 fixture 模式使用 `Backend::Headless`，缓存 key 不变。
- `HeadlessCanvas : Canvas`：
  - 实现 `fillRect` / `copy` / `setClipRect` / `flush`；
  - 不进行像素操作，记录 `DrawOp`：
    `sequence, kind, texture, src, dst, color, clip`；
  - `clear()` 每帧重置 op 与序号。
- 新增 `tests/headless_canvas_test.cpp`（CMake `srheadless_test`）：
  验证 Headless BMP 尺寸/source、copy/fill 记录、clip 继承与清除、
  `clear()` 重置序号。

### 2. Reader fixture 接入真实 drawReader

`srreader --fixture` 每帧：

```text
clear HeadlessCanvas
drawReader(canvas, view, clef)
可选写 --draw-trace
可选写 --render-trace（原状态快照）
```

仍跳过 ImGui、SDL 窗口/Present、音频设备、`drawLyrics` 字体路径和
`drawContinueFallback`（默认 UI pack 由 `drawReader` 内的
`drawContinueOverlay` 覆盖）。

新增 `--draw-trace <csv>`：

```text
frame,seq,op,texture,src_x,src_y,src_w,src_h,dst_x,dst_y,dst_w,dst_h,
color_r,color_g,color_b,color_a,clip_x,clip_y,clip_w,clip_h
```

每帧输出实际 Canvas 调用；同输入两次运行逐字节一致。

### 3. Draw cue 对比器

新增 `tools/analysis/fixture_render_compare.py`：

- 同一 fixture 跑两次 `srreader`，比较 draw/render trace 字节一致；
- 校验 draw/render 帧集合一致；
- 每帧必须出现：`sheet`、`score_frame`、`score_digits`、`clef`、
  frame/fill 层；
- 状态与 cue 对齐：
  - `overlay_visible && overlay_frame >= 0` ⇔ `continue_*`；
  - `caption_mode != 0` ⇔ `caption_*`；
  - `lamp_visible` ⇔ `hit_lamp`；
- 可选对照原版 fixture 日志：
  - `fixture.frame` 映射 `frame -> fixture index`；
  - 检查该 fixture 帧上原版有 `d3d9.draw_up` 时 reader 有 draw op；
  - 原版 `blit.ring reason=bg a=[0,0,1280,720,...]` 背景 cue 对照。

本地结果：

```text
=== base:  OK frames=11792 ops=478112 draw_frames=6967
=== fail:  OK frames=12884 ops=514696 draw_frames=12880
=== clear: OK frames=12019 ops=497063 draw_frames=12011
=== retry: OK frames=12059 ops=486617 draw_frames=12059
=== abort: OK frames=103   ops=3296   draw_frames=103
render cases=5 failures=0
```

说明：原版现有 fixture 日志的 `blit.ring` 是脏矩形/按 caller 采样日志，
全屏背景 blit 只出现在菜单/切背景帧（fixture 窗口内 `bg_checked=0`），
因此原版侧目前主要验证 `d3d9.draw_up` 帧存在性；reader 侧已完整覆盖
`drawReader` 的每个 Canvas 调用。若后续需要逐 note/clef 顺序与原版
blit 对照，需要 hook 增加 fixture 帧专用完整 blit trace。

### 4. Smoke 扩展

`fixture_smoke.py` 现在同时检查 reader 产出 `draw.csv`：

- 每帧必需类别：`sheet/score_frame/score_digits/clef`；
- 场景覆盖：
  - `play_fail`：note、overlay、frame、clef 等；
  - `retry`：note、overlay 等；
  - `abort`：不允许 continue overlay；
- 仍比对 `srreader` 与 `srreplay` 的 frame/hit/final 行。

结果：

```text
fixture smoke: cases=3 failures=0
```

## 回归

- 12 个 C++ 测试全部通过（含新 `srheadless_test`）；
- `fixture_reader_compare.py`：24 用例 0 失败；
- `fixture_path_matrix.py`：38 变体 0 失败；
- `fixture_render_compare.py`：5 用例 0 失败；
- `fixture_smoke.py`：3 用例 0 失败；
- 交互模式 dummy SDL smoke 仍可正常进入结果（`result 1`）；
- 既有 `--render-trace` schema 未变。

## 复现

```powershell
python tools\analysis\fixture_render_compare.py
python tools\analysis\fixture_smoke.py
python tools\analysis\fixture_reader_compare.py
python tools\analysis\fixture_path_matrix.py
.\build-cmake\Release\srheadless_test.exe
```

## 限制与后续

- 原版 fixture 日志没有完整 per-draw blit（只有采样 ring 日志），
  逐 note 坐标/顺序对齐需要新增 hook fixture render trace；
- ImGui 歌词与 `drawContinueFallback` 不在 `drawReader` 内，未纳入 draw trace；
- draw trace 是行为/cue 级对比，不替代已有参考帧像素验证。
