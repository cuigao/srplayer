# D-2026-12-26-02 ImGui Gauge 控件 ID 冲突修复

- 状态：完成
- 问题：reader 调试窗口内同时使用 `ImGui::PlotLines("Gauge", ...)` 与
  `ImGui::SliderInt("Gauge", ...)`；gaugeHistory 非空时两者同时可见，
  鼠标移到 Gauge 滑块触发 `Programmer Error: 2 visible items with
  conflicting ID!`
- 修复：`src/reader/main.cpp` 给曲线与滑块分别使用唯一 ID：
  - `PlotLines("Gauge curve##gauge_curve", ...)`
  - `SliderInt("Gauge##gauge_slider", ...)`
- 验证：`build-cmake --config Release --target srplayer` 构建通过；
  无运行时逻辑/视觉演奏器改动。
