# D-2026-12-28-07 Win3.1 SR 特色画面重构（CG/横向曲谱/左侧面板）

- 状态：完成首版（Win3.1 VM 实机验证 demo/SR01 画面）
- 分支/worktree：`port/win31`，合回 `master`
- 关联：`flavors/win31/**`

## 内容

- 新增 `importer/win31_ui_import.py`：
  - 原版布局 4:3 适配：CG 320×150、左侧面板 67×90、横向曲谱 253×90；
  - `assets/ui/original` note/clef/lamp 纹理像素化为带 1bpp mask 的
    `NOTE.DAT`/`CLEF.DAT`/`LAMP.DAT`；无原版素材时生成程序化 fallback；
  - 原版 ornate 面板直缩 16 色噪点严重，改为按原版布局/配色重绘清晰
    `BOTTOM.DAT`（木/金框、酒红标签、深蓝分数框、灰石 gauge、羊皮纸谱线）；
  - 解析歌曲 `bg/anime.json` 的 `bgpic` 事件生成 `CG.SCR` + `CGnn.DAT`
    （320×150，默认 dither=0.0，实测比 0.55 清晰）。
- 重写 `src/render.c`：
  - 顶部 CG 时间线播放（直接切换/280ms Bayer 抖动过渡）；
  - 底部左侧 score/gauge 面板 + 右侧横向五线谱（10 音高行、右→左滚动、
    打击线 x=98）；原版音符/谱号/灯精灵 + 5×7 字母；
  - 击键动态：音符下移 2px 短暂保留、clef 弹跳、hit_lamp、score 数字高亮、
    gauge 大格（>=40 闪烁）/小格、底部 PERFECT/GREAT/GOOD/MISS；
  - 标题/结果画面同样使用 CG+SR 底部布局；
  - 修复 16 位 int 溢出后全屏 4bpp 绘制、去掉每帧黑底清屏避免实机闪烁。
- `game.c`/`sr.h`：Note 增加 `stateMs` 支持命中/失误动画；gauge 上限 60；
- `win31_import.py`：`--ui-dir`/`SR_WIN31_UI_DIR`；`PACK.INI` 改为
  `CG=CG.SCR`/`UI=BOTTOM.DAT`；移除旧 BG.DAT 输出；
- `stage.ps1`：新增 `-UiDir`，部署目录清理旧文件；
- 测试更新（BOTTOM/NOTE/CLEF/LAMP/CG 格式），3/3 通过；
- 文档/美术记录更新：`01/06/07/09/10`、art-log `2026-12-28-04`。

## 实机验证

- DOSBox-X + 英文 Win3.1 Standard VGA 640×480 16 色 + SB2 驱动；
- SR01 45s（`--ui-dir ..\..\..\assets\ui\original`）：
  标题原版 songbg + 原版风格面板/谱纸；Play KOGADO CG→后续 CG 切换、
  横向滚动音符/字母、clef/lamp/score/gauge、底部判定词正常；
- demo fallback UI 标题/Play/Result 正常，12s 跑完成绩/音频流正常。
