# 03 运行环境搭建（Win3.1 虚拟机）

目标：在 **DOSBox-X**（主）或 **86Box**（备选）中运行安装好的 Windows 3.1，
并把 `out/win31/deploy` 映射为 `D:`。

> 版权与分发：Windows 3.1 镜像和 MS-DOS 只在本机使用，不提交仓库；
> `local/win31/`、`out/win31/` 均已 gitignore。

## 1. 准备安装介质

### 英文版（主验证）

`Microsoft Windows 3.1 (3.10.103) (3.5).7z` 解压后含 6 张 3.5 英寸软盘：

```text
Disk01.img ... Disk06.img
```

脚本可自动解压到本地目录：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\scripts\extract_images.ps1
```

（该脚本读取 `WIN31_ARCHIVE`，默认优先使用本地归档
`archive\win31_deps\windows31\Microsoft Windows 3.1 (3.10.103) (3.5).7z`，
再回退外部原始路径；输出到 `local\win31\images\english\`。若想跳过安装，
可用 `flavors\win31\scripts\restore_deps.ps1 -RuntimeOnly` 直接恢复已安装的
`local\win31\c` 快照。）

### 简中版（兼容性检查）

`Microsoft Windows 3.1 [Simpl. Chinese].7z` 解压后是平铺安装文件，
可作为安装源或后续 UI 兼容性测试素材；首版主验收用英文版。

## 2. 安装 Windows 3.1 到本地运行目录

推荐用 DOSBox-X 完成一次性安装。安装后的目录保存为 `local\win31\c`
（`run_dosboxx.ps1` 默认查找此目录）。

### 2.1 DOSBox-X 便携版

下载 `dosbox-x-vsbuild-win64-*-portable.zip` 并解压到
`local\tools\dosbox-x\`（本机已用 2026.12.01 版本验证文件结构）：

```text
local\tools\dosbox-x\bin\x64\Release\dosbox-x.exe
```

### 2.2 用 DOSBox-X 安装（概要）

1. 新建空的 `local\win31\c` 作为 C: 盘；
2. 启动 DOSBox-X（`dosbox-x.exe`），在 DOS 提示符下挂载：

   ```bat
   MOUNT C D:\path\to\srplayer\local\win31\c
   MOUNT A D:\path\to\...\Disk01.img -t floppy
   C:
   A:\SETUP
   ```

3. 按 Setup 提示换盘：DOSBox-X 用 `Ctrl+F4` 切换软盘镜像
   （A: 盘挂载后按提示换 Disk02..Disk06）；安装到 `C:\WINDOWS`；
4. Setup 检测到 DOSBox-X 显卡/声卡时选择：
   - 显示：**VGA (640x480, 16 colors)** / Standard VGA；
   - 声音：**Sound Blaster 16** / 或先跳过声音（Player 会自动静音）；
   - 鼠标/键盘：默认；
5. 安装完成后在 DOSBox-X 中确认：

   ```bat
   C:
   CD \WINDOWS
   WIN
   ```

   能进入 Program Manager 即可。

**本项目实测通过的免换盘安装法（2026-12-28）**：

DOSBox-X 中逐张换盘可以用 `Ctrl+F4`，但更省事的是把 6 张安装软盘内容
合并到同一目录作为 A:（Setup 只按文件名取文件，会直接读全所有磁盘文件）：

```powershell
$diskdir = 'local\win31\images\english\Microsoft Windows 3.1 (3.10.103) (3.5)'
New-Item -ItemType Directory -Force local\win31\install\a | Out-Null
foreach ($i in 1..6) {
  & 'C:\Program Files\7-Zip\7z.exe' x -y '-olocal\win31\install\a' `
    (Join-Path $diskdir ("Disk0$i.img"))
}
```

然后用 `mount c local\win31\c`、`mount a local\win31\install\a`、
`c:`、`a:\setup` 启动安装。实测英文版 3.10.103 可完整安装（复制文件约
2–3 分钟 @3000 cycles/ms），无需中途换盘；安装完成选择
`Return to MS-DOS`，退出 DOSBox-X 后即可用 `run_dosboxx.ps1` 挂载
`local\win31\c` 启动 Win3.1。

实测安装结果：
- 显示驱动 `SYSTEM.INI: display.drv=vga.drv`（Standard VGA 640×480 16 色）；
- 无驱动时 `mmsystem.dll` 存在但无 wave 设备，Player `waveOutOpen`
  失败时自动静音并写 `SR.LOG`（已实测静音回退）；
- **声卡驱动实测方案**见 `runtime/sound-blaster-win31.md`：
  Creative Windows 3.1 驱动包（`SB20SND.DRV`/`SBFM.DRV`/`VSBPD.386`）
  + DOSBox-X `sbtype=sb2`，`[drivers] Wave=sb20snd.drv`、
  `[sndblst.drv] port=220/int=5/dmachannel=1`，实测
  `waveOutGetNumDevs=1`、`waveOutOpen rc=0`、流式播放启动；
  驱动文件只缓存本地 `local/win31/snddrv/`，不提交仓库。

> 如果只使用经典 DOSBox 0.74，Win3.1 386 增强模式兼容性较差，不在本项目
> 支持路径内；请优先 DOSBox-X。

### 2.3 验证显示模式

Win3.1 启动后打开 `Main` → `Windows Setup`，确认 Display 为
`VGA`（640×480 16 色）或兼容的 16 色驱动。Player 的 16 色 DIB 在
Standard VGA 640×480 16 色下无需自定义调色板。

## 3. 86Box（第二执行器）

86Box 更接近真实 PC，适合做兼容性/声卡验收；它自身不提供 DOS，
需要可启动的 MS-DOS 磁盘环境。

建议机器配置：

- Machine：486DX2/66 或 Pentium 级别；
- RAM：16MB 或以上；
- Video：S3 Trio64 或 Standard VGA，显存 ≥1MB，目标模式 640×480 16 色；
- Sound：Sound Blaster 2.0 / 16（base 220h, IRQ 5, DMA 1；Win3.1 侧
  可用 Creative `SB20SND.DRV` 或 SB16 专用驱动，见
  `runtime/sound-blaster-win31.md`）；
- Storage：IDE 200MB–500MB 硬盘镜像，安装 MS-DOS 6.22 + Windows 3.1；
- 安装介质：Win3.1 3.5 英寸软盘镜像 `Disk01..06.img`。

部署方式：
- 使用 86Box 的磁盘工具/挂载或 DOS 下复制，将 `out/win31/deploy` 下
  5 个文件放入硬盘 `C:\SRWIN31\`（8.3 文件名可直接使用）；
- 若使用第二块 FAT 镜像/软盘镜像，同样需保证目录为 `\SRWIN31\`。

86Box 的完整 `86box.cfg` 由本机设备选择生成，仓库只保存
`runtime/86box.md` 的配置要点，不提交含 BIOS/ROM 的配置。

## 4. DOSBox-X 运行目录约定

`scripts/run_dosboxx.ps1` 会生成 `out\win31\dosbox-x.generated.conf`：

```ini
[dosbox]
machine=svga_s3
memsize=16
vmemsize=2

[autoexec]
mount c "local\win31\c"
mount d "out\win31\deploy"
c:
cd \WINDOWS
win
```

说明：

- `mount c` 指向已安装 Win3.1 的本地目录；若 DOSBox-X 需要磁盘镜像而非目录，
  可先在 DOSBox-X 中按同样目录完成安装，后续仍可直接挂载该目录；
- `mount d` 指向 `out/win31/deploy`（`SR.EXE`、`PACK.INI`、`CHART.TXT`、
  `BG.DAT`、`AUDIO.WAV`）；
- 声卡配置见模板 `runtime/dosbox-x.conf.template`；
- 若当前机器没有 `local/tools/dosbox-x`，传入 `-DosboxExe <path>`。

## 5. 启动 Player

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\scripts\run_dosboxx.ps1
```

在 Win3.1 的 DOS 窗口（或 Program Manager 的 File → Run）运行：

```bat
D:
CD \SRWIN31
SR.EXE
```

如果 `waveOutOpen` 失败，Player 仍可运行，并在 `SR.LOG` 记录静音回退。
运行结束后可查看 `D:\SRWIN31\SR.LOG` 和截图，按 `docs/07-testing.md` 验收。
