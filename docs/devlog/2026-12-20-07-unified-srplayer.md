# D-2026-12-20-07 合并为单一 srplayer（菜单 + 读谱器）

- 状态：完成（单一进程/可执行文件；菜单 → 进程内 Reader → 返回 Song Select；回归套件通过）
- 关联：`CMakeLists.txt`、`src/app/srplayer_main.cpp`、`src/app/player_api.h`、
  `src/app/select_main.cpp`、`src/reader/main.cpp`、`tools/analysis/*`、
  `README.md`、`docs/GETTING_STARTED.md`、`specs/00`、`specs/09`
- 结论标记：`[实测]` 本地回归；`[静态]` 代码结构

## 1. 结构

原两个可执行文件：

```text
srselect  (src/app/select_main.cpp)   Title / Song Select，CreateProcess(srreader)
srreader  (src/reader/main.cpp)       Reader / 训练器 / headless fixture
```

合并为唯一游戏可执行文件 `srplayer`：

```text
srplayer (src/app/srplayer_main.cpp + src/app/select_main.cpp + src/reader/main.cpp)
```

- `src/app/player_api.h`：进程内接口
  - `SelectLaunchRequest { readerArgs, songId, difficulty }`
  - `SelectResumeState { startSong, difficulty, status }`
  - `runSelectApp(argc, argv, launchOut, resume)`
  - `runReaderApp(argc, argv)`
- `src/app/select_main.cpp`：
  - `main()` 改为 `sr::app::runSelectApp()`；
  - 选择 PLAY/Enter/双击/`--play <id>` 不再构造外部命令，而是填充
    `SelectLaunchRequest` 并返回；
  - 删除 `findReader` / `runCommand`（`CreateProcessA` / `std::system`）；
  - 支持 `SelectResumeState`：从 Reader 返回后恢复选曲、难度与
    `reader exited: N` 状态；
  - 新增测试钩子 `--auto-launch` / `--menu-auto-quit`（仅菜单模式）。
- `src/reader/main.cpp`：
  - `main()` 改为 `sr::app::runReaderApp()`；其余直接 Reader 行为不变；
  - 入口用法/错误前缀改为 `srplayer`。
- `src/app/srplayer_main.cpp`：
  - 统一入口；直接 Reader 参数（`--song/--fixture/--screenshot/...`）路由到
    `runReaderApp()`，供所有回归/分析工具与命令行直接回放；
  - 裸 `--play` 或含 `--song/--fixture/...` 判为直接 Reader；
    `--play <songId>` 判为菜单一次性启动；
  - 菜单模式循环调用 `runSelectApp`：返回 launch request 后进程内调用
    `runReaderApp(readerArgs)`；正常菜单启动会返回 Song Select 并恢复
    选曲/难度/状态，`--play <id>` 一次启动后退出；
  - `--reader-arg <arg>` 可重复，剥离后转发给进程内 Reader（用于菜单启动的
    无头回归测试）；
  - 单一游戏 CMake target `srplayer` 替代 `srreader`/`srselect`；post-build
    同时复制 `SDL2.dll` 与 `SDL2_image.dll`。
- 工具脚本统一把 `srreader.exe` 改为 `srplayer.exe`（直接 Reader 参数仍兼容）。
- `srreplay`、`srchart`、`srimport`、`srvalidate` 等仍为独立 CLI 工具。

## 2. 菜单/Reader 生命周期

```text
srplayer 启动
  ├─ 直接 Reader 参数？ → runReaderApp(args)
  └─ 菜单模式 → runSelectApp → SelectLaunchRequest
                    ↓ 进程内（无子进程）
              runReaderApp(readerArgs)
                    ↓ 退出/曲末/--quit-on-end
              resume(songId, difficulty, status)
                    ↓ 回到 Song Select 菜单
              runSelectApp(..., resume)
```

- 菜单与 Reader 各自创建/销毁 SDL/ImGui 上下文（顺序窗口生命周期），
  不共享冲突的 SDL/ImGui 全局状态；
- 菜单返回时重新读取 UI pack，因此 Reader 内切换 UI pack 后菜单也使用新包；
- 音频、纹理、判定状态、选曲索引均在返回流程中重新初始化/恢复。

## 3. 验证

新增 `tools/analysis/player_selftest.py`，并接入 `fixture_verify.py` 默认套件：

```text
player_selftest: ok
  - srplayer --list 列出 DEMO/SR01/SR03/SR09
  - --play DEMO --reader-arg --fixture ... 进程内 Reader headless 运行
    （含 launch 参数、difficulty/language 转发、headless fixture、A-B loop）
  - --select --start-song DEMO --auto-launch --menu-auto-quit
    → 菜单启动请求 → 进程内 fixture Reader → 返回 Song Select：
      menu: resumed song=DEMO difficulty=hard status=reader exited: 0
  - 缺少 --reader-arg 值报错
  - src/app/{srplayer_main,select_main}.cpp 不含 CreateProcess/ShellExecute/std::system
```

回归：

```text
14 个 __test.exe 全 OK
fixture_verify.py --pixel：smoke / reader_compare / render_compare /
  path_matrix / jitter_offline / trainer_selftest / player_selftest /
  pixel / fps144 全 OK
clock_chain_report.py fixture 30/60/144：offset_diffs=0 grade_mismatch=0
原版像素捕获：20 个用例 diff_pixels=0（max<=2，仅 x=1279）
```

## 4. 文件

```text
CMakeLists.txt
src/app/player_api.h
src/app/srplayer_main.cpp
src/app/select_main.cpp
src/reader/main.cpp
tools/analysis/{clock_chain_report,fixture_144_check,fixture_jitter_matrix,
  fixture_path_matrix,fixture_pixel_verify,fixture_reader_compare,
  fixture_render_compare,fixture_smoke,fixture_verify,flow_compare,
  trainer_selftest,player_selftest}.py
README.md
docs/GETTING_STARTED.md
docs/devlog/2026-12-20-07-unified-srplayer.md
docs/devlog/INDEX.md
docs/specs/{00,09}.md
docs/roadmap.md
```
