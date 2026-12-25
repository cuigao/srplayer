# D-2026-12-26-06 歌曲导入脚本、release 带 demo 曲目与空歌曲提示

- 状态：完成
- 关联：`README.md`

## 1. 背景

`no playable songs under "data\songs"`：release 目录不包含本地导入的
`data\songs\SRxx`，且原 release 包未携带 demo，`SONGS_DIR=data\songs` 相对
release 根不存在。

## 2. 新增 `srplayer_import_songs.ps1/.bat`

- 读取 `GAME_DIR`、`SONGS_DIR`（默认 `data\songs`）、`SRIMPORT_EXE`（按
  `LAYOUT=auto` 在开发构建目录/发布根解析 srimport.exe）；`GAME_DIR` 找不到
  `Game.pak` 时复用 `Resolve-SrplayerGameDir -Persist` 交互询问一次并写回
  当前目录的 `srplayer.env`；`--no-prompt` 禁止询问；
- 选项：`--list`（列出原版可导入曲目及 `已导入/未导入/目录存在但无 song.json`
  状态，并列出其他本地曲目如 `demo`）、`--all`、`--songs SR01,SR02`（可重复/
  逗号/空格分隔，大小写不敏感匹配游戏目录曲目）、`--force`、`--language`
  （默认 `zh`）、`--no-prompt`、`--help`；
- 导入逻辑：目标已有 `song.json` 且非 `--force` 跳过；`--force` 或目标目录
  不完整（无 `song.json`）先清理旧目录再导入；调用
  `srimport.exe --game <GAME_DIR> --song <ID> --out <SONGS_DIR>\<ID> --language <lang>`，
  以 `song.json` 生成作为成功判据；单曲失败继续其余曲目，最后汇总新导入/跳过/
  失败数量（有失败 exit 1）；
- 结束后用 `srplayer.exe --list --songs <SONGS_DIR>` 验证可玩曲目并打印目录；
- 不修改 C++ 源码；导入歌曲属本地版权内容，`data/songs/*` 与 `release/` 均被
  gitignore。

## 3. release 打包更新

- `srplayer_release.ps1` 额外复制：
  - `data/songs/demo/` → `release/data/songs/demo/`（仓库跟踪的试玩曲，约 1MB），
    发布包开箱即可选曲；
  - `srplayer_import_songs.ps1/.bat` → release 根，便于在发布目录直接从游戏
    目录导入原版曲目；
- 同步更新源文件存在性校验、发布后必需文件校验与提示文字；排除项不变
  （本地 `srplayer.env`、`assets/ui/original`、其他本地导入歌曲、`*_test.exe`、
  `.lib/.pdb`）。

## 4. `srplayer_start.ps1` 空歌曲提示

- 启动/`--dry-run` 前检查 `SONGS_DIR` 下是否存在含 `song.json` 的子目录；
  不存在时打印黄色中文提示（运行 `srplayer_import_songs.bat --all`、在
  `srplayer_config.bat` 设置 `SONGS_DIR` 或复制 `data\songs\demo`），随后
  仍按原逻辑启动；若命令行已追加 `--songs` 则不再提示。

## 5. 验证

- PowerShell 5.1 语法解析全部 `.ps1` 通过；BOM/CRLF 维持；
- `srplayer_import_songs.ps1 --list`（开发目录）：正确列出 SR01–SR10/SR12
  全部 `已导入`，并显示 `其他本地曲目: demo`；
- 临时 `SONGS_DIR=out\import_songs_test` 实导 SR02：生成 `SR02\song.json`
  （srimport 输出 notes=247/lyrics=72/samples=74/images=33/source=6），
  末尾 `srplayer --list` 显示 `SR02 即使淚流滿面 HNE`；二次运行提示已导入跳过；
  未知曲目 `--songs NOPE` 报错 exit 1 并列出可选曲目；
- 临时 `RELEASE_DIR=out\release_test_new` 执行 `srplayer_release.ps1 --no-build`：
  打包成功，含 `data/songs/demo/song.json` 与 `srplayer_import_songs.ps1/.bat`；
  未改动现有本地 `release\`（保留其本地 `srplayer.env` 与 original UI）；
- 临时发布目录 `srplayer_import_songs.ps1 --list`：正确解析平坦
  `srimport.exe`，显示 SRxx `未导入` 与 `其他本地曲目: demo`；
- 临时发布目录 `srplayer_start.ps1 --list`：输出 `DEMO Demo Practice HNE`；
- 空 `SONGS_DIR` 的 `--dry-run` 输出中文导入提示，dry-run 仍退出 0；
- 测试临时文件/目录已清理；未改动 C++ 运行时/判定/视觉演奏器。
