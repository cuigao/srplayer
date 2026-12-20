---
status: verified
confidence: high
evidence: [D-2026-10-18-03, D-2026-10-18-04]
---

# 02 谱面格式

## 位置

```text
<GAME_DIR>/Song/SRxx/Song.pak : song.txt
```

UTF-8 BOM，逗号分隔。

## 行格式

```text
time_words, seconds, sample, key, ...
```

示例：

```text
869395,9.857087,bell1001,o,
1814389,20.571312,pian1001,h,
1675800,19.000000,@EN,Everyone has their own sadness,
```

字段：

| 字段 | 含义 |
|---|---|
| `time_words` | 音频时间，单位 88,200 words/s |
| `seconds` | 秒，供歌词/背景使用 |
| `sample` | `Key.pak` 中的样本名；`@xx` 表示歌词 |
| `key` | 物理键字符 |
| 后续 | 歌词文本等 |

时间关系：

```text
time_words = seconds * 88200
```

## 时间基

```text
song.ogg: 44.1kHz, stereo, 16-bit
1 frame = 2 words
88,200 words/s
```

原版音频流位置 `>>1` 得到 16-bit word 数，与谱面第一列同单位。

## Note 结构

`TMusicUnit+0x1B20` 指向数组，`+0x1B24` 为数量，最多 1024。

单条 `0x1C` 字节：

```text
+0x00 u32  time_words
+0x04 f32  seconds
+0x08 i32  sample_index（-1 = 无）
+0x0C i32  lane/index
+0x10 i32  lyric_index（-1 = 无）
+0x14 u8   auto
+0x15 u8   colored/active
+0x18 i32  state
```

## 歌词事件

`sample` 以 `@` 开头时：

- `sample_index = -1`
- `lane = -1`
- 文本进入歌词池
- `+0x10` 为歌词索引

语言代码：`@JA`、`@EN`、`@ZH`、`@CN`。

歌词行原始格式为 `time_words,seconds,@LANG,text,`：`text` 本身可以包含逗号
（例如 EN `I want to know your heart, if it can be stolen`）；解析器必须取第 3 个
逗号后的全部文本，并只去掉末尾的单个字段分隔逗号（D-2026-12-20-05）。一次歌词
事件只对应 WordP 的单个 1152×38 文本行，原版没有多行换行/淡入淡出，事件到达立即
替换/清空（`@,,`）。

## 难度折叠

谱面加载时（约 `0x44C7F4`）：

```text
if difficulty != Hard:
    lane = lane % 10
    if lane > 7:
        lane -= 5
```

效果：

```text
8 -> 3
9 -> 4
```

Hard 保留 0~29。

## 背景时间轴

`Anime_xx.txt`：

```text
[Load]
    BGPIC, 0, songbg_xx.png
    BGPIC, 1, 01.png
    ...
[Init]
    T0, BGPIC, 0, 0
[Before]
[Perform]
    T00.000, BGPIC, 0, 0
    T08.000, BGPIC, 1, 3
    ...
[After]
```

`BGPIC` 第一个参数是图片索引，最后一个参数是转场类型。`T` 为秒。

## 曲目清单

- 11 个可玩槽位：SR01–SR10、SR12。
- 10 份唯一谱面；SR02 与 SR12 的 `song.txt` 完全相同。
- SR13–SR18 只有 `Event.pak`，没有 `song.txt`。

## 待实测

- 歌词事件的 `time_words` 与 `seconds` 哪个用于显示。
- 空歌词（`@,,`）：已确认是全局清空歌词事件（`0x451A8B → 0x450B00`
  默认空条目），导入时写入各语言流；见 `D-2026-12-19-01`。
- `+0x15` 的具体绘制语义（灰色/彩色）。
- 非 Hard 折叠后，样本是否仍按原始样本播放（静态看是）。
