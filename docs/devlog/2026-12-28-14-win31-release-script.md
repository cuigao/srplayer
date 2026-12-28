# D-2026-12-28-14 Win3.1 无素材发布包与发布脚本

- 状态：完成；分支 `port/win31`，合回 `master`
- 目标：发布预编译 Win3.1 程序、宿主机导入器与导入/运行脚本，不含任何原版资源。
- 新增 `flavors/win31/scripts/release.ps1`：构建（或 `-SkipBuild` 复用）
  `SR.EXE` 并校验 MZ/NE；清空重建 `release/win31/`；白名单复制
  `payload/` 与 `importer/`/`tools/`/`LICENSE`；写入 `SHA256SUMS.txt`；
  `-Zip` 生成 `release/srplayer-win31-<sha>.zip`；禁止资源扫描
  （`SONGS/`、`*.DAT`、`*.WAV`、图片、`*.7z/*.zip`、驱动/安装包等）。
- 新增 `flavors/win31/payload/`：
  - `README.md`（发布说明：依赖、导入、运行、键位、版权）；
  - `scripts/import_library.ps1`（`sr-song/1` 目录集合 -> deploy，
    复制发布包自带 `SR.EXE`，`-UiDir` 可选）；
  - `scripts/import_song.ps1`（单曲模式，移除 `LIBRARY.INI`）；
  - `scripts/run.ps1` + `run_dosboxx.ps1` 兼容别名（自动查找 Win3.1/
    DOSBox-X 或参数指定，生成配置并启动；`-GenerateOnly`）；
  - `runtime/dosbox-x.conf.template`。
- 发布内容：`SR.EXE`（40,168 B）+ LICENSE + importer 4 py + presets/SR01.json
  + tools/art_style.py/check_library.py + 4 个脚本 + 模板 + README +
  SHA256SUMS，共 15 文件约 110KB。
- 验证：发布目录复制到临时路径脱离仓库后，`import_library.ps1`（demo、
  无 UI 走 fallback）导入成功且 `check_library.py` 0 errors；`import_song.ps1`
  单曲导入成功；`run.ps1 -GenerateOnly` 正确生成挂载配置；SHA256 全部通过。
- 文档：flavors/win31 README、docs/06、docs/07、payload README。
