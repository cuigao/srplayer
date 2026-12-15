# D-2026-12-16-01 Legacy `[lo, now]` 窗口的精确实现

- 状态：完成（原版规则 0 例外；clone 窗口 0 words 差；150/150 grade）
- 关联：`D-2026-12-15-06`、`src/game/timeline_clock.*`、
  `src/reader/main.cpp`、`tools/analysis/clock_window_compare.py`
- 结论：原版 `lo` 只在 `delta > 0` 时折叠为当前 `now`；judge 在更新前
  使用上一帧留下的 `[lo, now]`。clone 已按这个顺序重写。

## 原版 update 的完整规则

`0x451870` 入口先做早退判断：

```asm
004518D5: cmp dword ptr [ebp+8], 0     ; delta
004518DD: jne 004518EB                 ; delta != 0 -> 继续
004518DF: cmp [esi+1B30h], ebx         ; delta == 0 时比较 stored now 与 current
004518E5: je 00451FED                  ; 相同 -> 整个 update 提前返回
```

所以 update 的执行门控是：

```text
delta > 0  ||  current stream position != stored now
```

即：逻辑 tick 到了，或 10 ms 音频位置变了，才进入完整的扫描/更新。

update 末尾：

```asm
00451FD7: mov [esi+1B38h], eax   ; lo = now（仅 delta > 0 的路径）
00451FDD: mov [esi+1B30h], eax   ; now = current（每次完整 update）
```

judge（`0x4519E2` / `0x451BD4`）在这个写点之前，所以：

- judge 窗口 = **上一帧完整 update 结束时留下的** `[lo, now]`；
- 本帧结束才把 `now` 推到 current；`delta > 0` 时同时把 `lo` 推到 current。

## 输入消费

三次原版 run（`clock_pos1`、`dinput_trace2`、`flow_retry4`）共 173 条
`judge.hit`，**全部落在 `delta=1` 的帧**。所以按键事件的消费门控是
`delta > 0`，而 note 扫描 / Miss / Auto / gauge 走完整 update 门控
（`delta>0 || position changed`；gauge 变化确实也会出现在 `delta=0` 帧）。

## clone 实现

`TimelineClock` 改为窗口状态机：

```cpp
struct Window { std::int64_t loWords; std::int64_t nowWords; };

bool needsUpdate(rawWords, deltaTicks) const; // delta>0 || quantize(raw)!=now
Window window() const;                        // 上一帧的 [lo, now]
void advance(rawWords, deltaTicks);           // now=quantize(raw); delta>0 时 lo=now
```

- `quantizeOriginal` 加 `+2` words，对齐原版 `now = 882*k + 2`。
- `needsUpdate` 对应 `0x4518D5` 的早退；`advance` 对应末尾写点。
- Precise 模式仍保持 raw（lo=now=raw）。

Reader 顺序：

```text
raw = currentRawWords()
win = timeline.window()              // 上一帧的窗口
if needsUpdate:
    如果 delta>0: 用 win 判定 pending lanes
    judge.update(win.nowWords)       // Miss/Auto 走完整 update 门控
    timeline.advance(raw, delta)
flowInput.judgeWords = win.nowWords  // flow 和 judge 同一时钟
```

- `pendingLanes` 在 `delta==0` 的扫描帧不清空，等下一次 `delta>0` 再消费；
- `flowInput.judgeWords` 不再用当前 raw，而是 judge 窗口的 now；
- Precise 分支不变（事件时间 + latency）。

## 验证

### 1. 窗口模型

`tools/analysis/clock_window_compare.py` 用 `flow.trace` 的 `(now, delta)`
逐帧回放新模型，和 `judge.hit` 的 `nowLo/now` 对比：

```text
dinput_trace2: 75 hits, max dlo=0, max dhi=0
flow_retry4  : 75 hits, max dlo=0, max dhi=0（含 3528 words 的 hitch 窗口）
clock_pos1   : 23 hits, max dlo=0, max dhi=0
```

之前 retry4 的 8/75、1762 words 差已经消失。

### 2. grade / score A/B

用模型生成的 `tick,lane,lo`（不借用原版 `nowLo`）喂 `srreplay`：

```text
retry4: perfect=57 great=18 score=6267  grade mismatches=0/75
trace2: perfect=55 great=20 score=5541  grade mismatches=0/75
```

### 3. 回归

- 11 个测试全过；
- `srfreeplay_test` 更新了 TimelineClock 用例：
  - 同位置 + delta=0 不更新；
  - 位置变化推进 now、lo 不动；
  - delta tick 把 lo 折叠为 now；
  - `trace 2244..2247` 的窗口序列 `[881120,882002] → [883766,883766]
    → [883766,885530] → [886412,886412]`。
- demo AutoFree smoke（seek 7.9）result 1 / gauge 23 是 demo 只有 10 个
  note 的预期结果，不是回归。

## 结论

Legacy 的输入消费、`lo/now` 生成、判定窗口和顺序现在与原版一致：

```text
update gate = delta>0 || position changed
judge window = previous [lo, now]
input consume = delta>0
end: now = current; if delta>0: lo = now
thresholds: <=1176 / <=4704 / <=9408
```

未完成项仅剩 8 键轮询路径（手柄/第二设备，普通键盘不走）和 Precise
模式（clone 自己的事件时间训练器）。
