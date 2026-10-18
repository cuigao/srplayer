# D-2026-10-19-01 读谱器：背景、歌词与 SR03 对比

- 状态：完成（初版）
- 关联阶段：Phase 3
- 关联规格：`specs/01-engine-and-resources.md`、`specs/05-rendering-and-layout.md`
- 关联记录：D-2026-10-18-15

## 目标

把标准化歌曲包的背景、歌词和分数/气槽接入 `srreader`，并用原版 SR03 截图做一次
静态布局对比，找出剩余视觉差异。

## 实现

### 背景

- 导入器 `pickBackground` 优先使用 `bg00.png` / `01.png` 等游戏内背景帧，
  再回退到 `songbg_*` 标题图；
- 重新导入 SR03 后，`background.base` 为 `bg/bg00.png`；
- `srreader` 新增 `--background <png>` 覆盖静态背景，便于做对比截图；
- 背景按纹理原始尺寸绘制，不强行缩放到 450px。

### 歌词

- `srreader` 新增：
  - `--language <code>`：选择歌词/标题语言；
  - `--font <file>`：指定 CJK 字体；
  - `--lyric-size <px>`：默认 30；
  - `--lyric-y <px>`：相对 `word_panel` 的顶部偏移，默认 15。
- 使用 ImGui background draw list 绘制当前歌词行；
- 默认查找 Windows 的 SimSun/SimHei/微软雅黑；非 Windows 使用 Noto/WQY 常见路径；
- 歌词按 `tick <= t_now` 选择当前行。

### 分数/气槽

- 气槽改为始终绘制 5 个大圆槽和 10 个小圆槽：
  - 大圆：`gauge / 10` 个点亮；
  - 小圆：`gauge % 10` 个点亮；
- 分数前导零使用灰度和暗色；实际数字保持原色；
- `score_digits` 的黑色背景通过 color key 转为透明；
- 新增 `--score` / `--gauge`，便于复现截图状态。

## 对比

原版 SR03 截图客户端区域裁切为 1280×720，读取到的当前歌词行为：

```text
tick 3118496 / 35.357098s
想知道妳的真心 如果能夠偷取的話
```

使用：

```powershell
srreader --song <SR03_PACKAGE> --ui <ORIGINAL_UI_PACK> `
  --language zh --time 35.358 --clef 2 --score 3400 --gauge 1 `
  --screenshot out/reader_sr03_match4.bmp
```

静态区域差异：

```text
sheet clean area       MAE 0.00, exact 100.00%
background left area   MAE 0.00, exact 100.00%
frame top (opaque)     MAE 0.17, exact 95.63%
gauge slots            MAE 0.08, exact 87.08%
score panel            MAE 0.91, exact 93.41%
```

结论：

- UI 布局、谱号、五线谱、气槽槽位和背景左侧已经对齐；
- 歌词文本正确，但字体/描边仍与原版不同；
- 原版人物嘴部/眼部动画来自 `BGANIM` / `ECHAR00`，当前导入器未导出；
- HitLamp 颜色/帧尚未复刻；
- 分数数字的灰度/描边仍略有差异。

## 数据层问题

`Anime_xx.txt` 不只有 `BGPIC`。SR03 的 `[Load]` 还有：

```text
BGANIM, 0, bg0[0-1].png
BGANIM, 1, bg0[2-3].png
ECHAR00, 0, kuchi02.txt
ECHAR00, 1, kuchi01.txt
```

`[Perform]` 里有 `BGANIM` 和 `CHAR00` 时间轴。当前 `srimport` 只转换 `BGPIC`，
所以标准包丢失了人物动画；这是后续精确复刻必须补上的部分。

## 证据

- `evidence/logs/2026-10-19-reader-sr03-compare.txt`
- `out/reader_sr03_match4.bmp`（本地生成，不提交）

## 未决

- BGANIM 帧时序、ECHAR 口型叠加位置；
- 原版歌词字体、字号、描边、字距和基线；
- HitLamp 动画/着色；
- 分数数字的 off 段颜色与描边；
- 背景转场、标题、幕布。

## 下一步

1. 扩展 `srimport` 和标准包 schema，保存 BGANIM/ECHAR 时间轴；
2. 实现背景帧动画和口型叠加；
3. 用原版截图校准歌词字体/描边；
4. 再处理 HitLamp 和分数数字细节。
