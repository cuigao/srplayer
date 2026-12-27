# D-2026-12-28-02 原版主循环唤醒源与 FPSMode 门控复核

- 状态：完成（静态反汇编 `SR.exe` 1.0.0.3，base 0x400000）
- 背景：此前 `specs/19` 把 `[form+314h]` 记成“主循环等待事件”。
  本次定位 `Wait/PulseEvent/CreateEvent/CreateMutex` 引用，修正为：
- `[form+314h]` 是主循环 **mutex 对象指针**：
  - `0x424310` 内 `CreateMutexA(NULL, FALSE, NULL)`（`0x424368`），
    分配 4 字节对象存 handle；
  - 初始化 `0x41C97F → 0x41C98A mov [form+314h], eax`；
  - 主循环 `0x41E9AC`：
    `mov eax,[esi+314h]; push -1; push [eax]; call WaitForSingleObject`；
  - 末尾 `0x41EB6B`：`ReleaseMutex(*[form+314h])`。
  - 因此 `Wait [+314] INFINITE` 是加锁，不是事件等待；无竞争立即返回。
- `[form+8Ch]` 是 **auto-reset 心跳事件**：
  - `0x41C4EA CreateEventW(NULL,FALSE,FALSE,NULL)`，handle 存 `[edi+8Ch]`；
  - `PulseEvent` 全程序 3 处：`0x41E43A`（心跳 `0x41E3D0` 在 `+318++`
    后 pulse，每 30Hz tick 一次：30/65/100 或 30/60/100ms）、
    `0x41CFF2` / `0x41D06A`（状态切换/退出路径）；
- 主循环 FPSMode 分支（`0x41E9BD..0x41E9E8`）：
  - `fps = [form+9Ch]`；`fps < 2`（30/15）额外
    `WaitForSingleObject([form+8Ch], 100)`；
  - `fps >= 2`（FULL=2 / NOSYNC=3）不等事件，仅当全局 `[0x6C2190] == 2`
    时 `Sleep(1)`；否则主循环忙转（与 FULL 动态观测 `0x41E970` ~582/s 一致）；
  - `[0x6C2190]` 是全局显示/窗口模式变量（具体命名待补），不是 FPSMode。
- gate（`0x41EA32..0x41EA6C`）：
  - defaults pass=1；`fps==1` 且 `frames==0` → pass=0；
    `fps==0` 且 `frames<=1` → pass=0；`fps>=2` 恒 pass；
  - pass 才在 `0x41EB1D` 提交 `[form+31Ch]=[form+318h]` 并调用
    `0x41E450`/`0x41E550(delta=frames)`；失败直接 release mutex 回循环。
- 对判定含义（更新 `specs/04`/`18`/`19`）：
  - `0x451870`/`0x452000` 不读 FPSMode；阈值 1176/4704/9408 words、
    距离公式、计分/气槽不变；
  - FULL 下 step 可高频/`delta=0` 执行，`0x451870` 更新门控为
    `delta>0 || 音频位置(10ms量化)变化`，按键消费按 `delta>0` 约 30Hz；
  - 30FPS step 约 30Hz（`frames>0`，delta≈1），15FPS 约 15Hz
    （`frames>1`，delta≈2）；15FPS 输入消费/扫描/自动 Miss/反馈节奏变慢、
    `[lo,hi]` 窗口变宽（约 66.7ms 量级，需原版强制 patch 动态确认）；
  - 原版无正常 FPSMode 配置入口，30/15 只能调试器/内存 patch 实验，
    现有 FULL 下 profile/lead 不可直接套用。
- 同步更新 `diagrams/main-loop.mmd`（并重新生成 `main-loop.svg`）、
  `docs/reference/addresses.md`。
