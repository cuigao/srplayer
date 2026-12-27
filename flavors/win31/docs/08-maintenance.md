# 08 维护与主线跟随

## 契约

Win3.1 移植只依赖：

1. 标准歌曲包 `sr-song/1`（`song.json`、chart CSV、可选 audio/bg）；
2. 本目录自己的导入器/Player/文档。

它**不**链接主线 C++ 库、不调用主线构建产物、不修改根 CMake。
主线解析原版/LinOuyang 格式的变化由 `srimport` 吸收；Win3.1 侧只需
在需要时更新 `importer/win31_import.py` 对 `song.json` 新字段的读取
（或新增可选字段支持）。

## 分支与 worktree

- 开发分支：`port/win31`；
- worktree 示例（本项目实际使用）：`git worktree add local\worktrees\win31 -b port/win31`；
- 主 worktree 的 `master` 保持主线可独立开发和回归；
- 里程碑及时合并回 `master`（文档/工具链骨架、可玩版本、发布整理），
  不要把长期分支留太久；
- 主分支合并前检查：
  ```powershell
  git diff --check
  python -m unittest discover -s flavors\win31\tests -v
  powershell -NoProfile -ExecutionPolicy Bypass -File flavors\win31\build\build.ps1
  python flavors\win31\tests\check_exe.py
  ```
  确认未改动根 `CMakeLists.txt`/`src/`/`tools/analysis/` 等主线文件。

## 跟随主线的具体做法

1. 主线新增/调整 `sr-song/1` 字段或 `srimport` 输出：
   - 先确认主线 `schema/anime.schema.json`、`docs/specs/08` 等；
   - 只改 `flavors/win31/importer/win31_import.py` 的读取/校验；
   - 若新字段影响资源（例如新背景字段），补 importer 单测与 `06-importer.md`。
2. 主线修改判定阈值/评分（如果将来需要保持一致）：
   - 目前 Win3.1 固定简化阈值（13/53/107ms），写死在 `src/sr.h`；
   - 修改时同步 `docs/01-architecture.md`、`docs/08-maintenance.md` 和
     art/log 不涉及；不要反向要求主线适配移植。
3. 平台美术风格更新：
   - 稳定规则写入 `docs/09-art-style.md`；
   - 每次实验在 `docs/art-log/` 新增带日期的记录；
   - 若出现第二个低色平台，可把通用经验提升到 `flavors/README.md` 或
     `flavors/docs/low-color-art.md`，并保留 Win3.1 特有部分。

## 限制与后续路线

- 首版固定 640×480 16 色输出、320×240 内部画布；若需 256 色/更高分辨率，
  作为独立配置/分支实验，不要破坏 Standard VGA 默认路径；
- 后续可增加：选曲 UI、命中音效（短 WAV 混音）、歌词/立绘风格化、
  背景调色板研究、86Box 自动部署脚本、VM 内自动冒烟日志；
- 任何新增平台目录按 `flavors/README.md` 约定创建。
