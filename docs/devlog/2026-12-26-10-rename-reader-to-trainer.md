# D-2026-12-26-10 界面名称 Reader → Trainer

- 状态：完成
- 背景：`Reader` 是早期读取谱面/素材时的历史名称，现在程序已包含完整
  曲目选择、演奏、判定统计与训练器功能，界面统一使用 `Trainer`（训练器）。
- 修改（仅用户可见名称，保留内部模块名与兼容参数）：
  - Reader 窗口标题 `Symphonic Rain Reader` → `Symphonic Rain Trainer`；
  - ImGui 训练面板标题 `Reader` → `Trainer`；
  - 返回菜单状态 `reader exited: N` → `trainer exited: N`；
  - 帮助文案与 README/GETTING_STARTED/specs 当前说明统一为 Trainer/训练器；
  - 新增 `--trainer-arg`；旧 `--reader-arg` 保留为兼容别名；
    `srplayer_start.ps1` 改为传递 `--trainer-arg`；配置模板/自检脚本同步。
- 未改：`src/reader/main.cpp`、`ReaderView`、`runReaderApp`、`--reader`
  等内部/历史标识，避免大面积重命名和回归风险；`srplayer` 内部分场景
  trace 仍记录 `scene.enter reader` 供既有测试使用。
- 验证：`srplayer` Release 构建通过；`player_selftest.py` 覆盖
  `--trainer-arg` 转发、旧 `--reader-arg` 兼容与缺失值报错；
  `continuous_app_verify.py` 更新状态断言；其余 `--reader-arg` 调用由
  兼容别名覆盖。
