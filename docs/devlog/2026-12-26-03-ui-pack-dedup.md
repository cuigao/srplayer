# D-2026-12-26-03 UI pack 下拉重名去重

- 状态：完成
- 问题：reader 调试窗口的 `UI pack` 下拉出现两个 `original`（`default`
  之外）。枚举逻辑同时扫描 `assets/ui`、`build/ui`、`local/ui`，显示名
  直接取目录名；本地 `assets/ui/original`（当前正式导入）与
  `build/ui/original`（2026-10-18 旧导入残留，旧 `ui.json` 4.5KB、无
  `layout.json`）目录名相同，因而重名。
- 修复（`src/reader/main.cpp`）：
  - 按目录名去重，同名只保留一个下拉项；
  - 优先保留当前已加载的 `uiPack.root`；否则按扫描顺序优先靠前根目录
    （`assets/ui` > `build/ui` > `local/ui`）；
  - 每个根内按目录名排序，保证下拉顺序稳定；
  - 被跳过的重复目录打印 `skipping duplicate UI pack: <path>` 到 stderr；
  - 同步删除本地旧的残留目录 `build/ui/original`（build/ 被 gitignore，
    非构建产物，删除后仅剩 `assets/ui/original` 与 `assets/ui/default`）。
- 验证：`cmake --build build-cmake --config Release --target srplayer`
  构建通过；无判定/视觉演奏器逻辑改动。
