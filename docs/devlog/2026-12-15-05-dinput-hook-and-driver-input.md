# D-2026-12-15-05 DInput hook 破坏 CreateDevice；驱动级键盘注入可用

- 状态：完成（根因修复；Retry / lane / Esc 原版实测）
- 关联：`tools/win32/hook/hook.cpp`、`tools/win32/input/inject_keys.py`、
  `tasks/freeplay-flow.md` F8/H、`devlog/2026-12-15-03`
- 结论：之前的 hook 版本把 `IDirectInput8` 对象的 vtable 换掉，导致
  `CreateDevice(GUID_SysKeyboard)` 返回 `0x80070057`；原版在 hook 运行时
  根本没有创建键盘设备。修复后 Interception 驱动注入可以被原版
  DirectInput 当作真实按键处理。

## 根因

旧的 `SRHOOK_CLOCK_WATCH` 路径会给 `DirectInput8Create` 返回的对象换
vtable（`PatchDInput`），再在 `CreateDevice` 返回后换设备 vtable，用于
`dinput.state` / `dinput.event` trace。实测：

```text
dinput.create_device hr=0x80070057 guid1=6F1D2B61 ... outer=00000000
```

`0x80070057` = `E_INVALIDARG`。用 32 位探针复现（`out/tmp-ui/dinput_wrap_test.cpp`）：

```text
plain CreateDevice hr=0x00000000 kb=...
patched CreateDevice hr=0x80070057 kb=00000000
```

即：同一对象、同一 GUID，直接调用成功，替换 vtable 后失败。原版菜单
仍能响应键盘，是因为菜单走窗口消息；演奏/倒计时的 DirectInput 键盘
在 hook 下一直是坏的。这解释了此前“合成输入无效”“AutoFree 下 0 命中”
“countdown 用另一个输入对象”的现象——不是输入对象不同，而是设备没建出来。

## 修复

- 新增 `SRHOOK_DINPUT_HOOK`，默认 `0`；只有显式设为 `1` 才走旧的
  vtable patch。正常 trace / 注入测试不要打开。
  （D-2026-12-15-06 已删除该开关，改为安全的函数入口 detour trace：
  `SRHOOK_DINPUT_TRACE=1`。）
- 旧的 `dinput.state` / `dinput.event` trace 因此暂不可用；若以后需要，
  应改成对 `dinput8.dll!CreateDevice` 和 `IDirectInputDevice8` 方法做
  函数入口 detour，不能替换对象 vtable。
- 新增诊断日志（仅在 `SRHOOK_DINPUT_HOOK=1` 时）：
  `dinput.create`、`dinput.create_device`、`dinput.state_call`、
  `dinput.data_call`。

## 驱动注入实测

环境：Interception 驱动；`interception.dll` 由 upstream
`library/interception.c` 用 VS 编译（8 字节 `InterceptionKeyStroke`）。
注意 `interception-python` 的 12 字节 `KeyStroke` 在本机不生效；用它自带的
WinForms TextBox 验证时还需要关闭 IME（`ImeMode = Disable`），否则按键被
输入法吃掉。

### Esc（abort）

`out/game-run/test_input1.log`：

```text
state 3 -> state 5
skip = 1
result = 2
```

命令：`inject_keys.py --device 1 esc:1500`（按住 1.5 s）。

### lane（真实演奏输入）

用 SR01 hard 谱面前 60 s 的按键时间，通过驱动注入 75 个 note 键：

```text
out/game-run/flow_retry4.log
judge.hit 75 条
grade = 3 (Perfect) / 2 (Great)
score = 6267，gauge 峰值 59（146 s 时降到 24）
delta = noteTime - now，范围约 -4315 .. -135 words
```

发送时间记录在 `out/tmp-ui/replay_send2.csv`；发送时刻与谱面时间差
约 -15 .. -2 ms（`audio_start` 由 `flow.trace` 的 `tms`/`now` 推算）。
`delta` 是判定帧的音频时钟，不是 DInput 事件时间；后续 A/B 应以同一
`now` tick 回放 clone。

### Retry（state 6 → 3）

同一条 trace：

```text
244.681  state 4
244.718  state 6
245.631  state 3   ; 在 state 6 内注入 Enter
gauge = 20, score = 0, now 从 0 重新开始
```

倒计时接受 Enter（spec 的 Y / Space / Enter 都映射到 retry）。
`inject_keys.py --device 1 enter:80` 即可；不需要 detour `0x4524A0`。

## 复现

```powershell
$env:SRHOOK_FLOW_WATCH='1'
$env:SRHOOK_FLOW_DETOUR='1'
$env:SRHOOK_JUDGE_WATCH='1'
$env:SRHOOK_AUTOFREE='0'
$env:SRHOOK_DSOUND_POS='0'
$env:SRHOOK_TICK_WATCH='0'
$env:SRHOOK_VERBOSE='0'
# 不要设置 SRHOOK_DINPUT_HOOK

.\build-win32\Release\srhook_launcher.exe --seconds 460 `
  --log out\game-run\flow_retry4.log `
  --cwd "archive\Symphonic Rain" "archive\Symphonic Rain\SR.exe"
```

进入 Free Play 后：

```powershell
python tools\win32\input\inject_keys.py --device 1 enter:80
```

## 判定 A/B

同一份 `flow_retry4.log`（75 条 `judge.hit`）：

```text
grade: Perfect 57 / Great 18
score: 6267
```

把原版的 grade 序列按 clone 的记分规则（Perfect 20*streak+15、gauge 59 时
+96、Great +8）回放，得到 **score = 6267**，与原版 trace 的
`flow.trace.score` 完全一致；气槽峰值 59，之后全 Miss 下降，146 s 时
trace 为 24（按 60..101 s 的 36 个 Miss 算是 23，差 1 个边界 note）。

逐 note 用 `judge.hit.delta`（`noteTime - now`）回放 clone 阈值只有
34/75 一致。这说明 **`judge.hit` 的 `delta` 不是原版的判定时间**：
`now` 只是处理按键的那一帧的音频 cursor，原版 grade 更可能基于 DInput
事件时间（待事件时间戳 trace 证实）。因此：

- clone 的 score/气槽规则已对上；
- clone Legacy 用帧 `scanNow` 判定，手动输入的 grade 可能和原版不一致；
- 需要补 DInput `DIDEVICEOBJECTDATA.dwTimeStamp` trace，才能做 grade
  级别的 A/B。旧 vtable patch 不可用，需要 COM wrapper 或函数入口 detour。

## 后续

- D-2026-12-15-06 已用函数入口 detour 实现 `dinput.event` 时间戳 trace，
  并用 `[nowLo,now]` 窗口完成 75/75 的 grade A/B；
- 本次修复前所有 hook 运行的演奏输入结论都需要重跑。
