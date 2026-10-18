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

`Kuchi01.bmp` 的其他帧也有重复的张口/闭口形状。SR03、SR05、SR07、SR09 的
`Kuchi01.txt` 都使用 `S266`，因此它不太像每个文件独立配置的 266ms 帧时长，
更可能是某种同步/声音标记或另一种时间单位。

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
