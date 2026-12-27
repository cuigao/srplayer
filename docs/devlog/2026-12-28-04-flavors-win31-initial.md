# D-2026-12-28-04 flavors/win31 趣味移植骨架与首版 Win16 Player

- 状态：完成首版骨架（宿主机编译/导入/测试通过；VM 内 Win3.1 冒烟待本地安装后执行）
- 分支/worktree：`port/win31`（`local/worktrees/win31`），合回 `master`
- 关联：`flavors/README.md`、`flavors/win31/**`

## 内容

- 新目录 `flavors/`：平台趣味移植总约定；首个子项目 `flavors/win31/`。
- `flavors/win31/importer/win31_import.py`：消费主线 `sr-song/1`，
  输出 8.3 资源包 `PACK.INI` / `CHART.TXT` / `BG.DAT` / `AUDIO.WAV`；
  demo 10 notes 验证；本地 SR01 `--max-seconds 45` 52 notes/23 lanes 验证。
- `flavors/win31/src/`：Win16 C Player（`main/game/render/audio/font5x7`），
  Open Watcom 16 位 `wcl -bt=windows -l=windows -ml` + `mmsystem.lib`
  编译出 NE `SR.EXE`（32,258 字节）。
- 画面基线：640×480 16 色输出，320×240 4bpp 内部画布 2× 最近邻放大；
  Windows 3.1 标准 16 色固定色板；5×7 点阵字；简化 30Hz/消息循环判定。
- 音频：PCM 8-bit mono 11025Hz WAV，`waveOut` 双缓冲流式播放，
  失败自动静音并写 `SR.LOG`。
- `flavors/win31/tools/art_style.py` + `art_preview.py`：16 色 Bayer 抖动、
  4bpp raw、1×/2× PNG 预览；`docs/09-art-style.md` + `docs/art-log/`
  （程序化 demo、SR01 背景抖动扫描）建立美术经验积累机制。
- 文档 `01`–`10`：架构/开发环境/运行环境（DOSBox-X 主、86Box 备选）/
  构建/部署运行/导入器/测试/维护/美术风格/实验索引。
- 脚本：`build/build.ps1`、`scripts/stage.ps1`、`scripts/run_dosboxx.ps1`、
  `scripts/extract_images.ps1`；本地 `local/tools` 缓存 Open Watcom
  win-x64 与 DOSBox-X 便携版（gitignored）。
- 测试：`tests/test_win31.py` 3/3 通过；`check_exe.py` 确认 MZ/NE。

## 未完成/后续

- 本机尚未在已安装的 Win3.1 虚拟机内完成 GUI 冒烟（镜像已解压到
  `local/win31/images/english/`，DOSBox-X 已备；按
  `flavors/win31/docs/03-runtime-environment.md` 安装后执行
  `docs/07-testing.md` 清单）；
- 86Box 配置按 `runtime/86box.md` 手动准备；
- 后续可增加选曲 UI、命中音效、更精细的 16 色背景/立绘风格化。
