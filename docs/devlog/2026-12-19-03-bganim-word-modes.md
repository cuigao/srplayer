# D-2026-12-19-03 BGANIM 帧时长实测、WordNormal/HighQuality 区分与音符像素对齐

- 状态：完成（SR09 BGANIM 三组捕获共 121 帧 + WordNormal/HighQuality 10+10 帧全部通过；离线基线已更新）
- 关联：`specs/05-rendering-and-layout.md`、`specs/08-song-package-format.md`、
  `specs/20-render-layers.md`、`specs/03-rhythm-rules.md`、`tasks/render-layers.md`
- 结论标记：`[实测]` 来自原版 framebuffer/GDI 日志与逐像素对比

## 1. BGANIM `extra` = 每帧 delta tick 时长

原版 SR09 的 `Anime_en.txt`：

```text
BGANIM, 3, bg0[6-7].png ,40 ,30
```

原版捕获（fixture `out/fixture_trace2`，SR09，`--no-present`，`SRHOOK_AUTOFREE=0`）
证明 `extra` 是每个组内帧的 **30Hz delta tick 时长**：

- `bg06` 停留 40 ticks，`bg07` 停留 30 ticks，循环；
- 组切换激活帧把 animation timer 置 0 且不消耗该帧 delta；之后逐帧累加
  `deltaTicks`，当 `timer > duration[frame]` 时 `timer -= duration` 并切到下一帧
  （实测等价：第一次在累计 41 ticks 切换，后续每 30/40 ticks 切换）；
- fixture 余弦验证：group 3 在 fixture 5896 首次显示 `bg06`，toggles 在
  5977(bg07)、6037(bg06)、6117(bg07)、6177(bg06)、6257(bg07)、6317(bg06)。

当前 clone（`main.cpp` 维护 `bgGroupCueIndex/bgGroupFrame/bgGroupTimer`，
`drawBackground` 用 `backgroundGroupFrame`）按上述规则累计；group 没有合法
`extra`（或 `extra` 数量不足/非正）时保持第一帧静态（SR03/05/07 的重复帧组
本身无视觉差别）。`--bganim-frame-ms` 保留为实验覆盖。

### 1.1 事件时间与顺序 `[实测]`

原版 `Anime_*.txt` 的时间轴按**文件顺序**消费：SR09 的原始文件在
`T98.250 CHAR00,3`、`T98.300 CHAR00,0` 之后才出现
`T98.000 BGANIM,3,0`，因此该 BGANIM 事件实际不能早于 T98.300 生效。
`srimport` 现在对全部带时间事件累计 `orderedTime = max(orderedTime, time)`，
并在 `anime.json` 中导出修正后的触发时间（SR09 group 3 导为 98.300）。

同时捕获显示：

- `transition==0` 的 BGANIM 切换（98.300、106.500）按 30Hz scene tick
  时钟（`sceneTimelineTicks`，当前帧使用前一帧累计 delta）生效；
- `transition!=0` 的 BGANIM 组（如 11.450 的 group 0→1）按 30Hz 量化后的
  visual 时钟生效；`--bganim-fade-ms` 仍走实验路径。
- `backgroundTransitionStep` 仍由 main 的 `bgCueIndex`/delta tick 驱动，
  与 BGPANIM 的 16 步阶梯一致。

验证捕获：

```text
sr09_bganim       70 帧 (fixture 5870..6124 密集；fixture_trace2)
sr09_bganim_early 30 帧 (fixture 675..735 step2；无输入 fixture，含 11.45 切换)
sr09_bganim_end   21 帧 (fixture 6385..6405 密集；含 106.50 切回 group2)
```

三组加上 coarse 53 帧（5870..6390 step10）均 `diff_pixels=0 max=2`（仅 x=1279）。

## 2. WordNormal 与 WordHiQuality 是两条 GDI 管线

原版配置 Word 模式（`[0x6C3D04]`，`+0x270`）有两个明显不同的视觉路径；
旧 clone 在两种模式下都输出同一条 HQ 管线，所以强制 `SRHOOK_WORD_MODE=1`
后捕获差异暴露出来。

`[实测]` 原版 GDI 日志（`flow_pixel_wordnormal.log` / `flow_pixel_wordhq.log`）：

| 模式 | 字体 | DIB | 描边/合成 |
|---|---|---|---|
| WordNormal (1) | Microsoft YaHei 36px, quality=3 (非抗锯齿) | 1152×38 32bpp | 二值白字 + 1px 四邻域 `#444444`，不透明覆盖 |
| WordHiQuality (2) | Microsoft YaHei 72px, quality=4 (抗锯齿) | 2304×76 8bpp mask → 2x2 box 1152×38 | 四向平移饱和加描边 + 饱和减/白字加 |

实现：

- `GdiLyricRenderer` 同时保留 72px HQ 管线与 36px normal 管线；
  `buildLyricOverlay(..., wordMode, ...)` 按模式选择并对缓存 key 加前缀；
- normal 输出编码成既有 overlay API 可直接表达的 `base/outline`：
  白字 `base=255,outline=255`，描边 `base=68,outline=255`，透明 `0,0`
  （`sat_sub(dst,255)+base` 即不透明替换），无需改 Canvas 后端；
- normal 使用 `x=(1152-extent+1)/2+2`、`y=1`，GDI 直接画 32bpp DIB 后按
  每像素三通道判白，再做四邻域扩张；
- 强制模式捕获各 10 帧（fixture 1140..10710）与 clone 对比均 max≤2
  （仅 x=1279），WordNormal 捕获下的歌词空白/长句/多行逐像素一致。

注意：原版测试运行可能把 forced Word 模式保存回配置；抓像素时必须在日志中
确认/显式设置 `SRHOOK_WORD_MODE`。现有旧捕获（`flow_pixel_lyrics.log` 等）
对应原版保存的 WordHiQuality，因此 `fixture_pixel_verify.py` 默认对这些用例
传 `--word hq`；新 SR09 用例捕获时为 WordNormal，传 `word: normal`。

## 3. 音符 x 使用整数毫秒时钟 `[实测]`

SR09 早期捕获暴露了音符位置在部分帧偏 1px。对比 texture 像素与
`0x4518C2` 反汇编：

- 原版把当前流位置换算为 `ms = floor(words*1000/88200)`（整数毫秒）；
- 音符 x 用 `floor((note.time*1000 - now_ms) * 3 / 10)`（300 px/s）；
- clone 之前用 raw `(note.tick - currentTick)/294`，在 exact-ms 音符
  （如 SR09 tick 99.000/99.750/100.500s，offsets 348/573/798）上因浮点
  347.999… 向下取整误差整列左移 1px。

修正为毫秒网格上先做整数尺度 `(note.time*1000-currentMs)*3/10` 再 floor，
并将 currentSeconds 改成 `currentMs` 整数毫秒；SR09 密集捕获全部音符/字母/
谱号差异消失。离线 default UI 基线因 demo 同样有边界音符，帧 fixture_62
哈希更新（A/B 仍一致）。

## 4. 角色口型层修正

- `Kuchi*.bmp` 绿幕色有 `(0,255,0)`（SR03）与 `(0,200,0)`（SR09）两种；
  `Texture::load` 的 `transparentGreen` 条件从 `G > 200` 放宽为 `G >= 200`
  且 `R/B < 60`，SR09 绿块不再绘制。
- 角色事件组切换使用量化 visual 时钟，且严格 `cue.time < characterTime`
  （等时刻在下一量化 tick 生效）：fixture 5894/5895 不提前画 Kuchi03，
  fixture 696 的 T11.600 组切换延后一 tick，均与原版一致。

## 5. 导入残留：空歌词事件与本地 SR09 重导入

原版 SR09 在 `8731800`（99.000s）有一条 `@,,` 全局空歌词；
`srimport` 第一轮已支持保留全局空歌词到所有语言流，但本地
`data/songs/SR09/lyrics/*.csv` 仍是旧导入产物，缺少该空行，导致 clone 在
99.000s 后继续显示上一句歌词（原版已在 99.0 变空）。重新导入 SR09 后修复：

```powershell
srimport --game "archive\Symphonic Rain" --song SR09 --out out\tmp_sr09_new --language en
# 将 bg/anime.json 与 lyrics/*.csv 同步到本地 data/songs/SR09
```

本地 SR03 等其它旧包若需要参与像素对照，也应重新 `srimport` 以包含空歌词
和按序事件时间（这些包不入库）。

## 6. 新发现（未在本轮实现）：空按键的扣气槽行为

SR09 早期带 trace2 输入的捕获显示：原版在第一个 SR09 note（12.000s）之前，
trace2 的空按 keydown（fixture 592/606/618/656）各自把气槽从 20 扣到 16
（`flow.trace.gauge` 在 fixture 593/607/619/657 依次 19/18/17/16；
score 保持 0）。当前 clone `handleKeyWindow` 对无候选 note 的按键返回
未命中、不扣气槽，因此早期 SR09 带输入捕获会有 score_frame/clef 差异。

这不是 BGANIM 回归（BGANIM 早期验证用无输入 fixture 规避），已记入
`specs/03` 待实测/实现项和 roadmap 下一阶段：需要确认空按/同窗多按的
精确规则后修改 `RhythmJudge`。

## 7. 回归结果（本轮）

- `fixture_pixel_verify.py --original`：**15 个原版用例全部通过**
  （新增 `sr09_bganim` 70 帧、`sr09_bganim_early` 30 帧、`sr09_bganim_end`
  21 帧；其余 12 个旧用例 `--word hq` 保持不变）。
- 离线 default UI A/B=0 且与更新后的 `pixel_baseline.json` 一致。
- 容差不变：默认 tolerance=1；仅 `hit/trans/trans12_full2/trans4/lyrics/
  lyricend/sr09_bganim*` 允许 x=1279 单列≤2；clear/capdemo/fail/fail_overlay/
  retry/abort 全部≤1。

## 8. 涉及文件

```text
src/render/{reader_scene,lyrics,texture}.{cpp,h}
src/reader/main.cpp
src/format/song_package.h
src/import/song_import.cpp
tools/win32/hook/hook.cpp
tools/win32/README.md
tools/analysis/fixture_pixel_verify.py
tools/analysis/pixel_baseline.json
docs/devlog/2026-12-19-03-bganim-word-modes.md
docs/devlog/INDEX.md
docs/specs/{03-rhythm-rules,05-rendering-and-layout,08-song-package-format,20-render-layers}.md
docs/tasks/render-layers.md
docs/roadmap.md
```
