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
ID=DEMO
TITLE=DEMO PRACTICE
SUBTITLE=GENERATED TEST SONG
NOTES=10
LANES=8
DURATIONMS=12000
BG=BG.DAT
AUDIO=AUDIO.WAV
FORMAT=WIN31PACK1
```

`DURATIONMS` 取 `max(音频时长, 最后音符 + 2000ms, 10000ms)`，并在
`--max-seconds > 0` 时截断到该值。`AUDIO=` 为空表示静音运行。

### `CHART.TXT`

每行 `time_ms,vk,lane`（ASCII，按时间/lane 排序）：

- `time_ms = round(tick / 88.2)`；
- `vk` 为 Win3.1 `WM_KEYDOWN` 虚拟键码：
  - 字母 `A-Z` = ASCII 大写；
  - 数字 `0-9` = ASCII；
  - `;` = `0xBA`，`,` = `0xBC`，`.` = `0xBE`，`/` = `0xBF`；
- `lane` 与主线 `src/core/chart.cpp:laneForChar` 保持一致
  （a=0,s=1,...,;=7, q=10..p=17, z=20../=27 等）。

`LANES = max(lane)+1`；demo 为 8，SR01 全谱为 30（45s 截断样本为 23）。

### `BG.DAT`

- 固定 320×240、4bpp、底朝上（DIB 顺序）；
- 160 字节/行 × 240 行 = 38,400 字节，无文件头；
- 高半字节为左像素，低半字节为右像素；
- 调色板固定为 Windows 3.1 标准 16 色（索引见
  `tools/art_style.py` 的 `STANDARD_16`）。

### `AUDIO.WAV`

- RIFF WAVE，PCM 8-bit 无符号 mono，11025 Hz；
- 源为 WAV 时用 Python `wave` 直接重采样；OGG/MP3 等调用 `ffmpeg`
  转 PCM 后再重采样；
- `--max-seconds` 同时截断音频和谱面（默认 60s），用于控制 1990 年代
  机器上的转换/播放负担；`--max-seconds 0` 不截断。

## 与主线导入器的关系

原版 `song.txt` / LinOuyang editor 的解析仍在主线 `srimport`；本导入器
不重复实现这些解析，只消费统一的 `sr-song/1`。因此主线新增歌曲格式支持后，
Win3.1 移植只需重新跑 `srimport` + 本导入器即可跟随。

## 限制

- 只取静态 background.base，不导入 BGA 动画、立绘表情、歌词；
- 不导入命中音效 samples（首版只有 BGM + 判定反馈文字）；
- 不支持多难度切换；固定取 hard→normal→easy 的第一项；
- 中文字体/汉字显示不在首版范围。
