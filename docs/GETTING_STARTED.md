# Getting Started

## 只使用标准化歌曲包

复刻程序运行时只依赖标准化歌曲包：

```text
<SONG_DIR>/
  song.json
  chart/*.csv
  audio/
  samples/
  bg/
```

仓库自带 `data/songs/demo/`，不需要原版游戏即可运行。

## 可选：导入原版曲目

如果你合法拥有原版游戏，可以用 `srimport` 把原版资源转换成本项目的标准化格式：

```powershell
srimport --list-songs --game <GAME_DIR>
srimport --game <GAME_DIR> --song SR01 --out <OUT_DIR>/SR01
srimport --song <EXTRA_SONG_DIR> --out <OUT_DIR>/EXTRA
```

建议：

- `<GAME_DIR>`、`<OUT_DIR>` 由使用者自行提供，不写进仓库；
- 导入结果通常包含版权音频/图片，**不要提交到仓库**；
- 把导入目录放在仓库外，或加入本地的 `.gitignore`；
- 没有原版游戏也可以使用 demo 和 `templates/song/` 创作新曲。

## 可选：导入原版 UI

```powershell
srimport --ui --game <GAME_DIR> --out <UI_DIR>
srvalidate --ui <UI_DIR>
```

- `original` UI pack 只保存在本地，不提交；
- 运行时默认使用 `assets/ui/default/`；
- 导入原版 UI 后，可把 `ui_pack` 指向本地 pack；
- UI pack 是全局的，不需要为每首歌复制一份；
- 默认 UI 由 `python tools/generate_default_ui.py` 生成。

### 菜单模式与直接 Trainer 模式

```powershell
# 单一可执行文件：默认进入 Title -> Free Play -> Song Select -> Trainer
.\build\Release\srplayer.exe --songs data\songs --ui assets\ui\default

# 直接进入训练器 Trainer（等价于原 srreader 用法）
.\build\Release\srplayer.exe --song data\songs\demo --ui assets\ui\default

# 一次性启动某首曲目并退出
.\build\Release\srplayer.exe --play DEMO --songs data\songs --ui assets\ui\default

# 无 ImGui 纯游戏流程（训练参数全部走命令行）
.\build\Release\srplayer.exe --no-imgui --song data\songs\demo --play --no-audio --loop-a 0 --loop-b 0.1 --max-loops 1

# 列出可玩曲目
.\build\Release\srplayer.exe --list --songs data\songs
```

- 菜单单击（Title/Song Select 按钮/PLAY/Enter）后在进程内运行 Trainer（训练器）；Title/Song Select/Option 共用同一个窗口；Trainer 结束/`--quit-on-end`
  后返回 Song Select，保留选曲与难度并显示 `trainer exited: N`；
- `--trainer-arg <arg>` 可重复，用于把额外参数转发给进程内 Trainer（例如 headless
  fixture 回归）；旧名 `--reader-arg` 保留为兼容别名；
- 原 `srselect` / `srreader` 两个可执行文件已合并为 `srplayer`，不再使用
  `CreateProcess`/`std::system` 子进程。

## 运行训练器

`srplayer` 是 SDL2 + SDL_Renderer + Dear ImGui + miniaudio 的训练器（Trainer），用于检查
UI 布局、音符滚动、谱号动画和音频时钟。依赖不提交到仓库，先运行：

```powershell
powershell -ExecutionPolicy Bypass -File tools\fetch_deps.ps1
cmake -S . -B build -DSR_DEPS_DIR="$PWD\local\deps"
cmake --build build --config Release --target srplayer
```

运行：

```powershell
.\build\Release\srplayer.exe --song data\songs\demo --ui assets\ui\default
```

默认使用音频播放位置作为谱面时钟；按空格播放/暂停，拖动时间会 seek 音频。
Hard 音游键位使用 US 物理位置：

```text
A S D F G H J K L ;
Q W E R T Y U I O P
Z X C V B N M , . /
```

`key-down` 触发判定；Perfect/Great/Good/Miss 会更新分数、气槽和谱号。
曲末会显示 `CLEAR`（气槽 ≥ 40）或 `FAILED`，按 `R` 重试。
Trainer 面板的 Difficulty 下拉框可在运行时切换并保存；切换会重置分数/气槽并从当前
音频位置继续。UI pack 下拉框可在 default/original 等已存在的 pack 间运行时切换。
A-B loop 可用当前时间设置循环起止，到 B 后回到 A 并重置该段判定。
没有音频设备时可用 `--no-audio` 退回帧累加时间。

可用参数：

```text
--time <seconds>    初始时间
--clef <0..6>       初始谱号等级
--difficulty <mode> hard / normal / easy
--language <code>   歌词/标题语言
--background <png>  覆盖静态背景
--font <file>       CJK 字体
--lyric-size <px>   歌词字号（默认 30）
--lyric-y <px>      歌词相对 word_panel 的顶部偏移（默认 15）
--mouth-unit-ms <ms> 一个 S266 口型单位（默认 233.333）
--mouth-start-offset-ms <ms> 口型起始延迟（默认 30）
--input-offset-ms <ms> 输入延迟补偿（默认 0）
--speed <x>        播放速度 0.25..2.0（变速会变调）
--score <value>     初始分数
--gauge <0..59>     初始气槽
--play              启动后自动播放音频
--clock <original|precise> 判定时钟（默认 original）
--timing <legacy|precise>  时间线 profile（默认 legacy）
--heartbeat <legacy5|legacy10|smooth30|render30>
--timer <sim|os>     心跳定时器来源（默认 sim）
--fps-mode <full|30> 帧率模式（默认 full）
--visual <refresh|smooth30> 视觉刷新
--reorder-ms <ms>    precise 输入重排窗口（默认 20）
--output-latency-ms <ms> precise 输出延迟补偿（默认 0）
--flow-trace <csv>   输出 Free Play 每帧 trace
--auto-free <0|1|2>       0=off，1=Auto，2=Demo
--anime <on|off>     BGA/角色动画开关（默认 on）
--word <off|normal|hq> 歌词字号模式（默认 normal）
--quit-on-end        结果完成后退出
--no-audio          禁用音频，使用帧累加时间
--calibrate         打开 120 BPM 标定模式
--hand-hints        显示未来键位/左右手提示
--fixed60           固定 60Hz 渲染/输入轮询
--loop-a <sec>      A-B 循环起点（训练器）
--loop-b <sec>      A-B 循环终点（训练器）
--max-loops <n>     完成 n 次循环后退出（非交互自检）
--screenshot <bmp>  渲染一帧并退出（不初始化音频）
```

原版 `Anime_xx.txt` 的 `BGANIM` / `ECHAR00` 已导入：训练器会切换 BGANIM 组并播放口型帧；
当前 BGANIM 只取活动组首帧，组内帧循环和转场仍待确认。

### 输入延迟标定

```powershell
.\build\Release\srplayer.exe --calibrate
```

会播放 120 BPM 节拍。跟着节拍按 Space 或任意游戏键，程序统计每次按键相对节拍的
median，并显示 suggested offset。`Use offset` 会保存到用户配置目录，
下次启动自动读取；命令行 `--input-offset-ms` 优先于配置文件。

用户配置位置：

```text
Windows: %APPDATA%\srplayer\config.json
Linux:   $XDG_CONFIG_HOME/srplayer/config.json
macOS:   ~/Library/Application Support/srplayer/config.json
```

Trainer 面板可调 Music/Sample volume，并用 `Save settings` 保存。

当前后端是 SDL_Renderer，作为可替换的临时 2D 后端；正式版本仍计划使用 OpenGL。

## 创作新曲

1. 复制 `templates/song/` 到 `data/songs/<你的曲目>/`。
2. 放入 `audio/song.ogg`（或 wav）和 `samples/`。
3. 编辑 `song.json` 与 `chart/hard.csv`。
4. 运行：

```powershell
srvalidate <SONG_DIR>
srplay --song <SONG_DIR>
```

## 时间格式

- 规范时间是整数 `tick`，88,200 ticks/秒。
- `time` 字段是秒，方便人阅读；校验时会检查它与 `tick` 一致。
- 同一 `tick` 多行表示和弦。

## 资产与版权

- 仓库只提交代码、文档、schema、模板和自带的 demo。
- 原版游戏、导入的音频/图片、UI pack 都不要提交。
- 新曲若使用第三方素材，请确认授权。
