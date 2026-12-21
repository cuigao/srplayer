# D-2026-12-21-02 非 Windows 跨平台文字回退（stb_truetype）

- 状态：完成（`TextRenderer` 非 Windows 路径从空实现改为 stb_truetype 栅格化；
  复用 Canvas/Texture 绘制与歌词/Continue/菜单回退；Windows 保持 GDI 默认，
  可通过 `SR_TEXT_RENDERER=stb` 强制走同一路径验证）
- 关联：`specs/09`、`specs/21`、`tasks/render-layers.md`、`roadmap.md`、
  `README`

## 1. 实现

- `src/render/text_renderer.cpp`：
  - 保留 Windows GDI `TextOutW` 路径（现有像素/默认 UI 基线不变）；
  - 增加 stb_truetype 路径（`SR_HAVE_STB_TRUETYPE`，使用本地依赖中的
    `imstb_truetype.h`，以 `STBTT_STATIC` 编译为本 TU 私有实现）；
  - 逐码点解码 UTF-8、计算字宽/字距/基线，按 `pixelSize` 缩放字形，
    使用 `stbtt_GetCodepointBitmapBox` + `stbtt_MakeCodepointBitmap` 生成
    coverage alpha，输出白色 RGB + alpha 的 RGBA 纹理，继续走
    `Texture::loadFromRgba` + Canvas；
  - 非 Windows 自动使用 stb 路径；Windows 默认 GDI，可通过环境变量
    `SR_TEXT_RENDERER=stb` 强制测试 stb 路径。
- 字体发现：
  - `TextRenderer::setFontPath(path)`（Reader 的 `--font` 指定有效字体时传入）；
  - 环境变量 `SR_FONT`；
  - 平台候选字体：
    - Windows：Microsoft YaHei / SimHei / SimSun / Arial；
    - Linux：Noto Sans CJK / WenQuanYi ZenHei / DejaVu Sans /
      Liberation Sans；
    - macOS：PingFang / STHeiti / Arial Unicode / Arial。
- CMake：
  - 检测到依赖目录的 `imstb_truetype.h` 时为 `sr_render` 添加 include 路径与
    `SR_HAVE_STB_TRUETYPE=1`；无该头文件时优雅退回不支持文字回退。
- 与 ImGui 完全无关：仍通过 `Canvas` 输出，`--no-imgui` 下同样可用。

## 2. 验证

- 在 Windows 通过 `SR_TEXT_RENDERER=stb` 强制走非 Windows 代码路径：
  - default UI `select_initial` 正常渲染回退标题/艺术家；
  - `no_imgui_verify.py` 新增 `text_stb_fallback` 检查（曲目卡内部存在深色
    字形像素，证明栅格化实际产出 coverage），通过。
- 原有 GDI 路径不变：
  - 15 C++ 测试 `failures=0`；
  - `fixture_verify.py --pixel` overall OK（含 no_imgui）；
  - `menu_pixel_verify.py` OK；
  - `fixture_pixel_verify.py --original --jobs 4` 20 捕获 OK；
  - default UI 确定性基线保持通过。

证据：`docs/evidence/logs/2026-12-21-cross-platform-text.txt`。
