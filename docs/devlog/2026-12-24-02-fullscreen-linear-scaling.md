# D-2026-12-24-02 全屏/放大呈现改为双线性过滤

- 状态：完成（全屏/缩放输出改双线性；1:1 窗口保持最近邻与像素基线；
  `fullscreen_scale_verify.py` 接入回归；全套测试通过）
- 关联：`specs/21-freeplay-flow.md` §17、`specs/17-mechanisms.md`、
  `tasks/freeplay-flow.md`、`roadmap.md`
- 上游：`D-2026-12-23-01`（Option Window/Full 真实切换）
- 证据：`docs/evidence/logs/2026-12-24-fullscreen-linear-scaling.txt`

## 1. 问题与定位

用户反馈全屏模式有明显马赛克。原版曲目画面固定 1280×720 软件合成
framebuffer → 1280×720 `tex1` → D3D9 单个 quad，本身也没有更高分辨率源；
但原版全屏过滤策略尚未实测（`specs/17` 未决第 8 项）。

clone 默认 SDL 后端的行为：

```cpp
SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
SDL_RenderSetLogicalSize(renderer_, 1280, 720);
SDL_SetWindowFullscreen(window_, SDL_WINDOW_FULLSCREEN_DESKTOP);
```

输出 1920×1080 时逻辑缩放 1.5×，最近邻采样把每个源像素交替复制成 1/2
个屏幕像素，形成明显锯齿块；1440p 2× 形成整齐 2×2 大块；文字、遮罩与
歌词 overlay 同样最近邻放大。GL 后端纹理默认 `GL_LINEAR`，但歌词 overlay
纹理固定 `GL_NEAREST`，放大态也会块状。

## 2. 实现

- `src/render/canvas.{h,cpp}`：
  - `SdlCanvas::setLinearScaling(bool)`；`copy` 每次绘制前按当前模式设置
    纹理 `SDL_SetTextureScaleMode`（`SDL_ScaleModeLinear` /
    `SDL_ScaleModeNearest`）；
  - `SdlCanvas::drawLyricOverlay` 对动态 `lyricTexture_` 同步设置 scale mode；
  - `GlCanvas::drawLyricOverlay` 在 viewport scale == 1 时保持
    `GL_NEAREST`，放大态改 `GL_LINEAR`（创建与逐帧设置）；
- `src/app/app_session.{h,cpp}`：
  - `beginFrame` 根据 `SDL_GetRendererOutputSize`（GL 为 drawable size）
    计算 `linear = output != 1280x720`，SDL 侧即时更新
    `sdlCanvas_->setLinearScaling(linear)`；1:1 仍为最近邻，像素基线不变；
  - 尺寸或过滤变化时 `--app-trace` 记录
    `window.scale output=<W>x<H> filter=linear|nearest`；
  - 构造参数新增可选初始窗口宽高（0 使用 1280×720）；
- `src/app/select_main.cpp`、`src/reader/main.cpp`：
  - 新增测试钩子 `--window-size <W>x<H>` 覆盖初始窗口/backbuffer 尺寸，用于
    截屏验证放大路径；正常 Window/Full 切换逻辑不变；
- `tools/analysis/fullscreen_scale_verify.py` 并接入
  `fixture_verify.py --pixel`：
  - Reader 1280×720 / 1600×900 双后端截图与 trace 检查；
  - 放大输出 SDL vs GL parity（max=1）；
  - 放大帧与 1280 参考的双线性/最近邻上采样误差对比；
  - 持久化 `window_mode=false` 的真实桌面全屏路径（`--menu-auto-quit`）
    trace 检查。

## 3. 验证

- `python tools/analysis/fullscreen_scale_verify.py`：
  - 1280×720 双后端 trace `filter=nearest`，1600×900 `filter=linear`；
  - 1600×900 SDL/GL parity max=1 gt1=0；
  - 放大帧对比：bilinear mean=0.464 gt8=12106 vs nearest mean=1.121
    gt8=38838 -> OK；
  - 真实全屏 1920×1080 trace：`window.mode fullscreen` +
    `window.scale output=1920x1080 filter=linear` -> OK。
- 16/16 C++ 测试通过；`fixture_verify.py --pixel` overall OK（含
  `fullscreen_scale`、`demo_audio`、各过场/后端/no-imgui 回归）；
- `menu_pixel_verify.py`：OK；
- `fixture_pixel_verify.py --original --jobs 4`：20 原版捕获全过。

## 4. 说明

原版全屏时的 D3D9 采样方式（点采样/驱动双线性、是否切 1280×720 显示
模式）仍未捕获；若后续实测要求严格对齐，可再按原版证据调整全屏过滤策略，
而不影响本次 1:1 窗口像素基线。
