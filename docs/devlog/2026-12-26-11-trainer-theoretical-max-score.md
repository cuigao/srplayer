# D-2026-12-26-11 训练器面板显示理论最高分

- 状态：完成
- 需求：在 Trainer 面板顶部附近显示当前曲目/难度的理论最高分。
- 实现：
  - `RhythmJudge::load()` 计算整曲全 Perfect 理论最高分并保存；
    规则与 `tools/analysis/srplayer_max_score.py` 一致：初始 score=0、
    gauge=20；手动 Perfect 连击 `min(streak+1, 10)`，基础分
    `20*streak+15`，判分前 `gauge==59` 时 +96；Auto 不加分、不改变
    Perfect 连击、只加气槽；上下限同 `applyGrade`。
  - `RhythmJudge::theoreticalMaxScore()` 暴露给界面；在难度切换
    `judge.load()` 后自动更新；不影响 `setAllAuto` / 调试初始值。
  - `src/reader/main.cpp` Trainer 面板顶部 `Flow` 行下方显示
    `Theoretical max: <score>`（Difficulty 上方）。
- 验证：
  - `tests/rhythm_judge_test.cpp` 新增 4 个用例：10 手动 Perfect=1250；
    40 手动 Perfect=7796（含首次满槽 +96）；39 Auto + 最后 1 手动=131；
    Easy 边界 lane 0 为 Auto=0 / Hard 同 Note=35；
  - 构建 `srplayer` 与 `rhythm_judge_test` 通过，测试输出 ok；
  - `docs/specs/25-theoretical-max-score.md`、`README.md` 补充说明。
