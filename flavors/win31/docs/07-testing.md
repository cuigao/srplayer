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

- `SR.EXE`：MZ + NE 头，32,258 字节，由 `wcl -bt=windows -l=windows -ml`
  加 `mmsystem.lib` 链接成功；
- demo 导入：10 notes / 8 lanes / 12,000ms；`AUDIO.WAV` 为
  8-bit mono 11025Hz 132,300 帧（12.0s）；`BG.DAT` 38,400 字节；
- 本地 SR01 导入（`--max-seconds 45`）：52 notes / 23 lanes / 45,000ms，
  背景来自 `bg/01.png` 风格化，音频 ffmpeg/重采样转换为 45s；
- `art_preview.py --demo` 及 `--input SR01/bg/01.png` 输出 1×/2× PNG 与
  38,400 字节 `.DAT`；
- 单元测试 3/3 通过。

## 导入器附加检查

```powershell
python flavors\win31\importer\win31_import.py `
  --song data\songs\demo --out out\win31\pack
Get-Content out\win31\pack\PACK.INI
Get-Content out\win31\pack\CHART.TXT
```

期望 demo 谱面前两行 `1000,65,0`、`2000,83,1`，最后两行
`9000,65,0`、`10000,83,1`。

## Win3.1 虚拟机冒烟清单

先按 `docs/03-runtime-environment.md` 安装 Win3.1 并生成部署目录，然后：

1. 运行 `SR.EXE`，应出现标题画面（程序化背景 + `DEMO PRACTICE`）；
2. 按 `SPACE` 开始，BGM 若声卡配置正确应开始播放；检查 `SR.LOG`：
   `game: pack loaded` / `win31: startup` / `game: play started` /
   可选 `audio: waveOut streaming started`；
3. 在 1–10 秒按 `A S D F J K L ; A S`（demo 10 个音符），应命中并显示
   PERFECT/GREAT/GOOD，分数/连击/气槽更新；
4. 不按键等到 12 秒，应自动 Miss 并进入 RESULT，显示 `FAILED` 和统计；
5. 按 `R` 重试，音频应重新从 0 播放；按 `ESC` 回到标题/退出；
6. 窗口应保持 640×480 内容（2× 最近邻），颜色限制在 16 色内；
7. 用 SR01 包（`stage.ps1 -Song ...SR01`）重复：确认多 lane 排布、
   45s 截断与 BGM 播放，结果页正常；
8. 在 86Box 中用同样部署目录再跑一次（可选第二验收）。

把运行日志、截图放到 `out/win31/smoke/`（本地忽略），不要提交。

## 当前未完成

- 本机尚未在已安装好的 Win3.1 虚拟机内完成上述 GUI 冒烟（Win3.1
  安装介质已从本地 7z 解压，DOSBox-X 便携版已备；安装后按本节执行）；
- 86Box 配置未做自动化，按 `runtime/86box.md` 手动配置；
- 无音频设备/声卡驱动失败时的静音回退已在代码中实现，待 VM 中确认日志。
