# D-2026-12-28-15 Win3.1 worktree 迁移与主线 release 子目录

- 状态：完成；主线 `master`
- 将 Win3.1 worktree 的本地忽略数据迁移到主线：
  - `out\win31`、`archive\win31_deps`、`release\win31` +
    `release\srplayer-win31-ede90a3.zip`；
  - `local\win31`、`local\tools\dosbox-x`、`local\tools\watcom`、`local\tmp`；
  - 迁移前确认 `master` 已完整包含 `port/win31`（tree 无差异、无未合并提交）。
- 调整主线发布目录：`srplayer_release.ps1` 默认 `RELEASE_DIR=release\mainline`，
  `srplayer.env.example` 与 `srplayer_common.ps1` 同步；已有主线发布产物
  移入 `release\mainline\`。主线发布仅清空并重建 `release\mainline`，
  保留 `release\win31` 与 Win3.1 release zip。
- 验证：`srplayer_release.ps1 --no-build` 成功发布到 `release\mainline`
  （66 文件 / 6.25MB），`release\win31\SR.EXE` 哈希前后一致；
  主线重新生成 `out\win31\dosbox-x.generated.conf`，路径指向主线；
  `check_library.py`、Win3.1 单元测试、release payload 校验通过。
- 删除已合并的 `port/win31` worktree 与分支。
