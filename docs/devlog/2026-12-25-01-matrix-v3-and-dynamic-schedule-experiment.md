# D-2026-12-25-01 matrix_v3 precise 基线与长程动态调度负结果

- 状态：完成（保留 D-10/D-11 静态解；长程动态重排实验回退；保留 IME 焦点修复）
- 关联：`docs/evidence/logs/2026-12-24-matrix-v3-and-dynamic-experiment.txt`
- 上游：`D-2026-12-24-10`（precise 高频输入/回调锚点）、
  `D-2026-12-24-11`（LastPresentTime 帧时钟）

## 1. matrix_v3_precise 结果

用 D-10/D-11 默认精确配置（`lead_ms=-19`, `horizon=22`,
`use_present_qpc=true`）跑完 11 曲：

- **10/11 曲全 Perfect，3146/3147 Perfect，1 Great，0 Miss**；
- `matrix_v2` 修复前为 5/11、3134/3147、13 Great；
- 唯一 Great 在 SR10（+21.85ms 早），原因是轨迹单帧 `96,90,84,72`
  跳变导致预测被拉到立即注入；其余 10 曲均值在 +1.1..+3.4ms、std 2.4–5.0ms。
- 各曲明细见证据文件。

## 2. 长程动态调度实验（回退）

基于 SR10 的跳变案例实现：

- 每个 track 维护 schedule generation；
- 长程（60ms）先锁定，后续帧更新 `dueQpc`，旧事件保留为丢帧兜底；
- 新帧到来时 push 新 generation 事件，旧事件过期丢弃；
- `schedule_min_frames`、`schedule_update_epsilon_ms`、
  `schedule_max_update_ms`、`schedule_max_residual_px`；
- `xFit` 用回归拟合值代替最新量化像素参与预测；
- 模拟调度日志 `schedule_update`（old/new due、delta、x_fit）。

小样本（SR01 短前缀 66/66、SR10 前 115s 177/177、SR08 整曲 310/310，
std 2.4–3.1ms）看起来优于静态；但放大到全 11 曲后：

| 版本 | Perfect | Great | Miss | 全 Perfect 曲目 |
|---|---:|---:|---:|---:|
| matrix_v3 静态 D-10/D-11 | 3146 | 1 | 0 | 10/11 |
| v4 朴素逐帧更新 | 3085 | 62 | 0 | 0/11 |
| v5 xFit + max_update 8ms | 3133 | 12 | 2 | 3/11 |

失败分析：

- v4 早按 Great 的最后一次 `schedule_update` delta 多为
  `-12.6..-23.3ms`，对应 x 单帧跳变（如 `86→74`）或捕获帧 `dt>25ms`；
- v5 已用 `xFit` 与单步上限 8ms，仍出现 +15..+21ms 早按、-17/-38ms
  晚按以及 2 个 Miss；
- 根因是 30Hz 渲染/30Hz 视觉量化 + 偶发掉帧使回归速度在像素阶跃上
  不稳定；长程预测窗口把这些速度估计误差转化成 dueQpc 偏移；
- 静态短窗口（horizon22）只依赖最近 1–2 帧，虽不能防卡顿但误差显著更小，
  在当前本机环境优于动态长程方案。

因此回退所有动态调度源码与 profile 改动，保持 D-10/D-11 默认；保留
`schedule_update`/generation 设计记录供后续若改用更稳健跟踪器
（如多模型/鲁棒速度估计 + 帧丢失检测）再评估。

## 3. 输入焦点/IME 修复（保留）

诊断 clone_original 时发现本机中文 IME/输入上下文会让目标前景线程收到
`VK_PROCESSKEY`/composition 而非 SDL `WM_KEYDOWN`；precise poll 因直接读
`GetAsyncKeyState` 不受影响，clone legacy 则 judge=0。

在 `tools/analysis/srvision_verify.py::focus_window` 增加：

```python
hkl = user32.LoadKeyboardLayoutW("00000409", 0x1)
user32.PostMessageW(hwnd, 0x0050, 0, ctypes.c_ssize_t(hkl))  # WM_INPUTLANGCHANGEREQUEST
```

修复后 clone original 短测恢复 21/21、66/66 Perfect；临时的
`SR_READER_KEY_DEBUG` 日志已从 reader 源码删除并重建。

## 4. 验证与提交

- `srvision_tracker_test`、`srvision_verify.py` py_compile 通过；
- 默认 profile/二进制恢复 D-11 状态；工作树只保留 `srvision_verify.py`
  焦点修复和本记录/证据文件。
