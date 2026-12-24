# D-2026-12-24-06 全 SR 曲目闭环矩阵与跨曲目 profile 分析

- 状态：完成（全部 11 个可玩槽位导入并整曲测试；三套跨曲目 profile；
  未达到全部曲目 0 Great，已完成失败归因）
- 关联：`tools/vision/README.md`、`specs/07-validation-and-debugging.md`、
  `tools/vision/baselines/sr_all_v2_matrix.json`、
  `docs/evidence/logs/2026-12-24-srvision-all-songs-matrix.txt`
- 上游：`D-2026-12-24-05`（srvision 首次 SR01 闭环基线）

## 1. 范围与 profile 约束

- 全部 11 个可玩槽位用 `srimport` 导入 `data/songs/`（本地忽略）：
  SR01–SR10、SR12；其中 SR02/SR12 谱面相同，仍分别测试。
- 允许按目标/时钟模式使用不同 profile，但每套 profile 对全部曲目固定：
  - `srvision_original.json`：scheduled，`play_ofs_px=18`，`lead_ms=-35.2`，
    `schedule_horizon_ms=30`，`pre_lookahead=false`，hold 33.34ms，warmup10；
  - `srvision_clone_original.json`：scheduled，同 ofs，`lead_ms=-22.7`，
    horizon=22；
  - `srvision_clone_precise.json`：scheduled，同 ofs，`lead_ms=-19.0`，
    horizon=22。
- 新机制：单触发线（关闭 `x_pre` 分支）+ 预测过线时刻的 QPC 定时注入
  （独立高优先级线程）；玩家/目标进程高优先级 + timeBeginPeriod(1)；
  clone 新增 test-only 流式 `--live-judge-trace` 用于前缀扫描；原版选曲
  `--select-next` + chart tick 校验；矩阵脚本 `tools/analysis/srvision_matrix.py`。

## 2. 调参过程

- 首轮 v1（原版 lead -42；clone original -17；clone precise -17.5/horizon30）
  整曲矩阵 33 局：
  - 原版 9/11 曲有 1–7 个偏晚 Great（全部为 late outlier，系统性偏晚）；
  - clone original 10/11 全 Perfect，SR05 2 个偏早 Great（raw +18.98/+15.07ms）；
  - clone precise 5/11 全 Perfect，12 个 Great 多为边界或离散异常。
- v2 调整：
  - 原版 lead -42 → -35.2（提前约 6.8ms）：v2 剩 SR01 1 个孤立晚向 Great；
    同一 profile 单独复跑 SR01 曾 235/235 Perfect，证明非固定曲目偏差；
  - clone original lead -17 → -22.7、horizon 30→22：SR05 变 414/414 Perfect，
    但 SR06/SR08 各出现 1 个孤立晚向 Great；
  - clone precise lead -17.5 → -19.0、horizon 30→22：SR01/SR03 变全 Perfect，
    但仍有 13 个 Great/3147，集中在 +13.4..+20ms 的偏早边界和偶发晚向 outlier。

## 3. 第二轮矩阵结果（每 profile × 曲目 1 次完整整曲，共 9441 notes）

| profile | 全 Perfect 曲目 | Perfect | Great | Miss |
|---|---:|---:|---:|---:|
| original | 10/11 | 3146/3147 | 1 | 0 |
| clone_original | 9/11 | 3145/3147 | 2 | 0 |
| clone_precise | 5/11 | 3134/3147 | 13 | 0 |

- 所有 33 局均 0 Miss、result 0 clear、气槽 59（或运行结束状态正常）；
  所有全 Perfect 曲目分数等于该曲目满分。
- 失败明细：
  - original SR01：1 Great，delta -57.61ms，dist 37.6ms，触发帧 dt 16.17ms /
    infer 7.17ms 正常，schedule margin 3.06ms；孤立。
  - clone_original SR06：1 Great，offset -23.65ms；SR08：1 Great，
    offset -74.01ms；触发帧 dt 16.5–16.6ms、infer 7.0–7.1ms，实际注入与
    due 差 <0.01ms；均为孤立晚向窗口/时钟异常。
  - clone_precise：13 个 Great；多数为 +13.4..+20ms 偏早，触发集中在
    x=75/76、schedule margin 1.7–5.1ms（预测接近触发线时的像素步进量化）；
    另有个别晚向 outlier（SR08 -34.6ms，x=63 且回归速度 -127.7px/s 异常）。
- 结论：当前本机环境下没有任何单一跨曲目 profile 能稳定保证 11 曲全 Perfect；
  最接近为 original（10/11 曲全 Perfect、整矩阵 1 Great）与 clone_original
  （9/11 曲、2 Great）。失败为 1–2 个 note 的随机尾部，不是按曲目调参可
  系统性消除的固定偏差；按要求未做按曲目 override，保留分析证据。

## 4. 验证

- `srvision_tracker_test` 新增 `pre_lookahead=false` / `lead_ms` 单分支用例；
- 16 个既有 C++ 测试与 `srvision_tracker_test` 通过；
- `fixture_verify.py --pixel` overall OK（包含 smoke/pixel/fullscreen/fps144 等 19 个 section）；
- 全曲矩阵 33 局输出在 `out/srv/matrix_v2/`，汇总
  `tools/vision/baselines/sr_all_v2_matrix.json`。

## 5. 决定

- 保留三套 `srvision_*.json` profile 作为当前全曲矩阵 profile；旧
  `baseline.json`/`sr01_baseline.json` 保留为历史 SR01 基线。
- 不再以“固定阈值/提前量”继续追 0 Great；若要求严格全 Perfect，下一步
  应修复 clone precise 的事件时间戳/音频锚点映射抖动与减少宿主机调度
  异常，或把判定窗口改为可复现的固定时钟测试模式。
