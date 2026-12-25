# D-2026-12-26-01 同版本三 profile 全册全 Perfect 与性能口径 stall 审计

- 状态：完成（clone_original / clone_precise / original 均为 3147/3147
  Perfect，0 Great/Good/Miss；同一运行时版本 b99188b）
- 关联：`docs/evidence/logs/2026-12-26-clean-full-suite.txt`
- 上游：`D-2026-12-25-05`（h30+fit_x）、`D-2026-12-25-06`（启动锁相/窗口配置）

## 1. 固定版本与配置

- 运行时源码基于 `b99188b`；本轮只新增/调整 analysis 工具，未改运行时行为；
- `clone_original`：固定 `--start-phase-ms -10`（逐曲一致）；profile lead -35.7/h30；
- `clone_precise`：默认启动锁相（偏移0）；profile lead -22/h30；
- `original`：固定 profile 不变；
- 三套均固定音频设备，不改参数；一条 run 对应完整曲目。

## 2. 锁相相位选择

- phase0：SR01 235/235 Perfect（余量5.78ms），但 SR02 全曲出现
  2 Great（同一 tick lane16/18，窗口距离13.44ms，仅超阈值0.11ms）；
- phase -10：SR01 235/235、SR02 247/247、SR10 255/255 Perfect；
- 选择 phase -10 作为 clone_original 固定启动参数，再跑全册。

## 3. Stall 审计口径调整

初版严格口径把“任何 >25ms gap 覆盖 key hold”都判 host anomaly，即使
全 Perfect；SR04 两次 212/212 Perfect 但因非致命 gap 触发停止。按用户
后续指示改为性能口径：

- 全 Perfect run 即使包含非致命 host gap 也接受（verdict=
  clean_with_nonfatal_host_gap）；
- 只有 non-Perfect 且存在 gap/key hold/trigger/phase trace 异常证据时
  判 host_stall 并重试；
- 不完整/异常退出判 incomplete；
- 无 stall 证据的 non-Perfect 判 real_nonperfect，不静默重试。

## 4. 全册结果（每条曲线用同版本/固定参数）

### clone_original（固定 phase -10）

- 11/11 曲全 Perfect，**3147/3147 Perfect，0G/0Good/0Miss，late=0**
- 可见 >25ms gap 共13次，均未造成失分；最小 Perfect 余量 SR04=0.79ms
  （窗口距离12.54ms），其余1.4–9.4ms；各曲 offset mean -30.54..-22.12ms
- 崩溃恢复：SR01–SR03 为重启前有效轮次，SR04–SR12 为重启后有效轮次；
  均使用同一二进制、同一 profile、同一 phase 参数
- 运行中曾因实际机器死机中断 SR04，已保留/恢复有效结果

### clone_precise（默认锁相0）

- 11/11 曲全 Perfect，**3147/3147 Perfect，0G/0Good/0Miss，late=0**
- offset mean +0.608ms、std1.694ms、min/max -7.65/+5.73ms，
  最小 Perfect 余量 SR05=5.68ms；5次可见>25ms gap，均未影响 Perfect
- 全册在重启后同一次 clean_matrix 会话内连续完成

### original（固定 profile）

- 11/11 曲全 Perfect，**3147/3147 Perfect，0G/0Good/0Miss，late=0**
- original.log 解析 offset mean -4.533ms/std10.132ms、范围
  -37.46..+24.98ms（不同坐标口径，不能直接与 precise±13.333比较）
- >25ms 视觉 gap 共35次（SR09 8次、含3次 key 期间，均未失分）
- SR07 首次 SR.exe 启动自身以 0xC0000005 崩溃（23s，未判定），保留
  SR01–SR06 后重试 SR07–SR12 全部 Perfect；最终有效集合3147/3147

## 5. 细化 lead sweep（SR05，414 notes，同一版本）

在完整全册结果之后继续做了晚侧细化（clone_original 固定 phase -10；
original 沿用相同固定 profile，-25/-35/-45 复用 pilot，新增 -40/-50）：

| lead_ms | clone_original (phase -10) | original |
|---:|---|---|
| -25 | 414P / 0G，off mean -16.90ms | 414P / 0G，off mean +4.79ms |
| -35 | 414P / 0G，off mean -23.57ms | 414P / 0G，off mean -4.82ms |
| -40 | 413P / 1G，off mean -28.71ms | 414P / 0G，off mean -9.87ms |
| -45 | 356P / 58G，off mean -37.34ms | 389P / 25G，off mean -14.80ms |
| -50 | 292P / 122G，off mean -41.56ms | 330P / 84G，off mean -19.82ms |

- 至 -50ms 仍只有 Perfect/Great，0 Good/Miss；劣化先表现为 Great；
- clone_original 在 -40 开始出现 1G，-45 为 58G、-50 为 122G；
  original 直到 -40 仍全 Perfect，-45 为 25G、-50 为 84G；
- 两者均值随 lead 近似线性向晚移动，std 仍约 10ms（clone 因窗口相位
  在 -25 约13.15ms、其余约10–13.6ms），lead 只平移分布不压抖；
- clone_original 的劣化起点更早、斜率更陡，符合其 30Hz tick/窗口量化
  更窄的机制；定性支持窗口模型同源但容错不同；
- 该 sweep 仅 SR05 单曲、单次、晚侧；早侧（如 -15）与 Good/Miss 段仍待补。

## 6. 工具与验证

- `tools/analysis/srvision_matrix.py`：新增 `--clone-start-phase-ms`，固定
  传给每个 clone collect；
- `tools/analysis/srvision_stall_audit.py`：性能口径 stall 审计（不完整 /
  host_stall / real_nonperfect / clean_with_nonfatal_host_gap）；
- `tools/analysis/srvision_clean_matrix.py`：逐曲跑矩阵并审计，出问题立即
  停下并报告；
- py_compile 通过；运行时源码未再改动；此前 16 C++ tests + srjudge_test +
  fixture --pixel overall OK 适用。
