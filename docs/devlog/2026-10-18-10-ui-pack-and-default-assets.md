# D-2026-10-18-10 UI Pack、原版 UI 导入与 default UI

- 状态：完成（精确视觉对比待做）
- 关联阶段：Phase 0/3
- 关联规格：`specs/09-ui-pack-format.md`
- 关联决策：`ADR-0005`

## 目标

建立 UI pack 抽象，让渲染器只依赖 `ui.json` + 纹理，不硬编码原版贴图。

先导入原版 UI 作为本地黄金参考，再提供项目自有 default UI。

## 实现

新增：

```text
src/ui/ui_pack.h/.cpp          ui.json 加载、图片尺寸校验
src/import/ui_import.h/.cpp    原版 UI 提取
schemas/ui.schema.json         UI pack schema
tools/generate_default_ui.py   default UI 生成脚本
assets/ui/default/             项目自有 UI
```

CLI：

```text
srimport --ui --game <GAME_DIR> --out <UI_DIR>
srvalidate --ui <UI_DIR>
```

## UI pack 契约

- 画布 1280×720；
- 判定线在 SheetP 内 x=124；
- 五线谱 267,450,1013,270；
- 分数面板 0,450,267,270；
- 判定灯 392,450,39,45；
- 音符 41×99，5×2；
- 分数数字 18×29，1×10；
- 大圆 34×38，1×7；
- 小圆 15×17，1×2；
- 幕布 1280×24，1×3。

`ui.json` 还包含：

- `note_geometry.y_by_column`；
- `note_geometry.sprite_by_column`；
- 9 位分数坐标；
- 5 大 + 10 小气槽坐标；
- 动画帧数、歌词字体、tint。

## 原版 UI 导入

```text
textures=15
errors=0
warning: optional sprite 'frame_bottom' is missing
```

已提取：

```text
sheet.png
note.png
hit_lamp.bmp
score_frame.png
score_digits.png
gauge_big.png
gauge_small.png
frame_top.png
frame_left.png
frame_right.png
clef.png
curtain.png
caption_auto.png
caption_demo.png
alphabet.png
```

`frame_bottom` 在原始 UI 中没有独立纹理，先允许缺失并 warning，等待视觉对比阶段确认原版如何绘制底边。

原版 UI pack 只保存在本地，不提交。

## default UI

`tools/generate_default_ui.py` 生成：

- 纸面五线谱；
- 简洁音符头/符干；
- 发光判定灯；
- 深色分数面板；
- 七段数字；
- 7 帧/2 帧气槽；
- 边框、谱号、幕布、AUTO/DEMO；
- 30 键字母贴图。

校验：

```text
srvalidate --ui assets/ui/default
errors=0 warnings=0
```

default UI 的布局、sprite 尺寸、帧数与 `ui.json` 契约一致；渲染器只需切换 pack 名称。

## 结论

- 原版 UI 与 default UI 共用同一套数据契约。
- 原版 UI 可用于后续逐像素对比；default UI 可提交、可分发给没有原版素材的用户。
- 目前还没有做原版截图/像素 diff，精确视觉对比是下一步。

## 未决

- `frame_bottom` 原版绘制方式。
- 原版纹理过滤/alpha 混合。
- 原版歌词字体/字号/颜色/淡入淡出。
- 原版幕布/标题/背景转场的精确时间轴。
- 原版 UI pack 的 localized 覆盖规则。

## 下一步

- 渲染器接入 UI pack。
- 运行原版并截图，做静态布局和动画对比。
- 根据对比结果调整过滤、alpha、坐标、字体。
