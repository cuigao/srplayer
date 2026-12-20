# D-2026-12-20-09 原版 Option / ConfigMenu 与配置持久化接入

- 状态：完成（原版 UI 重建 + 配置持久化 + Reader 启动参数接入；15 个 C++ 测试 / 全量 fixture 回归通过）
- 关联阶段：Phase 3/4
- 关联规格：`specs/05`、`specs/09`、`specs/21`、`tasks/freeplay-flow.md`、`roadmap.md`
- 关联记录：`D-2026-12-14-09`（全局值与字段映射）、`D-2026-12-20-04`（MusicTimingMode）
- 结论标记：`[静态]` DFM/反汇编；`[实测]` 原版 ConfigMenu 截屏对照

## 1. 原版界面与默认值（实测）

原版 Title → Option（双击进入）→ ConfigMenu 截屏 `out/config_orig2.png`
（1280×720 客户区，去除窗口边框/鼠标指针后与克隆对照）：

- 背景 `CfgBack.png`（1280×720 PNG，含标题/标签/滑轨）；
- 共享 atlas `CfgParts.png`（576×340）：
  - 按钮 96×40 单元，8 行 × 6 列：
    - 行 0..3 列 0..5：`Full / Window / Normal / Simple / ON / OFF`，
      行状态 = 蓝 normal / 蓝 hover / 橙 selected / 灰 disabled；
    - 行 4..7 列 0..4：`Easy / Hard / Hi-Quality / 标准设置 / 返回`，
      状态行同上（4..7）。
  - 数字 0..9：`x=480..492, y=160+18*d`（13×15），不透明色 `(87,66,17)`；
  - 滑块 knob：`x=497..512, y=160+24*k`（16×24，4 种配色）；
  - 滑块左右箭头：`x=517..530 / 533..546, y=160+16*k`（14×15，4 色）；
- 原版默认值（截屏读数）：
  - `BGM 70 / VOICE 100 / SE 100 / REAR 90 / Main Sound 100 / KeyBoard 100`
  - 显示 `Window`（橙）、讯息速度 knob x=441、系统透明度 65（预览块
    `(362,443)-(500,472)`）、自动播放 1500、效果 `Normal`、显示位置 `OFF`
  - 自动演奏冒险 `ON`、自动演奏 FreePlay `OFF`、难度 `Hard`、
    歌词同步 `Hi-Quality`、动画 `ON`
- 按钮位置、滑块坐标/knob 位置见 `docs/evidence/logs/2026-12-20-option-config.txt`。
  原版配置键名（`out/SR.disasm.txt` / `.rdata`）：
  `MusicRankMode`（NORMAL/HARD/EASY→0/1/2）、`MusicAutoMode`（NOAUTO/AUTO）、
  `MusicWordMode`（NORMAL/HIGHQUALITY/NOTHING→1/2/0）、`MusicAnime`（ON/OFF）、
  `VolumeMainPlay` / `VolumeKeyboard`（0..100）、`MusicTimingMode`（WAVE/TIMER）。

## 2. 实现

### 2.1 数据模型与持久化

`src/app/config.h/.cpp` 扩展 `UserConfig`（保留旧的 `musicVolume`、`sampleVolume`、
`inputOffsetMs`、`difficulty`、`uiPack`）：

```text
option:
  bgmVolume=70, voiceVolume=100, seVolume=100, rearVolume=90
  mainVolume=100, keyVolume=100, windowMode=true
  textSpeed=65, windowTransparency=65, autoPlayWait=1500
  effectMode=0 (Normal) / 1 (Simple), showPlaceName=false
  autoAdv=true, autoFree=false, wordMode=2 (Hi-Quality), anime=true
```

- `config.json` 新增 `"option"` 对象；旧配置没有该对象时保持旧字段并补默认值；
- 新增路径重载 `loadUserConfig(path)` / `saveUserConfig(config, path)` 供测试；
- Reader 的 `saveCurrentConfig` 改为先 `loadUserConfig()` 再改自己拥有的字段，
  避免保存设置时丢失 Option 配置块。

### 2.2 Option 界面逻辑（纯逻辑可测试）

新增 `src/app/option_state.h/.cpp`：

- 完整按钮布局表（21 个按钮）与 9 条滑块表；
- `optionButtonPressed` 处理 `RankEasy/Normal/Hard`、`WordNormal/HiQuality/OFF`、
  `AnimeON/OFF`、`AutoAdvON/OFF`、`AutoFreeON/OFF`、`DisplayFull/Window`、
  `EffectNormal/Simple`、`PlaceON/OFF` 以及三组 `标准设置` 重置：
  - System 重置：BGM 70 / VOICE 100 / SE 100 / REAR 90 / Window；
  - Music Action 重置：Main 100 / Key 100 / AutoAdv ON / AutoFree OFF /
    Hard / Word Hi-Quality / Anime ON；
  - Adventure 重置：speed 65 / transparency 65 / AutoPlay 1500 / Normal / Place OFF；
- 9 条滑块（BGM/VOICE/SE/REAR/Main/Key/Speed/Transparency/AutoPlay）支持
  点击左右箭头 ±step、点击/拖动滑轨设值，clamp 到各自范围；
- `syncOptionAudioVolumes` 把 BGM/Key 同步到 Reader 使用的
  `musicVolume = bgm/100`、`sampleVolume = key/100`；
- `menuDifficultyIndex/fromIndex` 映射菜单难度索引（0=Hard、1=Normal、2=Easy）。

### 2.3 UI pack 与 srplayer 接入

- `src/ui/ui_pack.{h,cpp}`：`screens.option { background, parts }` 可选段与
  sprite 校验；
- `src/app/select_main.cpp`：
  - Title 选中项 6 `Option` → Option 模式（Esc 或 Back 返回 Title）；
  - 原版 `cfg_back.png` 全屏背景 + `cfg_parts.png` 单元绘制按钮/数字/knob/箭头，
    并绘制透明度预览块；鼠标命中沿用同一份布局表；
  - 配置变更即时 `saveUserConfig`；菜单初始难度读取配置难度；
  - `makeReaderArgs` 追加 `--word <off|normal|hq>`、`--anime <on|off>`、
    `--auto-free <0|1>`，把 Option 配置接入进程内 Reader；Reader 命令行参数
    （含 `--reader-arg`）仍在 menu 参数之后解析，可覆盖配置（回归兼容）；
  - 测试钩子 `--option-shot <bmp>` 渲染一帧 Option 并保存 BMP；
- `src/import/ui_import.cpp`：原版 UI 导入增加 `CfgBack.png` → `cfg_back`、
  `CfgParts.png` → `cfg_parts` 与 `screens.option`；
- `tools/generate_default_ui.py`：生成项目自有的 `cfg_back.png`（同布局标签/
  滑轨/纸面）和 `cfg_parts.png`（同 atlas 布局按钮/数字/knob/箭头），
  `assets/ui/default` 同步更新；本地 `assets/ui/original` 追加两贴图与选项段。

## 3. 像素与回归验证

原版对照（本地 `out/config_orig2.png` vs `out/option_clone_orig.bmp`）：

```text
srplayer --songs data/songs --ui assets/ui/original --option-shot out/option_clone_orig.bmp
排除窗口边框与鼠标指针后:
  最大差异 = 10（仅透明度预览块区域；纸面纹理半透明混合舍入）
  预览块外最大差异 = 2
  按钮/标签/数字/箭头/knob 全部吻合（<=2）
```

`--option-shot` 使用 default UI 也能输出 1280×720 图像（`player_selftest.py` 检查）。

测试：

```text
srconfig_test.exe（tests/config_option_test.cpp）
  - 默认值（含 9 个滑块默认 knob 坐标）
  - 全部按钮切换/三组标准设置重置
  - 滑块 ±step / clamp / 音量同步
  - option 配置块 roundtrip；旧 config.json 兼容
15 个 build-cmake/Release/*_test.exe 全 OK
python tools/analysis/player_selftest.py
  player_selftest: ok（新增 option-shot BMP 与持久化配置→Reader 参数检查）
python tools/analysis/fixture_verify.py --pixel
  overall: OK
```

证据：`docs/evidence/logs/2026-12-20-option-config.txt`。
