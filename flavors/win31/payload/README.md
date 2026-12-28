# Symphonic Rain · Win3.1 Fun Port（发布包）

这是一个**不含原版游戏资源**的 Win3.1 趣味移植发布包：

- `SR.EXE` 预编译好的 Win16 NE 可执行文件（仅程序代码，MIT）；
- `importer/`：宿主机导入器，把 `sr-song/1` 标准歌曲包转换为 Win3.1 资源包；
- `tools/`：`art_style.py`（导入器配色/低色工具）与 `check_library.py`（曲库校验）；
- `scripts/`：导入与运行脚本；
- `runtime/`：DOSBox-X 配置模板。

本包**不包含**：Windows 3.1 系统镜像、DOSBox-X、Open Watcom、原版歌曲/图片/音频/UI 素材、声卡驱动文件。请使用你自备的合法副本。

## 运行环境要求

- Windows 主机（PowerShell 5+）；
- DOSBox-X（建议 2026.12.01 或更新）；
- 已安装好的 Windows 3.1 目录（含 `WINDOWS\WIN.COM`，能启动到 Program Manager）；
- 导入歌曲时需要 Python 3 + Pillow；若歌曲音频是 OGG/MP3，还需要 ffmpeg（WAV 用标准库）。

## 1. 导入歌曲

把主线 `srimport` 导出的本地 `sr-song/1` 目录（或自己的兼容歌曲包）放到任意本机目录。

### 批量曲库（推荐，带曲目选择界面）

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\import_library.ps1 `
  -SongsDir D:\my-songs `
  -OutDir .\deploy
```

可选 `-UiDir D:\my-assets\ui\original` 使用你自备的原版 UI 纹理（不提供时使用 16 色重绘 fallback UI）。
导入成功后 `deploy\` 包含：

```text
SR.EXE
LIBRARY.INI
SONGS\<ID>\
```

曲目选择：标题按 `SPACE` 进入 Song Select；`UP/DOWN` 选曲、`ENTER/SPACE` 开始、`ESC` 返回标题；演奏 `ESC` 返回选曲；Result `R` 重试、`ESC` 返回选曲。

校验导入结果：

```powershell
python tools\check_library.py .\deploy
```

### 单曲

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\import_song.ps1 `
  -Song D:\my-songs\SR01 -OutDir .\deploy_single
```

没有 `LIBRARY.INI` 时 Player 自动按单曲模式运行。

## 2. 运行

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\run.ps1 `
  -Win31Dir D:\win31-c `
  -DeployDir .\deploy `
  -DosboxExe "C:\DOSBox-X\dosbox-x.exe"
```

脚本生成 DOSBox-X 配置并启动 Win3.1，把 `DeployDir` 挂载为 `D:`。
在 Win3.1 Program Manager 中 `File -> Run...`，输入：

```text
D:\SRWIN31\SR.EXE
```

如果 `DeployDir` 目录中直接含 `SR.EXE` 与 `LIBRARY.INI`/`PACK.INI`，也可复制/映射为虚拟机里的 `C:\SRWIN31` 后运行 `SR.EXE`。

只生成配置不启动可加 `-GenerateOnly`。`scripts\run_dosboxx.ps1` 是 `run.ps1` 的兼容别名。

## 3. 常见问题

- **导入失败缺 Pillow/ffmpeg**：`python -m pip install pillow`，并安装 ffmpeg 到 PATH；
- **音频无声**：Win3.1 需安装声卡驱动（如 Sound Blaster 2.0 驱动 + DOSBox-X `sbtype=sb2`），无驱动时 Player 自动静音；
- **字体/标题显示 `?`**：非 ASCII 标题会做 ASCII 折叠/回退；
- **显示模式**：Win3.1 使用 640×480 16 色 Standard VGA。

## 4. 版权与许可

- 本发布包程序与脚本代码采用仓库 MIT License（见 `LICENSE`）；
- 原版《Symphonic Rain》的资源、Windows 3.1、DOSBox-X、Open Watcom 及声卡驱动不在本包内，也不在 MIT 许可范围内；
- 请仅使用你合法拥有的游戏/系统资源。
