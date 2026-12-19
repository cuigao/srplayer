# D-2026-12-19-01 读谱器像素级收尾、原生歌词层与像素回归

- 状态：完成（原版 6 组捕获像素对照在文档化容差内通过；离线 default UI A/B 0 差异；离线像素基准已入库）
- 关联：`tools/analysis/pixel_compare.py`、`tools/analysis/fixture_pixel_verify.py`、
  `src/render/canvas.cpp`、`src/render/reader_scene.cpp`、`src/render/lyrics.cpp`、
  `src/reader/main.cpp`、`src/import/song_import.cpp`、`src/ui/ui_pack.cpp`、
  `src/cli/replay_main.cpp`、`tools/analysis/fixture_render_compare.py`
- 证据（本地、`out/` 不入库）：`out/game-run/fb_pixel_{hit,trans,lyrics,lyricend,clear,fail}`、
  `out/game-run/flow_pixel_{hit,trans,lyrics,lyricend,clear,fail}.log`、`out/pixel_verify/`

## 1. 像素捕获与比较协议

- 原版：hook 环境变量 `SRHOOK_FB_DUMP`、`SRHOOK_FB_FIXTURE_ONLY=1`、
  `SRHOOK_FB_INDICES`（或 `SRHOOK_FB_MAX`）；hook 在 `fb_dump` 日志中写入
  `"fixture":<fixture 下标>`。`fb_dump` 发生在 update 渲染之后、下一次 update 之前。
- Clone：`srreader --pixel-dump <dir> --pixel-indices a,b,c`（或 `--pixel-every N`），
  用 `PixelCanvas` 在 fixture 模式的同一帧调用真实 `drawReader`，输出
  `fb_<index:06d>.raw` 与 `pixel_trace.csv`。
- 两侧 raw 均为 1280×720 BGRA、pitch=5120、alpha=0；比较只看 RGB，
  忽略 alpha、忽略光标区域（`--mask-cursor` 可选）。
- `tools/analysis/pixel_compare.py`：支持单对 raw/PNG/BMP、目录 auto-pair、
  ROI 统计、bbox/首差/top diffs、diff 面板与 JSON/CSV；`--tolerance` 采用严格
  “允许的最大单通道差”，统计中同时保留 `max_channel_diff`，diff 面板放大 8×。
- 原版日志中的 Windows 路径未做 JSON 转义，解析器对 `json.loads` 失败行用
  正则 `"path":"..." ... "fixture":N` 兜底。

## 2. 本轮定位并修复的实现差异

### 2.1 HitLamp 时序（0x4519E2..0x451A11、0x451F64..0x451F91）

原版用两个 tick 快照：`[0x1b38]`（仅在 `delta>0` 的 update 末尾提交）与
`[0x1b30]`（每次提交）；音符距离：

```text
note.tick <= prevTick        -> distance = prevTick - note.tick + 1
note.tick >  currentTick     -> distance = note.tick - currentTick
otherwise (在窗口内)          -> distance = 0
distance <= 0x498            -> [0x220] = 3
```

显隐在递减**之前**判断：`countdown>0` 时显示并 `--countdown`，因此递减到 0 的
那一帧仍保持显示，下一次 update 才隐藏。`updateLamp(delta)` 现在按该顺序实现，
并保留 `lampStoredTick`/`lampPrevTick` 双快照。fixture `1230..1260` 验证：
`1236` 原版灯仍亮（clone 曾提前一帧灭）、`1237` 两侧一致熄灭。

### 2.2 音符左视口 11px（0x44F370 / 0x483F10 / 0x493AA0）

原版 `0x44F2B0` 用音符本地矩形与 `{11, 0, 1013, 270}` 求交，即 `SheetP`
左侧 11px 装饰边不属于音符视口。Clone 原来只裁到 `sheet` 整矩形，导致
`1256/1260` 的贴边音符多画出 x=267..277 的列。`drawNotes` 改为裁剪
`{sheet.x+11, sheet.y, sheet.w-11, sheet.h}`；`1256/1260` 大块差分消失。

### 2.3 气槽大段循环动画（0x44F04D..0x44F0C5、0x4516AF..0x4516DB）

- `gauge >= 40` 时，每次 update `timer++`；`timer >= 8` 时 `timer=0`、
  `anim++`，`anim > 3` 归 0。
- 显示时 `anim==3` 映射为 1；大段前 3 个点亮帧为 `1,3,5`，后 2 个为 `2,4,6`；
  `gauge < 40` 时仅用 `1/2`；未点亮帧 0。
- 帧 `2200/2800/3400` 原 4000+ 像素的 score ROI 差已全部收敛到 1-LSB 边缘；
  `clear` 的 Fade 阶段帧也同步匹配。

### 2.4 谱号缩放采样（0x44EF10 / 0x493AA0）

原版谱号是黑色字形 + 抗锯齿 alpha，尺寸表
`w=2*(63-(6-level)*42/8)`、`h=2*(174-(6-level)*116/8)`，中心 `(324,586)`。
用无谱号背景帧做离线拟合发现最近邻采样并非单一公式：

```text
放大/等比 (dst >= src):  src = floor(dst_index * src_size / dst_size)
缩小      (dst <  src):  src = floor(((dst_index + 1) * src_size - 1) / dst_size)
```

即缩小按目标像素右边界内缩采样。原先统一 floor 在 level 0/1 误差 4000+ 像素；
改为上述分支后 `level 0` 与原始像素 0 差异、`level 1` 仅余约 40 个 1-LSB 边缘
像素，其余原版捕获帧维持 <=2 LSB。

### 2.5 Caption 资源元数据与闪烁

- `caption_auto.png` / `caption_demo.png` 是 256×144、1×2 帧（0=文字，1=空白），
  每帧 256×72。旧 original UI pack 描述缺少 `cell/grid`，clone 会把整张
  256×144 压进 256×72 面板。`ui_pack.cpp` 对缺省元数据补
  `cell=[256,72] grid=[1,2]`，渲染与原始文字位置/alpha 完全一致。
- 闪烁逻辑按 `0x44EEAE..0x44EEE4`：`timer += delta`，`timer > 15` 时
  `timer -= 15` 并翻转 `captionFrame`（不是 `>=15`，也不是 `(ticks/15)&1`）。
- Fixture 原版在进入 state3 前经历 state1 的 81 个 delta tick 以及 2 个未记入
  flow trace 的预更新（合计 83 tick，5 次翻转，`timer=8`、frame=1）。clone
  fixture 模式直接 `startAtPlay`，因此在 fixture + autoFree 启动时灌入等价相位
  `captionBlinkTicks=8, captionFrame=1`。`clear` 捕获帧 0/25/55/60/65/72/80/95
  的 caption 区全部 0 差异（仅余全帧 1-LSB 边缘）。

### 2.6 空歌词事件 `@,,` 与歌词隐藏

- 原版 `song.txt` 中有两条 `@,,`：`tick=8845149`（100.285s）与
  `tick=15724710`（178.285s）。`0x451A8B` 对空语言/空文本歌词事件调用
  `0x450B00` 默认空条目，隐藏 WordP。
- `srimport` 旧逻辑跳过 `language.empty()` 与 `event.lyric.empty()`；
  现在把空文本事件保留进对应语言流，`@,,` 则写入所有已出现语言流。
  因此 `SR01/lyrics/*.csv` 增加两行空文本；`selectActiveLyric` 选中空文本时
  返回 false，自然隐藏。改了导入器后需重新执行
  `srimport --game "archive/Symphonic Rain" --song SR01 --out data/songs/SR01 --language en`
  生成本地空文本行（本地包不入库）。
- 原版验证：`173.34s` 仍显示 “In the rain”，`178.34s` 已隐藏；clone 帧
  `10700..11790` 歌词区 0 差异（此前固定差 1135 像素）。

### 2.7 Auto 模式首帧欠账

`clear_a+0ms_short60` 的 fixture 从 `audio=17555945`（约 199s）直接进入 Play。
原版在第一个 update 用当前流位置处理所有已到期的 auto note（气槽从 20 直接到
59），clone 却用上一帧的量化 `window.nowWords=0`，导致 frame 0 气槽显示 20。
主循环在 `options.autoFree == 1` 时改用 `frameRawWords` 传给 `judge.update`；
`srreplay` 同步同一规则以保持 reader/replay 逐行一致。`clear` 帧 0 气槽/分数
与原始一致。

### 2.8 原生歌词层进入生产路径

- `lyrics.cpp` 已在 Windows 用 GDI 8bpp DIB 复刻 WordP mask/2×2 下采样/B+A
  表面，并保持早期 `BITMAPINFO` 含 256 色表防 /GS 栈溢出。
- `SdlCanvas::drawLyricOverlay`：读回逻辑歌词带 → 按
  `sat_add(sat_sub(dst, outline), base)` 逐像素合成 → 流式 RGBA 纹理以
  `BLENDMODE_NONE` 覆盖回原带。
- `GlCanvas::drawLyricOverlay`：先 `flush()`，`glReadPixels` 读回逻辑带，
  CPU 合成后 `TexImage2D` 上传节日纹理并走既有投影批次绘制。
- `nativeLyricsSupported()` 在 Windows 返回 true，主循环不再调用 ImGui 近似
  歌词；非 Windows 保留 `drawLyrics` fallback。
- 实机截图验证：`--renderer sdl` 与 `--renderer gl` 在 `--time 20` 均只出现一条
  正确位置/描边的歌词（`out/pixel_clone/sdl_lyr*.png`、`gl_lyr*.png`）。

### 2.9 回归工具修正

`hook.cpp` 在 real MusicUpdate 返回后立刻 `++g_fixtureIndex`，同帧渲染的
`render.blit` 记录的 `fixture` 是**下一帧下标**（例如日志里
`fixture.frame index=296` 后同帧 blit 标为 `fixture=297`）。`fixture_render_compare.py`
此前直接按原值比较，因未显示命中位移时偶尔可通过；接入 hit offset 后暴露。
现在 `parse_original` 将 `render.blit` 的 `fixture` 减 1 映射回产生该画面的
update，`rate30/rate60/jitter` 的 note cue 均 100% 匹配（4911/4911 等）。

## 3. 残留 LSB 差异与文档化容差

- 全帧绝大多数差异为 **1 LSB**：主要来自原版软件合成器的 alpha 取整与
  `sheet.png` 右列 `alpha=254` 的半透明边缘（以及谱号抗锯齿缩放的 1-LSB）。
- `hit/trans/lyrics/lyricend` 捕获每帧最多 154~169 个差异像素位于 `x=1279`，
  通道差最大 **2**：原版 dirty-rect 保留的 framebuffer 历史使该列在部分扫描带
  保持 raw source，而干净全量重绘 clone 得到 `src-2`（或 `src-1`）。这是
  历史残留，无法由单层公式静态复现；其它位置没有 >1 的差异。
- 因此 `fixture_pixel_verify.py --original` 对含该列的捕获设置
  `tolerance=2`，对 `clear/fail` 设置 `tolerance=1`；`pixel_compare.py` 的
  统计仍输出 `max_channel_diff`。当前本地结果：

```text
original pixel clear:    frames=8  tolerance=1 diff_pixels=0 gt1=0 max=1 OK
original pixel fail:     frames=5  tolerance=1 diff_pixels=0 gt1=0 max=1 OK
original pixel hit:      frames=19 tolerance=2 diff_pixels=0 gt1=0 max=2 OK
original pixel lyricend: frames=10 tolerance=2 diff_pixels=0 gt1=0 max=2 OK
original pixel lyrics:   frames=7  tolerance=2 diff_pixels=0 gt1=0 max=2 OK
original pixel trans:    frames=20 tolerance=2 diff_pixels=0 gt1=0 max=2 OK
```

## 4. 离线像素基准与统一回归

新增 `tools/analysis/fixture_pixel_verify.py`：

- 用 `data/songs/demo` + `assets/ui/default` 生成 370 帧确定性 fixture，分为
  `play`（脚本化按键命中）与 `auto`（`--auto-free 1`）两例；`--word off` 避免
  平台字体差异（歌词像素由原版捕获与截图测试覆盖）。
- 每例渲染 A/B 两次到 `out/pixel_verify/`，断言所有抽样帧字节一致（0 差异），
  并对照 `tools/analysis/pixel_baseline.json` 中 20 帧 SHA-256（BGRA 原始字节）。
- `--original`（或 `--original-case NAME`）重跑 6 组本地原版捕获对比，diff 面板
  与报告留在 `out/pixel_verify/original/`（不入库）。
- `fixture_verify.py --pixel` 接入离线像素回归，`--pixel-original` 追加原版捕获
  对比，`--pixel-update-baseline` 仅在有意更新渲染基准时重写基线 JSON。

已验证：

```text
python tools/analysis/fixture_pixel_verify.py
  offline pixel play: frames=20 A/B=0 -> OK
  offline pixel auto: frames=20 A/B=0 -> OK
  pixel verify: OK

python tools/analysis/fixture_pixel_verify.py --original  (6 例全 OK，如上)
python tools/analysis/fixture_verify.py --pixel           (overall: OK)
12 个 C++ *_test.exe 全部 OK
```

## 5. 复用要点 / 坑

- 修改渲染顺序或资源元数据后，先跑离线 `fixture_pixel_verify.py` 更新/比对
  基线，再跑 `--original` 确认原版捕获未出现 >2 LSB 新差异。
- 谱号缩小与放大采样公式不同；只改缩放公式会破坏另一侧等级，必须按
  `dst >= src` 分支。
- 原版 `word_panel` 的视觉位置是 `layout.y + 12`（387），GDI mask 行是
  bottom-up，合成前需按 `flipY` 翻转；`drawLyricOverlay` 在 SDL/GL 读回时同样
  按逻辑像素带处理。
- Fixture 模式与实时模式在 Pre-Play 阶段不同：caption 相位、auto note 首帧、
  以及 `render.blit` hook 的 fixture 下标偏移都要按原版 update/render 的先后
  对齐，不能把工具日志的表观下标直接当状态下标。

## 6. 涉及文件

```text
src/render/{canvas,reader_scene,texture,lyrics}.{cpp,h}
src/reader/main.cpp
src/game/rhythm_judge.{h,cpp}
src/format/song_package.cpp
src/import/song_import.cpp
src/ui/ui_pack.cpp
src/cli/replay_main.cpp
CMakeLists.txt
tools/win32/hook/hook.cpp
tools/analysis/{pixel_compare,fixture_pixel_verify,fixture_verify,fixture_render_compare}.py
tools/analysis/pixel_baseline.json
docs/tasks/render-layers.md
docs/specs/{05-rendering-and-layout,20-render-layers,02-chart-format}.md
```
