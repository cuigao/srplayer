# D-2026-10-18-06 C++ 数据层与 srchart CLI

- 状态：完成
- 关联阶段：Phase 0
- 关联规格：`specs/01-engine-and-resources.md`、`specs/02-chart-format.md`

## 目标

把 Python 原型的 HyPack/Cocotte/谱面解析移植到 C++，并建立可重复的命令行验证工具。

## 实现

新增：

```text
CMakeLists.txt
src/core/cocotte.h/.cpp   Cocotte 解码
src/core/hypack.h/.cpp    HyPack 读取
src/core/chart.h/.cpp     song.txt 解析、难度折叠、统计
src/cli/main.cpp          srchart CLI
README.md                 构建与用法
```

CLI 命令：

```text
srchart list <pak>
srchart cat <pak> <entry> [out]
srchart chart <song.pak> [--difficulty hard|normal|easy] [--auto] [--csv <out>]
srchart manifest <SongDir>
```

## 验证

### 解码正确性

导出 SR02 的 `song.txt`：

```text
size = 11774
md5  = 02B5E12AF1078F8A9B56B67843A647B5
```

导出 SR01 的 `song.txt`：

```text
size = 10889
md5  = D2B68679A995B65C7FD09856521D9F4A
```

两者均与 Python 原型完全一致。

### 谱面统计

SR01 Hard：

```text
notes=235
lyrics=62
auto=0
chord_groups=10
max_chord=2
keys=24
```

与 Python 统计一致。

### 曲目清单

```text
playable=11
event_only=6
total=17
```

与 D-2026-10-18-03 的修正一致。

## 修复记录

首次移植时第二块 Cocotte 解码失败（`BWT top out of range`）。

原因：MTF 表必须**跨 block 持续存在**，C++ 初版每个 block 都重置了 MTF 表，而 Python/GARbro 只在文件开始时初始化一次。

修复：把 MTF 表提升到 `cocotteDecode` 的循环外，作为状态传入 `mtfDecode`。

## 证据

- `evidence/logs/2026-10-18-cpp-data-layer.txt`
- 本地命令输出（见上）。

## 结论

- C++ 数据层可用，HyPack/Cocotte 解码与原版数据一致。
- 谱面解析、难度折叠、manifest 可作为后续 ImGui 读谱器和判定内核的基础。

## Song.ID / Anime / SampleTable

新增 `src/core/songmeta.h/.cpp`：

- `parseSongId`：解析 `Ver`、曲目代码、`CLASS=`、`[JA]/[EN]/[ZH]` 多语言段。
- `parseAnime`：解析 `Anime_xx.txt` 的 `[Load]/[Init]/[Before]/[Perform]/[After]` 与 `BGPIC` 事件。
- `SampleTable`：读取 `Key.pak`，把 `bell1001` 这样的样本名解析为索引。
- `loadSongAssets`：一次加载 `Song.ID`、`Anime_xx.txt`、`Key.pak`。

`srchart manifest` 现在输出：

```text
notes / samples / missing / code / title
```

11 首可玩曲中只有 SR06 有 1 个缺失样本：

```text
11717993,132.857072,CZH,觉得我很无情吧,
```

这是缺少 `@CN` 前缀的异常歌词行，样本 `CZH` 不存在，key 也不是 ASCII 键。原版解析后应得到 `sample=-1, lane=-1` 的无效 Note；复刻时按无效事件跳过。

## CMake / MSVC 构建

已用 CMake 3.27 + Visual Studio 2022 x64 构建成功：

```text
build-cmake/Release/srchart.exe
```

MSVC 只报了一个 `getenv` 安全警告，已在 CMake 中对 `sr_core` 加 `_CRT_SECURE_NO_WARNINGS` 消除。

## 未决

- `Song.ID` 多语言解析尚未实现。
- 样本名到 `Key.pak` 索引的解析尚未加入 C++。
- 尚未实现 ImGui 读谱器。

## 下一步

- CMake/MSVC 构建验证。
- 解析 `Song.ID`、`Anime_xx.txt`。
- 读取 `Key.pak` 清单，把 `sample` 解析为索引。
- ImGui 读谱器。
