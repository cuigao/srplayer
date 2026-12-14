# D-2026-12-15-03 Free Play CLEAR / ABORT / Retry 原版实测

- 状态：CLEAR、ABORT 完成；Retry clone 单测通过，原版输入注入未捕获
- 关联：`tasks/freeplay-flow.md` F4/F8/H、`tools/win32/README.md`
- 前置：`D-2026-12-15-02` 已修 DirectSound 时钟 hook

## 工具

- `SRHOOK_ESC_HOLD_MS=1500`：state 3 后自动按住 Esc 1.5 s；
- `SRHOOK_AUTOFREE=1|0`：每帧强制写 `[0x6C3D00]`；`0` 用于把上次
  AutoFree 保存值压回去；
- `SRHOOK_FLOW_DETOUR=1`，不开 tick watch，`SRHOOK_DSOUND_POS=0`。

Esc 的注入点：music update（`0x44E730`）的第二个参数就是输入对象，
`+0x18` 是 DIK 状态数组。Hook 在原函数执行前改 `[input+0x19]`（Esc）。

## ABORT

`out/game-run/flow_abort5.log`：

```text
state_sequence = [1, 2, 3, 5]
state 3 -> 5 由 1.5 s Esc 按住触发
state 5        = t=30.636..31.319（21 tick）
result         = 2
skip           = 1
gauge          = 20
```

没有 state 4/6，符合“演奏中 abort → state 5 → result 2”。

## CLEAR（AutoFree）

原版：`SRHOOK_AUTOFREE=1`，选第一首，AutoFree 自动 Perfect。

```text
state_sequence = [1, 2, 3, 4, 5]
state 4        = t=229.014，gauge 59，score 0
state 5        = 21 tick
result         = 0（初始值，无 flow.result 变化）
```

AutoFree 的行为：气槽升到 59，**分数保持 0**，与 `D-2026-12-09-11`
“Auto 不加分”一致。

Clone：`--auto-free 1` 现在会把所有音符设为 auto（`RhythmJudge::setAllAuto`）。
`out/traces/clone_clear.csv`（SR03）：

```text
phases  = Intro, Track1, Play, Track3, Fade, Done
result  = 0
gauge   = 59
score   = 0
```

`flow_compare.py`：

```text
state_sequence clone=[1,2,3,4,5] original=[1,2,3,4,5]
result 0/0, gauge/score 59/0 vs 59/0
RESULT: OK
```

注意：原版 AutoFree 可能把 `[0x6C3D00]` 保存到配置；测试时用 launcher
超时终止，避免正常退出落盘。若已被写成 1，下次用
`SRHOOK_AUTOFREE=0` 强制压回。

## Retry

Clone：`srfreeplay_test` 已覆盖 `6→3`、计数/分数/气槽清零。

原版：`out/game-run/flow_retry4.log` 确认失败进入 state 6，但没有可用的
自动 Enter 注入；14 s 后 state 5 → result 1。原因：countdown 的输入扫描
使用的不是 abort 路径的 `device` 指针，`[music+0x144]` 的猜测也未命中，
DInput 事件注入没有触发。

还试过 detour 输入轮询 helper `0x6040`，在 buffer 里追加 `DIK_RETURN`
事件；但该 helper 在 state 2 也被调用，trampoline/调用约定不匹配，
游戏以 `0xC0000005` 崩溃，代码已移除。

另外在 state 6 从外部用 Windows API 注入（`flow_retry_api.log`）：

- `keybd_event` Enter / Space / Y；
- `PostMessage` `WM_KEYDOWN/WM_KEYUP` Enter；

全部无效，14 s 后 state 5 → result 1。说明原版 countdown 的输入扫描
不读系统键盘状态/窗口消息，而是读 DInput 事件队列/内部事件，合成输入
被忽略。

这不是状态机差异；原版 state 6 帧/超时已经实测。剩余工作：

- 对 `0x4524A0` 入口做 detour，记录它的输入参数/事件队列，找到真正的
  countdown 输入对象；
- 或物理按 Enter（不依赖注入）抓一条原版 retry trace。

（原版 retry 输入捕获待补。）

## 对照结论

- FAIL：`3→4→6→5`，result 1，14 s 倒计时；
- ABORT：`3→5`，result 2，21 tick fade；
- CLEAR：`3→4→5`，result 0，AutoFree 气槽 59/分数 0；
- Retry：clone 单测通过；原版 Windows API 注入无效，待物理按键或内部事件注入。
