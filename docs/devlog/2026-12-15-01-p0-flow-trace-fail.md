# D-2026-12-15-01 P0 原版 Free Play 失败 trace

- 状态：完成（原版实跑 + clone 对照通过）
- 更正：`D-2026-12-15-02` 推翻了本文“本环境音频不推进”的结论；
  根因是 DirectSound `GetCurrentPosition` hook，已修复。
- 关联：`tasks/freeplay-flow.md` F6/F8、`tools/win32/README.md`、
  `tools/analysis/flow_compare.py`、`tools/analysis/flow_summary.py`
- 目标：拿到一次原版失败/Continue 流程的 `flow.trace`，和 clone CSV 比较
  state、倒计时帧、结果码。

## 实跑方法

- 把 `archive/Symphonic Rain/Movie/SROP_Cn.wmv` 临时改名，跳过开场影片；
- 启动：

```powershell
$env:SRHOOK_TICK_WATCH='1'
$env:SRHOOK_TICK_SET='6'
$env:SRHOOK_FLOW_WATCH='1'
$env:SRHOOK_FLOW_DETOUR='1'
$env:SRHOOK_FLOW_POLL='0'
$env:SRHOOK_LOG="$PWD\out\game-run\flow_detour2.log"
.\build-win32\Release\srhook_launcher.exe --seconds 600 `
  --log "$env:SRHOOK_LOG" --cwd "$PWD\archive\Symphonic Rain" `
  "$PWD\archive\Symphonic Rain\SR.exe"
```

- 标题出现后鼠标进入 Free Play，选第一首（天空的彼端），PLAY；
- 不输入，让气槽保持 20；歌曲流结束后进入失败/Continue；
- 结束后读 `[0x6D0440]+0x1C` = 1。

鼠标/键盘注入需要先把 SR 切到前台；`SetForegroundWindow` 单独调用会失败，
用 Alt + `SwitchToThisWindow`：

```powershell
keybd_event(VK_MENU, 0, 0)
SwitchToThisWindow(hwnd, true)
keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP)
```

## 发现

### 1. 硬件断点在 state 3 结束后不再命中

- `0x44E730` 的 execute breakpoint 在 state 1..3 命中正常（约 60 Hz）；
- 进入 state 4/6/5 后 trace 直接消失，但游戏确实跑完了 14 s 倒计时并写入
  result=1；
- 原因是调试寄存器按线程生效，且 `[0x6D0458]` 的 music unit 指针在
  state 3 结束时被清空；之后轮询该指针只能看到 0；
- 解决：`SRHOOK_FLOW_DETOUR=1` 把 `0x44E730` 前 5 字节改成全局 `jmp`
  （trampoline 复制原 prologue），不依赖线程/指针，完整记录 state 1..7。

### 2. 本环境音频不推进

- 进入演奏后谱面空白、score=0、gauge=20 一直不变；
- `song.ogg` 已加载、DSound `play` 也发生，但判定用 play cursor 始终 0
  （staff 不滚动），所以没有 Miss；
- 歌曲仍按自身流长度在约 199.9 s 后结束，进入 state 4；气槽 20 < 40，
  进入 state 6，倒计时结束 result=1；
- 因此本轮只能验证**失败路径的流程时序**，不能验证音符判定/分数。

### 3. 原版倒计时

| 帧 | 内容 | 实测墙钟 | 逻辑 tick |
|---:|---|---:|---:|
| 0 | CONTINUE | 1.960 s | 60 |
| 1 | 9 | 0.871 s | 26* |
| 2..10 | 8..0 | 约 1.000 s/帧 | 30 |
| 11 | GAME OVER | 1.928 s | 60 |

\* 原版 `[+140] += delta` 一次调用加整个 delta；遇到 delta>1（逻辑追赶）时
可能越过 30/60 边界，帧实际 tick 数会略少/略多。整个倒计时 13.814 s，
clone 确定性 30 Hz 为 13.984 s，差 170 ms。

### 4. 结果码写入

- state 5 最后一次调用后 `[TGameThread+0x1C] = 1`，`+0x20` 递增；
- detour 在调用前读 result，最后一次仍是 0；因此 hook 在调用**之后**
  比较 result，写 `flow.result`（`"src":"detour"`）。
- 本版 `+0x20` 读到的不是干净的 0/1（实测为 0xA…0000 +1），trace 里的
  `done` 字段不参与判定。

## 对照结果

`python tools/analysis/flow_compare.py out/traces/clone_fail.csv out/game-run/flow_detour2.log`

```text
state_sequence clone=[3, 4, 6, 5] original=[1, 2, 3, 4, 6, 5]
  aligned original sequence=[3, 4, 6, 5]
continue frame list=[0,1,...,11,12]
countdown_span_ms clone=13984 original=13814
result clone=1 original=1
track3 gauge/score clone=17/0 original=20/0
RESULT: OK
```

- 状态顺序一致；
- 倒计时帧 0..11 一致，总长在 500 ms 容差内；
- 结果码一致（1=fail）；
- 气槽差异是预期的：clone 合成 trace 有 Miss（17），原版本环境无音符（20）。

## 工具改动

- `tools/win32/hook/hook.cpp`
  - `SRHOOK_FLOW_DETOUR=1`：0x4E730 全局代码 detour；
  - `SRHOOK_FLOW_POLL=1`：4 ms 轮询 `[0x6D0458]`（保留备用）；
  - result 在调用后比较并入 trace。
- `tools/analysis/flow_compare.py`
  - 对齐 clone 与 original 的首个共同 state；
  - 去掉 clone 末尾合成的 Done/0；
  - 倒计时用帧列表 + 总墙钟跨度；逐帧 tick 仅提示，不作为失败条件。
- `tools/analysis/flow_summary.py`
  - 单独打印 state 序列、intro sub、Continue 帧时间。

## 限制 / 后续

- 未拿到 CLEAR（需要音频可推进、气槽 ≥40）和 ABORT/Esc 的原版 trace；
- 音频不推进的原因（默认设备/解码）未继续调查，不影响 P0 的流程时序；
- 真实输入下的判定、分数、气槽曲线留到有可用音频输出的环境；
- 下一阶段按 roadmap 进入 P1 或 C8 菜单视觉。
