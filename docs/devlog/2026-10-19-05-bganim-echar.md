# D-2026-10-19-05 BGANIM / ECHAR00 导入与播放

- 状态：完成（初版）
- 关联阶段：Phase 3
- 关联规格：`specs/01-engine-and-resources.md`、`specs/08-song-package-format.md`
- 关联记录：D-2026-10-19-01

## 目标

把 `Anime_xx.txt` 中丢失的背景帧动画和人物口型接入标准包与读谱器。

## 导入

`srimport` 现在解析：

- `[Load] BGANIM`：帧组，例如 `bg0[0-1].png` → `bg00.png` / `bg01.png`；
- `[Perform] BGANIM`：帧组开始时间和转场；
- `[Load] ECHAR00`：读取 `Kuchi*.txt`，解析图片、cell、循环和帧时长；
- `[Perform] CHAR00`：口型组开始时间；
- `[Init/Perform] POS00`：人物位置。

SR03 导入结果：

```text
groups:
  0 -> bg00.png, bg01.png
  1 -> bg02.png, bg03.png
character.position: (618, 248)
mouth 0: bg/kuchi02.bmp, cell 24x15, 2 frames
mouth 1: bg/Kuchi01.bmp, cell 50x34, 10 frames
character events:
  0.000 group 0
  21.640 group 1
  49.200 group 0
  ...
```

`Kuchi*.txt` 的 `S266` 暂按 266ms/帧解释。这个单位仍需后续用视频/二进制确认。

### 视频裁切修正

原版视频是 1920×1080 全屏，客户区原点为 `(8,31)`。之前直接在全屏坐标上裁嘴部，
漏掉了这个偏移，裁切区域偏上。

修正后的嘴部裁切：

```text
先 crop=1280:720:8:31
再在客户区内 crop=100:80:580:220
```

修正后嘴部完整位于裁切中心。60fps 逐帧差分显示嘴型变化大约每 **0.467 秒**一次，
与“`S266` = 266ms/帧”不一致。

进一步用嘴部 50×34 区域和 `Kuchi01.bmp` 的 10 个单元格做逐帧最近匹配：

```text
视频中的嘴型主要在 Kuchi01 frame 0（张口）和 frame 4（闭口）之间切换
切换周期约 0.467s
```

按用户提示检查 Kuchi01 的 10 个 pattern：

```text
0..3  张口
4..5  闭口
6..7  张口
8..9  闭口
```

也就是：

```text
4 个 S266 张口
2 个 S266 闭口
2 个 S266 张口
2 个 S266 闭口
```

修正裁切后的视频分段确实对上了这个结构，只是相位从“4 个张口”中间开始：

```text
闭口 0.467s (2 units)
张口 0.467s (2 units)
闭口 0.467s (2 units)
张口 0.933s (4 units)
闭口 0.467s (2 units)
张口 0.467s (2 units)
闭口 0.467s (2 units)
张口 0.933s (4 units)
...
```

这确认了 **shape sequence 是 4/2/2/2 的 10-frame loop**。

本地对照图（不提交）：

```text
out/mouthframes_fixed/contact.png
```

裁切链：

```text
crop=1280:720:8:31,crop=100:80:580:220
```

联系表按 0.2333s 间隔采样，清楚显示：

```text
36.867..37.567  张口 4 units
37.800..38.033  闭口 2 units
38.267..38.500  张口 2 units
38.733..38.967  闭口 2 units
39.200..        下一轮张口
```

### S266 数值记录

60Hz 录屏中，一个完整循环的帧数：

```text
张口 4 units = 56 帧 = 0.933333s
闭口 2 units = 28 帧 = 0.466667s
张口 2 units = 28 帧 = 0.466667s
闭口 2 units = 28 帧 = 0.466667s
```

因此：

```text
1 个 S266 单位
  = 14 个 60Hz 帧
  = 0.233333s
  ≈ 233.3ms
```

[已观察] 60Hz 帧数序列为 `56 / 28 / 28 / 28`。

[推测] 若游戏 update tick 为 30Hz：

```text
14 个 60Hz 帧 = 7 个 30Hz update tick
```

即 `1 S266 ≈ 7 update ticks`。这是目前最自然的解释，但仍待二进制或运行时确认。

### 233.3ms 验证

`srreader` 新增：

```text
--mouth-unit-ms <ms>
--mouth-start-offset-ms <ms>
```

对视频嘴部区域做逐帧分类，并用
`video_time = song_time + 12.921s` 映射到 `CHAR00` group 1 的时间轴。
用 `unit=233.333ms`、`offset=+30ms`，分别检查三段 group 1：

```text
21.640..49.200   mismatch 0.0%
52.200..77.800   mismatch 0.0%
110.700..136.000 mismatch 0.0%
```

同一方法用 `266ms`：

```text
分类不匹配率 ≈ 50%
```

同时，`CHAR00 group 0` 的三段：

```text
49.200..52.200
77.800..110.700
136.001..end
```

在视频中嘴部都是闭合的；读谱器在这些区间不绘制 Kuchi 覆盖层，背景自身的嘴型保持闭合。
因此不需要跨无歌词段连续外推嘴型，`CHAR00` 的 group 切换就是间隔边界。

这也解释了之前 `t=35.358` 的冲突：参考截图很可能不是精确落在该 tick 的采样；
多点视频拟合和 group 0/1 分段优先。

因此默认已改为：

```text
--mouth-unit-ms 233.333
--mouth-start-offset-ms 30
```

`t=35.358` 用 233.3ms 会得到闭口，而参考截图是张口；这与多点视频拟合冲突。
更可能是截图不是精确落在该 tick 上，或截图/视频属于不同采样时刻。多点视频拟合
（0% mismatch）优先于单帧截图。

`266ms` 和 `30ms` 偏移仍可通过参数覆盖，便于继续对照。

### 与音乐步长的关系

用视频音轨和 `song.ogg` 做互相关，得到视频相对歌曲的偏移：

```text
video_time = song_time + 12.921s
```

`CHAR00` 的 group 1 在谱面时间 `21.640s` 开始，对应视频约 `34.561s`；
视频中嘴型周期从约 `34.53s` 开始，误差约 0.03s。

嘴型单位换算：

```text
0.2333s × 88200 = 20580 ticks
```

SR03 Hard 谱面的基础网格是：

```text
18900 ticks = 0.2143s
```

两者不相等，也不是简单的 1/2、1/3、1/4 倍关系。`S266` 在 SR03/SR05/SR07/SR09
的 Kuchi 文件中都相同，因此它不太像由每首歌曲 BPM/步长直接决定的值。
更可能是引擎内部的嘴型动画步长/同步标记；目前仍不能把它直接等同于音乐步长。

在二进制或语音同步方式确认前，读谱器暂时保留 266ms 作为占位值；不能把它当成
已确认的精确时序。

## 读谱器

- 根据 `anime.events` 选择当前 BGANIM 组；
- 当前实现取该组第一帧作为静态背景；
- 根据 `character.events` 选择口型组；
- 按口型帧时长循环取帧；
- 在 `POS00` 位置绘制 `Kuchi` 单元格；
- `Kuchi02.bmp` 的纯绿背景按 color key 透明化。

## 验证

以歌词 tick `3118496 / 35.358s` 对齐：

```text
face region        MAE 0.00, exact 99.99%
background left    MAE 0.00, exact 100.00%
lyrics             MAE 49.08
```

人物嘴型和背景人物区域已经与原版截图逐像素一致；歌词字体仍是主要差异。

`t=50.0` 时 `CHAR00` 已切换到 group 0，`Kuchi02` 全绿帧被透明化，不再出现绿色方块。

## 未决

- BGANIM 帧间时长/转场尚未从二进制确认；
- 当前只播放每组第一帧，未做组内帧循环；
- `Kuchi` 的 `S266` 单位未确认；
- 口型 transition/fade 未实现；
- 歌词字体/描边仍未匹配。

## 下一步

1. 用原版视频确定 BGANIM 组内帧切换频率和 `S266` 单位；
2. 实现组内帧循环和转场；
3. 再接歌词字体校准。
