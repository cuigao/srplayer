# Symphonic Rain 音游复刻

目标：精确复刻 Symphonic Rain 的音游判定、音频、分数、气槽、难度和画面，并在其上实现训练器。

## 当前状态

- 资源格式、谱面格式、判定/分数/气槽/难度规则已完成静态还原。
- C++ 数据层已建立：
  - HyPack 读取
  - Cocotte 解码
  - `song.txt` 解析
  - 曲目清单/manifest
  - `srchart` CLI
- 文档见 `docs/`。

## 构建

### CMake（推荐）

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

### 直接使用 MinGW g++

```powershell
New-Item -ItemType Directory -Force build | Out-Null
g++ -std=c++20 -O2 -Isrc `
  src/core/cocotte.cpp src/core/hypack.cpp src/core/chart.cpp src/core/songmeta.cpp src/cli/main.cpp `
  -o build/srchart.exe
```

## CLI

```powershell
$GameDir = "<GAME_DIR>"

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
- `docs/roadmap.md`
- `docs/specs/`
- `docs/devlog/`
- `docs/reference/`

## 说明

复刻程序不随包分发游戏原始资源；运行时从用户自己的游戏目录加载。
