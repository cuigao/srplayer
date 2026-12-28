# Symphonic Rain · Windows 3.1 趣味移植

把核心节奏玩法带到 **Windows 3.1 / Win16**。这是非精确复刻：

- 原生 **Win16 NE** 可执行文件，Open Watcom 16 位 C；
- 固定 **640×480 16 色**输出，内部 **320×240 16 色**画布 2× 最近邻放大；
- **SR 风格画面**：上方 CG 按 `anime.json` 时间线播放；下方左侧原版风格
  score/gauge/clef/hit-lamp 面板，右侧**横向五线谱曲谱**（音符右→左滚动，
  10 音高行，原版 note/clef/lamp 纹理像素化）；
- 标准 Windows 3.1 16 色色板 + 有序抖动/硬边像素风；
- 简化 timing：消息循环 + `timeGetTime`，判定阈值仍为
  Perfect 13ms / Great 53ms / Good 107ms；
- BGM 为 PCM 8-bit mono 11025 Hz WAV，`waveOut` 流式播放；声卡不可用时自动静音；
- 输入使用 Win16 `WM_KEYDOWN`，不追求原版 30Hz heartbeat/10ms 音频量子。

## 目录

```text
flavors/win31/
  README.md
  docs/                     # 完整开发/运行/构建/部署/美术/维护文档
  importer/win31_import.py  # sr-song/1 -> Win3.1 资源包
  src/                      # Win16 C Player
  build/build.ps1           # Open Watcom 构建
  scripts/
    stage.ps1               # 导入 + 构建 + 汇入 out/win31/deploy
    run_dosboxx.ps1         # 生成 DOSBox-X 配置并启动
  runtime/                  # 虚拟机配置模板
  tools/
    art_style.py            # 16 色抖动/4bpp/预览
    art_preview.py          # 美术风格化预览 CLI
  tests/
    test_win31.py           # 导入器/美术工具单元测试
    check_exe.py            # 检查 NE 可执行文件
```

## 离线依赖恢复

Win3.1 依赖安装包（DOSBox-X、Open Watcom、英文版 Win3.1 3.5 安装盘、
Creative SB 驱动包）与已安装运行目录快照归档在本地
`archive/win31_deps/`（gitignored，含 `SHA256SUMS.txt` 与 `README.md`）。
断网恢复：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\scripts\restore_deps.ps1
```

恢复到 `local/tools/watcom`、`local/tools/dosbox-x`、`local/win31/c`、
`local/win31/snddrv`（已存在则跳过；支持 `-ToolsOnly/-RuntimeOnly/-SoundOnly`
和 `-TargetRoot`）。

## 演示视频

```powershell
# 实机录制（DOSBox-X 内置捕获：AVI + ZMBV + PCM 音频）
python flavors\win31\video\record_win31.py --out-dir out\win31\video

# 渲染右侧幻灯片并合成 1920x1080 60fps 成片
python flavors\win31\video\render_slides.py --out-dir out\win31\video\slides
python flavors\win31\video\build_video.py `
  --record out\win31\video\record.json `
  --slides-dir out\win31\video\slides `
  --out out\win31\video\SR_win31_demo_1080p60.mp4
```

流程与布局见 [`video/README.md`](video/README.md)；产物在 `out/win31/video/`
（gitignored，源素材不入库）。

## 发布包（不含原版资源）

```powershell
# 重新编译 SR.EXE，生成 release/win31 目录并校验禁止资源
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\scripts\release.ps1

# 复用已有构建并追加 zip 压缩包
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\scripts\release.ps1 -SkipBuild -Zip
```

发布内容为预编译 `SR.EXE`、宿主机导入器/presets、曲库校验工具、
`import_library.ps1` / `import_song.ps1` / `run.ps1`、DOSBox-X 模板、
`README.md`、`LICENSE` 与 `SHA256SUMS.txt`；不包含 `SONGS/`、`*.DAT`、
`*.WAV`、原版图片/音频、Win3.1/DOSBox-X/Open Watcom 安装包或声卡驱动。
`release/` 已 gitignore，不进入提交。

## 快速开始（宿主机）

前提：Windows + Python 3 + Pillow（背景处理）、7-Zip、Open Watcom v2 win-x64。
Open Watcom 可安装到 `C:\WATCOM`，也可解压到 `local/tools/watcom`。

```powershell
# 1) 导入 demo 歌曲 + 构建 + 汇总到 out/win31/deploy
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\scripts\stage.ps1

# 2) 单元测试
python -m unittest discover -s flavors\win31\tests -v
python flavors\win31\tests\check_exe.py

# 3) 美术风格预览（无版权素材）
python flavors\win31\tools\art_preview.py --demo
```

## 运行

先在本地准备 Win3.1 运行目录（镜像来源见 `docs/03-runtime-environment.md`），然后：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\scripts\run_dosboxx.ps1 `
  -Win31Dir local\win31\c
```

进入 Win3.1 后在 DOS 窗口：

```bat
D:
CD \SRWIN31
SR.EXE
```

按键：`SPACE` 开始；谱面音符对应键（demo 为 `A S D F J K L ;`）；
`R` 重试；`ESC` 返回标题/退出。

## 当前状态

- [x] 12 曲完整曲库（`LIBRARY.INI` + `SONGS/<ID>/`，完整音频/全部 CG/CARD 曲绘）+
  Song Select 界面（7 行滚动列表、卡片元数据、Title→Select→Play→Result）
- [x] Note 12×26 亮色黑轮廓手绘、按键字母黑描边、HitLamp 12×14 两帧、
  GAUGE 大格/小灯等距
- [x] 离线依赖归档 `archive/win31_deps/` + `restore_deps.ps1`
- [x] 发布脚本 `release.ps1`（不含原版资源，预编译 `SR.EXE` + 导入/运行脚本）
- [x] Open Watcom Win16 编译链接产生 NE `SR.EXE`（约 40KB）
- [x] `sr-song/1` 导入器（demo / 本地 SR01 均验证）
- [x] 16 色 320×240 风格化预览与 4bpp 原始帧
- [x] DOSBox-X/86Box 运行配置与部署脚本
- [x] **Win3.1 实机冒烟（DOSBox-X + 英文版 3.10.103，Standard VGA 640×480 16 色）**：
  demo 标题/演奏/命中/结果/重试/退出；SR01 45s 标题/Play/CG 时间线/23 lanes
  原版 note/clef/lamp 与横向曲谱画面；详见 `docs/07-testing.md`
- [x] 声卡不可用时的静音回退（`SR.LOG: audio: waveOutOpen failed; running silent`）
- [x] Win3.1 声卡驱动验收（Creative SB20SND.DRV + VSBPD.386，DOSBox-X `sbtype=sb2`）：
  `audio: devs=1 open_rc=0 ...`、`audio: waveOut streaming started`
- [ ] 86Box 第二执行器验收
- [ ] 完整 45s SR01 曲目跑到结果页


详细文档从 [`docs/01-architecture.md`](docs/01-architecture.md) 开始阅读。
