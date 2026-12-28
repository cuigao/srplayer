# 02 开发环境搭建

## 宿主机要求

- Windows 10/11 x64（PowerShell 5+ 或 PowerShell 7）；
- Python 3.9+，安装 Pillow（背景 PNG 处理）；
- 7-Zip（解压 Win3.1 镜像/工具包）；
- Open Watcom v2（win-x64 发行包）；
- 可选：`ffmpeg`（导入 OGG/MP3 音频时需要；WAV 用 Python 标准库即可）；
- 可选：DOSBox-X、86Box（运行原版 Win3.1）。

## 1. Python 依赖

```powershell
python -m pip install pillow
# ffmpeg 可用 ImageMagick 自带或单独安装；确认：
ffmpeg -version
```

仅导入 demo（WAV、无背景）时不需要 Pillow/ffmpeg。

## 2. Open Watcom v2

推荐从 Open Watcom v2 的 `Current-build` 发行页下载
`open-watcom-2_0-c-win-x64.exe`（约 130MB）。

### 方式 A：正常安装

运行安装程序，默认安装到 `C:\WATCOM`。脚本会自动发现，或：
- 设置环境变量 `WATCOM=C:\WATCOM`；
- 或构建时传 `-WatcomDir C:\WATCOM`。

### 方式 B：便携解压（本项目本地验证方式）

该 exe 实为带 stub 的 zip，可直接用 7-Zip 解压到仓库的 gitignored 目录：

```powershell
New-Item -ItemType Directory -Force local\tools\watcom | Out-Null
& 'C:\Program Files\7-Zip\7z.exe' x -y -olocal\tools\watcom `
  local\tools\open-watcom-2_0-c-win-x64.exe
```

本机实际验证的 Watcom 版本：Open Watcom 2.0 beta (2026-12-27 build)。
构建脚本需要 `binnt64\wcl.exe`、`h\win\windows.h`、`h\win\mmsystem.h`、
`lib286\win\windows.lib`、`lib286\win\mmsystem.lib` 和 16 位库/运行时。

## 3. 7-Zip

Win3.1 镜像目录为：

```text
D:\迅雷下载\ibm-os2-v2.x-windows-3.1-source-code\archive\retail\
  Microsoft Windows 3.1 (3.10.103) (3.5).7z   (英文 3.5 英寸软盘 6 张)
  Microsoft Windows 3.1 [Simpl. Chinese].7z   (简中版)
```

7-Zip 默认路径可为 `C:\Program Files\7-Zip\7z.exe`。

## 4. 目录与忽略规则

以下目录均已由根 `.gitignore` 忽略，不会提交：

- `local/tools/`：本地下载的 Watcom/DOSBox-X；
- `local/win31/`：本地 Win3.1 镜像/安装后的运行目录；
- `out/win31/`：导入包、构建产物、预览图、生成配置。

不要把 Win3.1 镜像、SR 原版素材提交进仓库。

## 4.1 离线依赖归档（archive/win31_deps）

所有安装包已归档到本地 gitignored 目录 `archive/win31_deps/`（不提交）：
`tools/dosbox-x.zip`、`tools/open-watcom-2_0-c-win-x64.exe`、
`windows31/Microsoft Windows 3.1 (3.10.103) (3.5).7z`（仅当前英文版）、
`sound/sound_blaster_windows_3.1_drivers.zip`、`runtime/win31-c.7z`
（已安装 Win3.1 快照）、`README.md`、`SHA256SUMS.txt`。

断网恢复：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\scripts\restore_deps.ps1
```

只解压缺失的组件，不访问网络；7-Zip 仍是本机解压工具。

## 5. 环境自检

```powershell
python -c "import PIL; print(PIL.__version__)"
& 'C:\Program Files\7-Zip\7z.exe' | Select-Object -First 2
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\build\build.ps1
python flavors\win31\tests\check_exe.py
```

如果成功，输出 `out\win31\build\SR.EXE`（NE 格式）。
