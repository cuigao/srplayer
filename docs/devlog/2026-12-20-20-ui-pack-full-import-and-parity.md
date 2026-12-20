# D-2026-12-20-20 完整 UI 解包、layout.json 与 default UI 语义对齐

- 状态：完成（`srimport --ui` 一次输出完整 textures + ui.json + layout.json；
  default UI 生成器与提交包逐文件一致；original/default 语义自动校验通过）
- 关联：`specs/09`、`tasks/render-layers.md`、`roadmap.md`、`README`、`tools`

## 1. `srimport --ui` 完整一次解包

- 从 `Game.pak` / `Game_Cn.pak` 解包全部 36 个基础界面贴图到 `textures/`；
- `ui.json` 补齐与 default UI 一致的语义字段：
  - `caption_auto` / `caption_demo` 显式记录 `cell=[256,72]`、`grid=[1,2]`
    （原版 256×144 的 2 帧图）；
  - `layout` 补入 `continue_count` `(240,60,800,227)`、
    `continue_info` `(232,240,816,426)`、`frame_bottom` `(46,434,1185,16)`；
- 当 `GAME_DIR/SR.exe` 存在时，额外用 `sr::dfm::loadForms` +
  `layoutFromForm("MusicUnit","music")` 导出 `layout.json`，因此一次命令即可
  生成完整的 original UI pack（贴图 + ui.json + layout.json）。
- 本地已重新执行 `srimport --ui --game "archive/Symphonic Rain" --out assets/ui/original`，
  当前 `assets/ui/original` 与工具输出一致。

## 2. default UI 语义对齐

- `assets/ui/default/ui.json`：
  - `colors.auto_tint` 由 `#8A8A8A` 对齐为原版 `#808080`；
  - `layout`、`screens`、`note_geometry`、`score_layout`、`animations`、
    sprite `cell/grid` 元数据与 original 解包结果完全一致；
  - 允许且仅允许 `frame_bottom`（原版无独立纹理的可选扩展 sprite）、
    字体 family 与纹理文件名差异；
- `tools/generate_default_ui.py` 新增 `--out <dir>`，可在临时目录重新生成
  default pack 做一致性检查。

## 3. 自动校验

新增 `tools/analysis/ui_pack_verify.py`（接入 `fixture_verify.py --pixel`）：

1. 临时重新生成 default UI，要求与提交的 `assets/ui/default` 文件哈希完全一致；
2. `srvalidate` 校验生成 pack；
3. 若本地存在原版游戏目录，执行 `srimport --ui` 到临时目录，要求：
   - 生成 `textures/`（≥36）、`ui.json`、`layout.json`（music，33 widgets）；
   - original 与 default 的 `layout/screens/canvas/note_geometry/score_layout/
     animations/colors` 与 sprite `cell/grid` 完全一致；
   - `assets/ui/original/ui.json` 与本次新解包结果一致；
   - 两 pack 均通过 `srvalidate`。

## 4. 验证

```text
python tools/analysis/ui_pack_verify.py:
  default_committed_matches_generator files=38 -> OK
  default_srvalidate errors=0 warnings=0 -> OK
  original_import textures=36 layout=True -> OK
  original_default_semantics semantic match -> OK
  original_layout_json widgets=33 -> OK
  original_srvalidate errors=0 warnings=1 -> OK
  local_original_pack_current assets/ui/original/ui.json equals fresh import -> OK
python tools/analysis/fixture_pixel_verify.py -> OK
```

证据：`docs/evidence/logs/2026-12-20-ui-pack-full-import.txt`。
