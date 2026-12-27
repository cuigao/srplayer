# flavors · 平台趣味移植

`flavors/` 存放各平台的趣味移植（fun ports）。它们：

- **不追求精确复刻/时间线精准**，重点是把核心玩法带到特殊平台；
- **不修改主线运行时代码**，默认不进入根 CMake 构建；
- 跟随主线前进：以主线 `srimport`/标准歌曲包 **`sr-song/1`** 作为输入契约；
- 每个平台目录自包含源码、资源导入器、构建/部署脚本和完整文档。

## 平台列表

| 平台 | 目录 | 状态 | 执行器/工具链 |
|---|---|---|---|
| Windows 3.1 | [`win31/`](win31/README.md) | 可编译可导入；VM 安装按文档本地准备 | Open Watcom Win16 NE / DOSBox-X（86Box 备选） |

## 新增平台约定

```text
flavors/
  README.md
  <platform>/
    README.md
    docs/
      01-architecture.md
      02-dev-environment.md
      03-runtime-environment.md
      04-build.md
      05-deploy-run.md
      06-importer.md
      07-testing.md
      08-maintenance.md
      ...平台特有文档（例如美术风格）
    importer/
    src/
    build/
    runtime/
    scripts/
    tests/
```

- 平台代码只放在 `flavors/<platform>/`；不要在主 `src/` 中加入平台条件分支。
- 资源导入器接受 `sr-song/1` 歌曲包（原版/LinOuyang 曲目先用主线 `srimport` 归一化）。
- 生成物、虚拟机镜像、原版素材放 `out/` / `local/`（均已 gitignore）。
- 开发可用独立 worktree/分支（例如 `port/win31`），完成里程碑后及时合回 `master`。
- 每个平台文档写清：开发环境、运行环境、构建、部署、运行、限制、测试方法。
- 低色彩/复古风格化经验在各平台 `docs/art-style.md` + `docs/art-log/` 中持续记录；
  成熟后可在本 README 汇总跨平台通用规则。
