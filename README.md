# Symphonic Rain 音游复刻

目标：精确复刻 Symphonic Rain 的音游判定、音频、分数、气槽、难度和画面，并在其上实现训练器。

## 当前状态

- 资源格式、谱面格式、判定/分数/气槽/难度规则已完成静态还原。
- C++ 数据层已建立：
  - HyPack 读取、Cocotte 解码
  - `song.txt` 解析、曲目清单/manifest
  - `srchart` CLI
  - srkgo CLI（.kgo 容器解析、反汇编、符号注解与校验）
  - srdfm CLI（引擎窗体布局解析）
- 标准化歌曲包已建立：
  - `song.json` + `chart/*.csv` + `lyrics/*.csv` + `audio/` + `samples/` + `bg/`
  - `srimport` 原版资源导入
  - `srvalidate` 校验
  - `data/songs/demo/` 示例曲
  - `templates/song/` 创作模板
  - `schemas/` JSON Schema
- UI pack：
  - `assets/ui/default/` 项目自有基础 UI
  - `srimport --ui` 原版基础 UI 一次完整解包（textures + ui.json +
    layout.json，本地）
  - `srvalidate --ui` UI pack 校验
- `srplayer` 单一游戏可执行文件（Title/Song Select 菜单 + 训练器 Trainer）：
  - 菜单（原 `srselect`）：Title 8 项、Song Select、歌曲卡、难度 H/N/E、鼠标指针，
    `--songs/--ui/--language/--select/--start-song/--play/--list`；
  - 选择歌曲后在**同一进程内**启动 Trainer（训练器），结束后返回 Song Select（不再启动
    `srreader.exe` 子进程）；
  - 菜单与 Trainer 共用同一个 SDL 窗口连续切换（不再销毁重建窗口）；
    `--renderer sdl|gl` 同时作用于菜单与 Trainer（默认 SDL）；
  - 游戏本体（菜单输入/绘制、文字回退、Trainer 画面与流程）完全由 SDL/GL
    Canvas 支撑，不依赖 ImGui；ImGui 仅用于可选训练器/调试面板，`--no-imgui`
    可完全关闭且全部流程仍可运行；
  - 文字回退跨平台：Windows 用 GDI（保持原版旁路基线），非 Windows 用
    stb_truetype 栅格化系统/指定字体（Noto/WenQuanYi/DejaVu/PingFang 等候选，
    `SR_FONT` 或 `--font` 可覆盖），均通过 Canvas 绘制；
  - 直接 Trainer 模式等价于原 `srreader`：带 `--song` / `--fixture` / `--screenshot`
    等参数时直接进入训练器/无头 fixture；
  - SDL2 + SDL_Renderer / OpenGL 3.3 + Dear ImGui + miniaudio
  - 1280×720 逻辑画布、UI pack、音符、谱号、分数/气槽
  - 音频时钟驱动谱面时间；30Hz 谱号反馈 tick
  - Hard/Normal/Easy 输入、Auto Note、Perfect/Great/Good/Miss、分数/气槽/连击初版
  - Trainer 面板可直接切换难度并保存到用户配置，顶部显示当前难度理论最高分
    （`Theoretical max`，按当前曲目谱面计算）
  - A-B 循环、0.25x~2.0x 播放速度（保持音高，依赖 Signalsmith Stretch）
  - Trainer 面板可运行时切换 default/original UI pack
  - 判定计数、均值偏移与偏移直方图
  - A-B 循环上一轮成绩/判定统计与最近 3 轮历史
  - 循环历史可导出到 `out/loop_history.csv`
  - 逐次命中偏移明细可导出到 `out/offsets.csv`（tick/lane/grade/offset/sample/auto）
  - legacy/original 时钟下真实 SDL 按键在 `deltaTicks==0` 的渲染帧保留到下一次
    判定 tick（fixture 回放语义不变），由 `tools/vision` 视觉演奏复测发现并覆盖
  - A-B 循环明细可导出到 `out/loop_offsets.csv`（按 loop 分组）
  - 气槽曲线与 `out/gauge.csv` 导出
  - 键位/左右手提示（`--hand-hints`）
  - `FIXED60` 固定 60Hz 渲染/输入轮询
  - OpenGL 3.3 后端（`--renderer gl`，菜单与 Trainer 均支持；SDLRenderer 仍为默认）；
    放大呈现支持 `--scale-filter bilinear|sharp|fsr1|bicubic`（GL，默认 bilinear；
    sharp 在整数倍时保持像素锐利、分数倍时等同整帧双线性）
  - 视觉演奏/闭环基线工具在 `tools/vision/`（独立构建，LibTorch/模型/Interception
    外部提供，不入 `srplayer` 或默认测试）：`srvision_player.exe` +
    `tools/analysis/srvision_verify.py` + `tools/analysis/srvision_matrix.py` +
    `tools/analysis/srvision_timing_sim.py` + `tools/vision/baselines/`（含全部
    11 个可玩槽位的矩阵汇总）；多时钟时序模型见 `docs/specs/22-timing-model.md`
  - 开场幕布/标题（`--intro`，默认 2.7s pre-roll；RE 确认 60+21 tick）
  - 判定命中触发标准包 `samples/` 样本混音
  - 曲末 CLEAR/FAILED 与 R 重试初版
- 文档见 `docs/`。

## 构建

### CMake（推荐）

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Windows 一键构建（仅开发目录；输出到 `build-cmake\Release`，路径可在
`srplayer.env` 中通过 `BUILD_DIR` / `BUILD_CONFIG` 等修改）：

```powershell
.\srplayer_build.bat                 # 构建 srplayer / srimport / srvalidate / srreplay / srchart / srdfm / srkgo
.\srplayer_build.bat --tests         # 同时构建 16 个 C++ 测试程序
.\srplayer_build.bat --all           # 构建全部 CMake 默认目标
.\srplayer_build.bat --fetch-deps    # local\deps 缺失时先运行 tools\fetch_deps.ps1
```

发布打包（仅开发目录；输出目录 `RELEASE_DIR` 默认 `release/mainline/`，已 gitignore，
每次发布前只清空重建该子目录）：

```powershell
.\srplayer_release.bat               # 构建默认 7 个工具并打包到 release\mainline\
.\srplayer_release.bat --no-build    # 用现有构建产物重新打包
```

`release\mainline\` 内容：平坦放在该目录的 7 个正式工具 exe（`srplayer.exe`、`srimport.exe`、
`srvalidate.exe`、`srreplay.exe`、`srchart.exe`、`srdfm.exe`、`srkgo.exe`）+
`SDL2.dll`/`SDL2_image.dll` + `assets/ui/default/` 整个 default 主题 +
`data/songs/demo/`（自带试玩曲）+ `srplayer_start/config/import_songs` 脚本、
`srplayer_common.ps1`、`srplayer.env.example`。
不复制本地 `srplayer.env`、`assets/ui/original`、其他本地导入歌曲、测试 exe、`.lib/.pdb`。
发布目录默认含 `data/songs/demo`，开箱即可选曲；需要原版曲目时使用下方导入脚本。
发布目录首次启动默认 `UI_PACK=original`：缺少 original 时会提示 `GAME_DIR` 并自动导入；
想直接使用自带 default 主题，运行发布目录里的 `srplayer_config.bat` 选择 `default`。
打包脚本会拒绝清空仓库根、盘符根或包含工程/构建文件的目录。

### 导入原版曲目

开发目录和发布目录都可以用 `srplayer_import_songs` 从 `GAME_DIR` 导入标准化歌曲包到
`SONGS_DIR`（默认 `data\songs`；目标目录不存在时自动创建）：

```powershell
.\srplayer_import_songs.bat                          # 无参数：交互式菜单
.\srplayer_import_songs.bat --list                   # 列出原版可导入曲目及是否已导入
.\srplayer_import_songs.bat --all                    # 导入全部可导入曲目（已导入的跳过）
.\srplayer_import_songs.bat --songs SR01,SR02        # 只导入指定曲目
.\srplayer_import_songs.bat --songs SR01 --force     # 删除旧目标目录后重新导入
```

无参数运行会先解析 `GAME_DIR`（找不到 `Game.pak` 时立即询问一次并写回
`srplayer.env`），显示带编号的曲目/导入状态列表，然后循环菜单：
`[1]` 导入全部未导入曲目、`[2]` 按编号或 ID 选择导入、`[3]` 强制重导（支持
编号/ID/`all`）、`[4]` 修改 `GAME_DIR`、`[5]` 修改 `SONGS_DIR`、`[0]` 退出；
每次操作后自动刷新状态。带参数时保持非交互行为。

- 从 `srplayer.env` 读取 `GAME_DIR`、`SONGS_DIR`、`SRIMPORT_EXE`（布局自动解析）；
  `GAME_DIR` 找不到 `Game.pak` 时交互询问一次并写回 `srplayer.env`；
- 需要完整 `song.json` 的包默认跳过，不完整的目录会先清理再重导；`--language` 默认 `zh`；
- 导入结束用 `srplayer.exe --list --songs <SONGS_DIR>` 验证可玩曲目；
- 导入歌曲属于本地版权内容，不提交 git；`srplayer_release` 每次打包会清空 `release\mainline\`，不会影响 `release\win31` 等其他
  子目录；若希望歌曲库不随重打包消失，把 `SONGS_DIR` 指向 release 外部固定目录（如仓库
  `data\songs` 或其它绝对路径）；
- `srplayer_start` 在歌曲目录为空时也会打印导入/配置提示，不再只有英文
  `no playable songs`。

### 训练器依赖

`srplayer` 需要 SDL2、SDL2_image、Dear ImGui 和 miniaudio（含 stb_vorbis）。仓库不提交这些依赖，先下载到
`local/deps/`（已被 `.gitignore` 忽略）：

```powershell
# 网络较慢时可加 -Proxy http://127.0.0.1:10809
powershell -ExecutionPolicy Bypass -File tools\fetch_deps.ps1

cmake -S . -B build -DSR_DEPS_DIR="$PWD\local\deps"
cmake --build build --config Release --target srplayer
```

运行：

```powershell
.\build\Release\srplayer.exe --song data\songs\demo --ui assets\ui\default
```

也可以使用仓库根的 unified 启动脚本（`.bat` 只是调用同名 `.ps1` 的入口，
可追加任意 `srplayer` 参数，会原样转发）。配置集中在 `srplayer.env`
（本地文件，已 ignore；默认值与注释见 `srplayer.env.example`）：

```powershell
.\srplayer_config.bat                # 交互式更新 srplayer.env：先选 Quick / Full，逐项显示当前值与默认值
.\srplayer_config.bat --show         # 只查看当前有效配置与解析结果
.\srplayer_start.bat                 # 按 srplayer.env 启动（默认 UI_PACK=original）
.\srplayer_start.bat --list          # 追加参数原样传给 srplayer
.\srplayer_start.bat --dry-run       # 只打印解析后的命令行，不启动
```

`srplayer.env` 主要配置项：

- 路径：`SRPLAYER_EXE`、`SRIMPORT_EXE`、`GAME_DIR`、`SONGS_DIR`、`UI_PACK`、`RELEASE_DIR`；
- 构建（开发目录）：`BUILD_DIR`、`BUILD_CONFIG`、`DEPS_DIR`、`CMAKE_EXE`；
- 启动：`LANGUAGE`、`AUTO_IMPORT_UI`、`RENDERER`、`SCALE_FILTER`、`WINDOW_SIZE`、`NO_IMGUI`；
- 延时/同步与训练器参数：`INPUT_OFFSET_MS`、`OUTPUT_LATENCY_MS`、`START_PHASE_MS`、
  `LOCK_START_PHASE`、`TIMING`、`CLOCK`、`HEARTBEAT`、`FPS_MODE`、`VISUAL`、`JUDGE_*`、
  音量、`SPEED`、`HAND_HINTS`、`NO_AUDIO` 等；
  训练器级参数由脚本自动包装为 `--trainer-arg <flag>` 传给 `srplayer`（`--reader-arg` 保留为兼容别名）；
- 值为空表示不传该参数，沿用游戏内保存的设置或内置默认。

布局自动适配：

- 开发布局：脚本在仓库根，exe 默认解析到 `build-cmake\Release\`；
- 发布布局：exe 平坦放在脚本同目录，`assets/ui/default` 等同目录资源按相对路径读取；
- `LAYOUT=auto`（默认）先探测开发构建目录，再探测脚本根；可用 `LAYOUT=dev|release` 或显式
  `SRPLAYER_EXE` / `SRIMPORT_EXE` 覆盖。

`UI_PACK=original` 且本地缺少 `assets\ui\original\ui.json` 时，会调用 `srimport --ui`
从 `GAME_DIR` 自动导入一次（`AUTO_IMPORT_UI=1`）。`srplayer.env` 的 `GAME_DIR` 会被
PowerShell 启动脚本和 Python 测试/分析工具共同读取；未设置或无效时自动探测上级目录
`..\Symphonic Rain`（并兼容旧位置 `archive\Symphonic Rain`），仍找不到 `Game.pak` 时，
启动过程会交互式询问一次游戏本体目录，保存到 `srplayer.env` 的 `GAME_DIR` 后继续导入，
下次不再询问；`original` 资源仍只保存在本地、不入库。
发布目录可随包携带 `srplayer.env.example` 与上述脚本，首次运行后本地生成 `srplayer.env`。

默认使用音频时钟；按空格播放/暂停，时间滑块会 seek 音频。
音游键位使用 US 物理位置：

```text
A S D F G H J K L ;
Q W E R T Y U I O P
Z X C V B N M , . /
```

没有音频设备或只想离线预览时：

```powershell
.\build\Release\srplayer.exe --song data\songs\demo --ui assets\ui\default --no-audio
```

生成单帧截图（用于对照布局）：

```powershell
.\build\Release\srplayer.exe --song data\songs\demo --ui assets\ui\default `
  --time 1.0 --clef 5 --screenshot out\reader_level5.bmp
```

导入原版曲目后，可以显示背景和歌词：

```powershell
.\build\Release\srplayer.exe --song <SONG_DIR> --ui <UI_DIR> `
  --language zh --background <SONG_DIR>\bg\bg00.png
```

常用参数：

```text
--difficulty <mode> hard / normal / easy
--language <code>   歌词/标题语言
--background <png>  覆盖静态背景
--font <file>       CJK 字体
--lyric-size <px>   歌词字号
--lyric-y <px>      歌词相对 word_panel 的顶部偏移
--mouth-unit-ms <ms> 一个 S266 口型单位（默认 233.333）
--mouth-start-offset-ms <ms> 口型起始延迟（默认 30）
--input-offset-ms <ms> 输入延迟补偿（默认 0；会覆盖用户配置）
--speed <x>         播放速度 0.25..2.0（变速会变调）
--score <value>     初始分数
--gauge <0..59>     初始气槽
--play              启动后自动播放音频
--clock <original|precise> 判定时钟（默认 original：10ms 量化 + 扫描输入）
--timing <legacy|precise>  时间线 profile（默认 legacy）
--heartbeat <legacy5|legacy10|smooth30|render30>
--timer <sim|os>     心跳定时器来源（默认 sim）
--fps-mode <full|30> 帧率模式（默认 full）
--visual <refresh|smooth30> 视觉刷新（默认 legacy=smooth30，precise=refresh）
--reorder-ms <ms>    precise 输入重排窗口（默认 20）
--output-latency-ms <ms> precise 输出延迟补偿（默认 0）
--flow-trace <csv>   输出 Free Play 每帧 trace（对比原版用）
--judge-trace <csv>  输出判定记录 CSV
--fixture <frames.csv>  headless fixture 回放（不建窗口/音频/渲染）
--fixture-inputs <csv>  fixture DInput 事件
--fixture-trace <csv>   同时写出 fixture frame/hit 轨迹
--render-trace <csv>    headless 渲染状态轨迹
--draw-trace <csv>      headless drawReader draw cue 轨迹
--fixture-fps <hz>      fixture 合成时钟（默认 60）
--auto-free <0|1|2>       0=off，1=Auto，2=Demo（任意键中止）
--anime <on|off>     BGA/角色动画开关（默认 on）
--word <off|normal|hq> 歌词字号模式（默认 normal）
--quit-on-end        结果完成后退出
--no-audio          禁用音频，使用帧累加时间
--calibrate         打开 120 BPM 标定模式
--hand-hints        显示未来键位/左右手提示
--fixed60           固定 60Hz 渲染/输入轮询
```

依赖缺失时，CMake 仍会构建数据层/CLI，只跳过 `srplayer`。

### 直接使用 MinGW g++（仅 srchart）

```powershell
New-Item -ItemType Directory -Force build | Out-Null
g++ -std=c++20 -O2 -Isrc `
  src/core/cocotte.cpp src/core/hypack.cpp src/core/chart.cpp src/core/songmeta.cpp src/core/json.cpp `
  src/cli/main.cpp -o build/srchart.exe
```

完整工具链（`srchart`、`srimport`、`srvalidate`）请使用 CMake。

## CLI

```powershell
$GameDir = "<GAME_DIR>"

# 列出可解包曲目
.\build\srimport.exe --list-songs --game "$GameDir"

# 导入原版曲目（单曲完整解包，可选，需要合法副本）
.\build\srimport.exe --game "$GameDir" --song SR01 --out data\songs\SR01
# 也可直接指定带 Song.pak 的额外/自定义曲目目录
.\build\srimport.exe --song "<EXTRA_SONG_DIR>" --out data\songs\EXTRA

# 导入原版基础 UI（一次完整解包 textures + ui.json + layout.json，本地保存）
.\build\srimport.exe --ui --game "$GameDir" --out assets\ui\original

# 校验标准化歌曲包 / UI pack
.\build\srvalidate.exe data\songs\demo
.\build\srvalidate.exe --ui assets\ui\default

# 无窗口判定回放
.\build\srreplay.exe --song data\songs\demo --difficulty hard --input replay.csv

# Trainer headless fixture 回放 / 统一回归
.\build\srplayer.exe --song data\songs\demo --fixture out\fixture\frames.csv --fixture-inputs out\fixture\inputs.csv
python tools\analysis\fixture_verify.py
# 有原版环境时追加原版矩阵（需要本地游戏资产/日志）
python tools\analysis\fixture_verify.py --with-original

# 列出 pak 内容
.\build\srchart.exe list "$GameDir\Song\SR01\Song.pak"

# 导出 song.txt
.\build\srchart.exe cat "$GameDir\Song\SR01\Song.pak" song.txt out\song.txt

# 解析谱面
.\build\srchart.exe chart "$GameDir\Song\SR01\Song.pak" --difficulty hard

# 导出 CSV
.\build\srchart.exe chart "$GameDir\Song\SR01\Song.pak" --difficulty hard --csv out\SR01.csv

# 扫描曲目
.\build\srchart.exe manifest "$GameDir\Song"

# 查看 .kgo 脚本结构
.\build\srkgo.exe info "$GameDir\Script_Cn.pak" scr0001.kgo
.\build\srkgo.exe sym "$GameDir\Script_Cn.pak" scr0003.kgo
.\build\srkgo.exe strings "$GameDir\Script_Cn.pak" scr0002.kgo --limit 20

# 反汇编 / 指令统计 / 结构化导出
.\build\srkgo.exe disasm "$GameDir\Script_Cn.pak" scr0001.kgo --limit 40
.\build\srkgo.exe opcodes "$GameDir\Script_Cn.pak"
.\build\srkgo.exe dump-json "$GameDir\Script_Cn.pak" scr0001.kgo -o out\scr0001.json

# 场景流程图
.\build\srkgo.exe graph "$GameDir\Script_Cn.pak" --from a01
.\build\srkgo.exe graph "$GameDir\Script_Cn.pak" --dot -o out\scenes.dot

# 校验全部脚本与 Scene.tbl
.\build\srkgo.exe verify "$GameDir\Script_Cn.pak"

# 界面布局：列出窗体 / 导出中立布局
.\build\srdfm.exe list "$GameDir\SR.exe"
.\build\srdfm.exe export "$GameDir\SR.exe" MusicUnit --id music -o out\music.layout.json
```

## 文档

- `docs/README.md`
- `docs/GETTING_STARTED.md`
- `docs/roadmap.md`
- `docs/specs/`
- `docs/devlog/`
- `docs/reference/`

## 说明

复刻程序不随包分发游戏原始资源；运行时从用户自己的游戏目录加载。

## 许可证

本项目自有的源代码、文档、脚本与自制资源（`assets/ui/default/`、
`data/songs/demo/` 等）采用 [MIT License](LICENSE) 授权。

原版《Symphonic Rain》的游戏资源（图形、音乐、音效、字体、脚本等）版权归
原权利人所有，不随本仓库分发，也不在 MIT 许可证覆盖范围内；`assets/ui/original/`
与从游戏目录导入的歌曲均被 `.gitignore` 排除，仅保留在用户本地。

仓库未内置的外部依赖（SDL2、SDL2_image、Dear ImGui、miniaudio、Signalsmith
Stretch、LibTorch、Interception 等）遵循各自的许可证。
