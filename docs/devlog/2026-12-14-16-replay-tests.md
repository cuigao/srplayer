# D-2026-12-14-16 帧率回放与状态日志

- 状态：完成（clone 侧）；原版 trace 对照待做
- 关联：`tasks/freeplay-flow.md` F6、`specs/21`
- 上一步：`D-2026-12-14-15` F4/F5

## 回放测试

`tests/freeplay_flow_test.cpp` 新增：

1. **Original scan 频率**
   - 模拟 1 秒音频 words + 30 Hz delta；
   - 144 Hz：109 次 scan（不是每帧）；
   - 60 Hz：60 次；
   - 30 Hz：30 次。

2. **倒计时帧与帧率无关**
   - 60/144/30 Hz 三种帧间隔；
   - 帧切换 tick 都是 `60, 90, ..., 360`；
   - 因为 flow 只按 30 Hz delta 推进。

## reader 日志

`srreader` 在 phase 变化时输出：

```text
flow: state Track1
flow: state Play
flow: state Track3
flow: state Fade
flow: state Done
flow: done, result 0
```

便于以后与原版 trace 对齐。

## 验证

```text
srfreeplay_test: freeplay flow ok
all 10 tests ok
```

无音频 clear smoke：

```text
flow: state Track3
flow: state Fade
flow: state Done
flow: done, result 0
```

## 剩余

原版 Free Play trace（state、结果码、overlay 帧）与 clone 的对照；
需要一次原始运行/录制或 hook 记录。
