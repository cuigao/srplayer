# D-2026-12-26-13 视频后全量回归与 clone_original lead 微调

- 状态：完成
- 背景：视频完成后启动的 11 曲 × 3 profile Vision clean matrix 中，
  `clone_precise` 11/11 3147/3147 Perfect 通过；`clone_original` 使用旧
  profile lead=-35.7、phase -10 时 SR01 clean，SR02 出现 246P/1G
  （real_nonperfect：lane 15 tick 14369244，窗口 30ms，窗口距离
  13.435ms，超出 Perfect 13.333ms 约 0.102ms；audit 无 host overlap 证据）。
- 数据分析：
  - 旧 clean 数据（3147 notes）全部在窗口内或偏晚侧，early raw max -2.51ms；
    整体提前按键约 5~7.5ms 可把最差余量从 0.79ms 提到约 6~8ms。
  - 失败 SR02 的 early raw max -9.73ms，提前 5~7ms 预计可修复且保留余量。
- 候选测试（SR02 整曲）：
  - lead -30.7（提前 5ms）：247/247 Perfect，maxdist5.113ms，margin8.22ms，
    audit clean，late=0；
  - lead -28.7（提前 7ms）：247/247 Perfect，maxdist3.288ms，margin10.05ms，
    audit clean_with_nonfatal_host_gap，late=1。
  - 采用 `tools/vision/profiles/srvision_clone_original.json` lead_ms=-30.7。
- SR04 复测：首轮 host_stall（39ms present gap 覆盖按键，211P/1G）→
  重试 212/212 Perfect，audit clean，margin4.55ms。
- 最终全册回归（binary a8cfd27）：
  - clone_original（lead -30.7, phase -10）：11/11 曲 3147/3147 Perfect，
    0 Great/Good/Miss；min margin 0.431ms（SR06，maxdist12.90ms）；
    offset mean/std -20.922/11.44ms，range -70.75..+2.04ms；gaps>25=8，
    late=2（SR06/SR07），SR04/06/08 为 clean_with_nonfatal_host_gap。
  - original（lead -35.2）：11/11 曲 3147/3147 Perfect，gaps40，late1；
    offset mean/std -4.79/10.40ms。
  - clone_precise（lead -22, phase0）：11/11 曲 3147/3147 Perfect，gaps6，
    late0；mean/std +0.533/1.635ms，min margin 6.553ms。
  - 三 profile 合计 9441/9441 Perfect。
- 证据：`docs/evidence/logs/2026-12-26-regression-lead-retune.txt`、
  `out/video/regression_clean_matrix.log`、
  `out/video/regression_clean_matrix2.log`、`out/srv/regression_showcase*`。
- 备注：旧 profile lead -35.7 的基线文档保留为历史；当前 profile 与
  docs/specs/22、24、23、07、tools/vision/README 已更新为 lead -30.7
  的复测结果。clone_original 的 min margin 仍受宿主逐帧调度抖动影响
  （SR02 已从失败变为 8.22ms 余量；全册最小变为 SR06 的 0.431ms）。
