# D-2026-12-28-06 Win3.1 waveOut 音频实机验收与 PCMWAVEFORMAT 修复

- 状态：完成（DOSBox-X + Creative SB 2.0 驱动 + `sbtype=sb2`）
- 分支/worktree：`port/win31`，合回 `master`
- 关联：`flavors/win31/runtime/sound-blaster-win31.md`

## 问题定位

1. 仅安装 Win3.1 内置 `SNDBLST2.DRV`（`[drivers] soundblaster2=...`，
   `[sndblst.drv] port=220 int=5 dmachannel=1`）时，Control Panel 能看到
   驱动，但 `waveOutGetNumDevs=0`、`waveOutOpen rc=2`；用 `sbtype=sb1.5`
   还会弹出版本过旧错误。最终改用 Creative Windows 3.1 驱动包
   （`SB20SND.DRV`/`SBFM.DRV`/`VSBPD.386`）并按驱动 README 配置：
   `[drivers] MIDI=sbfm.drv / Wave=sb20snd.drv / MIDI1=sb20snd.drv`，
   `[386Enh] device=vsbpd.386`（非旧 `vsbd.386`），`[sndblst.drv]`
   port=220/int=5/dmachannel=1，DOSBox-X `sbtype=sb2`；之后
   `waveOutGetNumDevs=1`。
2. 驱动加载后 `waveOutOpen` 返回 `32 (WAVERR_BADFORMAT)`：Win3.1 对
   PCM 需要 `PCMWAVEFORMAT`（含 `wBitsPerSample=8`），原来只传 14 字节
   `WAVEFORMAT`。改用 `PCMWAVEFORMAT` 后 `waveOutOpen rc=0`。

## 实机结果

- `SR.LOG`：
  `audio: devs=1 open_rc=0 fmt=1 ch=1 rate=11025 bits=8`、
  `audio: waveOut streaming started`；
- 完整 12s demo 跑完 Result 无崩溃；
- 证据：`out/win31/smoke/SR_demo_audio.LOG`、`result_demo_audio.png`。
- 驱动文件/下载来源与配置写入 `runtime/sound-blaster-win31.md`，
  `run_dosboxx.ps1`/`dosbox-x.conf.template` 改为 `sbtype=sb2`。
- 说明：未做录音/听感客观采集；`waveOutOpen` 成功且流式缓冲入队。

## 后续

- 86Box 第二执行器验收；
- 45s SR01 完整跑到结果页（当前已验证标题/10s Play）。
