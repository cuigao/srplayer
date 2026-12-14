# D-2026-12-14-18 UI pack 双套补齐与回退

- 状态：完成
- 关联：`reference/ui-pack-assets.md`、`specs/09`、`specs/15`
- 原则：`assets/ui/original/` 仍不入库

## 问题

- `default` 34 sprites，完整；
- `original` 31 sprites，缺：
  - `continue_count`
  - `continue_info`
  - `frame_bottom`
- 使用 original pack 时，Continue/GAME OVER 覆盖层为空白。

## 改动

### 1. importer 补 Continue

`src/import/ui_import.cpp` 增加：

```text
continue_count ← SongCount.png   cell 800×227  grid 1×12
continue_info  ← SongCountYN.png 816×426
```

`srimport --ui` 现在会导入 33 个贴图（原来 31）。

### 2. 渲染回退

`src/reader/main.cpp` 新增 `drawContinueFallback`：

- `continue_count` 缺失 → ImGui 文本：
  - CONTINUE
  - 9..0
  - GAME OVER
- `continue_info` 缺失 → `(Y/N)`
- 只画缺失的那一项，不覆盖已有贴图。

`src/render/reader_scene.cpp`：

- `frame_bottom` 缺失时用深色矩形回退。

### 3. 校验

`srvalidate` 对两个 Continue sprite 增加 optional warning：

```text
optional sprite 'continue_count' is missing
optional sprite 'continue_info' is missing
```

### 4. 文档

新增 `docs/reference/ui-pack-assets.md`：

- default/original 资产矩阵；
- 旧 original pack 需重新 `srimport --ui`；
- 不在 UI pack 内的视觉资产列表；
- fallback 行为。

## 验证

```text
srvalidate --ui assets/ui/default     errors=0 warnings=0
srvalidate --ui assets/ui/original    errors=0 warnings=3
srvalidate --ui out/tmp-ui-import     errors=0 warnings=1 (frame_bottom)

srimport --ui --game out/game-run --out out/tmp-ui-import
  textures=33，continue_count/info 均已导入
```

original pack 运行 smoke：

```text
layout: layout.json (13 widgets, id music)
renderer: SDL
```

无崩溃；Continue 使用 ImGui fallback。

## 注意

- `out/tmp-ui-import` 只是本地验证，不入库；
- `assets/ui/original/` 仍在 `.gitignore` 中；
- 重新导入 original pack 不会影响 default。
