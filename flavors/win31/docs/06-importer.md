# 06 资源导入器

`importer/win31_import.py` 在宿主机运行，输入是主线标准歌曲包
**`sr-song/1`**（目录，含 `song.json`、`chart/*.csv`、可选 `audio/`、`bg/`），
输出 Win3.1 Player 使用的 8.3 资源包。

```powershell
python flavors\win31\importer\win31_import.py `
  --song data\songs\demo --out out\win31\pack `
  [--max-seconds 60] [--no-audio] [--bg-mode auto|procedural|none] `
  [--dither 0.55] [--contrast 1.05]
```

## 输入选择

- 谱面优先级：`charts.hard` → `charts.normal` → `charts.easy`；
- 标题/副标题优先 `title.en` / `subtitle.en`，否则 zh/ja/id；
  非 ASCII 字符替换为 `?` 并截断到 40 字符（首版界面仅 ASCII 5x7 字模）；
- 背景：`background.base` 指向的图片存在时用 Pillow 风格化；
  否则生成程序化 16 色演示背景；
- 音频：`audio.file` 存在且未 `--no-audio` 时转换。

## 输出格式

### `PACK.INI`

ASCII `key=value`：

```ini
ID=SR01
TITLE=BEYOND THE SKY
SUBTITLE=SYMPHONIC RAIN THEME SONG
NOTES=52
LANES=23
DURATIONMS=45000
CG=CG.SCR
UI=BOTTOM.DAT
AUDIO=AUDIO.WAV
FORMAT=WIN31PACK1
```

### `CHART.TXT`

每行 `time_ms,vk,lane`（ASCII，按时间/lane 排序）：

- `time_ms = round(tick / 88.2)`；
- `vk` 为 Win3.1 `WM_KEYDOWN` 虚拟键码（字母 A-Z / 数字 / `;`=0xBA 等）；
- `lane` 与主线 `laneForChar` 一致；hard 谱面渲染时 `lane % 10` 映射到
  10 个音高行。

### 画面资源

- `CG.SCR`：`time_ms,file,transition`（原版 `anime.json` 的 `bgpic` 事件）；
- `CGnn.DAT`：320×150 4bpp 底朝上 raw（24,000 B），固定 16 色；
  默认 `--dither 0.0`（VM 实测高抖动在 16 色下过于噪点）；
- `BOTTOM.DAT`：320×90 4bpp 底朝上 raw（14,400 B），左侧面板 + 右侧乐谱；
- `NOTE.DAT`：10 个 10×24 sprite（color 120 B + mask 48 B = 168 B/个）；
- `CLEF.DAT`：22×58（color 638 + mask 174 = 812 B）；
- `LAMP.DAT`：10×12（color 60 + mask 24 = 84 B）。

`--ui-dir` 指定本机原版 UI 资源目录（如 `assets/ui/original`，可用
`SR_WIN31_UI_DIR` 环境变量）：note/clef/lamp 从原版 PNG/BMP 像素化导入；
未提供时生成程序化 16 色 fallback。原版素材不提交仓库。

### CG 风格参数 / 每图预设

默认 CG 管线（`win31_cg_style.py`）：保边预模糊 + cover/contain +
CIELAB 最近色 + 边缘保护选择性 Bayer 0.22；可用 CLI 覆盖：

```text
--cg-fit cover|contain   --cg-focus-x 0.5 --cg-focus-y 0.5 --cg-smooth 1.0
--cg-dither selective|ordered|fs|none   --cg-dither-strength 0.22
--cg-edge-threshold 42   --cg-saturation 1.0 --cg-gamma 1.0
--cg-mode raster|vector  --cg-posterize 8 --cg-outline 0|1|2 --cg-outline-color 0
--cg-overrides path.json [--no-cg-preset]
```

- `importer/presets/<SONG_ID>.json` 会按歌曲 `id` 自动加载（如
  `presets/SR01.json`），键为 `bg/01.png` 等相对路径，值为该图参数；
- `--cg-overrides` 在其上覆盖/补充；
- `vector` 模式：中值平滑 + median-cut `posterize` 色平涂 + 16 色映射 +
  3×3 众数清理 + Sobel 边缘重绘深色轮廓；
- 本地效果筛选矩阵：

```powershell
python flavors\win31\tools\cg_matrix.py --song ..\..\..\data\songs\SR01 `
  --out out\win31\cg-matrix --max-seconds 45
```

生成 `matrix_<图>.png`、`index.html`、`variant_params.json`，包含
tuned/orig_ref/old_lanczos/raster_sel22/12/none/contain/vector_p6/p8/p12/o2
等对照，供本地浏览器查看（产物 gitignored）。

### `AUDIO.WAV`

- RIFF WAVE，PCM 8-bit 无符号 mono，11025 Hz；
- 源为 WAV 时用 Python `wave` 直接重采样；OGG/MP3 等调用 `ffmpeg`；
- `--max-seconds` 同时截断音频/谱面/CG 事件（默认 60s，0=整曲）。

## 与主线导入器的关系

原版 `song.txt` / LinOuyang editor 的解析仍在主线 `srimport`；本导入器
不重复实现这些解析，只消费统一的 `sr-song/1`。因此主线新增歌曲格式支持后，
Win3.1 移植只需重新跑 `srimport` + 本导入器即可跟随。

## 全曲库构建

```powershell
python flavors\win31\importer\build_library.py `
  --songs-dir ..\..\..\data\songs --out out\win31\library `
  --ui-dir ..\..\..\assets\ui\original --max-seconds 0
python flavors\win31\tools\check_library.py out\win31\library
```

输出 `LIBRARY.INI`（COUNT/SONGi/TITLEi/SUBTITLEi/NOTESi/DURATIONi/CGi/AUDIOi）
与 `SONGS/<ID>/`（额外 `CARD.DAT` 176×72 4bpp 曲绘卡片）；`stage_library.ps1`
自动完成导入+构建+部署。

## 限制

- 只取静态 background.base，不导入 BGA 动画、立绘表情、歌词；
- 不导入命中音效 samples（首版只有 BGM + 判定反馈文字）；
- 不支持多难度切换；固定取 hard→normal→easy 的第一项；
- 中文字体/汉字显示不在首版范围。
