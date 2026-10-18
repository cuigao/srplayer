# D-2026-10-18-14 谱号反馈动态确认

- 状态：完成
- 关联阶段：Phase 0
- 关联规格：`specs/05-rendering-and-layout.md`
- 关联记录：D-2026-10-18-13

## 目标

用 x32dbg 动态确认 `0x44F250` 的调用参数和衰减行为，回答 D-13 留下的问题：

- 每次调用的 `delta` 是多少；
- 等级是否严格每 4 次调用变化一档；
- 谱号逻辑是 60Hz 还是 30Hz。

## 操作与观察

- 工具：x32dbg GUI（32 位）；
- 目标：`SR.exe` 1.0.0.3；
- 断点：`SR.exe+0x4EAA1`，即调用 `0x44F250` 的 `call` 指令处；
- 断点日志：

```text
delta={ebx}
level={dword(esi+0x218)}
last={dword(esi+0x21c)}
counter={dword(esi+0x2b4c)}
time={dword(esi+0x1b30)}
```

- 采集方式：在 SR03 演奏中记录约 70 秒游戏时间，日志共 1077 次调用；
- 完整原始日志保存在本地忽略目录，不纳入版本库。

## 结果

### delta

1077 次调用中：

```text
delta = 1
```

没有观察到 `delta = 2` 或 `delta = 0`。

### 等级与计数器

典型 Perfect 序列：

```text
level=6 counter=0
level=6 counter=1
level=6 counter=2
level=6 counter=3
level=5 counter=0
...
level=5 counter=3
level=4 counter=0
...
level=4 counter=3
level=3 counter=0
...
level=3 counter=3
level=2 counter=0
```

即：

- 每次调用计数器 +1；
- 计数器到 4 后归零，并让等级向 2 移动一档；
- 6 → 5 → 4 → 3 → 2 各 4 次调用；
- Great 4 → 3 → 2 各 4 次；
- Good/Miss 0 → 1 → 2 各 4 次；
- 命中会立即把等级设为 6/4/0，并把计数器清零。

`last` 字段在全部 1077 行中都与 `level` 相等，说明记录点处两者同步。

### 频率

日志中的 `time` 是游戏时间（words），但断点日志本身有显著开销：

- 时间差主要是 2646 或 3528 words，即 44100Hz 下约 60ms / 80ms；
- 整体约 15 次调用/秒。

这不是未附加调试器时的真实更新频率，不能用来反推 60Hz/30Hz，只能用于确认 `delta` 和 4 次调用一档。

## 证据

- `evidence/logs/2026-10-18-clef-x32dbg.txt`
- 日志摘要：
  - 1077 次调用；
  - `delta` 全部为 1；
  - level 计数：2:752，0:160，1:121，4:13，3:12，6:11，5:8；
  - counter 计数：0:842，1:88，2:77，3:70。

## 结论

- `[已确认]` 每次调用 `0x44F250` 的 `delta` 为 1；
- `[已确认]` 等级严格每 4 次调用变化一档；
- `[已确认]` 命中重置计数器并直接设置等级；
- `[已推导]` 60fps 录屏每档 8 帧，而动态日志确认每档 4 次调用。
  因此每次 update tick 跨 2 个渲染帧，对应 **30Hz 谱号反馈逻辑 + 60Hz 渲染**。
- 不能用附加调试器后的 `time` 间隔测原始帧率。

## 影响

- 更新 `specs/05-rendering-and-layout.md`：把“FPS 口径待确认”改为 30Hz 逻辑/60Hz 渲染，并注明调试器开销；
- 更新 `reference/formulas.md`：补充 `delta=1` 与 4 次调用一档；
- 更新 `roadmap.md`：勾掉谱号 update tick 与 FPSMode 对应关系；
- 不需要新增 ADR。

## 未决

- 原版真实 update 调用频率仍未用无开销方式直接测量；
- 本次只验证了谱号衰减，没有验证重绘函数的实际每帧调用频率；
- 纹理过滤仍未确认。

## 下一步

- 渲染器接入 `ClefAnimation` 时，按 30Hz 反馈 tick 驱动；
- 用录屏逐帧对比谱号 bbox，确认缩放时序；
- 需要时再加 `0x44EF21` 重绘断点，独立测量重绘频率。
