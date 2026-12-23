# D-2026-12-23-01 Option 行为接线：派生难度可用性、Free Play 音量与窗口模式

- 状态：完成（hard-only 包 Normal/Easy 派生并实际进入菜单/PLAY；Main/Key
  音量接通并统一配置优先级；Window/Full 真实切换；仅 ADV/无声源选项保持
  持久化无效果）
- 关联：`specs/03`、`specs/06`、`specs/08`、`specs/21`、
  `tasks/freeplay-flow.md`、`roadmap.md`
- 上游：`D-2026-12-20-16`（仅有 hard 包的临时强制回退与 BGM→歌曲增益由此条
  取代）

## 1. 难度：hard-only 包派生 Normal/Easy 视为可用

- `src/app/song_catalog.cpp`：`charts.hard` 存在时，`normal`/`easy` 缺省或
  `null` 仍标记为可用；独立 CSV 路径存在时同样可用。
- `src/app/select_main.cpp`：
  - 菜单 `ensurePlayableDifficulty()` 不再把仅有 hard 包的 Normal/Easy 强制
    回退为 Hard；默认配置难度 Normal 原样作为 `--difficulty normal` 传给 Reader；
  - `--play <song>` 一次性启动也读取配置难度 / `--menu-difficulty`，不再硬编码
    按 hard 优先回退（`player_selftest` 曾因此暴露）。
- `src/reader/main.cpp`：配置难度缺少 normal/easy CSV 且 hard 存在时视为可用；
  Reader 仍只加载 hard 谱面 `notes`，Normal/Easy 继续按原版 lane 折叠、输入过滤
  与 Easy 2..5 外 Auto 规则派生。显式 `--difficulty` 保持请求映射。
- 显式独立 `charts.normal/easy` CSV 目前仍不单独加载，菜单可用性判定保留原状。

## 2. 音量：Main Sound / KeyBoard 接入真实声源

- `option_state.cpp::syncOptionAudioVolumes`：
  - `Main Sound`（`main_volume/100`）→ Reader 歌曲流增益 `musicVolume`；
  - `KeyBoard`（`key_volume/100`）→ `Key.pak` 命中/按键样本增益 `sampleVolume`。
- `config.cpp::loadUserConfig`：带数值 `option.main_volume` / `option.key_volume`
  的配置以它们派生有效增益；旧配置缺失对应字段时保留 `audio.music_volume` /
  `audio.sample_volume`（不回退覆盖）。
- Reader `saveCurrentConfig` 写回 music/sample 增益时同步更新 option Main/Key；
  `srconfig_test` 更新 canonical / legacy / partial / corrupt / invalid 边界用例。
- `BGM/VOICE/SE/REAR` 当前 Free Play 没有菜单 BGM、ADV 语音、系统 SE、后置声道
  音源，仅保存；不再把 BGM 误接到歌曲流。

## 3. 窗口模式与其余选项

- `AppSession::setWindowMode(bool)`：
  - `Window` = 窗口态 1280×720；`Full` = `SDL_WINDOW_FULLSCREEN_DESKTOP`；
  - 交互会话初始化/ Option 修改即时应用并由 `--app-trace` 记录
    `window.mode fullscreen|windowed`；`--menu-shot`/Reader 截图模式不改窗口尺寸。
- `AutoAdv / 讯息速度 / 自动播放等待 / 画面效果 / 显示位置 / Window Alpha`
  属于 ADV 或当前无消费点，保持仅持久化；Window Alpha 仍只影响 Option 预览块。

## 4. 验证

- 15 个 C++ 测试全部通过（含新增派生可用性、Main/Key 优先级与增益同步断言）。
- `python tools/analysis/player_selftest.py`：新增 Option 页面点击 RankEasy →
  `input.difficulty=easy` → PLAY `--difficulty easy`；点击 Main Sound 左箭头 →
  `main_volume=95` / `audio.music_volume=0.95`；默认 Normal 进入 PLAY 断言通过。
- `python tools/analysis/fixture_verify.py --pixel`：overall OK（smoke 11、
  reader_compare 24、render 12、path_matrix 40、no_imgui 等全过；原版 Hard
  捕获脚本显式传 `--difficulty hard`，以区别默认 Normal 派生行为）。
- `python tools/analysis/menu_pixel_verify.py`：SDL/GL 菜单状态全部通过
  （fresh/saved Option swatch max=1，其余 ≤2）。
- `python tools/analysis/fixture_pixel_verify.py --original --jobs 4`：20 个
  原版捕获全过（默认 tolerance=1，仅允许 x=1279 单列 ≤2）。
- 窗口模式 trace 实测：配置 `window_mode=false` 的 `--select` 会话输出
  `window.mode fullscreen`，单窗口 create/destroy。

证据：`docs/evidence/logs/2026-12-23-option-functional-wiring.txt`。
