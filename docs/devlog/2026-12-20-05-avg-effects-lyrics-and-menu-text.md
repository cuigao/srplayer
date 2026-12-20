# D-2026-12-20-05 AVG 水波/Halo/雪/雨归属、歌词长句/多行/淡入淡出与菜单按钮文字

- 状态：完成（静态归属 + 歌词解析修复/单测 + 菜单文字像素证据；原版像素 20 用例全过）
- 关联：`specs/02`、`specs/05`、`specs/09`、`specs/17`、`specs/18`、`tasks/clock-chain`、
  `tasks/freeplay-flow`、`specs/21`、`src/core/chart.cpp`、`tests/chart_parse_test.cpp`
- 结论标记：`[静态]` 反汇编/DFM/资源表；`[实测]` 原版 framebuffer 与本地截图对照

## 1. AVG 水波 / Halo / 雪 / 雨：属于 `TStageUnit`/AVG，不属于曲目画面

### 1.1 资源加载点

| 资源 | 原版加载/调用点 | 宿主 |
|---|---|---|
| `WaterDist/Sin/MultiTbl.bin` | `0x412390` ← `0x433045`（app `+0x2A0`）与 `0x459BCF`（`TStageUnit+0x170`，命令 id `0x0E`） | AVG/TStageUnit 嵌入对象 |
| `HaloBack/BlueB/YellowB/YellowS/BlueS/Green.bmp` | `0x412900` ← `0x433069`（app `+0x2BC`）与 `0x459BF2`（`TStageUnit+0x18C`，命令 id `0x0F`） | AVG/TStageUnit 嵌入对象 |
| `Snow.bmp`（44×14，4 帧 11×14 雪花） | `0x456F87` 在 `TStageUnit::BGStatCreate`（字符串 `0x683F68`） | TStageUnit 天气层 |
| `MesRain.png` | DFM `MesWin.MesRain`（`Text='MesRain.png'`，900×7，OffsetY=201） | UI 消息条贴图，不是雨滴 |
| `rain01..10{,"L","R"}.ogg` | `0x420610` 音频加载（`rain%02d*.ogg`） | 雨声 BGM/SE，不是视觉粒子 |

`StageUnit` 窗体/字符串（`0x683E00` 起）包含 `WeatherBack`/`WeatherFront`/`CharLeft..Right`/
`BGAnime.csv`/`EyeAnime.csv`/`FeaAnime.csv`；`TStageUnit` 与 `TMusicUnit`（`0x44E..0x452`）
是两套单位，曲目画面/判定使用后者。

### 1.2 绘制与时钟归属

- 径向水波核心 `0x4125A0` 只被 `0x4139C0` / `0x413C20` / `0x413DD0` 调用；这些是
  `TStageUnit` 图层绘制包装，参数 `sinPhase/multiPhase` 由图层/绘制对象字段给出，
  受 `TStageUnit` 的 30Hz 场景 tick 推进，不读取 `TMusicUnit`/音频流 words。
- `AVGBGEFFECT`（`0x76`，handler `0x42A040`）把参数 clamp 到 `0..5` 写
  `[0x6D56C8]`。全部消费点（`0x4351F0`/`0x4375F0`/`0x437A40`/`0x42B8B0` 等）
  都是 AVG 背景切换/转场函数，把模式复制到 AVG background 对象
  `+0x1BC/+0x1C8/+0x80`；`0x4583E4` / `0x45860D` 读取 `[bg+0x1BC]` 选择背景帧/效果层。
  `TMusicUnit` 没有对 `0x6D56C8`、Water/Halo/Snow 的引用。
- 雨没有粒子渲染器/雨滴资源：视觉雨来自预渲染背景/Anime/视频或 `MesRain.png` 消息条；
  声音是 `rain%02d*.ogg`。`Snow.bmp` 是唯一雪花粒子帧表，同样只在 `TStageUnit`。

结论：这些特效**不在 Free Play 曲目画面范围内**；不接入 `reader_scene` 是正确的。
现有 `src/game/water_ripple.*`/`halo_blend.*`/`effect_assets.*` 仅作为 AVG 参考算法保留。

## 2. 歌词长句、多行与淡入淡出

### 2.1 长句解析修复（真实 bug）

原版 `song.txt` 歌词行格式：

```text
time_words,seconds,@LANG,text,
```

`text` 可包含逗号（EN 歌词多个 `,`）；旧 `parseChart()` 用 `splitCsv()` 后取
`fields[3]`，在第一个内嵌逗号处截断。CI 原版捕获使用中文（`@CN`/`@ZH` 行无内嵌逗号），
所以此前未暴露。

修复：`src/core/chart.cpp` 对 `sample` 以 `@` 开头的歌词行，定位**第 3 个逗号**后的
全部剩余文本，只去掉行尾的单个分隔逗号；保留文本自身的任意逗号/UTF-8。
新增 `tests/chart_parse_test.cpp`（`srchartparse_test`）覆盖：
EN 内嵌逗号、空歌词 `@EN,,`、UTF-8、文本自身以逗号结尾、普通音符不受影响。

本地重新导入 SR03/SR09/SR01 后，`data/songs/*/lyrics/en.csv` 恢复完整长句：
`I want to know your heart, if it can be stolen`（46 字符）、
`I don't ask for any rewards, because...` 等。SR03 `--language en --word normal
--time 21.5` 截图显示整句居中（本地 `out/sr03_en_long.bmp`）。
修复后 `fixture_pixel_verify.py --original` 20 个原版捕获仍全部 `diff_pixels=0`。

### 2.2 多行与淡入淡出：原版没有多行排版或逐行淡入淡出

- `0x451A8B` 歌词事件处理：取事件文本，`0x451B9E` 调用 `0x450B00` 重绘；`@,,`
  传空条目隐藏 WordP。没有排队/淡入逻辑。
- `0x450B00` 的 WordNormal 与 WordHiQuality 两条管线都只对单个字符串调用一次
  GDI 文本绘制（单行）；`0x4511E0` 绘制 WordP 层时按 `[music+0x2B48]` 水平偏移
  并在 `WordP` 1152×38 面板内裁剪；超出部分直接截断，**没有换行/多行布局**。
- 没有歌词 alpha 过渡：不存在对 WordP 的淡入/淡出混合路径。动态证据：
  `flow_probe_sr09lyr2.log` 的 fixture 5936..5939（99.000s 前的
  `Because of only love`）歌词 ROI 与清空基线差 >8 的像素 2045 个；fixture 5940
  为 99.000s `@,,` 事件，该 ROI 差像素立即变 0（无中间透明帧）。
- state 5 `0x44EBF4` 的 19 步淡出的是 19 条幕布 `[music+0x150+i*4]`（`0x15` 上限），
  不是歌词；进入 state 4 前 `0x44EAD6` 直接隐藏 WordP（vtable `+0x34`）。
- 结论：歌词长句按单行居中并可被 1152 宽面板裁剪；多行布局 N/A（原版 song.txt
  也没有换行/多行事件）；逐行淡入淡出 N/A。`--lyric-size/--lyric-y` 仅为调试近似，
  默认原生管线和原版一致。

## 3. 菜单按钮文字：烘焙在贴图帧中，无运行时文字层

- `TitleMenu` DFM：`BtnStart..BtnExit` 均为 `THyRGBBtn`，`NumBlock=3`，
  `Text='TitleStart.png'..'TitleQuit.png'`；原版贴图 3 帧 × 47px（白/蓝/绿），
  文字 `Game Start / Data Load / Album / Music / Free Play / Score / Option / Quit`
  已烘焙在 PNG 中。
- `SongSelectMenu` DFM：`BtnBack/Next/Play` `NumBlock=6`（`SSelBtn*.png` 6 帧），
  `BtnExit` `NumBlock=4`（`SSelBtnExit.png` 4 帧）；`BEFORE/NEXT/PLAY/EXIT` 文字
  同样烘焙在贴图；`SSelBG.png` 已含 `FREE PLAY` 标题与 program 卡。
- `srselect` 从 `ui.json` `screens` 读取 `title_*`/`ssel_btn_*`，选中帧 1、未选中帧 0
  ×110；歌曲卡 `songtitle/songdata` 来自歌曲包，缺省才用 ImGui 文本回退
  （`kTitleLabels` 仅无 sprite 的纯文本回退，文案与原版 8 项一致）。
- 本地原版对照（已有截图，non-committed）：逐像素比较
  `out/final_title.png` vs 原版包克隆 `out/orig_title_pack.png` = 0 差异；
  `out/final_sr03.png` vs `out/orig_sr03_pack.png` = 0 差异。
- `tests/ui_pack_test.cpp` 增补断言：default pack 8 个 title sprite 名称与 4 个
  select 按钮（back/next/play/exit）均在 `screens` 与 `sprites` 中。

## 4. 回归与涉及文件

```text
srchartparse_test.exe       chart_parse_test: ok
sraudio_test.exe            audio_clock_test: ok
14 个 build-cmake/Release/*_test.exe 全 OK
fixture_pixel_verify.py --original：20/20 用例 diff_pixels=0（max<=2，仅 x=1279）
```

涉及文件：

```text
src/core/chart.cpp
tests/chart_parse_test.cpp
tests/ui_pack_test.cpp
CMakeLists.txt
docs/devlog/2026-12-20-05-avg-effects-lyrics-and-menu-text.md
docs/devlog/INDEX.md
docs/specs/{02,05,09,17,18}.md
docs/tasks/{clock-chain,freeplay-flow}.md
docs/roadmap.md
```
