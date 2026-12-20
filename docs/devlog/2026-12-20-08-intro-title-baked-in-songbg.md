# D-2026-12-20-08 开场左上角「♪ 曲名」归属：烘焙在 `songbg_xx.png`

- 状态：完成（无需运行时实现；原计划 P0-1 关闭）
- 关联阶段：Phase 3（像素复刻）
- 关联规格：`specs/05-rendering-and-layout.md`
- 关联记录：`D-2026-10-25-20`、`D-2026-10-26-08`（旧记录的“引擎文本”待办被本条 supersede）
- 结论标记：`[实测]` 本地原版资源/视频与克隆像素核对

## 1. 结论

开场左上角「♪ 秘密」（英文语言为「♪ Secret」）**不是运行时引擎文本**，而是
直接烘焙在歌曲背景图 `bg/songbg_<lang>.png` 的左上角像素中。Reader 画出
`songbg_xx.png` 后文字即自然出现；`songbg → bg00` 的 transition 4 淡出时，
文字作为旧背景图的一部分一起淡出，因此不需要额外的文本层，也没有独立时钟。

旧记录把它归为“引擎文本、约 x=62..160, y=59..90，未复刻”是因为此前只核对了
`SongCurtain.png` / `curtain_xx.png` / `songname_xx.png`，没有检查
`songbg_xx.png` 顶部的像素内容。

## 2. 原版资源证据

`Song.pak` 的 `songbg_{cn,zh,ja,en}.png` 均为 1280×454 RGBA，顶栏区域
（x=40..220, y=40..120）存在白色描边字：

```text
data/songs/SR03/bg/songbg_cn.png  white_px=497  bbox=(66,67)..(155,95)  「♪ 秘密」
data/songs/SR03/bg/songbg_zh.png  white_px=486  bbox=(66,67)..(155,95)  「♪ 秘密」
data/songs/SR03/bg/songbg_ja.png  white_px=568  bbox=(66,66)..(157,93)  「♪ 秘密」
data/songs/SR03/bg/songbg_en.png  white_px=432  bbox=(66,65)..(179,92)  「♪ Secret」
```

- `out/pak_songbg_zh.png`（`srchart cat ... songbg_zh.png` 从原版
  `archive/Symphonic Rain/Song/SR03/Song.pak` 直接取出）与
  `data/songs/SR03/bg/songbg_zh.png` 的 MD5 完全一致
  （`37dab9721670015312c0cc86366a0564`）；
- 四语言拼图 `out/songbg_lang_grid.png` 与 `out/tl_compare4.png` 可见文字与
  背景同图；
- 视频帧（`archive/2026-02-28 00-18-24.mp4` @ 15.0s，窗口客户区）左上角显示
  同样的「♪ 秘密」，与克隆截图可见位置一致（视频压缩使逐像素不完全相等）。

## 3. 克隆核对

命令：

```powershell
.\build-cmake\Release\srplayer.exe --song data\songs\SR03 --ui assets\ui\original `
  --no-audio --time 15 --language zh --screenshot out\sr03_clone_15.bmp
```

核对 `out/sr03_clone_15.bmp`（1280×720）与 `data/songs/SR03/bg/songbg_zh.png`：

```text
ROI x=50..320, y=58..140（避开左上 45px 木质边框与顶部 58px 边框）:
  max_diff = 0, nonzero_px = 0
  white_px = 1411（克隆） / 1411（原图资源），pixel_equal = True
```

文字像素（阈值 min(R,G,B)>200）bbox 约 `(66,67)..(155,95)`，与 `songbg`
原图一致；克隆截图里「♪ 秘密」位于同一位置。说明现有背景绘制路径已经完整
复刻该元素，未新增运行时代码。

证据文件：`docs/evidence/logs/2026-12-20-intro-title.txt`。

## 4. 文档更新

- `specs/05-rendering-and-layout.md`：将“左上角 ♪ 曲名文字待办”改为已闭合的
  资源归属说明；
- `tasks/render-layers.md`：记录第八轮闭合项；
- `roadmap.md`：Phase 3 背景/标题/幕布与歌曲切图项改为已完成。
