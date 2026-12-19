---
status: verified
confidence: high
evidence: [D-2026-10-18-09]
---

# 08 标准化歌曲包格式

## 目标

让复刻程序在运行时不依赖原版 HyPack/Song.pak/Key.pak，同时保留：

- 与原版一致的 tick、判定、难度折叠；
- 可手工编辑的谱面、歌词；
- 可替换的音频、样本、背景；
- 不提交版权素材的仓库结构。

## Schema

- `schemas/song.schema.json`
- `schemas/anime.schema.json`

## 目录结构

```text
<SONG_DIR>/
├─ song.json
├─ audio/
│  └─ song.ogg | song.wav
├─ samples/
│  ├─ bell1001.ogg
│  └─ ...
├─ chart/
│  ├─ hard.csv
│  ├─ normal.csv      # 可选
│  └─ easy.csv        # 可选
├─ lyrics/
│  ├─ en.csv
│  └─ ...
└─ bg/
   ├─ songbg.png
   ├─ 01.png
   └─ anime.json
```

`<SONG_DIR>` 是包根目录；所有路径都相对于它。

## `song.json`

```json
{
  "format": "sr-song/1",
  "id": "SR01",
  "title": { "en": "Beyond the Sky", "ja": "空の向こうに" },
  "subtitle": { "en": "Symphonic Rain Theme Song" },
  "artist": {
    "vocal": "Ritsuko OKAZAKI",
    "lyricist": "Ritsuko OKAZAKI",
    "composer": "Tatsuya NISHIWAKI",
    "arranger": "Ritsuko OKAZAKI"
  },
  "audio": {
    "file": "audio/song.ogg",
    "tick_rate": 88200,
    "offset_ticks": 0
  },
  "charts": {
    "hard": "chart/hard.csv",
    "normal": null,
    "easy": null
  },
  "derive": {
    "normal": "original",
    "easy": "original"
  },
  "samples": "samples",
  "lyrics": {
    "en": "lyrics/en.csv"
  },
  "background": {
    "base": "bg/songbg.png",
    "anime": "bg/anime.json"
  },
  "ui_pack": "default"
}
```

字段：

| 字段 | 必需 | 说明 |
|---|---|---|
| `format` | 是 | 固定 `sr-song/1` |
| `id` | 是 | 曲目 ID |
| `title` / `subtitle` | 否 | 多语言文本，键为小写语言码 |
| `artist` | 否 | `vocal`/`lyricist`/`composer`/`arranger` |
| `audio.file` | 是 | 音频文件，相对包根 |
| `audio.tick_rate` | 否 | 必须为 88200 |
| `audio.offset_ticks` | 否 | 谱面时间偏移，默认 0 |
| `charts.hard` | 是 | 基准谱面 |
| `charts.normal/easy` | 否 | 独立谱面；`null` 表示派生 |
| `derive.*` | 否 | `original` 表示按原版折叠规则派生 |
| `samples` | 否 | 样本目录，默认 `samples` |
| `lyrics` | 否 | 语言 → 歌词 CSV |
| `background.base` | 否 | 基础背景图 |
| `background.anime` | 否 | 背景/角色时间轴 JSON（`sr-anime/1`） |
| `ui_pack` | 否 | UI 包名，默认 `default` |

### anime.json

`background.anime` 指向 `sr-anime/1`：

```json
{
  "format": "sr-anime/1",
  "groups": [
    { "id": 0, "images": ["bg00.png", "bg01.png"] },
    { "id": 1, "images": ["bg02.png", "bg03.png"] }
  ],
  "events": [
    { "time": 0.0, "type": "bgpic", "image": "bg/songbg_en.png", "transition": 0 },
    { "time": 18.001, "type": "bganim", "group": 0, "transition": 4 }
  ],
  "character": {
    "position": { "x": 618, "y": 248 },
    "mouths": [
      {
        "id": 0,
        "file": "bg/kuchi02.bmp",
        "cell": [24, 15],
        "loop": true,
        "frames": [
          { "index": 0, "duration_ms": 266 },
          { "index": 1, "duration_ms": 266 }
        ]
      }
    ],
    "events": [
      { "time": 0.0, "group": 0, "transition": 0 },
      { "time": 21.64, "group": 1, "transition": 1 }
    ]
  }
}
```

`groups[].images` 是 `bg/` 下的帧文件名。`character.position` 来自 `POS00`，
`mouths` 来自 `ECHAR00` / `Kuchi*.txt`，`character.events` 来自 `CHAR00`。
`groups[].extra` 为 BGANIM 每个帧的 30Hz delta tick 时长（如 SR09
`[40, 30]`，见 `D-2026-12-19-03`）。

事件时间由 `srimport` 按原版文件的**行顺序**规范化：原版按单一游标顺序消费
带时间事件，乱序行（SR09 `T98.000 BGANIM,3,0` 位于 `T98.300 CHAR00,0`
之后）实际不能早于前面较晚事件生效。导入时对全部带时间事件做累计
`orderedTime = max(orderedTime, event.time)` 并写入 `anime.json` 的 `time`
（SR09 group 3 导出为 98.300）。本地旧歌曲包需重新 `srimport` 才能获得
该修正及全局空歌词行。

## 谱面 CSV

```text
tick,time,sample,key,lane,auto
869395,9.857087,bell1001,o,,
888294,10.071371,bell1002,i,,
```

| 列 | 必需 | 说明 |
|---|---|---|
| `tick` | 是 | 规范时间，88,200 ticks/秒 |
| `time` | 否 | 秒；缺省时由 tick 计算，校验时允许 ±1 tick |
| `sample` | 否 | `samples/` 下的样本名；空 = 无样本 |
| `key` | 否 | 原版物理键字符 |
| `lane` | 否 | 显式轨道 0~29；与 key 二选一或同时给出 |
| `auto` | 否 | 1/true 强制自动；0/false 强制手动 |

规则：

- 同一 `tick` 多行 = 和弦。
- 若未写 `lane`，运行时按 `key` 映射。
- 若既无 `key` 又无 `lane`，校验报错。
- 难度未提供独立 CSV 时，按原版规则从 hard 派生：
  ```text
  lane %= 10; if lane > 7: lane -= 5
  Easy 只保留 2..5，其余 auto
  Normal 保留 0..7
  ```

## 歌词 CSV

```text
tick,time,text
1675800,19.000000,Everyone has their own sadness
```

- `text` 支持逗号，使用标准 CSV 引号转义。
- 空文本行可省略。
- 语言由文件名（`en.csv`、`ja.csv`、`zh.csv`）决定。

## 背景

`anime.json`：

```json
{
  "events": [
    { "time": 0.0, "image": "songbg.png", "transition": 0 },
    { "time": 8.0, "image": "01.png", "transition": 3 }
  ]
}
```

- `image` 相对于 `bg/`。
- 缺失时使用纯色/默认背景。
- `transition` 的具体视觉效果在渲染阶段实现。

## 样本

- 支持 `.ogg`、`.wav`、`.flac`、`.mp3`。
- 谱面 `sample` 不含扩展名；查找时依次尝试上述扩展名。
- 缺样本是校验错误；空 `sample` 只产生警告以外的“无声音符”。

## 导入

`srimport` 把原版资源转换为上述格式：

```powershell
srimport --game <GAME_DIR> --song SR01 --out <OUT_DIR>/SR01
```

行为：

- `song.txt` → `chart/hard.csv`；
- `@xx` 行 → `lyrics/<xx>.csv`；
- `Key.pak` → `samples/`；
- `song.ogg` → `audio/song.ogg`；
- `Song.pak` 图片 → `bg/`；
- `Anime_xx.txt` → `bg/anime.json`；
- `Song.ID` → `song.json` 的标题/艺术家；
- 无效 Note（`lane < 0` 或空样本）跳过，并计入 `skipped`。

已知案例：SR06 有一条缺少 `@CN` 前缀的异常行，导入时会被跳过。

## 校验

`srvalidate <SONG_DIR>` 检查：

- `format`、`tick_rate`；
- 音频、谱面、歌词、背景文件存在；
- `tick/time` 一致性；
- `lane` 范围；
- 样本存在；
- 谱面排序；
- 空谱面警告。

退出码：0 = 无错误；1 = 有错误；2 = 加载失败。

## 路径安全

所有包内路径必须是相对路径，不允许绝对路径或 `..`。加载器会规范化并拒绝越界路径。

## 暂未实现

- 原版 UI pack 导入；
- `.srpack` 单文件打包；
- 谱面编辑器 GUI；
- 音频时长/波峰校验。
