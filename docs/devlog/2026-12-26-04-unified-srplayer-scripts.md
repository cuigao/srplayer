# D-2026-12-26-04 统一 srplayer_ 启动/配置/构建脚本与 srplayer.env

- 状态：完成
- 关联：`README.md`、`.gitignore`
- 取代：`start_srplayer_default.bat`、`start_srplayer_original.bat`、
  `build_srplayer.bat`（已删除，功能合并到新脚本）

## 1. 文件布局（全部 `srplayer_` 前缀，仓库根）

- `srplayer.env.example`：默认配置模板与注释（入库，默认值单一来源）；
- `srplayer.env`：本地配置（`.gitignore`，由 `srplayer_config` 生成/更新；
  不存在时按模板默认值运行）；
- `srplayer_common.ps1`：env 解析/合并/写回、schema/校验、路径解析、
  目录布局与 exe 解析、UI 包解析、游戏目录探测/询问、参数拆分与格式化；
- `srplayer_start.ps1` + `srplayer_start.bat`：统一启动；
- `srplayer_config.ps1` + `srplayer_config.bat`：交互式 Quick/Full 配置；
- `srplayer_build.ps1` + `srplayer_build.bat`：原构建逻辑迁移读取 env。
- `.bat` 只作 `powershell.exe -NoProfile -ExecutionPolicy Bypass -File` 薄入口；
  逻辑在 `.ps1`（UTF-8 BOM，兼容 Windows PowerShell 5.1 中文）。

## 2. srplayer.env 与启动参数映射

- 语法 `KEY=VALUE`，`#` 独占一行注释，按第一个 `=` 切分，值可含空格、
  自动去掉外层引号；相对路径相对脚本所在目录。
- 值为空 = 不向 srplayer 传该参数（保留游戏内 `%APPDATA%\srplayer\config.json`
  保存的 input offset / 音量等或内置默认）。
- 菜单级参数直接传：`SONGS_DIR→--songs`、`UI_PACK→--ui`、
  `LANGUAGE→--language`、`RENDERER→--renderer`、
  `SCALE_FILTER→--scale-filter`、`WINDOW_SIZE→--window-size`、
  `NO_IMGUI=1→--no-imgui`。
- reader 级参数自动包装为 `--reader-arg <flag> --reader-arg <value>`：
  `INPUT_OFFSET_MS`、`OUTPUT_LATENCY_MS`、`START_PHASE_MS`、`TIMING`、
  `CLOCK`、`HEARTBEAT`、`FPS_MODE`、`VISUAL`、`REORDER_MS`、`JUDGE_*`、
  `MUSIC_VOLUME`、`SAMPLE_VOLUME`、`SPEED`，以及 switch 型 `HAND_HINTS`、
  `NO_AUDIO`、`LOCK_START_PHASE`（`START_PHASE_MS` 非空时隐含锁相并忽略
  `LOCK_START_PHASE`，避免先后覆盖）。
- `EXTRA_ARGS` 用引号感知 tokenizer 追加原始顶层参数；命令行追加参数
  （旧 `%*` 语义）继续原样转发；`--dry-run` 只打印解析结果，
  `--no-prompt` 禁止交互询问。
- 支持 `SRPLAYER_ENV_FILE` 环境变量指向备用 env 文件（测试/多套配置）。

## 3. 同时适配开发与发布目录布局

- `LAYOUT=auto`（默认）先探测开发构建目录（`BUILD_DIR\BUILD_CONFIG`、
  `build\Release` 等），再探测脚本根平坦 exe（发布布局）；
  `LAYOUT=dev|release` 可强制；`SRPLAYER_EXE` / `SRIMPORT_EXE` 非空时
  显式相对/绝对路径优先。
- 失败时列出所有尝试过的路径并提示构建或修复 env。
- `srplayer_build` 仅开发目录可用：检测不到 `CMakeLists.txt`/`src` 时提示
  发布目录无需构建；读取 `BUILD_DIR`/`BUILD_CONFIG`/`DEPS_DIR`/`CMAKE_EXE`，
  构建后校验 7 个工具产物与 `SRPLAYER_EXE`/`SRIMPORT_EXE` 解析结果。
- 发布布局实测：脚本+平坦 `srplayer.exe`/`srimport.exe`+`assets/ui/default`
  置于临时发布根，`LAYOUT=auto` 正确解析根 exe；`UI_PACK=original` 缺失时
  交互询问游戏目录、保存 `GAME_DIR`、自动 `srimport --ui` 导入并成功
  `--list` 列出歌曲；第二次启动不再询问。

## 4. 游戏目录缺失交互询问并写回

- `Find-SrplayerGameDir`：检查 `GAME_DIR`（支持相对/绝对，去外层引号）与
  默认位置 `archive\Symphonic Rain` 是否含 `Game.pak`。
- 需要导入原版 UI 且都不存在时，`Resolve-SrplayerGameDir` 提示一次可输入/
  拖入目录，校验 `Game.pak`，成功后用 `Get-SrplayerConfig` 全量值 +
  `Write-SrplayerEnvFile` 写回 `srplayer.env`（保留模板注释与其他 key，
  无文件时从模板生成；根内相对路径、外部绝对路径），再继续导入；
  失败重问，空输入取消并报错退出；`--no-prompt` 跳过询问直接失败。
- `srplayer_config` 的 `GAME_DIR` 项显示当前值/默认值及 `Game.pak` 检测，
  exe 项显示自动解析结果，`UI_PACK` 列出 `assets\ui` 下已有包。

## 5. 交互式配置脚本

- 启动先选 `[1] Quick`（9 项：`GAME_DIR`、`UI_PACK`、`LANGUAGE`、
  `AUTO_IMPORT_UI`、`RENDERER`、`SCALE_FILTER`、`INPUT_OFFSET_MS`、
  `OUTPUT_LATENCY_MS`、`START_PHASE_MS`）或 `[2] Full`（36 项全部）或退出；
  `--quick`/`--full` 可跳过选择，`--show` 打印有效配置与解析结果。
- 每项显示序号、分组、说明、当前值、默认值、枚举/数值范围提示；输入约定：
  回车保留、`d` 恢复默认、`c` 清空、`q` 放弃不写入；按类型校验
  （枚举、0/1、tri-state、数字与 min/max、WxH、引号配对）非法重问。
- 结束显示变更摘要并确认保存；无变更不写文件；写回按模板顺序与注释生成
  `srplayer.env`，保留手写额外 key。

## 6. 验证

- PowerShell 5.1 语法解析全部 `.ps1` 通过；
- `srplayer_config.ps1 --show`/`--quick`/`--full`（管道输入）：默认值、
  非法值重问、`d` 默认、`c` 清空、`q`/无变更不写、确认保存、模板注释与
  额外 key 保留均通过；
- `srplayer_start.ps1 --dry-run`：开发布局 `build-cmake\Release\srplayer.exe`、
  `--songs/--ui/--language/--renderer/--scale-filter/--window-size/--no-imgui`
  直接传，`INPUT_OFFSET_MS`/`START_PHASE_MS`/`JUDGE_*` 等均为
  `--reader-arg` 成对包装，`EXTRA_ARGS` 引号拆分正确；
- `srplayer_start.bat --list` 开发目录实跑列出全部歌曲，退出码 0；
- 发布布局（`out/release_layout_test`）交互询问游戏目录 → 保存 `GAME_DIR`
  → `srimport` 导入 `assets/ui/original` → 启动 `--list` 成功，二次运行不询问；
- `srplayer_build.bat` 实际增量构建通过（7 工具产物校验通过）；
  发布目录运行构建脚本给出开发目录提示；
- 未改 C++ 运行时/判定/视觉演奏器，原有测试与全册验证结果不受影响。
