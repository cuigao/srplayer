# D-2026-12-26-05 srplayer_release 构建与发布打包脚本

- 状态：完成
- 关联：`README.md`、`.gitignore`、`srplayer.env.example`、`srplayer_common.ps1`

## 1. 新增

- `srplayer_release.ps1` + `srplayer_release.bat`（`.bat` 为 PowerShell 5.1
  薄入口，非零退出暂停）；保持 `srplayer_` 前缀聚合。
- `.gitignore` 增加 `release/`。
- `srplayer.env.example` / schema 增加 `RELEASE_DIR=release`（Full 模式可改，
  Quick 不包含；缺失时使用默认值 `release`）。

## 2. 脚本流程

1. 解析 `--help`、`--no-build`（跳过构建，用现有构建产物重新打包）；
2. 读取 `srplayer.env`（覆盖 `srplayer.env.example`），确认处于开发目录
   （存在 `CMakeLists.txt`/`src`）；
3. 默认调用 `srplayer_build.ps1` 构建默认 7 个工具；构建失败直接退出，
   **不清空旧 release**；
4. 解析 `RELEASE_DIR`（相对脚本根或绝对路径），安全保护：
   - 拒绝仓库根、盘符根、仓库根的祖先目录作为发布目录；
   - 已存在的发布目录若包含 `.git` / `CMakeLists.txt` / `CMakeCache.txt` /
     `src\reader\main.cpp` 等工程或构建标记，拒绝清空；
5. 校验全部发布源文件存在后，删除并重建发布目录；
6. 复制发布内容：
   - 平坦放根：7 个正式工具 exe（`srplayer`、`srimport`、`srvalidate`、
     `srreplay`、`srchart`、`srdfm`、`srkgo`）+ `SDL2.dll`、`SDL2_image.dll`；
   - `assets/ui/default/` 整个 default 主题（`ui.json` + `textures/` 等）；
   - `srplayer.env.example`、`srplayer_common.ps1`、`srplayer_start.ps1/.bat`、
     `srplayer_config.ps1/.bat`；
   - 不复制本地 `srplayer.env`、`assets/ui/original`、测试 exe、`.lib/.pdb`；
7. 复核必需文件存在、确认无 `*_test.exe` / `.lib` / `.pdb` / `srplayer.env` /
   `assets/ui/original`，输出文件数/总大小与顶层清单。

发布目录只带 `default` 主题与 `.env.example`（不写入本地 env）：默认
`UI_PACK=original`，首次启动缺少 original 时按既有逻辑询问 `GAME_DIR` 一次
并写回 release 内 `srplayer.env` 后自动导入；要直接用自带 default 主题可在
发布目录运行 `srplayer_config.bat` 选择 `default`。

## 3. 验证

- PowerShell 5.1 语法解析全部 `.ps1` 通过；BOM/CRLF 维持；
- 安全保护测试：临时 env 设 `RELEASE_DIR=.`，`--no-build` 正确拒绝清空仓库根
  （exit 1，仓库文件完好）；
- 实际发布：`srplayer_release.bat` 构建成功 → 清空/重建 `release\` → 校验通过，
  56 文件、5.03 MB；顶层 7 个 exe + 2 个 DLL + scripts + env.example +
  `assets/ui/default`，无测试 exe/库；
- 反复发布清理：`release\stale_old.txt` 在 `--no-build` 重打包后被清除；
- 发布目录运行验证：用临时 env（`UI_PACK=default`、`SONGS_DIR` 指向仓库歌曲）
  执行 `release\srplayer_start.ps1 --dry-run --list` 与 `--list` 均成功
  （平坦 exe、DLL、default 主题、`--reader-arg` 包装、歌曲列表正常），
  `release\srplayer_config.ps1 --show` 正确解析 `resolved_player_exe` 与
  `assets\ui\default`；
- `git status` 确认 `release/` 被忽略；
- 未改 C++ 运行时/判定/视觉演奏器，原有测试与全册验证不受影响。
