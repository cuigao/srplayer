# D-2026-12-14-02 主循环函数地图

- 状态：完成（静态为主）
- 关联：`specs/19-main-loop-map.md`、`specs/18`、`reference/addresses.md`

## 目标

沿 `0x41E970` 主循环，把每个地址对应的功能定下来，重点是 Free Play
的交互元素更新和音符判定链。

## 结果

### 主循环骨架

```text
0x41E970
  → Wait（FULL: [+314] INFINITE；30/15FPS: [+8C] 100ms）
  → delta = +318 - +31C；+31C = +318
  → FPSMode 门控
  → 0x41E450 鼠标 enter/leave
  → step 0x41E550(delta)
```

### step 0x41E550

```text
0x41E550(delta)
  ├─ mode != 9: 0x41E0A0 事件泵
  ├─ mode ∈ {3,4,5} && !paused:
  │     for i < delta: 0x49B190 场景图 tick
  ├─ mode != 9 && !paused:
  │     0x406450(delta)             8 键轮询
  │     0x423BC0(&[form+2E8])       music update → 0x44E730
  │     0x409C40(&[form+2E4], delta) 场景/渲染
```

### Free Play 交互/判定链

```text
0x406450  8 键轮询（0x406130 GetDeviceState / 0x406320 acquire）
0x423BC0 -> 0x44E730
  ├─ 排空 DInput（每次调用）
  ├─ delta>0: 0x44F250 谱号
  └─ 0x451870:
       ├─ 读音频 -> [lo,hi]
       ├─ 0x4519E2 距离 / 0x451BD4 分级
       ├─ 0x451A09 灯 / 0x451A27 AutoMiss / 0x451F64 灯递减
       ├─ 0x451CEB / 0x451D05 DInput 事件
       ├─ 0x451D7F / 0x451DE7 -> 0x452000 判定
       └─ 0x451670 HUD 刷新
```

`0x49B190` 是场景图（BGA/人物），`0x451870` 才是音符判定。

## 证据

- 静态：`out/SR.disasm.txt` 中对应地址；
- 动态：`clock.tick`（set5）确认心跳 200/s、主循环忙循环；
- `judge.hit`/`judge.trace` 确认判定时间窗（D-2026-12-09-12）。

## 仍未决

- `0x409C40` 目标对象 vtable+4 的具体绘制内容；
- `0x41E0A0` 跳表 `0x41E2F0` 各 handler；
- `0x41E450` 的 `0x41DFF0` 事件 4/5 后续动作；
- `0x1025` 场景 tick 事件；
- Free Play 启动时全局模式（3 或 5）。
