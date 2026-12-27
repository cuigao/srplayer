# Win3.1 声卡配置（实测可用：Creative SB 2.0 驱动 + DOSBox-X sb2）

Win3.1 原盘中的内置 `SNDBLST2.DRV` 在本项目 DOSBox-X 环境中没有注册
wave 设备（`waveOutGetNumDevs=0`）。实测可用方案是 Creative 的
Windows 3.1 驱动包 + DOSBox-X `sbtype=sb2`：

- 驱动包来源：`https://www.tal.org/vintage/software/sound-blaster-drivers-windows-31`
  （`sound_blaster_windows_3.1_drivers.zip`，内含 `SB31/`）；
- 驱动文件受 Creative 版权保护，**不提交仓库**，只在本机缓存：
  `local\win31\snddrv\SB31\`。

## 安装步骤（手工文件方式）

把以下文件从 `local\win31\snddrv\SB31` 复制到
`local\win31\c\WINDOWS\SYSTEM\`：

```text
SB15SND.DRV
SB20SND.DRV
SBFM.DRV
VSBPD.386
```

（只需 SB20SND.DRV 用于 2.0 声卡；SB15SND.DRV 可一起放，便于切换。）

编辑 `local\win31\c\WINDOWS\SYSTEM.INI`：

```ini
[386Enh]
device=vsbpd.386          ; 注意：不要再用旧的 device=vsbd.386

[drivers]
Timer=timer.drv
Midimapper=midimap.drv
MIDI=sbfm.drv
Wave=sb20snd.drv          ; 若用 SB 1.5 驱动则改 sb15snd.drv
MIDI1=sb20snd.drv

[sndblst.drv]
port=220
int=5
dmachannel=1
```

不要写 `soundblaster2=sndblst2.drv`（内置驱动），保持 `[boot]`
`drivers=mmsystem.dll` 不变。DOSBox-X 配置对应为：

```ini
[sblaster]
sbtype=sb2
sbbase=220
irq=5
dma=1
```

`flavors\win31\scripts\run_dosboxx.ps1` 与
`runtime\dosbox-x.conf.template` 已使用上述 `sbtype=sb2` 配置。

## 验证

运行 `SR.EXE` 并按 `SPACE` 开始后，`SR.LOG` 应出现：

```text
audio: devs=1 open_rc=0 fmt=1 ch=1 rate=11025 bits=8
audio: waveOut streaming started
```

如果仍出现 `devs=0` 或 `open_rc=32`：
- `devs=0`：驱动/SYSTEM.INI 配置未生效（检查 `[drivers]` 的
  `Wave=...`、`VSBPD.386` 与 DOSBox-X `sbtype=sb2`）；
- `open_rc=32 (WAVERR_BADFORMAT)`：检查 `audio.c` 是否仍用 14 字节
  `WAVEFORMAT` 而非 `PCMWAVEFORMAT` + `wBitsPerSample=8`。
