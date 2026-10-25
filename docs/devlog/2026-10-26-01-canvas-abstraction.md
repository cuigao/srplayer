# D-2026-10-26-01 渲染后端抽象（第一步）

- 状态：完成（重构，行为不变）
- 关联阶段：Phase 3（OpenGL 后端前置）
- 关联决策：`adr/0001-cross-platform-stack.md`
- 关联规格：`specs/05-rendering-and-layout.md`

## 背景

最终栈要求 OpenGL 3.3，但读谱器的绘制代码直接调用 `SDL_Renderer`。
先把绘制面抽出一层，再替换实现，避免一次性大改。

## 发现：绘制原语只有三个

读谱器用到的全部绘图操作：

```text
fillRect          填充矩形
copy              贴纹理（带 RGB 调色 + alpha）
setClipRect       裁剪矩形
```

`reader_scene.cpp` 里没有画线、画圆，也没有其它状态操作。这让抽象成本比预想低很多。

## 实现

新增 `src/render/canvas.h` / `canvas.cpp`：

```cpp
class Canvas {
    virtual void fillRect(const SDL_Rect&, SDL_Color) = 0;
    virtual void copy(const Texture&, const SDL_Rect* src, const SDL_Rect& dst, SDL_Color) = 0;
    virtual void setClipRect(const SDL_Rect*) = 0;
};
class SdlCanvas : public Canvas { ... };
```

`reader_scene.cpp` 的 `SDL_Renderer*` 参数全部改成 `Canvas&`，
`drawReader(Canvas&, ...)`。

## 一个差点漏掉的细节

第一版 `SdlCanvas::copy` 只设置了 alpha mod，结果分数前导零从"暗"变成"亮"。
原因是原来的 `drawTexture` 还会 `SDL_SetTextureColorMod(r,g,b)`——前导零遮罩
依赖 RGB 调制，不只是 alpha。

修正为 `copy(..., SDL_Color)`，SDL 后端同时设置 color mod 与 alpha mod。

## 验证

同一时间点、同一配置的截图与重构前**逐字节相同**：

```text
srreader --song data/songs/SR03 --ui assets/ui/original --no-audio --time 35.4 --language cn --screenshot ...
max diff 0, mean 0.000
```

同 build 连续两次渲染也完全一致（渲染是确定性的），说明这套对比方法可用。

## 下一步

在 `Canvas` 上实现 `GlCanvas`：GL 3.3 上下文 + 单着色器四边形批处理 + 纹理上传，
通过 `--renderer gl` 切换，默认仍用 SDL。
