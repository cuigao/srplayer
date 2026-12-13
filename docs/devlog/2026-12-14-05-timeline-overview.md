# D-2026-12-14-05 时间线总览与未决边界

- 状态：完成（静态/已有实测综合）
- 关联：`specs/18`、`specs/19`、`specs/20`
- 关联前序：`D-2026-12-14-04`

## 目标

回答“除主循环外，其他时间线是否清楚”，并把 C1–C8 的
“已确认 / 部分 / 未决”画成一张总览图。

## 结论

| 线 | 状态 |
|---|---|
| C1 音频主时钟 | 高；流位置、88,200 words/s、10ms 量子已确认 |
| C2 逻辑/主循环 | 核心闭；外围状态机部分 |
| C3 输入 | 两路机制清楚；延迟分布未测 |
| C4 判定/反馈 | 清楚；30Hz、4 tick/级、灯 3 tick |
| C5 墙钟/限帧 | 清楚；`timeGetTime` 中位 17ms、FULL/30/15 |
| C6 媒体/视频 | 部分；quartz + Free Play BGA 媒体对象，视频→演奏未决 |
| C7 AVG/背景 | BGANIM/ECHAR、场景图 30Hz 清楚；水波/光晕/雪/雨未决 |
| C8 菜单/UI | 未决；原版输入/刷新频率未分析 |

## 主循环判定 vs 音频 10ms

```text
DSound 流位置（882 words = 10ms）
  → 0x451870 读取 words
  → if delta==0 && words == [+1B30] return
  → 否则扫描/输入/HUD
```

- 主循环忙循环约 582/s，但判定/输入有效刷新受 10ms 量子限制；
- 动态复核（`clock_steps.py`，`trace.log`）：`now` 差值全是 882 的
  整数倍（2646/3528/1764），没有 1/2 words 步进；
- 底层 DSound 游标 4 bytes/帧 → 2 words/帧；`0x451870` 看到的是
  **882 words/步**，不是 1/2 words；
- 流对象 vtable `0x6811E8`，`+0x18` = `0x4089A0`；
  `[esi+1C]` 是 `IDirectSoundBuffer`，`[eax+0x10]` = `GetCurrentPosition`；
- 882 words 是 **DSound play cursor 的 10ms 更新/通知粒度**，
  不是应用层 feeder；无 `dsound.pos` 是因为 hook 没 hook COM vtable；
- 判定链没有减去音频输出延迟；输出延迟只造成听感偏移，不影响判定值；
- 音符窗口 1176 / 4704 / 9408 words ≈ 13.3 / 53.3 / 106.7ms；
- 音频输出延迟（DSound 缓冲 + 驱动）仍是一个未测量常量；
- 30Hz 心跳只驱动 `delta`、场景、谱号/灯，不决定判定精度；
- Present 跟随 FPSMode，与 10ms 量子无锁定。

## 修正

- `specs/18` 里过期的“Free Play 全局模式 3 或 5”改为 **4**；
- 新增 `diagrams/timeline-overview.mmd` + SVG；
- `specs/18` 增加 C1–C8 总览表与图。

## 仍差

- 音频输出延迟测量；
- quartz 视频时间戳 vs Present；
- AVG 水波/光晕/雪/雨时钟；
- 菜单/UI 输入与刷新频率。
