# D-2026-12-28-13 Win3.1 依赖归档到 archive/win31_deps 与离线恢复

- 状态：完成；分支 `port/win31`，合回 `master`
- 目标：断网也能恢复 Win3.1 开发/运行环境；仅保留当前使用的英文版镜像。
- 归档（gitignored，本地）：
  - `tools/dosbox-x.zip`（DOSBox-X 2026.12.01 win64 便携版）
  - `tools/open-watcom-2_0-c-win-x64.exe`（Open Watcom v2）
  - `windows31/Microsoft Windows 3.1 (3.10.103) (3.5).7z`（仅当前英文版）
  - `sound/sound_blaster_windows_3.1_drivers.zip`（Creative SB 驱动包）
  - `runtime/win31-c.7z`（已安装 `local/win31/c` 快照，3.3MB）
  - `README.md`、`SHA256SUMS.txt`
- 移动/复制：local 安装包移动到 archive；Win3.1 7z 从外部路径复制到 archive；
  现有 `local/tools/watcom`、`local/tools/dosbox-x`、`local/win31/c` 保留可用。
- 新增 `flavors/win31/scripts/restore_deps.ps1`：校验 SHA256 后按需解压
  Open Watcom / DOSBox-X / win31-c / SB 驱动到 `local/...`；支持
  `-TargetRoot/-ArchiveRoot/-ToolsOnly/-RuntimeOnly/-SoundOnly`；不联网。
- `extract_images.ps1` 默认优先从 `archive/win31_deps/windows31/` 读取英文版 7z。
- 验证：`restore_deps.ps1 -TargetRoot out/win31/restore_test` 通过，
  checksums 5 files verified，wcl.exe/dosbox-x.exe/WIN.COM/SB20SND.DRV/OEMSETUP.INF
  均存在；测试目录已清理；当前 local 环境未被破坏。
