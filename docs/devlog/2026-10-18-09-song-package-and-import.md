# D-2026-10-18-09 标准化歌曲包、导入与校验

- 状态：完成
- 关联阶段：Phase 0
- 关联规格：`specs/08-song-package-format.md`
- 关联决策：`ADR-0004`

## 目标

让运行时脱离原版 pak，建立可编辑的标准化歌曲包，并提供导入/校验工具。

## 实现

新增：

```text
src/core/json.h/.cpp              轻量 JSON 解析/输出
src/format/song_package.h/.cpp    song.json / chart / lyrics / anime 解析与校验
src/import/song_import.h/.cpp     原版 Song.pak/Key.pak/song.ogg -> 标准化包
src/cli/import_main.cpp           srimport
src/cli/validate_main.cpp         srvalidate
data/songs/demo/                  自生成示例曲
templates/song/                   创作模板
```

### 歌曲包格式

```text
<SONG_DIR>/
  song.json
  chart/hard.csv
  lyrics/<lang>.csv
  audio/song.ogg|wav
  samples/*.ogg|wav
  bg/*.png
  bg/anime.json
```

规范时间：`tick`，88,200 ticks/秒。  
`time` 为秒，导入时由 tick 计算，避免原版 6 位小数舍入导致校验误差。

### 导入行为

- `song.txt` → `chart/hard.csv`；
- `@xx` 行 → `lyrics/<xx>.csv`；
- `Key.pak` → `samples/`；
- `song.ogg` → `audio/song.ogg`；
- `Song.pak` 图片 → `bg/`；
- `Anime_xx.txt` → `bg/anime.json`；
- `Song.ID` → 标题/副标题/艺术家；
- 无效 Note（`lane < 0` 或空样本）跳过。

### 校验

`srvalidate` 检查：

- `format` / `tick_rate`；
- 音频、谱面、歌词、背景存在；
- tick/time 一致性；
- lane 范围；
- 样本存在；
- 排序；
- 空谱面警告。

## 验证

全部 11 个可玩槽位导入并通过校验：

```text
SR01 notes=235 samples=124 skipped=0 errors=0
SR02 notes=247 samples=74  skipped=0 errors=0
SR03 notes=276 samples=86  skipped=0 errors=0
SR04 notes=212 samples=82  skipped=0 errors=0
SR05 notes=414 samples=113 skipped=0 errors=0
SR06 notes=444 samples=223 skipped=1 errors=0
SR07 notes=203 samples=131 skipped=0 errors=0
SR08 notes=310 samples=134 skipped=0 errors=0
SR09 notes=304 samples=98  skipped=0 errors=0
SR10 notes=255 samples=125 skipped=0 errors=0
SR12 notes=247 samples=74  skipped=0 errors=0
```

SR06 的 `CZH` 异常行被正确跳过，导入后无错误。

示例曲：

```text
data/songs/demo -> errors=0 warnings=0
```

## 证据

- `evidence/logs/2026-10-18-song-package.txt`
- CMake + MSVC 构建成功：`srchart`、`srimport`、`srvalidate`。

## 结论

- 运行时可以只依赖标准化歌曲包。
- 原版资源只在 `srimport` 中使用。
- 用户可以复制 `templates/song/` 创作新曲。
- 仓库只提交自生成 demo 和模板，不提交版权素材。

## 未决

- 原版 UI pack 导入尚未实现。
- `.srpack` 单文件打包尚未实现。
- 运行时 `srplay` 尚未实现。
- 谱面编辑器/读谱器尚未实现。

## 下一步

- ImGui 读谱器：直接读取标准化包。
- 音频/判定内核：以标准化包为输入。
- UI pack：默认 UI + 可选原版 UI。
