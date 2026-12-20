# D-2026-12-20-14 菜单截图回归（Title / Song Select / Option）与语言/坐标修正

- 状态：完成（菜单截图钩子 + 原版截屏逐像素回归；修正 Song Select 语言/坐标/调试文字）
- 关联阶段：Phase 3/4（C8 菜单）
- 关联规格：`specs/09-ui-pack-format.md`、`specs/18-clock-loops.md`、`tasks/render-layers.md`、`roadmap.md`
- 关联记录：`D-2026-12-20-11`（按钮状态帧/光标）、`D-2026-12-20-09`（Option 配置 UI）
- 结论标记：`[实测]` 原版窗口客户区截屏 vs clone `--menu-shot`

## 1. 新增测试钩子

`src/app/select_main.cpp` 扩展菜单截图接口（仅测试/回归，不影响交互）：

```text
--menu-shot <title|select|option> <bmp>   渲染一帧菜单并保存 BMP，退出
--menu-mouse <x> <y>                      覆盖鼠标位置（悬停）
--menu-mouse-down                         模拟左键按住（按下帧）
--menu-tick <30Hz ticks>                  固定 30Hz 菜单 tick（扫光帧确定性）
--menu-song <id>                          指定 Song Select 歌曲
--menu-difficulty <hard|normal|easy>      指定难度
--option-shot <bmp>                       保留（等价 option 画面）
```

- `--menu-shot` 跳过光标绘制（原版截屏含光标，比较时按光标矩形掩码）；
- 渲染仍然消费同一份 `ui.json`/纹理与真实 `menuButtonFrame` 状态机。

## 2. 回归发现的修正

用原版截屏（本地 `out/p1_title_*`、`out/p1_select_*`、`out/config_orig2.png`）
与 `srplayer --menu-shot` 对比：

1. **Song.pak 语言图**：原版 `schinese` 使用 `songtitle_cn/songdata_cn`
   （SR01：`天空的彼端` / `交響樂之雨`），而 clone 默认 `--language zh` 先取
   `songtitle_zh`（`空之彼方`）。`loadSongArt` 对 `zh` 优先 `cn`，候选序列
   `{first, language, cn, zh, en, ja}`。
2. **Song Select 坐标**：按 DFM `OffsetX/OffsetY` 修正：
   - `song_card = (376, 87, 528, 216)`（原 `379,89`）；
   - `song_data = (439, 332, 400, 294)`（原 `439,334`）；
   - `EXIT` 按钮 `x=1065, y=680`（原 `1067`）。
   更新 `select_main.cpp` 默认布局、`ui_import.cpp`、`generate_default_ui.py`、
   本地 original `ui.json` 与 `ui_pack_test`。
3. **移除 clone 自加调试文字**：Song Select 左下 `H/N/E: difficulty ...`
   在原版画面中不存在，已删除（H/N/E 快捷键仍保留）。
4. Title/Song Select 状态帧/Cursor 已按 `D-2026-12-20-11` 对齐；`unselected_mod=255`。

## 3. 像素回归结果

新增 `tools/analysis/menu_pixel_verify.py`（本地缺少原版捕获时自动跳过）：

```text
python tools/analysis/menu_pixel_verify.py
menu pixel title_neutral: max=2 tol=2 -> OK       (光标 (800,650) 掩码)
menu pixel title_hover:   max=2 tol=2 -> OK       (Option frame1 蓝光)
menu pixel title_down:    max=2 tol=2 -> OK       (Option frame2 绿光)
menu pixel select_initial:max=1 tol=2 -> OK       (SR01 cn 卡/数据、EXIT x=1065)
menu pixel select_hover:  max=1 tol=2 -> OK       (BEFORE frame3, tick=8)
menu pixel select_down:   max=1 tol=2 -> OK       (BEFORE frame4 按下)
menu pixel option: max=2 outside swatch, swatch_max=10 -> OK
menu pixel verify: OK
```

- 原版截屏取自本地 `out/p1_title_*`、`out/p1_select_*`、`out/config_orig2.png`
  （窗口 PrintWindow 1~2 LSB 舍入，容差 2；Option 透明度预览块混合舍入
  ≤10 仅限该块区域）；
- `fixture_verify.py --pixel-original` 追加 `menu_pixel` 步骤；
- `player_selftest.py` 扩展 `--menu-shot title/select` BMP 尺寸检查；
- `fixture_smoke.py` 已有 11 用例；`fixture_verify.py --pixel` overall OK。

证据：`docs/evidence/logs/2026-12-20-menu-pixel.txt`。
