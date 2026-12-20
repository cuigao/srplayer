# D-2026-12-20-19 菜单交互修正：单击、光标隐藏、Free Play EXIT 返回主菜单

- 状态：完成（Title 单击生效；菜单隐藏系统指针且 Reader 恢复；Select EXIT
  返回 Title；双后端连续应用回归通过）
- 关联：`specs/09`、`specs/18`、`specs/21`、`tasks/render-layers.md`、`roadmap.md`

## 1. 系统光标与游戏 Cursor 重叠

- 根因：`AppSession` 一次性 `SDL_ShowCursor(SDL_DISABLE)` 后，
  `ImGui_ImplSDL2_NewFrame()` 每帧调用 `ImGui_ImplSDL2_UpdateMouseCursor()`，
  在未设置 `ImGuiConfigFlags_NoMouseCursorChange` 时重新 `SDL_ShowCursor(SDL_TRUE)`。
- 修正：`AppSession` 初始化 ImGui 时设置
  `io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange`，由
  `AppSession::setCursorVisible()` 独占控制光标；菜单在有 `ui.cursor` 时隐藏，
  Reader 进入时恢复，返回菜单再次隐藏。
- `--app-trace` 记录 `cursor.visible=0/1`。

## 2. 菜单单击触发

- Title 菜单原来只在 `IsMouseDoubleClicked()` 时 `activateTitle()`，改为
  `singleClicked`（`IsMouseClicked && !IsMouseDoubleClicked`）且悬停项立即激活；
  按下状态仍显示 frame2。
- 新增 `--menu-click` 测试钩子（配合 `--menu-mouse x y` 模拟一帧左键单击），
  用于自动化验证单击进入 Title 项 / Song Select EXIT。
- Song Select 的 Back/Next/Play/Exit、Option 按钮原本已按 `IsMouseClicked` 处理，
  保持单击语义。

## 3. Song Select EXIT 返回主菜单

- Song Select 的 `EXIT` 由推送 `SDL_QUIT` 改为 `mode = Mode::Title` 并清空状态；
  不销毁 `AppSession`、不退出进程。Title 的 Quit 项仍退出程序。

## 4. 测试

- `continuous_app_verify.py` 扩展：
  - 双后端（sdl/gl）render lifecycle 断言光标顺序：
    menu `cursor.visible=0` → Reader `cursor.visible=1` → resumed menu
    `cursor.visible=0`；
  - 双后端单击用例（默认 UI）：
    - Title 单击 Free Play → `menu.mode title` → `menu.mode select`；
    - Title 单击 Option → `menu.mode title` → `menu.mode option`；
    - Song Select 单击 EXIT → `menu.mode select` → `menu.mode title`，窗口仅
      create/destroy 一次；
- 统一回归：15 测试、fixture/fixture pixel、menu pixel、reader backend、
  continuous app、原版 20 捕获全过。

证据：`docs/evidence/logs/2026-12-20-menu-interaction-fixes.txt`。
