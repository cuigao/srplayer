# D-2026-12-27-05 原版游戏目录移出仓库

- 状态：完成
- 将 `srplayer/archive/Symphonic Rain`（289 个文件，2277 MB）移动到
  `D:\BaiduNetdiskDownload\gm\Symphonic Rain`；`archive/` 保留 `out-archive` 等归档。
- 路径解析更新：
  - 本地 `srplayer.env`：`GAME_DIR=D:\BaiduNetdiskDownload\gm\Symphonic Rain`；
  - `srplayer.env.example`：`GAME_DIR=..\Symphonic Rain`；
  - `srplayer_common.ps1` `Find-SrplayerGameDir`：显式 `GAME_DIR` → 上级
    `..\Symphonic Rain` → 旧位置 `archive\Symphonic Rain`（兼容回退）；
  - `srplayer_config.ps1` 提示与 `srplayer_import_songs.ps1` 报错文案同步更新；
  - `tools/analysis/out_paths.py` 新增 `game_dir()`（`SR_GAME_DIR`/`GAME_DIR` 环境变量 →
    `../Symphonic Rain` → 旧 `archive/Symphonic Rain` 回退），接入
    `ui_pack_verify.py`、`srvision_verify.py`、`song_import_verify.py`、
    `fixture_jitter_matrix.py`、`original_fixture_run.py`；
  - `README.md` 默认位置说明更新。
- 验证：`song_import_verify.py`、`ui_pack_verify.py` 通过；PowerShell
  `Find-SrplayerGameDir` 返回新路径；`archive/Symphonic Rain` 已不存在。
