# D-2026-12-27-06 Python 工具从 srplayer.env 读取 GAME_DIR

- 状态：完成
- `tools/analysis/out_paths.py:game_dir()` 增加 `srplayer.env` 读取：
  候选顺序为进程环境变量 `SR_GAME_DIR`/`GAME_DIR` → 仓库根 `srplayer.env` 的
  `GAME_DIR=`（相对路径相对仓库根，支持 BOM/注释/外层引号）→ 上级
  `../Symphonic Rain` → 旧位置 `archive/Symphonic Rain`，取第一个含 `Game.pak` 的目录。
- `README.md` 说明 PowerShell 与 Python 工具共同读取 `srplayer.env` 的 `GAME_DIR`。
- 验证：`_read_env_game_dir()`/`game_dir()` 返回 `D:\BaiduNetdiskDownload\gm\Symphonic Rain`；
  临时 `SR_GAME_DIR` 覆盖优先；`song_import_verify.py`、`ui_pack_verify.py` 通过。
