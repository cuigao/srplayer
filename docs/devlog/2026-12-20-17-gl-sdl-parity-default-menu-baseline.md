# D-2026-12-20-17 GL/SDL 后端一致性、default UI 菜单基线与 C8 扫光逐 tick 边界

- 状态：完成（SDL/GL 6 用例全帧 max=1；default UI 菜单 SHA-256 基线入库；
  C8 扫光 30Hz 边界单测；过时文档清理）
- 关联：`specs/03`、`specs/05`、`specs/09`、`specs/18`、`specs/21`、
  `tasks/render-layers.md`、`roadmap.md`
- 结论标记：`[实测]` 本机渲染/单测验证

## 1. Reader OpenGL vs SDL 像素一致性

- 现象：相同 demo 帧 SDL 与 `--renderer gl` 全屏差异 max=18；
  根因是 `GlCanvas::beginFrame` 清屏为 `(0,0,0)`，而 SDL 路径清屏为
  `(12,12,18)`（default UI 空背景与渲染间隙会透出清屏色）。
- 修正：`canvas.h` 定义共用 `kReaderClearR/G/B = 12/12/18`，
  `GlCanvas::beginFrame` 与 `reader_main` SDL 清屏共用；其余差异来自
  GL 与 SDL 混合舍入，实测为 ≤1。
- 新增 `tools/analysis/reader_backend_verify.py`：同一参数分别渲染
  `--renderer sdl` 与 `--renderer gl`，逐像素比较 1280×720 全帧，要求
  max ≤1（默认 tolerance=1）。覆盖面：
  - `--time 0.5 / 2 / 4.5`（native lyric 起止与中间帧）；
  - `--word off`、`--word hq`（native lyric 两条管线）；
  - `--auto-free 1`（AutoFree 状态）。
- 结果：6 用例全部 `max=1 gt1=0`（`out/reader_backend_verify`），
  接入 `fixture_verify.py --pixel` 的 `reader_backend` 步骤。

## 2. default UI 菜单确定性基线

- 新增 `tools/analysis/default_menu_verify.py`：用默认 UI pack 渲染
  Title neutral / hover / down、Song Select initial（DEMO）、Option fresh，
  每个用例在独立 `APPDATA` 下连续渲染两次：
  - 两次 BMP 字节必须完全一致（A/B=0）；
  - SHA-256 与入库 `tools/analysis/default_menu_baseline.json` 比对；
  - 本地无 SDL video 时跳过。
- 更新基线：`python tools/analysis/default_menu_verify.py --update-baseline`
  （`fixture_verify.py --pixel-update-baseline` 同步更新）。
- 接入 `fixture_verify.py --pixel` 的 `default_menu` 步骤。

## 3. C8 扫光逐帧时钟边界

- `srconfig_test` 补齐 Song Select 悬停扫光 `AnimeWait=4` 的逐 tick 边界：
  tick 0/3/4/7/8/11/12 → 帧 1/1/2/2/3/3/1（12 tick 回环）；
  `menuUiTick30(0/33/34/999/1000) = 0/0/1/29/30`。

## 4. 文档一致性清理

- `specs/03` 删除过时的“难度折叠 UI 未做”，同步配置 option 块与 Reader
  难度回退说明；
- `specs/09` 将“精确对比（待做）”更新为已覆盖范围（Reader 原版捕获、
  Title/SongSelect/Option 截屏、default UI 菜单基线），补 default UI 基线
  入口；
- `specs/05` 回归入口补 `default_menu_verify.py` 与
  `reader_backend_verify.py`；`specs/18` 补 C8 逐 tick 边界；`specs/21`
  补配置边界合并规则与 Reader 回退。

## 5. 验证

```text
15 个 C++ *_test.exe: failures=0（srconfig_test 新增边界/逐 tick 用例）
python tools/analysis/default_menu_verify.py: 5 用例 A/B=0 + baseline match -> OK
python tools/analysis/reader_backend_verify.py: 6 用例 max=1 gt1=0 -> OK
python tools/analysis/menu_pixel_verify.py: OK
python tools/analysis/fixture_verify.py --pixel: overall OK
python tools/analysis/fixture_pixel_verify.py --original --jobs 4: OK
```

证据：`docs/evidence/logs/2026-12-20-reader-backend-and-default-menu.txt`。
