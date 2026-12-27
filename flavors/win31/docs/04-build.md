# 04 构建

## 一键流程

```powershell
# 导入默认 demo + 编译 + 汇总到 out\win31\deploy
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\scripts\stage.ps1
```

等价的手动步骤：

```powershell
# 1) 导入标准歌曲包为 Win3.1 资源包
python flavors\win31\importer\win31_import.py `
  --song data\songs\demo --out out\win31\pack --max-seconds 60

# 2) 编译 Win16 NE
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\build\build.ps1
```

产物：

```text
out/win31/build/SR.EXE     Win16 NE 可执行文件
out/win31/pack/            PACK.INI / CHART.TXT / BG.DAT / AUDIO.WAV
out/win31/deploy/          stage.ps1 汇总后的部署目录
```

## Open Watcom 实际参数

`build.ps1` 核心命令（PowerShell 中 `-l=windows,mmsystem` 需要引号/拆开，
脚本使用 `-l=windows` + 直接传 `mmsystem.lib`）：

```powershell
wcl.exe ..\..\flavors\win31\src\main.c `
         ..\..\flavors\win31\src\game.c `
         ..\..\flavors\win31\src\render.c `
         ..\..\flavors\win31\src\audio.c `
  -bt=windows -l=windows -ml -zq -w4 -fe=SR `
  <watcom>\lib286\win\mmsystem.lib
```

环境：

```powershell
$env:WATCOM = "D:\...\local\tools\watcom"
$env:PATH = "$env:WATCOM\binnt64;$env:WATCOM\binnt;$env:PATH"
$env:INCLUDE = "$env:WATCOM\h;$env:WATCOM\h\win"
```

说明：

- `-bt=windows`：C 编译器目标 Win16；
- `-l=windows`：链接 Windows 3.x 目标库；
- `-ml`：16 位 large 内存模型（代码/数据远指针）；
- `mmsystem.lib`：WinMM（`waveOut*`/`timeGetTime`）；
- `-w4`：较高警告级别。

## 导入其他歌曲

```powershell
# 先用主线 srimport 把原版/LinOuyang 曲目转成 sr-song/1，或直接指定已有的
# data\songs\SR01（本地导入的歌曲目录是 gitignored，需要本机已有）
python flavors\win31\importer\win31_import.py `
  --song D:\cuigao\zz\ritz\srplayer\data\songs\SR01 `
  --out out\win31\pack_sr01 --max-seconds 45

powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\scripts\stage.ps1 `
  -Song D:\cuigao\zz\ritz\srplayer\data\songs\SR01 -MaxSeconds 45
```

- `--max-seconds 0` 表示整曲（注意 8-bit 11025Hz 流式播放不占大内存，
  但导入转换耗时和谱面长度都会增加）；
- `--no-audio` 生成静音包；
- `--bg-mode procedural|auto|none` 控制背景来源；
- `--dither` / `--contrast` 控制 16 色风格化参数。

## 构建检查

```powershell
python flavors\win31\tests\check_exe.py
python -m unittest discover -s flavors\win31\tests -v
```

`check_exe.py` 检查 MZ + NE 头；`test_win31.py` 检查导入器和 4bpp 风格化。
