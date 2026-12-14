# D-2026-12-14-19 原版 UI pack 重新导出

- 状态：完成（本地资产，不入库）
- 关联：`D-2026-12-14-18`、`reference/ui-pack-assets.md`

## 命令

```powershell
srimport --ui --game <GAME_DIR> --out assets/ui/original
```

`<GAME_DIR>` 为本地原版目录，不写入仓库。

## 结果

```text
ui_dir=assets/ui/original
textures=33
```

- `continue_count.png`（800×2724，1×12）已导入；
- `continue_info.png`（816×426）已导入；
- `layout.json` 保留，13 widgets；
- `srvalidate --ui assets/ui/original`：

```text
warning: optional sprite 'frame_bottom' is missing
errors=0 warnings=1
```

- `srreader --ui assets/ui/original` 失败路径 smoke 正常，无贴图加载错误；
- `assets/ui/original/` 仍被 `.gitignore` 排除，未进入 git。

## 当前资产

| pack | sprites | 备注 |
|---|---:|---|
| default | 34 | 项目自有，入库 |
| original | 33 | 本地导入，不入库；缺 `frame_bottom`（panel 自绘/可选） |
