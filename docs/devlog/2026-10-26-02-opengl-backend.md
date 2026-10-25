# D-2026-10-26-02 OpenGL 3.3 后端

- 状态：完成（可选后端，默认仍为 SDL）
- 关联阶段：Phase 3
- 关联决策：`adr/0001-cross-platform-stack.md`
- 关联记录：D-2026-10-26-01

## 实现

```text
srreader --renderer gl      OpenGL 3.3 core
srreader --renderer sdl     默认
```

组成：

```text
src/render/gl_api.{h,cpp}     GL 3.3 入口点加载（SDL_GL_GetProcAddress）
src/render/canvas.h           SdlCanvas / GlCanvas（同一 Canvas 接口）
src/render/canvas.cpp         顶点批处理 + 单着色器
src/render/texture.cpp        GL 纹理上传（ABGR8888 -> GL_RGBA）
main.cpp                      GL 上下文、ImGui OpenGL3 后端、glReadPixels 截图
```

`GlCanvas` 细节：

- 顶点格式 `x,y,u,v,r,g,b,a`，每次 `flush()` 用 `glBufferData(GL_STREAM_DRAW)` 上传；
- 正交投影 `0..1280 / 0..720`，左上原点，与 `SDL_RenderSetLogicalSize` 一致；
- 按窗口尺寸算 letterbox 视口；
- 裁剪矩形在 flush 时转成 `glScissor`（y 轴翻转）；
- 混合 `GL_SRC_ALPHA / GL_ONE_MINUS_SRC_ALPHA`，与 SDL 的 `BLENDMODE_BLEND` 一致；
- 纹理 `GL_LINEAR` + `GL_CLAMP_TO_EDGE`，对应 SDL 默认的线性缩放。

## 踩到的两个坑

### 1. `#include <windows.h>` 的宏污染

`gl_api.h` 为了拿 `APIENTRY` 引入 `windows.h`，结果 `near`/`far`/`min`/`max`
宏进了所有包含它的翻译单元，`bool near = false;` 直接编译失败。

改成只定义 `<GL/gl.h>` 需要的三个宏（`APIENTRY`/`WINGDIAPI`/`CALLBACK`），
不再引入 `windows.h`。

### 2. 批处理中加载纹理会改绑纹理单元

第一版把四边形攒起来，纹理变了才 flush。结果画面全部糊成条纹。

原因：`drawCharacter` 先 `textures->get(...)` **上传新纹理**（这一步会
`glBindTexture`），然后才调用 `canvas.copy()`；此时 flush 上一批四边形，
用的已经是**新纹理**——背景被嘴型图拉满屏。

修法：`flush()` 里按本批记录的纹理 id 重新 `glBindTexture` 再画。
这类"上传发生在绘制之间"的问题只有批处理才会暴露，逐四边形 flush 时看不出来。

## 验证

同一时间点、同一配置，两个后端逐像素比较：

```text
SR03 t=35.4    max diff 2   mean 0.005   像素差>8: 0
SR09 t=99.5    max diff 2   mean 0.003   像素差>8: 0
```

差异只有 1~2 个色阶，来自线性过滤的舍入，肉眼不可见。

窗口模式冒烟：

```text
srreader --renderer gl --no-audio --time 2
renderer: OpenGL 3.3
运行 3 秒无异常
```

ImGui 走 `imgui_impl_opengl3`，截图里的歌词（ImGui background draw list）正常，
说明 UI 层也已切过去。

## 为什么默认还是 SDL

- 两个后端输出一致，没有视觉收益；
- GL 路径还没测过窗口缩放、DPI 变化、多显示器、长时间运行；
- `--renderer gl` 随时可切，改默认只是把 `useOpenGl` 初值改一行。

等这几项补测完再把默认切到 GL，符合 ADR-0001 的最终栈。
