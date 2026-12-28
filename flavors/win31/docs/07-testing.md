# 07 测试与验收

## 宿主机自动测试

```powershell
# 导入器 + 4bpp 美术工具单元测试（demo 临时目录，不写仓库）
python -m unittest discover -s flavors\win31\tests -v

# 构建并检查产物是 Win16 NE
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\build\build.ps1
python flavors\win31\tests\check_exe.py
```

已验证项（2026-12-28，Open Watcom 2.0 beta win-x64）：

- `SR.EXE`：MZ + NE 头，36,292 字节，由 `wcl -bt=windows -l=windows -ml`
  加 `mmsystem.lib` 链接成功；
- demo 导入：10 notes / 8 lanes / 12,000ms；`AUDIO.WAV` 为
  8-bit mono 11025Hz 132,300 帧（12.0s）；`BG.DAT` 38,400 字节；
- 本地 SR01 导入（`--max-seconds 45`）：52 notes / 23 lanes / 45,000ms，
  背景来自 `bg/01.png` 风格化，音频 ffmpeg/重采样转换为 45s；
- `art_preview.py --demo` 及 `--input SR01/bg/01.png` 输出 1×/2× PNG 与
  38,400 字节 `.DAT`；
- 单元测试 3/3 通过；
- 新版 SR 布局（原版布局 4:3 适配）：上方 CG 时间线、下方左侧面板、
  右侧横向五线谱；原版 `assets/ui/original` 的 note/clef/lamp 纹理导入；
  VM 实机确认标题/Play/CG 切换/横向音符滚动/score/gauge/clef/lamp 动态
  正常。

## Win3.1 虚拟机实机冒烟（DOSBox-X，2026-12-28）

环境：DOSBox-X 2026.12.01 便携版 + 英文版 Windows 3.1 3.10.103
（Standard VGA `vga.drv` 640×480 16 色，未安装声卡驱动），
`local\win31\c` 安装目录，`out\win31\deploy` 挂载为 `D:`。

已通过项：

1. **启动/标题**：`SR.EXE` 正常加载 `PACK.INI`/`CHART.TXT`/`BG.DAT`，
   640×480 全屏无边框窗口；`SR.LOG`：
   `render: BG loaded first=66 64 last=44 44`、`render: client=640x480`；
   标题画面/16 色背景/文字正常（修复了 16 位 int 溢出导致的背景花屏和
   带边框窗口客户区只有 640×461 的问题）。
2. **demo 演奏**：按 `SPACE` 开始，BGM 尝试打开失败后自动静音：
   `audio: waveOutOpen failed; running silent`；谱面/HUD/音符/判定线正常。
3. **命中判定**：按 1s 间隔注入 `A S D F J K L ; A S`（`;` 为 VK_OEM_1
   0xBA），`SR.LOG` 记录 10 个 hit（5 Perfect + 5 Great），
   `game: result score=8500 P=5 G=5 gd=0 M=0 gauge=45 elapsed=12073`；
   早先无输入等待 12s 的 10 Miss 路径也验证为 `FAILED`。
4. **结果/重试/退出**：Result 面板统计正确；`R` 重试重置分数/气槽/
   连击并重新开始；`ESC` 从 Result 退出回 Program Manager。
5. **SR01 导入包**：`--max-seconds 45` 包（52 notes/23 lanes）在
   Win3.1 中启动，标题显示 `BEYOND THE SKY` 与风格化背景，
   Play 显示 23 条 lane 与 cyan 组音符，`SR.LOG` 正常记录。
6. 证据截图/日志保存在本地 `out/win31/smoke/`（gitignored）：
   `title.png`、`play_demo.png`、`result_demo.png`、`SR_demo.LOG`、
   `title_sr01.png`、`play_sr01.png`、`SR_sr01.LOG`。

## Win3.1 声卡 / waveOut 验收（2026-12-28）

- 测试中曾遇两类问题：
  1. 只装内置 `SNDBLST2.DRV` 时 `waveOutGetNumDevs` 仍为 0；
     最终使用 Creative Windows 3.1 驱动包（`SB20SND.DRV`/`SBFM.DRV`/
     `VSBPD.386`，见 `runtime/sound-blaster-win31.md`）并在 DOSBox-X
     使用 `sbtype=sb2`，`devs=1`。
  2. 驱动加载后 `waveOutOpen` 返回 `32 (WAVERR_BADFORMAT)`：原因是
     Win3.1 需要 `PCMWAVEFORMAT`（含 `wBitsPerSample`），原代码只传
     `WAVEFORMAT`；改为 `PCMWAVEFORMAT` + `wBitsPerSample=8` 后
     `open_rc=0`。
- 实机结果：`audio: devs=1 open_rc=0 fmt=1 ch=1 rate=11025 bits=8`、
  `audio: waveOut streaming started`，完整 12s demo 跑完 Result 无崩溃；
  证据 `out/win31/smoke/SR_demo_audio.LOG`、`result_demo_audio.png`。
- 未做录音/听感客观采集；驱动与 DOSBox-X 音频初始化成功且流式
  缓冲入队成功（`streaming started`）。

## 仍待验收

- **86Box 第二执行器**：按 `runtime/86box.md` 手动配置后重复本清单；
- 完整 45s SR01 曲目跑完与结果页（当前验证了标题/10s Play 画面）；
- 自动冒烟模式（可选后续）。

## 导入器附加检查

```powershell
python flavors\win31\importer\win31_import.py `
  --song data\songs\demo --out out\win31\pack
Get-Content out\win31\pack\PACK.INI
Get-Content out\win31\pack\CHART.TXT
```

期望 demo 谱面前两行 `1000,65,0`、`2000,83,1`，最后两行
`9000,65,0`、`10000,83,1`。

## 全曲库验证（2026-12-28）

- `python flavors\win31\tools\check_library.py out\win31\library`：
  12 首（SR01–SR10、SR12、DEMO）全部通过，0 errors，总大小 25.8MB；
  notes 10–444（`MAX_NOTES=512`），CG 事件 1–33（`MAX_CG_EVENTS=64`）；
- Win3.1 DOSBox-X 实机：Title→Song Select（12 项、7 行滚动窗口），
  Up/Down 切换时右侧 CARD 曲绘与曲名/副标题/NOTES/LENGTH/CG/TRACK 刷新；
  Enter 进入 SR01 Play，ESC 返回 Select；截图在 `out/win31/smoke/`。

## 发布包验证（2026-12-28）

- `release.ps1` 生成 `release/win31/`：15 个文件、约 110 KB，`SR.EXE`
  MZ/NE 校验通过；禁止资源扫描 0 violations（无 `SONGS/`、`*.DAT`、
  `*.WAV`、`*.png`、`*.7z` 等）；
- `SHA256SUMS.txt` 全部文件校验通过；
- 把发布目录复制到临时路径（脱离仓库）后：
  - `scripts\import_library.ps1` 用 demo `sr-song/1`（不提供 `-UiDir`）
    导入成功，`tools\check_library.py` 输出 `songs=1 errors=0`；
  - `scripts\import_song.ps1` 单曲导入成功（无 `LIBRARY.INI`，走单曲模式）；
  - `scripts\run.ps1 -GenerateOnly` 生成 DOSBox-X 配置，`mount c/d` 指向
    指定的 Win3.1 目录与 deploy 目录。

## 演示视频验证（2026-12-28）

- `record_win31.py`：DOSBox-X 内置 `DX-CAPTURE /V win` 捕获
  AVI + ZMBV + PCM 48kHz；`win_001.avi` 为 640x480 主段（约 53MB）。
- 宿主机按 `CHART.TXT` 注入 note 按键，并按 `SR.LOG` 的 `hit diff`
  反馈修正时间偏差：235/235 命中，Perfect 123 / Great 109 / Good 3 /
  Miss 0 / Max Combo 235，平均绝对偏差 15.4ms，最大 84ms；
  RESULT 显示 `CLEAR!`、`SCORE 200200`。
- 修复 `score` 16 位无符号溢出（`WORD` -> `DWORD`），避免总分超过
  65535 时显示负数；同步更新 `game.c`/`render.c`/`sr.h`，重建
  `SR.EXE`（40,202 字节）。
- `build_video.py` 输出 1920x1080 60fps H.264 + AAC 48kHz，时长
  3:45.31；右侧 10 张幻灯片按事件与曲目时间切换；音频 mean -16.9dB /
  max -1.1dB。

## 记录约定

把运行日志、截图放到 `out/win31/smoke/`（本地忽略），不要提交；
更新本节的已通过项和日期即可。
