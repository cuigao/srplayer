# D-2026-10-20-08 运行时 UI pack 切换

- 状态：完成
- 关联阶段：Phase 3
- 关联规格：`specs/09-ui-pack-format.md`
- 关联记录：D-2026-10-20-07

## 目标

在 Reader 面板直接切换 `assets/ui/default`、本地 `build/ui/original` 等 UI pack，
避免重启。

## 实现

- 扫描：
  - `assets/ui/*/ui.json`
  - `build/ui/*/ui.json`
  - `local/ui/*/ui.json`
- Reader 面板增加 `UI pack` 下拉框；
- 切换时：
  - 重新加载 `UiPack`；
  - 清空 `TextureCache`；
  - 更新 `ReaderView.ui`；
  - 更新 `options.ui`；
  - 保存用户配置。

`config.json` 的 `ui.pack` 支持相对路径，例如：

```json
{ "ui": { "pack": "build/ui/original" } }
```

## 验证

```text
srreader --song data/songs/demo --ui assets/ui/default --no-audio --screenshot ...
```

构建/截图正常；切到 original 时会重新加载对应纹理。

## 未决

- UI pack 名称重复时没有消歧；
- 切换 UI pack 时正在使用的纹理会重建，可能有一帧空白；
- 尚未做 original/default 逐像素差异评分。
