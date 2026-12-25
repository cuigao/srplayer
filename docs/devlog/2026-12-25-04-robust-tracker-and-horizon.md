# D-2026-12-25-04 掉帧续轨、late-commit 诊断与 horizon=30（稳健回归实验回退）

- 状态：最终实现/测试完成；clone_original 固定 horizon=30；全 11 曲矩阵
  需在安静宿主上复测。稳健回归/拟合位置实验均未保留。
- 关联：`docs/evidence/logs/2026-12-25-robust-tracker-horizon.txt`
- 上游：`D-2026-12-25-03`（BGA 预热、clone_original）、
  `D-2026-12-24-10/11`（precise 输入与 presentQpc）

## 1. 对 lead 与 horizon 关系的修正

`due_rel = time_to_line - lead_ms`，旧条件 `due_rel <= horizon` 一直是以
**计划触发时刻**为基准的锁定提前量，不是以过线时刻为基准。lead 改负会
让过线相对 arm 的时机后移，但到计划触发时刻的 horizon 不变；此前
“负 lead 吃掉 22ms horizon 预算”的解释是错的，代码没有按错误理解改
arm 语义。

## 2. SR03 Miss 根因与最终续轨修复

matrix_v7 SR03 note_tick=8126991 lane=16 Miss 的链路：

- lane16 检测在 93.079s 为 x=77，下一帧 93.129s（dt≈50ms）为 x=56；
- 旧关联比较 `x` 与 `nextX()=x+v/fps`（只外推一帧约5px），差约16px>12px，
  创建了新 track，`x0=56 < start_min_x=60`，此后永不触发；
- 负 lead 只是让计划触发点更靠近过线，使 50ms 掉帧落在 arm 前窗口里，
  不是 horizon 被缩短。

最终实现只改关联：

- 正常相邻帧（`dt <= 1.5 * 1/fps`）仍使用原 `nextX()` 判别，行为与旧版一致；
- 仅当实际帧间隔 >1.5 个标称帧时，用现有 OLS 拟合线按当前帧经过时间
  外推 `predictX(t)`，使 93.129s 处预测约62px，与56px差约6px<=12px，
  接回原轨迹（x0=122），正常 arm；
- 不修改 OLS、不改变 `v`/原始 `x` 的触发计算。

单元测试 `testAssociationAcrossDroppedFrameGap` 复现该 11 点序列并验证
不新建 x0=56 track 且可 arm。

## 3. 最终代码修改

- `tracker.*`：保留原 OLS 速度、原始 `x`、原 legacy `evaluateTrigger`；
  记录 OLS 直线用于跨真实帧间隔关联；抽出 `evaluateScheduledTrigger`，
  `dueRel` 仍相对计划触发时刻；保留负 due clamp 作为应急。
- `main.cpp` / 日志：增加 `planned_due_qpc`、`late_commit_ms`、
  `time_to_line_ms`、`fit_x/fit_v/fit_rmse/fit_inliers` 与 summary
  `late_commits`；`srvision_verify.py` 汇总 late 数。
- `srvision_clone_original.json`：`schedule_horizon_ms` 22→30。依据：
  horizon=22 小于一帧约16.7ms+推理约7.1ms，触发常在提交时已过期并 clamp
  到 now；matrix_v7 clone_original 总计 3146 triggers 中 1104 次 margin≤0。
  实验期 SR03 horizon=22 有 111/276 次 late，horizon=30 时为0。
  其他 profile 不改：precise 保持 lead=-19/horizon=22，original 保持
  lead=-35.2/horizon=30。

## 4. 已回退的稳健回归实验（负结果）

尝试过 LMS、Theil-Sen+内点 OLS、固定6px门限、用 `fit_x` 代替原始 `x`
作为过线位置。它们暴露出短轨迹（4–9帧）受 60Hz 像素步进影响很大：

- 首版 LMS 在 SR05 八点序列选出局部 -414px/s 并丢后3点，令触发提前；
- 随后的 Theil-Sen+3*median 裁剪在 precise 上把 std 从约4.2ms降到
  2.7–3.2ms，但均值前移约1.5ms，且速度出现 -333/-360px/s 尾部，早向
  Great 增多；临时 lead=-22 居中后仍因早向尾部出现多 Great；
- 即使固定6px门限，Theil-Sen 初值偏差仍会误删正常端点，最终 precise
  SR01 一次为 227 Perfect/8 Great；而回退到纯 OLS 后同机再次为
  227/8，说明当前宿主本身已进入抖动退化期，不可用这些轮次对代码/偏置
  下定论，但稳健回归未显示可靠收益，全部回退。

结论：保留零行为改动的旧 OLS 与原 `x`；只合并“真实掉帧按时间续轨”的
修复与 H30。

## 5. 实测与限制

- 单元测试 `srvision_tracker_test` 通过（新增掉帧续轨、due horizon 语义）；
- 16 个既有 C++ 测试全部通过；py_compile 通过；
- H30 的早期实验（稳健回归代码期）SR03 曾 276/276 Perfect、late=0；
- 最终纯 OLS 代码当前宿主复测：clone_original SR03 触发 276/276
  （Miss 消失），275 Perfect + 1 Great，late=19；precise SR01 为
  227 Perfect/8 Great（历史干净 matrix_v3 为 235/235），但同一最终代码
  等价旧逻辑在同机也不可复现历史 clean 数值，说明当前宿主/输入相位
  或后台抖动已变化，不能将其归为本次代码回归；
- 因此全 11 曲 matrix 必须在安静宿主上重跑；在此之前不宣称 precise/
  original 或全矩阵 100%。

## 6. 下一步

1. 安静宿主重跑 3 套 profile 全 11 曲矩阵，记录每轮 late_commits、offset
   mean/std、视觉掉帧；先确认 old-equivalent precise/original 恢复历史水平；
2. 用自动化离线审计把每个非 Perfect 分为预测偏差、late-clamp、检测丢轨、
   宿主帧 hitch；不继续盲调 lead；
3. 只对已被证明是主因的环节做 A/B（例如宿主 hitch / clone_original
   事件消费延迟），任何稳健估计改动必须先在保存的检测序列上离线对比
   trigger 时刻分布，再做受控实测。
