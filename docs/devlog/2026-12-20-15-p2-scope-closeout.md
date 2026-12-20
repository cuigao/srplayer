# D-2026-12-20-15 P2 范围收口：回放对比、菜单渲染后端与窗口生命周期

- 状态：完成（文档/清单收口；无运行时代码改动）
- 关联：`specs/09`、`tasks/clock-chain.md`、`roadmap.md`
- 关联记录：`D-2026-12-14-20`、`D-2026-12-15-01`、`D-2026-12-15-03`、
  `D-2026-12-20-07`、`D-2026-12-20-14`

## 1. 回放对比测试（B4 [~] 闭合）

`flow_compare.py` 已完成原版实跑对照：

- 失败/Continue：`flow_detour2.log` vs `clone_fail.csv` → state 序列
  `[3,4,6,5]` 对齐、continue 帧 0..11、总跨度 13.984 s vs 13.814 s（容差内）、
  result 1 一致（`D-2026-12-15-01`）；
- CLEAR/AutoFree：`D-2026-12-15-03` → state `[1,2,3,4,5]`、result 0、
  gauge/score 59/0 一致；
- ABORT：state `[1,2,3,5]`、result 2、skip 1、gauge 20；路径矩阵
  38/40 变体（30/60/144、jitter、ABORT/CLEAR/FAIL/RETRY）均 0 失败
  （`D-2026-12-15-03`、`D-2026-12-17-01`）。

结论：原版实跑 + `flow_compare.py` 回放对比已完成，`tasks/clock-chain.md`
B4 该项改为 `[x]`。

## 2. 菜单渲染后端（2.2 范围确认）

- 菜单（Title / Song Select / Option）使用 SDL2 Renderer + UI pack 纹理
  （`screens`/`cfg_back`/`cfg_parts`），已通过 `D-2026-12-20-14` 原版截屏回归；
- Reader 的 `--renderer gl` 为演奏画面可选后端（`OpenGL 3.3`）；
- 菜单 GL 后端不是现有需求：原版菜单本身为软件 framebuffer/D3D9 单 quad，
  与 Reader 渲染路径解耦；现有 SDL 菜单输出已逐像素对齐。若未来需要菜单 GL，
  应新建独立菜单渲染抽象，不作为本轮遗留缺陷。

## 3. `srplayer` 单窗口复用（2.3 延后决定）

- 当前菜单与 Reader 为顺序窗口生命周期（`D-2026-12-20-07`），单进程单 exe；
- 复用同一 SDL/ImGui 上下文需要跨模式迁移状态、音频/纹理/UI pack 生命周期，
  属于架构优化，无用户可见缺陷或性能问题；延后，不在本轮引入回归风险。

## 4. 路线图清理

- Phase 0 “原版 UI 逐像素/逐帧精确对比”改为 `[x]`（20 原版捕获 + 7 菜单截图）；
- Phase 2 已闭合验证项（气槽归零/Continue/Auto 计分、判定边界/分数日志）改为
  `[x]`；音频缓冲/输入延迟已测、输出延迟回环保持 `[~]` 阻塞；
- 当前未决列表移除已完成项（Free Play CLEAR/ABORT trace）。
