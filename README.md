# Symphonic Rain 音游复刻

目标：精确复刻 Symphonic Rain 的音游判定、音频、分数、气槽、难度和画面，并在其上实现训练器。

## 当前状态

- 资源格式、谱面格式、判定/分数/气槽/难度规则已完成静态还原。
- C++ 数据层已建立：
  - HyPack 读取、Cocotte 解码
  - `song.txt` 解析、曲目清单/manifest
  - `srchart` CLI
- 标准化歌曲包已建立：
  - `song.json` + `chart/*.csv` + `lyrics/*.csv` + `audio/` + `samples/` + `bg/`
  - `srimport` 原版资源导入
  - `srvalidate` 校验
  - `data/songs/demo/` 示例曲
  - `templates/song/` 创作模板
  - `schemas/` JSON Schema
- UI pack：
  - `assets/ui/default/` 项目自有基础 UI
  - `srimport --ui` 原版 UI 导入（本地）
  - `srvalidate --ui` UI pack 校验
- 文档见 `docs/`。

## 构建

### CMake（推荐）

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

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

# 导入原版曲目（可选，需要合法副本）
.\build\srimport.exe --game "$GameDir" --song SR01 --out data\songs\SR01

# 导入原版 UI（可选，本地保存）
.\build\srimport.exe --ui --game "$GameDir" --out assets\ui\original

# 校验标准化歌曲包 / UI pack
.\build\srvalidate.exe data\songs\demo
.\build\srvalidate.exe --ui assets\ui\default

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
