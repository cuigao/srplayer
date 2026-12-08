# D-2026-12-09-04 歌词条、clef 分段与 HUD blit

- 状态：完成（自动抓取 + 首次命中）
- 关联：`specs/17-mechanisms.md`、D-2026-12-09-03

## 滚动缓冲

`HookedBlit` 现在始终把每条 blit 压入内存环形缓冲（最多 14000 条，约 1 MB），
按 `kind` 分类：

```text
1 cursor   32x32，dest == scene
2 note     高 99，宽 18..50，y >= 450
3 bg       宽>=320 且高>=240，且不是 1280x720 全屏 present
4 text     宽>=1000，y 350..435，高<=60（歌词条）
0 other
```

`kind==3/4` 且 30 帧内未抓过时，自动请求 dump 最近 4 帧；F11 也手动 dump。
这样不需要人在歌词换行瞬间按键。

## 歌词条

命中：

```text
[0,408,1280,42]  -> layer 0A33F020
[0,408,1280,48]  -> framebuffer 05350000
```

结论：

- 歌词不是逐字形 blit，而是引擎先把整行 rasterize 成 **1280x42 的条带**，
  再整条 blit；
- 条带顶部 y=408；按参考截图，文字像素大约在 y=420..447；
- reader 目前 `wordPanel.y (375) + lyricY (15) = 390`，比原版高约 **30px**；
  建议把默认 `--lyric-y` 调到 **45**（375+45=420），待逐像素确认；
- 条带的源是引擎自己的文字 scratch 纹理，字体/栅格化仍是 8-bit 路径
  （`0x490BB6`）的产物。

## clef 是分段绘制

`[261,412,126,38]` 是 clef 的顶部段，不是整张 126x348 缩放：

```text
layout clef = (261,412,126,348)
blit        = (261,412,126,38)
```

原版把 clef 拆成若干 38px 段绘制/动画；reader 目前单张缩放，形状和动画
会不同。该 blit 之前被误判为 text，已把 text 条件收紧到 `width>=1000`。

## HUD

- HitLamp：`[392,450,39,45]`，与布局 `hit_lamp` 完全一致，idx=4；
- 光标：32x32，dest=scene；
- 音符：22/47x99，先画进 sheet buffer 再复制到 framebuffer。

## 工具

```text
F11      手动 dump 最近 4 帧
自动     bg/text 触发（30 帧冷却，最多 40 次）
输出     blit.ring / blit.ring.done，含 kind/rect/src/dest
```

## 下一步

1. 用 framebuffer 在歌词条那一帧测文字 bbox，确认 `lyric-y=45`；
2. 反汇编 clef 分段绘制，确认段数/缩放；
3. 8-bit 路径与字形 rasterize；
4. 雨/水波/光晕。

## 更正（同日后续）

- 1280x42 条带是 clef/背景的 dirty rect，不是歌词；1152x38 条带是歌词面板
  (64,375,1152,38) 的**背景 restore**，源内容仍是人物/背景，不含文字。
- 文字由另一条路径绘制，核心 0x490A00 的 detour 没抓到；可能是 0x490C60
  (special/8-bit) 或 GetGlyphOutlineW 直接写。
- framebuffer dump 有文字，但背景本身有大量高亮像素，单阈值 bbox 不可靠；
  在未确认文字绘制路径前，**不要**改 reader 的 lyricY。
- 下一步：detour 0x490C60 / hook GetGlyphOutlineW，或用两帧差分（有字/无字）定位。
- **clef 分段说已更正**：`[261,412,126,38]` 是 dirty band，clef 实际是单个
  84×232 最近邻缩放；见 **D-2026-12-09-09**。
