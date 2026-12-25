# D-2026-12-26-08 Release 源差异与 SR10 clone 复测；时序/判定文档更新与 vision 修正摘要

- 状态：完成
- 关联：`docs/specs/22-timing-model.md`、`docs/specs/23-core-rhythm-mechanics.md`、
  `docs/specs/24-vision-verification-summary.md`、
  `docs/diagrams/timing-model.mmd/.svg`、
  `docs/evidence/logs/2026-12-26-release-source-compare-and-sr10-clone.txt`

## 1. Release 与旧仓库源对比（Steam vs archive）

- `assets/ui/original`：41/41 文件字节级一致（39 纹理 + ui.json +
  layout.json）；Game.pak / Game_Cn.pak 在两个游戏目录哈希相同。
- `data/songs`：同一 11 首可玩 ID；`demo` 8/8 相同；`Key.pak`/音频/样本一致。
  新源每曲多 21 个文件（15 张 ko/ru/vi 本地化 bg + 3 个 lyrics +
  3 个 Anime source）；`song.json` 只在 lyrics 映射新增 ko/ru/vi；
  zh/cn 译文更新、Anime 注释乱码修复为日文；SR02/SR05/SR07/SR10/SR12
  的 `bg/anime.json` 由 `songbg_en.png` 改 `songbg_zh.png`（旧导入用
  `--language en` 默认，新导入用 `--language zh`）。
- **唯一谱面差异**：SR10 `chart/hard.csv` 新源少一行
  `3735525,42.352891,flut1002,e,,`（旧 255 notes → 新 254 notes）；
  `source/song.txt` 同样缺少该行。全部 release 歌曲包
  `srvalidate` errors=0 warnings=0。

## 2. Release SR10（254 notes）clone 复测

只测 clone（original 版本未通关 SR10，按要求不测）：

| profile | 启动相位 | 判定 | min Perfect 余量 | offset mean/std | score/result | audit |
|---|---:|---:|---:|---:|---|---|
| clone_original | `--start-phase-ms -10` | 254/254 Perfect，0G/G/M，late0 | 3.68ms（maxdist9.65） | -23.43 / 9.65ms | 74350 / 0 | clean（1 非致命 gap） |
| clone_precise | 默认锁相 0 | 254/254 Perfect，0G/G/M，late0 | 8.14ms（maxdist5.19） | +0.03 / 1.62ms | 74350 / 0 | clean（1 非致命 gap） |

旧 255-note SR10 基线 min margin 为 3.84 / 8.22ms（score74661），新源
结果与其接近。测试用 `out/srv/sr10_release_stage` 副本 + 临时 wrapper
修改 verify 的 ROOT，未改动仓库 `data/songs` 或 `release/` 内容。

## 3. 文档审视结论与更新

- **`specs/22-timing-model.md`**：新增 §1.2 当前最终口径（三 profile 固定
  参数、clean 全册 9441/9441 结果、启动相位语义/phase -10 选择、可配置
  判定窗口、latency 参数区分、误差分解）；新增 §2.5 当前最终多时钟协同
  时序图（含锁相、1kHz poll、回调锚点、DXGI Present、fit_x/h30）；
  §4 标注 matrix_v2 历史口径，新增 §4.6 最终 clean 矩阵/stall 审计/
  SR05 lead sweep/Release SR10 复测；结论补充 8–10。
- **`specs/03-rhythm-rules.md`**：修正“早于窗口按键被忽略不扣分”的矛盾
  （无候选 keydown 仍进 Miss 路径）；修正 `[lo,hi]` 约10ms 误记
  （10ms 是音频量子，legacy 窗口 30/40ms）；补可配置阈值/scan pad、
  startup phase 不改判定窗口、链接最终验证摘要。
- **`specs/17-mechanisms.md`**：新增 §0 2026-12-26 状态注记，将 MusicTimingMode、
  DInput/输入延迟、空按/lane 规则、判定窗口/阈值、cached-now、全屏/滤镜、
  输出延迟等原“未确定”项标为已闭合/仍开放并附证据。
- **`specs/18-clock-loops.md`**：文首加 2026-12-26 注记（当前多时钟口径以
  specs/22/24 为准）；修正 C1 `JudgeWindow` 的 10ms 误记。
- **`specs/04-audio-clock-and-frame-modes.md`**：新增 2026-12-24/25 当前
  实现补充（1kHz QPC poll、AudioClock 回调锚点、DXGI LastPresentTime、
  startup phase lock 与 input/output latency 区分、最终 profile/全册）。
- **`tools/docs/render_diagrams.ps1`**：改为自动枚举 `docs/diagrams/*.mmd`
  （原硬编码 6 个图名遗漏扩展）。
- **`docs/diagrams/README.md`**：补齐全部图索引并加入新的 timing-model。
- **`docs/diagrams/timing-model.mmd/.svg`**：新增多时钟协同时序图（音频流/
  回调锚点/30Hz heartbeat 锁相/60Hz Present/DXGI 抓屏/推理/tracker OLS
  fit_x/scheduled trigger/Interception、原版/clone legacy/clone precise
  三路输入到统一判定与计分）；已用 mermaid-cli 渲染 svg。

## 4. 新增文档

- **`docs/specs/23-core-rhythm-mechanics.md`**：核心音游机制详解（时间基/
  谱面/显示/输入扫描/三路径/启动相位/判定距离与等级/空按/分数/气槽/
  Auto/典型反直觉 FAQ/最终验证效果/风险）。
- **`docs/specs/24-vision-verification-summary.md`**：Vision 验证问题与修正
  摘要（方法/指标口径、12 项问题/根因/修正/效果总表、最终 clean 矩阵、
  SR05 lead sweep 细化、Release SR10 复测、剩余风险、证据与提交索引）；
  并在 `specs/07-validation-and-debugging.md` 与 `tools/vision/README.md`
  增加指向该摘要的链接。

## 5. 验证

- 文档链接/路径检查；`tools/docs/render_diagrams.ps1` 重新生成全部 7 张
  SVG（含 timing-model.svg）成功；
- 未改 C++/Python/视觉演奏器运行时；已有验证结果与基线不受影响；
- 新增 evidence 与 devlog 已归档，`docs/devlog/INDEX.md` 更新。
