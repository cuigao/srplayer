---
status: draft
confidence: high (坐标/尺寸) / medium (动画细节)
evidence: [D-2026-10-18-02, D-2026-10-18-04]
---

# 05 渲染与布局

## 逻辑分辨率

```text
1280×720
```

## 主要控件

| 控件 | 位置 | 尺寸 | 作用 |
|---|---|---|---|
| `MusicPanel` | 全屏 | 1280×720 | 根面板 |
| `BGPanel` | (0,0) | 1280×450 | 背景动画 |
| `SheetP` | (267,450) | 1013×270 | 五线谱/音符 |
| `ScoreFrameP` | (0,450) | 267×270 | 分数/气槽 |
| `HitLamp` | (392,450) | 39×45 | 判定灯 |
| `GClef` | (261,412) | 84×232 | 高音谱号 |
| `WordP` | (64,375) | 1152×38 | 歌词（由录像确认 y≈375） |
| `TitleP` | (361,137) | 562×220 | 标题 |
| `CaptionPanel` | (512,60) | 256×72 | AUTO/DEMO |
| `FrameTop` | (46,0) | 1185×59 | 上边框 |
| `FrameBottom` | (46,434) | 1185×16 | 下边框 |
| `FrameLeft` | (0,0) | 46×459 | 左边框 |
| `FrameRight` | (1231,0) | 49×459 | 右边框 |

## 五线谱

`SongSheet.png`：1013×270。

五条线：

```text
y = 63, 95, 127, 159, 191
```

间距 32px。

## 音符

`SongNote.png`：205×198 = 5 列 × 2 行，每格 41×99。

纵向位置（`index % 10`）：

```text
0:130  1:114  2:98   3:82   4:96
5:80   6:64   7:48   8:82   9:96
```

类型（选择 10 个格子）：

```text
0:0  1:1  2:2  3:3  4:8
5:7  6:6  7:5  8:3  9:8
```

## 字母贴图

`SongAlphabet.png`：410×105 = 10 列 × 3 行，每格 41×35。

字母按**轨道索引**排列，不按物理键盘行排列：

```text
行1（轨道 0..9）：  A S D F J K L : G H
行2（轨道 10..19）：Q W E R U I O P T Y
行3（轨道 20..29）：Z X C V M < > ? B N
```

音符绘制时，先画 `SongNote.png` 的彩色符头，再把对应轨道的字母叠在符头上。  
字母是白色字形，颜色来自音符贴图。

> 录像观察：SR03 中 Q/O/I/U/R/K/J/S 等字母都直接叠在音符头上，确认该贴图不是单独的键盘面板。

绘制位置：

```text
x = 124 + (t_note - t_now)/294   （SheetP 内部）
y = y_table[index % 10]
```

单元宽 41，判定灯宽 39，判定线在 x=124。

## 分数/气槽

`ScoreFrameP` 267×270：

- 9 个分数数字：`Score00`~`Score08`，18×29，y=95；
- 5 个大圆：`PopBig00`~`PopBig04`，34×38，y=165；
- 10 个小圆：`PopSmall00`~`PopSmall09`，15×17，y=216。

气槽：

```text
大圆数量 = gauge / 10
小圆数量 = gauge % 10
```

满分 59 = 5 大 + 9 小。

## 动画

- `SongPopLarge.png`：7 帧，34×38，大圆点亮/爆闪。
- `SongPopSmall.png`：2 帧，15×17，小圆点亮。
- `SongScore.png`：10 帧，18×29，数字 0~9。
- HitLamp：命中时闪 3 帧（`TMusicUnit+0x220`）。

## 背景/标题/幕布

- 背景帧 `01.png`~`30.png`，1280×?，由 `Anime_xx.txt` 的 BGPIC 切换。
- `songbg_xx.png` 为基础背景。
- `songtitle_xx.png` 为曲目标题。
- `SongCurtain.png` 1280×72 = 3 帧 × 24px，用于 21 条幕布。
- `SongCapAuto.png` / `SongCapDemo.png` 为 AUTO/DEMO 提示。

## 待确认

- 原版纹理过滤（point/linear）。
- alpha 混合模式（straight/premultiplied）。
- 音符灰色/彩色 tint 的实现。
- 背景转场 0~4 的具体效果与时长。
- 幕布/标题入场时间轴。
- 歌词字体、颜色、淡入淡出、语言选择。
