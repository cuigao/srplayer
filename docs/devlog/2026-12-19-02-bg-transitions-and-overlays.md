# D-2026-12-19-02 背景转场 tick 化、Caption 相位、Continue 全帧与回归收尾

- 状态：完成（原版 13 组像素捕获全部 0 差异，容差见 §6）
- supersedes：`D-2026-12-19-01` 中 Caption pre-Play tick 数（83→82）与
  原版捕获容差策略的说明
- 关联：`specs/05-rendering-and-layout.md`、`specs/20-render-layers.md`、
  `specs/21-freeplay-flow.md`、`specs/03-rhythm-rules.md`、
  `tasks/render-layers.md`、`tasks/freeplay-flow.md`
- 结论标记：`[实测]` 来自反汇编或原版 framebuffer 捕获；其余为工具/实现记录

## 1. 背景转场：统一 16 步、delta tick 驱动

### 现象

`trans12_full2` 原版捕获（fixture `retry_a+0ms` 完整从 0 运行，采样
65.5/67.5/89.8/111.5 s 附近 64 帧）与 clone 对比时，背景在转场帧出现大面积
差异；`transition1/2` 旧实现按墙钟/视觉时间连续插值，而原版是阶梯。

### 实测规律 `[实测]`

对 `transition = kind ∈ {1,2,3,4}`：

```text
ticks = 激活帧之后各帧 deltaTicks 的累加和（激活帧自身的 delta 不计）
step  = min(16, ticks / kind)          // 整数除法
alpha = min(255, step * 16)            // step=16 -> 255
```

- 每帧都画上一张不透明，再用 `alpha` 叠当前张。
- 16 步在 30Hz delta tick 下总时长：type1 ≈ 0.533s、type2 ≈ 1.067s、
  type3 ≈ 1.600s、type4 ≈ 2.133s。
- 密集捕获中：transition1 依次为 ticks 1→alpha16、2→32、…、15→240；
  transition2 为 ticks 2→16、4→32、…、32→255；
  111.5s 的 transition2 激活帧 `delta=1` 不参与累计。
- 旧文档曾说 transition1 是连续淡入、transition4 是 0.133s/步；对像素捕获
  而言正确描述是**全部 1..4 都是 16 步，只是每步消耗 `kind` 个 delta tick**。
  这也解释了旧录屏中 transition4 的 ~0.133s/步。

### 实现

- `ReaderView` 新增 `backgroundTransitionStep`、`backgroundTransitionTicksValid`。
- `main.cpp` 维护 `bgCueIndex`、`bgTransitionTicks`、`bgTransitionInitialized`：
  - 激活新 cue 的帧把 `bgTransitionTicks=0`，该帧 delta 不计；
  - 后续帧累加 `max(0, deltaTicks)`；
  - reset/Retry/重新开始时重新初始化。
- `drawBackground` 在 `transition 1..4` 且无 `bganimFadeSeconds` 覆盖时使用
  `explicitStep`；`cueAlpha` 时间路径只保留给实验性 BGANIM 淡入/非 tick 场景。
- **切片 fixture 的起点处理**：`clear/retry/abort/fail` 等切片从曲末约 199s
  开始，此时最后一个 cue（176s 的 `songbg_en`，type4）早已完成。若不处理，
  clone 首次看到 active cue 会误当成刚激活并显示上一张背景。初始化时若
  `cue.time < visualTimeSeconds`，用
  `floor((visualTimeSeconds - cue.time) * 30)` 估算已累计的 delta tick，再走
  同一 `step = min(16, ticks / kind)` 公式；完整从 0 开始的原版捕获不受影响。
- 验证：`trans12_full2` 64 帧 diff_pixels=0（x=1279 最大2，其余≤1）；
  新增 `trans4`（97s，type4）24 帧 diff_pixels=0（x=1279 最大2）；
  原有 `trans` 20 帧（type3）仍全过。

## 2. Fade 幕布裁剪与 render compare

- `drawFadeCurtain` 去掉 `bottom` 的 450 截断：原版 state-5 幕布继续推进，
  由 canvas 的 `{0,0,1280,450}` 背景裁剪区截断。截断到 450 会让最后几帧的
  扇贝边进入可见区，导致 abort 捕获 fixture_100 大差。
- `fixture_render_compare.py` 原先把 draw trace 的 `ry+rh` 直接与原版
  `min(450, y+h)` 比；draw trace 记录的是未裁剪 dst。工具改为同样取
  `min(450, max(ry+rh))` 后，`abort_render`、`short_fail_render`、
  `short_clear_render` 全部恢复 OK。

## 3. Caption / Demo 相位与 hook 修正

### hook `SRHOOK_AUTOFREE=2`

- 旧 `hook.cpp` 只解析 `'0'`/`'1'`，`SRHOOK_AUTOFREE=2` 被忽略，导致原版
  没有进入 Demo（`[0x6C3D00]=2`）；旧 `fb_pixel_probe_capdemo` 实际不是
  Demo 捕获，不能作为证据。
- 修复为 `0/1/2` 都强制写入 `[0x6C3D00]`，重建
  `build-win32/Release/srhook.dll`。
- `fb_dump` 日志的 Windows 路径在 `hook.cpp` 中做 JSON 反斜杠转义（之前
  转义只在未提交修改中，重建后才生效）。
- 原版 Demo 捕获：`flow_pixel_capdemo3.log` + `fb_pixel_capdemo3`，fixture
  `out/fixture_trace2`，144 FPS、`--no-present`、`SRHOOK_AUTOFREE=2`，
  抓 fixture 0..90 共 91 帧。

### pre-Play tick 数修正

- 从原版日志统计进入 state 3 之前：state 1 delta 合计 **82**，state 2 为 0；
  fixture 第 0 帧再贡献 delta=1。旧实现按 83 ticks 预置
  `captionBlinkTicks=8`（`D-2026-12-19-01` §2.5），实际应为
  `82 mod 15 = 7`、`82 / 15 = 5` 次翻转，`captionFrame=1`。
- 修正 clone fixture 初始化为 `captionBlinkTicks=7`、`captionFrame=1`。
  原版捕获的帧翻转点为 fixture 16、46、76（每 30 帧 = 15 delta ticks），
  clone 现在 91 帧全部一致，max channel diff=1。
- 既有 `clear`、离线 auto 基线和其它捕获未受破坏。

## 4. 自动 Miss 使用 committed tick 与 delta>0

- `RhythmJudge::updateWithClock(autoTick, committedTick, deltaTicks, grace)`
  对应原版 `0x451870` 自动路径：
  - 自动音符仍按 `autoTick` 在任意帧触发；
  - 普通音符只有 `deltaTicks > 0` 才执行自动 Miss，阈值比较
    `committedTick - note.tick >= 9408 + grace`（`committedTick` 是上一
    提交的时间线窗口 `loWords`，不是每帧 `now`），且保留 `!sample.empty()`
    条件。
- `srreader`（flow + Original 时钟）和 `srreplay` 改调该入口；
  `srjudge_test` 增加 delta=0 不 Miss、boundary=9408、committed tick、
  auto 帧触发与不二次 Miss 的断言。

## 5. FAIL Continue 覆盖层 12 帧全覆盖

- FAIL fixture 的 state 6 `sub` 每 60 个 fixture 帧递增一次，依次对应
  overlay_frame 0..11；对应当前捕获索引：
  `60,183,243,303,363,423,483,543,603,663,723,783`。
- 原版捕获：`out/game-run/flow_pixel_fail_overlay.log` +
  `fb_pixel_fail_overlay`（`fail_a+0ms_short60`，auto=0）。
- clone 12 帧 diff_pixels=0、max=1。原 `fail` 用例继续覆盖后续 Fade 帧
  （fixture 910/940），两者都作为回归用例。

## 6. 回归用例与容差（最终口径）

`fixture_pixel_verify.py --original` 现共 13 个原版捕获用例，全部通过：

| case | fixture | frames | 容差 | 结果 |
|---|---|---:|---|---|
| hit | fixture_trace2 | 19 | tol1 + col1279≤2 | diff0 max2 |
| trans | fixture_trace2 | 20 | tol1 + col1279≤2 | diff0 max2 |
| trans12_full2 | retry_a+0ms | 64 | tol1 + col1279≤2 | diff0 max2 |
| trans4 | retry_a+0ms | 24 | tol1 + col1279≤2 | diff0 max2 |
| lyrics | fixture_trace2 | 7 | tol1 + col1279≤2 | diff0 max2 |
| lyricend | fixture_trace2 | 10 | tol1 + col1279≤2 | diff0 max2 |
| clear | clear_a+0ms_short60 | 8 | tol1 | diff0 max1 |
| capdemo | fixture_trace2 (`--auto-free 2`) | 91 | tol1 | diff0 max1 |
| fail | fail_a+0ms_short60 | 5 | tol1 | diff0 max1 |
| fail_overlay | fail_a+0ms_short60 | 12 | tol1 | diff0 max1 |
| retry | retry_a+0ms_short60 | 12 | tol1 | diff0 max1 |
| abort | abort_a+0ms_short60 | 13 | tol1 | diff0 max1 |

规则（不再使用全局 tolerance=2）：

- 默认 tolerance=1；只有 `hit/trans/trans12_full2/trans4/lyrics/lyricend`
  允许 `x=1279` 单列 ≤2（`sheet.png` alpha=254 的原版脏矩形历史）。
- `clear/fail/fail_overlay/retry/abort/capdemo` 连 x=1279 也必须 ≤1。
- 比较前只比 RGB，忽略 BGRA alpha=0。

全量回归：

```text
python tools/analysis/fixture_pixel_verify.py --original   -> 13 原版用例 OK
python tools/analysis/fixture_verify.py --pixel            -> overall OK
所有 build-cmake/Release/*_test.exe                        -> 12/12 OK
python tools/analysis/fixture_render_compare.py 全 12 用例 -> OK
```

## 7. 复用要点 / 坑

- 原版转场必须在**从 0 开始的 faithful fixture** 上抓；从曲中切片运行的
  fixture 起始 BGA 历史固定为 `songbg_cn`，不能用来推演转场状态。
- 抓原版前确认 hook DLL 已重建（`cmake --build build-win32 --config Release`），
  否则改了的 `hook.cpp` 不会生效；`SRHOOK_AUTOFREE=0/1/2` 都要检查日志中的
  `flow.autofree` 行。
- 原版桌面导航偶发失败（日志出现 `nav attempt N did not reach state 3`），
  超时后重跑一次即可；`--wait-index` 不能超过目标 fixture 后续状态实际
  覆盖的索引。
- `fb_dump` 日志的 `fixture` 已经是呈现帧下标；`render.blit` 的 `fixture`
  是下一帧下标（工具中 `-1`），两者不要混用。
- render trace 记录绘制调用参数（未裁剪），像素/可见区域要按 canvas clip
  或原版日志的 `min(450, y+h)` 解释。

## 8. 涉及文件

```text
src/reader/main.cpp
src/render/reader_scene.{h,cpp}
src/render/lyrics.cpp
src/game/rhythm_judge.{h,cpp}
src/cli/replay_main.cpp
tests/rhythm_judge_test.cpp
tools/win32/hook/hook.cpp
tools/analysis/fixture_pixel_verify.py
tools/analysis/fixture_render_compare.py
tools/analysis/pixel_compare.py
tools/win32/README.md
docs/devlog/2026-12-19-02-bg-transitions-and-overlays.md
docs/devlog/INDEX.md
docs/tasks/render-layers.md
docs/tasks/freeplay-flow.md
docs/specs/{03-rhythm-rules,05-rendering-and-layout,20-render-layers,21-freeplay-flow}.md
```
