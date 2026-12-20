# D-2026-12-20-21 乐曲完整解包与运行时去 `Song.pak`

- 状态：完成（`srimport --song` 全量解包 Song.pak/Key.pak/song.ogg 并生成
  `menu_art`；`srplayer` 移除 `--game`/HyPack 运行时引用，Song Select 只读
  中立歌曲包；本地 SR01/SR03/SR09 已重新导出）
- 关联：`specs/08`、`specs/09`、`specs/21`、`schemas/song.schema.json`、
  `README`、`docs/GETTING_STARTED.md`、`tasks/render-layers.md`、`roadmap.md`

## 1. `srimport --song` 完整解包

- 支持指定曲目：
  - `--list-songs --game <GAME_DIR>` 列出 `<GAME_DIR>/Song/*` 下带
    `Song.pak` 的曲目 ID；
  - `--game <GAME_DIR> --song <ID> --out <DIR>` 解析 `Song/<ID>`；
  - `--song <SONG_DIR> --out <DIR>` 直接指定带 `Song.pak` 的目录（支持原版
    之外的自定义曲目，无需 `--game`）。
- 输出内容：
  - `Song.pak` 全部图片 → `bg/<原文件名>`（SR01: 50 张，含 songbg_*、
    songtitle_*、songdata_*、songname_*、curtain_*、01..30 帧）；
  - `Song.pak` 全部非图片原始条目（song.txt、Song.ID、Anime_*.txt 等，
    SR01: 6 个）→ `source/<原文件名>`；本地歌曲包不会丢失任何原始条目；
  - `Key.pak` 全部条目（SR01: 124 个）→ `samples/<原文件名>`；
  - `song.ogg` → `audio/song.ogg`；
  - 生成 `chart/hard.csv`、`lyrics/*.csv`、`bg/anime.json`、`song.json`。
- `song.json` 新增 `menu_art`：
  ```json
  "menu_art": {
    "title": { "cn": "bg/songtitle_cn.png", "en": "...", "ja": "...", "zh": "..." },
    "data": { ... },
    "name": { ... },
    "background": { ... }
  }
  ```
  `title/data/name/background` 每个语言变体只在存在时写入，值均为包内相对路径；
  `schemas/song.schema.json` 已补充定义。
- CLI 输出增加 `source=` 计数；`--list-songs` / 使用说明更新。

## 2. 运行时移除 PAK 引用

- `src/app/select_main.cpp`：
  - 移除 `Options.game`/`--game` 参数与 `sr::HyPack` 依赖；
  - 删除 `loadFromPak` 和 `Song.pak` 内存解码路径；
  - `SongArt` 只保留 `title/data` 两个菜单纹理；
  - `loadSongArt` 读取 `SongEntry.menuTitle/menuData`（来自 `song.json.menu_art`）
    对应的包内图片文件。
- `src/app/song_catalog.*`：
  - 新增 `menuTitle/menuData/menuName/menuBackground` 字段；
  - 解析 `menu_art` 并按 `zh -> cn`、`language/cn/zh/en/ja` 顺序解析相对路径，
    兼容没有 `menu_art` 的旧包（回退 `bg/songtitle_<suffix>.png` 等约定）。
- `src/app/srplayer_main.cpp` 不再把 `--game` 当作菜单/直读分类参数；
  运行时菜单与 Reader 均不读取 `Song.pak`/`Key.pak`/`Game.pak`。
- `menu_pixel_verify.py` 的 Select 原版截屏对比移除 `--game`，仍与
  `out/p1_select_initial.png` 等原版截屏 ≤2（SR01 卡片/资料区来自本地已解包包）。

## 3. 本地资源重新导出

使用新工具重新生成：

```powershell
srimport --game "archive\Symphonic Rain" --song SR01 --out data\songs\SR01 --language zh
srimport --game "archive\Symphonic Rain" --song SR03 --out data\songs\SR03 --language zh
srimport --game "archive\Symphonic Rain" --song SR09 --out data\songs\SR09 --language zh
```

核对结果：派生 `chart/lyrics/song.json` 与旧包除新增 `menu_art` 外完全一致；
SR01/SR03/SR09 分别有 50/27/33 张图片、6/8/10 个 source 原始条目、124/86/98
个样本。

## 4. 自动校验

新增 `tools/analysis/song_import_verify.py`（接入 `fixture_verify.py --pixel`）：

- `--list-songs` 可发现 SR01；
- `srimport --song SR01` 输出可覆盖 `Song.pak` 每个条目（图片→bg/、非图片→source/）；
- `Key.pak` 每个条目→samples/；必需音频/谱面/歌词/背景/`source` 文件存在；
- `menu_art` 四类 × 四语言引用文件均存在，`song.json` 无 `.pak` 引用；
- 直接 `--song <Song/SR01 目录>`（无 `--game`）导出 manifest 与标准调用一致。

## 5. 验证

```text
15 个 C++ *_test.exe: failures=0
python tools/analysis/song_import_verify.py: all checks OK
python tools/analysis/menu_pixel_verify.py:
  Title/Select/Option 双后端对原版截屏 ≤2；SDL/GL 同帧 max=1 -> OK
python tools/analysis/fixture_verify.py --pixel: overall OK
python tools/analysis/fixture_pixel_verify.py --original --jobs 4: 20 捕获 OK
```

证据：`docs/evidence/logs/2026-12-20-song-package-full-import.txt`。
