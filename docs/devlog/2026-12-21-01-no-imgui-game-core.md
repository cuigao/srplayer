# D-2026-12-21-01 ImGui 降级为可选叠层：游戏本体脱离 ImGui

- 状态：完成（菜单输入/文字回退/Reader 游戏画面与回退全部走 SDL/GL Canvas；
  `--no-imgui` 下无 ImGui 初始化仍完整执行菜单、选曲、Reader、训练循环；
  ImGui 仅在交互式训练器/调试面板懒初始化）
- 关联：`specs/09`、`specs/18`、`specs/21`、`tasks/render-layers.md`、
  `roadmap.md`、`README`、`docs/GETTING_STARTED.md`

## 1. 菜单完全脱离 ImGui

- `select_main.cpp` 不再包含/调用 ImGui：
  - 直接 `SDL_PollEvent` 实现菜单输入状态：
    - 鼠标位置（窗口坐标换算 1280×720 逻辑坐标）、左键按下/抬起、单击/双击；
    - Up/Down/Left/Right/Escape/Enter/KeypadEnter/H/N/E 键；
    - 窗口失焦复位鼠标按下状态；
    - 保留 `--menu-mouse`、`--menu-mouse-down`、`--menu-click` 测试钩子语义；
  - 移除 `ImGui::IsKeyPressed/IsMouseClicked/IsMouseDoubleClicked/IsMouseDown`；
  - 移除 `newImGuiFrame`/`ImGui::Render`/`renderImGui` 调用。
- 新增 `sr::render::TextRenderer`（`src/render/text_renderer.*`）：
  - Canvas 级文字栅格化，不使用 ImGui；
  - Windows 用 GDI 将 UTF-8 文本栅格化为 RGBA alpha 纹理并缓存；
    `Texture::loadFromRgba` 上传到 SDL 或 GL；`Canvas::copy` 负责着色/alpha；
  - 支持普通文字、轮廓/阴影文字、水平居中、水平垂直居中；
- 菜单文字回退/状态行改由 `TextRenderer` 绘制到 Canvas：
  - Title 缺 sprite 标签；
  - Song Select 缺曲目图时的曲名/艺术家；
  - Option 缺 atlas 时提示；
  - 底部状态行（如 `reader exited: N`）。

## 2. Reader 游戏内容脱离 ImGui

- `drawReader` 本来只走 Canvas；补齐两个回退：
  - `drawContinueFallback`：缺 `continue_count/continue_info` sprite 时的文字
    改由 `TextRenderer::drawOutlined` 绘制到 Canvas；
  - `drawLyrics`：非 Windows/无原生 GDI 歌词时的歌词回退改由
    `TextRenderer` 绘制（8 向阴影 + 白色填充），不再用 ImGui background list。
- Reader 中仍保留 ImGui 的仅以下附加内容，且仅在
  `imguiReady = !fixtureMode && !screenshotMode && !options.noImgui` 时执行：
  - `Reader` 训练/调试面板、校准面板、Hand hints 小窗、Result 调试小窗；
  - 相应 `ImGui::Render` 与 ImGui backend 渲染。
- `showDebugPanel = imguiReady && ...`，`--no-imgui`/截图/无头模式下不执行任何
  ImGui API。
- 补齐 ImGui 面板控制参数的 CLI 入口：
  - 新增 `--music-volume <x>`、`--sample-volume <x>`；
  - 新增 `--show-notes <0|1>`、`--draw-score <0|1>`；
  - 原有 `--play`、`--no-audio`、`--time`、`--speed`、`--loop-a/--loop-b`、
    `--max-loops`、`--auto-free`、`--hand-hints`、`--word`、`--lyric-size`、
    `--lyric-y`、`--clock/--timing`、`--heartbeat/--timer`、`--fps-mode/--fixed60`、
    `--score`、`--gauge`、`--clef`、`--input-offset-ms`、配置持久化等继续可用；
  - 菜单启动 Reader 时若带 `--no-imgui` 会通过 `makeReaderArgs` 透传；
  - `--no-imgui` 菜单/直接 Reader 均支持，帮助文本已更新。

## 3. AppSession ImGui 懒初始化

- `AppSession` 创建窗口/后端时不再创建 ImGui context，也不初始化 ImGui 字体；
- 新增：
  - `setImGuiAllowed(bool)`；
  - `ensureImGui()`：只有交互式 Reader 需要训练/调试面板时调用；
    `--no-imgui` 或 `setImGuiAllowed(false)` 时返回 false，不初始化任何 ImGui 后端；
  - `hasImGui()`；
  - `TextRenderer& text()`（会话级，绑定当前 SDL/GL 后端）。
- `--app-trace` 增加 `imgui.init backend=sdl|gl` 事件，便于断言：
  - `--no-imgui` 全程无 `imgui.init`；
  - 默认交互训练循环有 `imgui.init backend=<backend>`。

## 4. 验证与基线

- 新增 `tools/analysis/no_imgui_verify.py`（接入 `fixture_verify.py --pixel`）：
  - SDL/GL × `--no-imgui` 菜单三类截图 + Free Play/Option 单击 + Select EXIT
    返回 Title：无 `imgui.init`、单窗口、模式切换正确；
  - SDL/GL Reader `--no-imgui --screenshot`：1280×720、无 `imgui.init`、
    SDL/GL 同帧 max=1；
  - 交互式 CLI 训练循环（`--play --loop-a 0 --loop-b 0.1 --max-loops 1`）：
    `--no-imgui` 无 `imgui.init` 且完成训练；默认模式有 `imgui.init`；
  - 连续应用 fixture 生命周期 `--no-imgui`：单窗口一次 create/destroy、
    menu→reader→menu、无 `imgui.init`。
- `default_menu_verify.py` 中 default UI `select_initial` 因文字回退从 ImGui
  draw list 改为 GDI/Canvas 栅格化，SDL/GL 确定性哈希更新基线；两者跨后端 max=1。
- 统一回归全部通过：
  - 15 C++ 测试 `failures=0`；
  - `fixture_verify.py --pixel` overall OK（含 no_imgui/ui_pack/song_import）；
  - `menu_pixel_verify.py` 双后端 OK；
  - `fixture_pixel_verify.py --original --jobs 4` 20 捕获 OK。

证据：`docs/evidence/logs/2026-12-21-no-imgui-core.txt`。
