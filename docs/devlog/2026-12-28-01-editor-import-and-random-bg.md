# D-2026-12-28-01 支持导入 LinOuyang song editor 曲目与随机背景

- 状态：完成
- `srimport` 新增 `--editor-song <DIR|ZIP> --out <OUT_DIR> [--id SRnn] [--language zh]`：
  - 接受 LinOuyang editor `Ctrl+U` 导出的曲目目录或 `SRnn.zip`（松散
    `song.txt`/`song.ogg`/`Key/*.ogg`/`Song.ID`/`Song/`/`Bg/`）；
  - ZIP 通过 `src/third_party/miniz`（miniz 2.2.0，MIT/public domain）读到临时目录后导入，
    校验条目路径（拒绝绝对路径/`..`/`__MACOSX`），结束后清理；
  - `song.txt` 复用 `parseChart()` → `chart/hard.csv`/`lyrics/*.csv`；`Key/*.ogg` →
    `samples/`；`song.ogg` → `audio/song.ogg`；最小 `Song.ID` 兼容（缺歌手字段留空）；
    `Song/` 图片与 `Anime_*.txt` → `bg/` + `bg/anime.json` + `source/`；
  - `Anime` 的 `BGPIC, 0, random[, 秒]` 识别为 `bg/anime.json` 的
    `random_background`（池优先 `Bg/` 图片，否则回退 `Song/` 图片；缺省间隔 20s，
    `fade_seconds=0.7`、`alpha=0.8`、`blur=true`）；`buildAnime()` 跳过该伪 BGPIC，
    不生成 `bg/random` cue；
  - 不搬运对方 player 的判定/计分/键位映射规则；导入后统一按 `charts.hard` 处理。
- 运行时随机背景：
  - `SongPackage` 新增 `RandomBackground`；`anime.json` 新增可选 `random_background`，
    `schemas/anime.schema.json`/`docs/specs/08-song-package-format.md` 更新；
  - `drawBackground()` 在随机背景存在且没有 `--background` 覆盖时优先绘制池，
    纯视觉层使用 `visualTimeSeconds` 确定性选择（哈希 slot→图片，避免相邻重复）、
    contain 适配、alpha 与 0.7s 交叉淡出；`ReaderView::randomBackgroundSeed`
    在 fixture/screenshot/calibrate/capture 用 0（确定性），正常游玩随机；
  - 预加载：`src/reader/main.cpp` 进入 Play 前把 `random_background.images` 全部加入
    现有 `warmBackground()`（与 BGPIC/BGANIM/口型同一批），日志输出
    `preload: bga=N random_bg=M character=K in X ms`，运行期只命中 `TextureCache`，
    不读文件/解码/上传纹理，不改 `timeSeconds`、判定、音频时钟或 30Hz 心跳。
- 验证：
  - 新增 `tools/analysis/editor_import_verify.py`：构造 editor 目录/zip/无 Bg 回退
    三种 fixture，导入并校验 `song.json`/chart/lyrics/samples/anime.json/random_background/
    `srvalidate`，截图模式 t=0 与 t=6 帧不同；全部通过；
  - capture 模式确认 `preload: bga=3 random_bg=3 character=0 in 2 ms`；
  - 16 个 C++ 测试、`fixture_pixel_verify.py`、`player_selftest.py` 通过。
