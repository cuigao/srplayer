# D-2026-12-15-02 DirectSound GetCurrentPosition hook 修正

- 状态：完成（根因 + 修复 + P0 重跑）
- supersedes：`D-2026-12-15-01` 中“本环境音频不推进”的结论
- 关联：`tools/win32/hook/hook.cpp`、`tools/win32/README.md`、
  `tasks/freeplay-flow.md` F8

## 问题

`D-2026-12-15-01` 的原版 P0 实跑中，Free Play 谱面空白、`gauge` 一直 20、
`score` 0；当时的解释是“本环境音频不推进”。手动用**未注入 hook**的原版
运行时，谱面正常滚动、`gauge` 会因 Miss 下降，说明这个解释不对。

## A/B 定位

以下每轮都从标题进入 Free Play 第一首（天空的彼端），外部读
`TMusicUnit+0x1B30`（流位置，88,200 words/s）：

| 条件 | `+1B30` | 结果 |
|---|---:|---|
| 无 hook，手动运行 | 正常 +88,200/s | 谱面滚动、gauge 下降 |
| hook + `TICK_WATCH=1` + flow watch（旧 P0） | 0 | 空白谱面 |
| hook + flow detour，**不开 tick watch**，影片保留 | 0 | 空白谱面 |
| hook 只装 base hooks（无任何 watch） | 0 | 空白谱面 |
| hook + flow detour + `SRHOOK_DSOUND_POS=0` | 正常 +~88,200/s | 谱面滚动、gauge 到 0 |
| 同上，`SRHOOK_DSOUND_POS=1`（逐 buffer 修正后） | 正常 +~88,200/s | 谱面滚动 |

结论：**不是 tick watch，也不是影片缺失**，而是
`IDirectSoundBuffer::GetCurrentPosition` 的 vtable hook。

## 根因

旧实现只保存一个全局函数指针：

```cpp
if (g_realBufferGetCurrentPosition == nullptr) {
    g_realBufferGetCurrentPosition = copy[4];
}
copy[4] = &HookedBufferGetCurrentPosition;
```

第一次 patch 的 buffer 不一定是游戏歌曲流使用的 buffer；primary/secondary
或不同 DirectSound 对象的 `GetCurrentPosition` 实现可能不是同一个函数。
wrapper 用错误的真实函数地址调用，返回失败/0，游戏据此把歌曲时钟保持在 0，
所以判定、谱面、gauge 全部停住。

修复：每个 `BufferInfo` 保存自己的 `realGetPos`，wrapper 按 `self` 查表后
调用对应真实函数：

```cpp
const PFN_BufferGetCurrentPosition real =
    hit != nullptr && hit->realGetPos != nullptr
        ? hit->realGetPos
        : g_realBufferGetCurrentPosition;
```

## 行为 / 开关

- `SRHOOK_DSOUND_POS` 默认 **0**：正常 trace 不再 patch
  `GetCurrentPosition`，避免影响播放。
- 需要 `dsound.pos` 时钟分析时显式设 `SRHOOK_DSOUND_POS=1`，并同时开
  `SRHOOK_CLOCK_WATCH=1`。
- `SRHOOK_DSOUND_HOOK=0`：完全关闭 DirectSound vtable patch。

## P0 重跑（干净 trace）

`out/game-run/flow_nopos1.log`：

```powershell
$env:SRHOOK_FLOW_WATCH='1'
$env:SRHOOK_FLOW_DETOUR='1'
$env:SRHOOK_TICK_WATCH='0'
$env:SRHOOK_DSOUND_POS='0'
```

实测：

```text
state_sequence = [1, 2, 3, 4, 6, 5]
state 4        = t=227.522 (gauge 0)
state 6        = t=227.551..241.523
state 5        = t=241.539..242.299
result         = 1
continue frames 0..11 全部命中
countdown span  = 13.972 s（clone 13.984 s）
```

这次歌曲时钟真实推进，原版因全程无输入产生 Miss，`gauge` 从 20 降到 0；
`score` 仍为 0。与 `clone_fail.csv` 对比：

```text
state_sequence aligned = [3, 4, 6, 5]
continue frame list    = [0..12]
countdown_span_ms      = clone 13984 / original 13972
result                 = 1 / 1
track3 gauge/score     = clone 17/0 / original 0/0
RESULT: OK
```

`gauge` 差异是输入不同（clone 合成 trace 有部分命中，原版全 Miss），
不是时钟或状态机差异。

## 工具改动

- `BufferInfo::realGetPos` + 按 buffer 分派；
- `SRHOOK_DSOUND_POS` / `SRHOOK_DSOUND_HOOK` 环境开关；
- 默认不再 patch `GetCurrentPosition`。

## 限制

- 仍未拿到 CLEAR / ABORT 的原版 trace；
- 原版全 Miss 的 gauge 曲线和 clone 合成 trace 不同，需要相同输入/回放才能
  做逐 note 的分数/气槽对照；
- 流程、倒计时帧、结果码的 P0 对照仍然通过。
