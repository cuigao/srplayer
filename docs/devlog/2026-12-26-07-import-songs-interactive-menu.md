# D-2026-12-26-07 srplayer_import_songs 无参数交互菜单

- 状态：完成
- 关联：`README.md`

## 1. 问题

无参数运行 `srplayer_import_songs.ps1` 原先只打印 usage 并 `exit 1`，尚未
调用 `Resolve-SrplayerGameDir`，因此不会提示 `GAME_DIR`。

## 2. 修改

`srplayer_import_songs.ps1` 重构为带参数/无参数两种模式（C++ 未改）：

- 无参数 → 交互模式：
  - 先解析 `SONGS_DIR`、`SRIMPORT_EXE` 与 `GAME_DIR`；`GAME_DIR`/默认位置
    `archive\Symphonic Rain` 找不到 `Game.pak` 时立即交互询问一次并写回
    `srplayer.env`（复用 `Resolve-SrplayerGameDir -Persist`），随后继续；
  - 每次循环重新调用 `srimport --list-songs` 并显示歌曲目录、游戏目录、
    带编号 `[ 1] SR01 已导入/未导入/目录存在但无 song.json` 的状态表与其他
    本地曲目（如 demo）；
  - 菜单：
    - `[1]` 导入全部未导入曲目（已全部导入时提示“全部曲目均已导入”）
    - `[2]` 按编号或曲目 ID 选择导入（如 `1,3,5` 或 `SR01,SR02`）
    - `[3]` 强制重新导入（编号/ID 或 `all`，`--force` 语义）
    - `[4]` 修改 `GAME_DIR`（校验 `Game.pak`，去外层引号，写回 env）
    - `[5]` 修改 `SONGS_DIR`（相对/绝对路径，`d` 恢复默认 `data\songs`，写回 env）
    - `[0]` 退出；非法输入重问；EOF/空输入退出
  - 每次导入后刷新菜单与状态；`Invoke-SrplayerSongImport` 复用原导入/跳过/
    清理不完整目录/`--force`/验证逻辑；子进程输出通过 `Out-Host` 避免混入
    函数返回值；
- 带参数模式保持原行为：`--list`、`--all`、`--songs`、`--force`、
  `--language`、`--no-prompt`；返回码按失败数决定；
- `--help`/usage 更新为说明无参数交互模式与菜单动作。

## 3. 验证

- PowerShell 5.1 语法解析全部 `.ps1` 通过；BOM/CRLF 维持；
- 非交互 `--list` 不变：列出 SR01–SR10/SR12 全部 `已导入` 与 `其他本地曲目: demo`；
- 管道输入交互测试（临时 `SONGS_DIR=out\import_interactive_test`）：
  - 无参数进入菜单并显示编号/状态；
  - `2` → `SR02` 导入成功并回显 `srplayer --list` `SR02 即使淚流滿面 HNE`，
    下一轮状态刷新为 `SR02 已导入`；
  - `4` → 输入带引号的游戏目录：校验通过并写回
    `GAME_DIR=archive\Symphonic Rain`（根内相对路径）；
  - `5` → 修改为 `out\import_interactive_test2` 并写回 env，下一轮状态刷新为
    新目录未导入；`0` 正常退出（exit 0）；
- 开发目录 `1` → 全部曲目已导入时提示“全部曲目均已导入”，`0` 退出 0；
- 临时发布目录（release 打包 `--no-build`）无参数运行：默认游戏目录缺失时
  立即提示询问，输入游戏路径后写回发布目录 `srplayer.env` 的 `GAME_DIR`，
  显示可导入曲目（11）与 `demo` 后正常退出；临时文件/目录已清理；
- 未改 C++ 运行时/判定/视觉演奏器。
