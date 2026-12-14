# D-2026-12-14-14 Free Play 结果覆盖层（F3）

- 状态：完成
- 关联：`tasks/freeplay-flow.md`、`specs/21`
- 上一步：`D-2026-12-14-13` F2

## UI pack

新增可选布局与精灵：

```text
layout.continue_count  240, 60, 800, 227
layout.continue_info   232, 240, 816, 426
sprites.continue_count 1x12 cells 800x227
sprites.continue_info  816x426
```

- `UiPack` 增加 `continueCount` / `continueInfo`，缺省值就是原版 rect；
- `layout_bridge` 识别 `continue_count` / `continue_info`；
- `srvalidate` 检查 rect 与 `continue_count` 网格。

`tools/generate_default_ui.py` 生成项目自有：

- `continue_count.png`：CONTINUE + 9..0 + GAME OVER，共 12 帧；
- `continue_info.png`：`(Y/N)`；
- `caption_auto/demo.png` 改为 1x2 帧（0=文字，1=空白），用于 0.5 s 闪烁。

## 渲染

`ReaderView` 增加：

```cpp
bool overlayVisible;
int overlayFrame;   // 0..11
int captionMode;    // 0/1/2
int captionFrame;   // 0/1
```

`drawReader` 末尾新增：

- `drawCaption`：`drawCell("caption_auto|demo", captionFrame)`
- `drawContinueOverlay`：
  - `drawCell("continue_count", overlayFrame)`
  - `drawNamed("continue_info")`

z 序：HUD → 帧 → caption → Continue 覆盖层。

## main 接入

- 每帧从 `flow.status()` 同步 `overlayVisible/overlayFrame`；
- `captionMode = autoFree`（1/2），`captionBlinkTicks += deltaTicks`，
  `captionFrame = (ticks / 15) & 1`；
- 重置/重试/难度切换时清 overlay、caption 与 blink 计数。

## 验证

```text
srvalidate --ui assets/ui/default
  errors=0 warnings=0
all 10 tests ok
```

无音频 smoke：

```text
--intro 0 --time 7.9 --gauge 59  → flow: done, result 0
--intro 0 --time 7.9 --gauge 20  → flow: done, result 1
--auto-free 1                    → caption AUTO 闪烁
```

## 下一步

F4 剩余：`--anime`、`--word`（像素级字号/行数），可按需暂缓。
