# D-2026-10-18-15 初版读谱器：SDL2 + SDL_Renderer + ImGui

- 状态：完成（初版）
- 关联阶段：Phase 0 / Phase 3 过渡
- 关联规格：`specs/05-rendering-and-layout.md`、`specs/09-ui-pack-format.md`
- 关联记录：D-2026-10-18-14

## 目标

把已确认的 UI pack、音符几何和谱号动画接进一个可运行窗口，先得到一个能拖动时间、
检查布局和手动触发谱号反馈的读谱器。正式图形后端仍是 OpenGL；本阶段用 SDL_Renderer
作为可替换的临时 2D 后端。

## 依赖

仓库不提交二进制依赖。`tools/fetch_deps.ps1` 下载到 `local/deps/`：

| 依赖 | 版本 | 用途 |
|---|---|---|
| SDL2 | 2.30.11 | 窗口、输入、渲染器 |
| SDL2_image | 2.8.2 | PNG 解码 |
| Dear ImGui | 1.91.8 | 调试面板 |

`local/deps/` 已被 `.gitignore` 忽略。CMake 变量 `SR_DEPS_DIR` 指向该目录；依赖缺失时
只跳过 `srreader`，其他 CLI 仍可构建。

## 实现

新增：

```text
src/render/texture.*       SDL_Texture 加载/缓存
src/render/reader_scene.*  1280×720 场景绘制
src/reader/main.cpp        SDL 窗口、主循环、ImGui 面板、截图
tools/fetch_deps.ps1       依赖下载脚本
```

CMake 新增：

```text
sr_imgui     Dear ImGui + SDL2/SDL_Renderer backends
sr_render    texture cache + reader scene
srreader     reader executable
```

场景绘制：

- 从 UI pack 画 `sheet`、`score_frame`、`hit_lamp`、边框和谱号；
- 音符按 `x = 124 + (t_note - t_now)/294` 滚动，并裁剪到 `SheetP`；
- 音符字母按轨道索引叠加 `alphabet`（初版 y 偏移 59，待原版截图逐像素确认）；
- 分数数字和 5+10 气槽按 `ui.json` 的位置绘制；
- 谱号由 `ClefAnimation` 驱动，主循环按 30Hz 推进 `update(1)`；
- ImGui 面板可调时间、速度、气槽、分数，并手动触发 Perfect/Great/Good/Miss/Idle。

## 验证

构建：

```powershell
cmake -S . -B build-cmake -DSR_DEPS_DIR="$PWD/local/deps"
cmake --build build-cmake --config Release --target srreader
```

单帧截图：

```powershell
.\build-cmake\Release\srreader.exe --song data\songs\demo `
  --ui assets\ui\default --time 1.0 --clef 5 --screenshot out\reader_level5.bmp
```

结果：

- `out/reader_level5.bmp`、`reader_level0.bmp`、`reader_level6.bmp` 均为 1280×720；
- 谱号尺寸分别与 `116×320`、`64×174`、`126×348` 一致；
- 时间 1.0s 时，demo 的 A/S/D 音符分别落在 x≈391/691/991，字母叠加在符头上；
- 不截图的 ImGui 窗口运行 3 秒未退出，SDL2/ImGui backend 初始化正常。

截图是本地生成物，不提交；命令和结果记录在本文。

## 结论

- 30Hz 谱号反馈已经接入实际渲染循环；
- UI pack 和音符几何可以直接驱动窗口；
- SDL_Renderer 能作为短期验证后端，但不作为最终 OpenGL 3.3 方案。

## 未决

- 背景、标题、歌词、幕布尚未绘制；
- 音频时钟、输入判定、真实分数/气槽尚未接入；
- 原版 UI 的逐像素/逐帧对比尚未做；
- SDL_Renderer 的缩放过滤与最终 OpenGL 纹理过滤仍需对照原版；
- `srreader` 目前只读 Hard 谱面，难度切换尚未实现。

## 下一步

1. 用 `reader_level*` 截图和原版 SR03 截图做谱号/布局对比；
2. 加入背景帧、标题、歌词；
3. 接入音频时钟和真实判定，替换调试用的时间滑块；
4. 评估把 `sr_render` 的场景描述迁移到 OpenGL 后端。
