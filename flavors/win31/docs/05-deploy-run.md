# 05 部署与运行

## 部署目录

`scripts/stage.ps1` 生成 `out/win31/deploy/`，只包含 8.3 大写文件名的文件：

```text
SR.EXE      Win16 NE Player
PACK.INI    歌曲元数据/时长/资源名
CHART.TXT   谱面：time_ms,vk,lane
BG.DAT      320x240 4bpp 底朝上原始帧
AUDIO.WAV   PCM 8-bit mono 11025Hz（可无）
SR.LOG      运行时生成日志（不随包提交）
```

所有文件必须放在同一目录（默认当前目录）。DOSBox-X/86Box 部署到
`C:\SRWIN31\` 或挂载的 `D:\` 均可。

## DOSBox-X 运行

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\scripts\run_dosboxx.ps1
```

默认行为：
- 查找 `local\win31\c`（已安装 Win3.1 的运行目录）；
- 查找 `local\tools\dosbox-x\bin\x64\Release\dosbox-x.exe`；
- 生成 `out\win31\dosbox-x.generated.conf` 并启动；
- 自动把 `out\win31\deploy` 挂为 `D:`。

进入 Win3.1 后：

```bat
D:
CD \SRWIN31
SR.EXE
```

也可以只生成配置不启动：`run_dosboxx.ps1 -GenerateOnly`。

## 86Box 运行

按 `docs/03-runtime-environment.md` 在 86Box 内把部署目录复制到硬盘
`C:\SRWIN31\`，启动 Win3.1 后执行 `SR.EXE`。

## 操作

| 状态 | 按键 | 作用 |
|---|---|---|
| 标题 | `SPACE` / `ENTER` | 开始游戏（启动 BGM） |
| 标题 | `ESC` | 退出 |
| 演奏 | 谱面键 | 判定对应音符；demo：`A S D F J K L ;` |
| 演奏 | `ESC` | 停止 BGM，返回标题 |
| 结果 | `R` / `SPACE` / `ENTER` | 重新开始 |
| 结果 | `ESC` | 退出 |

说明：

- 键位来自歌曲谱面 `key` 字符转 Windows 虚拟键码（`VK_A` 等）；
- SR01 使用多行键盘映射（`qwerty`/`asdf`/`zxcv` 等），
  在 320×240 谱面上按实际最大 lane 数（23 或 30）横向排列；
- 按键自动重复被忽略（`WM_KEYDOWN` bit30），需要松开再按。

## SR.LOG 与排错

`SR.EXE` 为 640×480 无边框全屏窗口，在当前目录追加 `SR.LOG`，包含：

```text
game: pack loaded
render: BG loaded first=66 64 last=44 44
win31: startup
win31: cmdshow=1
render: client=640x480 first=66
audio: devs=1 open_rc=0 fmt=1 ch=1 rate=11025 bits=8
audio: waveOut streaming started
game: play started
game: hit note=0 diff=-22 grade=2
...
game: result score=8500 P=5 G=5 gd=0 M=0 gauge=45 elapsed=12073
```

常见问题：

- **启动提示 Missing PACK.INI or CHART.TXT**：DOS 当前目录不是部署目录；
  先 `CD \SRWIN31` 或 `D:` 后 `CD \SRWIN31`；
- **窗口黑屏/显示异常**：确认 Win3.1 显示为 640×480 16 色 VGA；
  Player 按整数倍缩放，窗口过小会裁剪/最小 1×；
- **没有声音**：查看 `SR.LOG` 是否有 `waveOutOpen failed`；
  在 Win3.1 中配置 Sound Blaster 16 / Wave mapper 驱动；静音不影响判定；
- **无法双击运行**：Win3.1 Program Manager 的 File → Run 输入
  `D:\SRWIN31\SR.EXE`，或在 DOS 窗口先切到该目录；
- **SR.EXE 是 Windows 程序但报错**：确认不是 64 位/PE 文件；
  `python flavors\win31\tests\check_exe.py` 应显示 NE 头。
