# D-2026-12-20-18 单窗口连续应用与菜单 GL 后端（双后端 `--renderer sdl|gl`）

- 状态：完成（`srplayer` 菜单/Reader 共用一个 SDL 窗口与 ImGui 上下文，SDL/GL
  双后端连续切换；菜单 GL 与原版截屏 ≤2、SDL/GL 同帧 max=1；连续应用 trace
  仅一次 window.create/destroy；全套回归通过）
- 关联：`specs/05`、`specs/09`、`specs/18`、`specs/21`、`tasks/render-layers.md`、
  `roadmap.md`、`README.md`
- 前序记录：`D-2026-12-20-15`（本记录收口其中“菜单 GL 后端/单窗口复用延后”项）
- 结论标记：`[实测]` 双后端渲染/窗口生命周期回归

## 1. 共享 `AppSession`

新增 `src/app/app_session.h/.cpp`：

- 进程内唯一的 `SDL_Window` + 后端上下文：
  - `Backend::Sdl`：`SDL_Renderer`（accelerated + vsync，software fallback）+
    `SdlCanvas` + `ImGui_ImplSDLRenderer2`；
  - `Backend::Gl`：SDL OpenGL 3.3 core context + `GlCanvas` +
    `ImGui_ImplOpenGL3`；
- 统一持有 ImGui context 与两套字体（菜单 UI 字体 24px、默认歌词字体 26px，
   额外 `--font` 由 `ensureLyricFont` 添加并重建字体纹理）；
- 统一帧接口：`beginFrame(clear)` / `flushScene()` / `renderImGui()` /
  `present()` / `captureScreenshot()`；
- 统一窗口状态：`setTitle`、`setCursorVisible`（菜单自绘 Cursor 关闭系统光标，
  Reader 进入时恢复）、`setSwapInterval`（Reader frame cap/vsync）；
- `srplayer_main` 持有 `std::unique_ptr<AppSession>`，在
  `runSelectApp` / `runReaderApp` 之间传递：
  - 菜单 `--play` 提前返回与 `--fixture` 无头 Reader 不创建窗口；
  - 独立直达 Reader/菜单调用仍自动创建临时会话；
  - 退出时只销毁一次窗口并 `SDL_Quit`。
- 新增 `--app-trace <file>` 调试钩子（由 `srplayer_main` 全局消费），记录
  `window.create backend=... handle=...`、`scene.enter <name>`、
  `window.destroy handle=...`。

## 2. 菜单迁移到 Canvas（双后端）

- `select_main.cpp`：
  - 移除独立 `SDL_Texture` 菜单封装与直接 `SDL_Renderer*` 调用，改用
    `sr::render::Texture` / `Canvas::copy` / `Canvas::fillRect`；
  - `Texture::loadFromMemory`（`src/render/texture.cpp`）支持从 `Song.pak`
    内存字节上传 SDL/GL 纹理；
  - Option 透明度预览兜底 fillRect 走 `Canvas::fillRect`（`SdlCanvas::fillRect`
    开启 `SDL_BLENDMODE_BLEND` 与 GL 行为对齐）；
  - 菜单新增 `--renderer <sdl|gl|opengl>`（默认 sdl），与 Reader 同一
    `AppSession` 后端；
  - 截图逻辑移入 `AppSession::captureScreenshot`（SDL readback / GL RGBA
    flip readback，输出同样 1280×720 BMP）。
- 菜单与原版截屏回归（本地 UI pack）双后端全部通过：
  - Title 三态 / Select 三态 / Option fresh+saved 在原版截屏容差内（≤2，
    Option swatch ≤1）；
  - SDL vs GL 同一菜单帧 max=1（gt1=0）。

## 3. Reader 接入共享会话

- `runReaderApp(argc, argv, AppSession** session)`：
  - fixture 模式不创建窗口，若已有会话只记录 `scene.enter reader`；
  - 非 fixture 模式若没有会话则创建（按 `--renderer` 选择后端），否则复用;
  - `options.useOpenGl` 由共享会话后端决定，保证菜单以 `--renderer gl`
    启动时 Reader 自动使用 GL；
  - 移除本地的 `SDL_Init/SDL_CreateWindow/SDL_CreateRenderer/GL context`、
    ImGui context/backend 初始化与 `SDL_Quit`；改为调用 `AppSession` 帧接口。
- 菜单启动参数不含 `--renderer` 时由既有会话后端传递到 Reader；
  独立 `srplayer --song ... --renderer gl` 仍正常创建 GL 会话。

## 4. 连续应用回归

新增 `tools/analysis/continuous_app_verify.py`（接入 `fixture_verify.py --pixel`）：

- 双后端（sdl/gl）运行 `--app-trace`：
  - fixture 生命周期：menu → headless reader → resumed menu，断言 trace 仅一次
    `window.create backend=<backend>`、句柄与唯一 `window.destroy` 一致，
    `scene.enter` 序列 menu→reader→menu；
  - 真实渲染生命周期：menu → Reader 截图帧 → resumed menu 截图（通过
    `--auto-launch --menu-shot select <bmp> --reader-arg --screenshot ...`），
    断言同样单窗口 create/destroy，两个 BMP 均 1280×720；
  - Reader 与 resumed menu 的 SDL/GL 截图逐像素 max=1；
  - one-shot headless `--play ... --reader-arg --fixture` 不产生
    `window.create`。
- `default_menu_verify.py` 扩展为 SDL/GL 各两次渲染确定性校验，baseline JSON
  按后端记录 SHA-256，并校验两后端同帧 max≤1；
- `menu_pixel_verify.py` 对每个原版截屏同时跑 SDL/GL 后端并校验两后端 ≤1；
- 既有 `reader_backend_verify.py` 6 用例 max=1 保持通过。

## 5. 验证

```text
15 个 C++ *_test.exe: failures=0
srvalidate --ui assets/ui/default: errors=0 warnings=0
python tools/analysis/menu_pixel_verify.py:
  SDL & GL × Title 三态/Select 三态/Option fresh+saved -> ≤2；SDL/GL 同帧 max=1 -> OK
python tools/analysis/default_menu_verify.py: 5 用例 × 双后端 A/B=0 + baseline match + 跨后端 max=1 -> OK
python tools/analysis/reader_backend_verify.py: 6 用例 max=1 gt1=0 -> OK
python tools/analysis/continuous_app_verify.py:
  headless no window; sdl/gl fixture lifecycle 一次窗口；sdl/gl render lifecycle
  menu→reader→menu 一次窗口；Reader/Resumed sdl/gl max=1 -> OK
python tools/analysis/player_selftest.py: ok
python tools/analysis/fixture_verify.py --pixel: overall OK
python tools/analysis/fixture_pixel_verify.py --original --jobs 4:
  20 个原版捕获全 OK（diff_pixels=0，容差内 max<=2）
```

证据：`docs/evidence/logs/2026-12-20-continuous-app-and-menu-gl.txt`。
