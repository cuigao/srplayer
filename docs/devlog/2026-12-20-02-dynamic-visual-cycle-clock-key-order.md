# D-2026-12-20-02 动态视觉全周期：BGANIM 切组门控、角色时钟、音符层序与 Kuchi 色键

- 状态：完成（新增 4 组原版捕获共 445 帧全部 0 差异；全部 20 个原版像素用例通过；离线基线更新）
- 关联：`specs/05-rendering-and-layout.md`、`specs/20-render-layers.md`、`specs/03-rhythm-rules.md`、`tasks/render-layers.md`、`roadmap.md`
- 结论标记：`[实测]` 来自原版 framebuffer 逐像素捕获与原始资源比对

## 1. 新增原版捕获矩阵

### 1.1 `sr09_cycle`（225 帧，SR09 + `fixture_trace2_nokey`）

覆盖 SR09 全部 BGANIM 切组和 CHAR00 角色事件，每个时间窗按 30Hz tick
（fixture 60fps 每 2 帧）采样：

| 时间窗（秒） | 行范围 | 覆盖事件 |
|---|---|---|
| 0.95–1.62 | 57..97 | BGANIM 1.001 group0（transition1 淡入 16 阶）；角色 group0 |
| 34.67–36.33 | 2080..2180 | CHAR00 34.8→group0、35.67→group1；BGANIM 35.62→group2 |
| 49.93–51.60 | 2996..3096 | CHAR00 50.0→group3、51.172→group0；BGANIM 51→group1 |
| 59.90–60.43 | 3594..3626 | CHAR00 60.0→group2 |
| 82.90–84.30 | 4974..5058 | CHAR00 82.98→group0、83.625→group1；BGANIM 83.575→group2 |
| 107.40–108.00 | 6444..6480 | CHAR00 107.625→group1 |
| 135.37–136.10 | 8122..8166 | BGANIM 135.5→group1；CHAR00 135.672→group0 |

配合已有 `sr09_bganim_early`（11.45）、`sr09_bganim`（98.3 + group3
`extra=[40,30]` 循环）、`sr09_bganim_end`（106.5），SR09 的全部 BGANIM/CHAR
切组均已原版捕获。初始实现出现 43 帧差异，逐项定位后全部消除。

### 1.2 `sr03_echar`（172 帧，SR03 + `fixture_trace2_nokey`）

- 1078..1222 step8：BGANIM 18.001 transition4（group0 16 阶）；
- 1287..1446 step4：BGANIM 21.52 transition1 + CHAR00 21.64→group1，
  覆盖 10 帧口型循环；
- 2943..3000、3123..3180、4659..4692、6633..6669 step2：CHAR00
  49.2→group0、52.2→group1、77.8→group0、110.7→group1；
- 8154..8190 step2：CHAR00 136.001→group0 前的口型循环尾段。

### 1.3 `sr03_lyric_empty` / `sr03_lyric_empty_hq`（各 24 帧）

SR03 重新 `srimport` 后补齐 80.571s 的空歌词事件；两个捕获分别强制
`SRHOOK_WORD_MODE=1`（WordNormal）与 `2`（WordHiQuality），fixture 4824..4870
step2，验证空歌词清屏和两种 GDI 歌词管线。

## 2. 根因与修复

### 2.1 BGANIM `transition!=0` 的切组门控用当前原始音频时间

原实现用 `visualTimeSeconds`（floor 30Hz）判断 BGANIM 切组；序列首帧
fixture 63..93 比 clone 早一阶。实测各切组门控满足：以**当前帧原始
`timeSeconds`** 与 `cue.time` 比较（`cue.time <= timeSeconds`），进入后
`backgroundTransitionTicks` 仍每帧累加 delta、激活帧自身 delta 不计，
`step=min(16,ticks/kind)` 阶梯不变。

- `drawBackground` 与 `main` 的 `activeCue` 对 `group>=0 && transition!=0`
  使用 `timeSeconds`；
- `transition==0` 的 BGANIM（98.3/106.5）继续用 scene tick 时钟；
- BGPIC/BGPANEL 与 transition 1..4 现有捕获保持通过。

### 2.2 角色使用“上一帧已存音频时间”，且口型相位也基于上一帧

原实现角色组选择和口型相位都用当前帧 `visualTimeSeconds`。逐一核对角色
切换边界帧（SR09 2088/2140/5018/6458、SR03 8154 及 1299/1303）后确认：

```text
charRawTime    = 上一帧的原始 timeSeconds（主循环 scene/character 更新在
                 music update 刷新流位置之前）
charVisualTime = floor(charRawTime * 30) / 30
组选择：cue.time < charRawTime（严格）
口型：elapsed = max(0, charVisualTime - active.time + 30ms)
```

`ReaderView` 新增 `characterTimeSeconds` / `characterVisualTimeSeconds`；
`main` 维护 `previousFrameTimeSeconds`（初始/reset 为当前 time，每帧末尾
提交；fixture 下即上一行音频时间）。该规则修复：

- SR09 34.8、35.67 两组提前一帧，83.625、107.625 两组延后一帧；
- SR03 136s 前最后口型帧相位（fixture 8154）；
- SR03 21.67/21.74 两个 1px 混合差异。

### 2.3 音符两遍绘制：先全部 note，再全部 alphabet

`sr09_cycle` 在 fixture 8122..8166 每帧出现 4 个像素差异，位于
137.003s `U`+`D` 和弦在 x=881 的 `U` 字右上角与另一音符边缘重叠处。
原版顺序是先把所有 note.png 画完，再统一画所有 alphabet.png；clone 原先
逐音符交替画 note/alphabet，后一个 note 的半透明边缘盖住了前一个音符的
字母。`drawNotes` 改为收集可见音符后两遍绘制，8122..8166 全部归零。

### 2.4 Kuchi 色键：同时支持左上角像素色与绿幕阈值

SR03 `Kuchi01.bmp` 没有绿幕，左上角底色为 `(255,250,228)`；原版按**左上角
像素色**做透明键，clone 只按绿色阈值判断，导致每个口型格中 19 个底色像素
被画成不透明（在 BGANIM 淡入背景上表现为 x=664,y=249 的 2 LSB 差异）。
`Texture::load` 的 `transparentGreen` 路径（Headless 与 SDL/GL 两分支）改为
同时透明化：颜色等于左上角 key 像素，或满足原绿色条件
`G>=200 && R<60 && B<60`。SR03 重新导入后本地包同步了 80.571s 空歌词；
SR09 仍走绿色阈值。

### 2.5 `alpha=254` 覆盖度取 255（`sheet.png` 右列）

原版软件混合表把 alpha=254 作为 255 覆盖处理（`sheet.png` 右列在清空
framebuffer 上为 `src-1`）；clone `PixelCanvas` 原按 `(src*a+dst*(256-a))>>8`
得到 `src-2`。新规则：

```cpp
ia = (a == 254) ? 255 : a;
inv = 256 - ia;
dst = (src * ia + dst * inv) >> 8;
```

- SR03 fixture3155 的 `x=1279` 像素差从 3 降到 ≤2；`lyrics/lyricend/trans`
  原有捕获最大差从 2 降到 1；
- 不改 `pixel_compare.py` 容差：默认 tolerance=1，仅指定用例允许
  `x=1279` 单列 ≤2；不恢复全局 tolerance=2；
- 离线 default UI 因该覆盖度修正更新 `pixel_baseline.json`，A/B 仍为 0。

## 3. 验证结果

```text
新增捕获：
  sr09_cycle              225 帧 diff_pixels=0 max=2 -> OK
  sr03_echar              172 帧 diff_pixels=0 max=2 -> OK
  sr03_lyric_empty         24 帧 diff_pixels=0 max=1 -> OK (WordNormal)
  sr03_lyric_empty_hq      24 帧 diff_pixels=0 max=1 -> OK (WordHiQuality)

全量原版像素捕获（20 个用例）：
  python tools/analysis/fixture_pixel_verify.py --original
  abort/capdemo/clear/fail/fail_overlay/hit/lyricend/lyrics/retry/
  sr03_echar/sr03_lyric_empty/sr03_lyric_empty_hq/sr09_bganim/
  sr09_bganim_early/sr09_bganim_end/sr09_cycle/sr09_empty_press/
  trans/trans12_full2/trans4  全部 diff_pixels=0 -> OK

全量回归：
  fixture_verify.py --pixel：smoke 9 / reader_compare 24 / render 12 /
  path_matrix 40 / jitter / fps144 / 离线像素 A/B+baseline 全部 OK
  12 个 C++ *_test.exe 全部 OK
```

## 4. 涉及文件

```text
src/render/reader_scene.{cpp,h}
src/render/texture.cpp
src/render/canvas.cpp
src/reader/main.cpp
tools/analysis/fixture_pixel_verify.py
tools/analysis/pixel_baseline.json
docs/devlog/2026-12-20-02-dynamic-visual-cycle-clock-key-order.md
docs/devlog/INDEX.md
docs/specs/05-rendering-and-layout.md
docs/specs/20-render-layers.md
docs/tasks/render-layers.md
docs/roadmap.md
```
