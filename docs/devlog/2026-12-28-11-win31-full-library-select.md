# D-2026-12-28-11 Win3.1 全曲库与曲目选择界面

- 状态：完成；分支 `port/win31`，合回 `master`
- 曲库格式：`LIBRARY.INI` + `SONGS/<ID>/...`（8.3 全大写；PACK/CHART/
  BOTTOM/NOTE/CLEF/LAMP/CARD/CG.SCR/CGnn.DAT/AUDIO.WAV）；
- `importer/build_library.py`：批量导入 12 个 `sr-song/1` 包（11 首正式曲
  + DEMO），完整音频（`--max-seconds 0`）、全部 CG 事件、每图预设；
- `importer/win31_import.py`：ASCII 折叠（Lycéenne→LYCEENNE）、生成
  `CARD.DAT` 176×72 曲绘卡片；`LIBRARY.INI` 含 ID/TITLE/SUBTITLE/NOTES/
  DURATION/CG/AUDIO；
- `scripts/stage_library.ps1`：全曲库导入+编译+部署到 `out/win31/deploy`
  （SR.EXE + LIBRARY.INI + SONGS/，约 25.8 MB）；
- `tools/check_library.py`：校验 12 首曲库文件大小/8.3/谱面行数/notes<=512/
  CG 事件<=64/CG 文件/CARD/8-bit mono 11025 音频——全部 0 errors；
- `src/game.c`/`src/sr.h`：多曲目库解析、`sr_path` 曲目目录前缀、
  `STATE_SELECT`、`game_select_move`、`game_start_selected`、`game_escape`；
  `MAX_NOTES=512`（最大曲 444）、`MAX_LIBRARY=16`；
- `src/render.c`：`render_reload_song` 切歌重载 UI/CG；新增
  `render_select` 曲目选择界面（列表 7 行滚动/选中高亮/右侧 CARD 曲绘与
  metadata/底部提示），Title→Select→Play→Result 状态流；
- 实机：Win3.1 DOSBox-X 640×480 16 色，Title→Select，上下键切换
  SR01/SR02 卡片与信息刷新，Enter 进入 Play（音效/BGM 正常），ESC 回 Select；
  12 首曲库静态校验通过。
- 文档：README、docs/01/06/07、art-log 08、10-art-experiments。
