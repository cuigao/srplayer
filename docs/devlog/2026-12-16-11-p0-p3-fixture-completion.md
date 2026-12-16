# D-2026-12-16-11 Fixture P0–P3 收尾：stream-end、逐帧相位、Fade 幕布与模式覆盖

- 状态：完成（stream-end 虚拟化 + 相位对照；路径矩阵 40 变体；smoke 9 用例；Fade 幕布对齐）
- 关联：`tools/win32/hook/hook.cpp`、`src/cli/replay_main.cpp`、
  `src/reader/main.cpp`、`src/render/reader_scene.*`、`fixture_reader_compare.py`、
  `fixture_path_matrix.py`、`fixture_smoke.py`、`make_fixture.py`、
  `D-2026-12-16-05/08/09`

## P0：stream-end 虚拟化与逐帧 flow 相位对照

### Hook

- `FixtureFrame` 解析 `frames.csv` 第 4 列 `state`（缺省 3）。
- 原版 state 3 的流结束判定在 `0x44EAAF`：读 `[stream+4] == 0` 即进入 state 4。
- fixture 模式在 state 3 更新前：
  - 若当前帧 `state==3` 且下一帧 `state==4`（state 列记录 update 前状态，
    所以结束发生在进入第一条 state-4 记录之前的那个 update），把
    `[stream+4]` 置 0；
  - 其他 Play 帧置 1，阻止真实音频时长提前结束歌曲。

### Reader / srreplay

- 两边都用同一 lookahead 条件：
  ```text
  streamEnded = frame.state == 3 && next.state == 4
  ```
- `fixture_reader_compare.py` 新增逐 fixture index 的 phase 对照：
  - FAIL 使用新原版日志 `flow_fixture_fail_stream.log`：
    `phases=12876/12876`，transition 索引逐帧一致；
  - CLEAR 对照源录制 `flow_clear1.log` phase：
    `phases=12011/12011`；
  - RETRY 对照源录制 `flow_retry4.log` phase，对照到合成 Enter 输入前
    `phases=12001/12001`；
  - base/fps30/fps60/abort/jitter 全部 phase 0 mismatch。

## P1：路径矩阵修正与短 fixture

- 修正 `fixture_path_matrix.py` 的 audio shift 单位 bug：此前把 ms 数值
  直接当 words 传给 `make_fixture.py`；现在按 `round(ms * 88.2)` 转换，
  变体名改为 `a-40ms` / `a+20ms` 等。
- 新增组合变体：
  - `retry/combo_a+20ms_r4`（audio +20 ms + retry offset 4）；
  - `abort/combo_a+20ms_o4`（audio +20 ms + abort offset 4）。
- `make_fixture.py` 新增第 8 参数 `play_tail_frames`：只保留进入 state 4 前
  最后 N 个 Play 帧，用于快速原版验证；修复 audio 重建基准仍使用原始
  Play 起点。
- `fixture_path_matrix.py --short-play N`：
  - 短 FAIL 954 帧（约 16 s）、CLEAR/RETRY 约 110–118 帧；
  - 短 fixture 模式全路径自洽 28 变体 0 失败。
- 完整路径矩阵（`--skip-rate` 关闭，含 rate）：
  ```text
  fixture_path_matrix.py: cases=40 failures=0
  ```
  覆盖 FAIL/CLEAR/RETRY/ABORT audio ±20/±40 ms、retry/abort offset、
  组合变体与 30/60/144 rate。

## P2：Fade 幕布与 render 对齐

- 确认原版 state 5 通过 `[music+150h + i*4]` 幕布条逐个设置 frame：
  Fade 从顶部向下关闭 24 px 条带，trim 边缘随行；原版 `render.blit
  kind==0` 记录为每 tick 新增的 72 px 脏带。
- Reader 新增 `ReaderView::fadeCurtain` / `fadeTicks`：
  - `main.cpp` 每帧从 `flow.phase()==Fade` 与 `flow.status().fadeTicks`
    写入；
  - `drawFadeCurtain` 在 `drawReader` 中绘制关闭幕布。
- `fixture_render_compare.py`：
  - 原版 `kind0` fade blit 与 reader `curtain` op 逐帧匹配，且
    `min(450, y+h)` bottom 完全一致；
  - abort fixture：`orig_fade=20` 全匹配；
  - 继续统计 `orig_cursor` / `orig_text`，但不做硬比较（系统 cursor 与
    GDI 歌词不归 drawReader）。
- 仍保留的限制：
  - 原版 note blit 是脏矩形合并/裁剪 rect，当前按 y 容差 + x 区间重叠
    匹配（4895/4895），非逐字段相等；
  - cursor、GDI 歌词、ImGui `drawContinueFallback` 未纳入 headless trace。

## P3：模式与输入覆盖

`fixture_smoke.py` 扩展到 9 用例（3 → 9），全部 0 失败：

| 用例 | 覆盖 | 结果 |
|---|---|---|
| play_fail | Hard、4 hits、Fail | Done/1/g23/s260 |
| play_fail_normal | Normal lane collapse | Done/1/g23/s260 |
| play_fail_easy | Easy auto lanes | Done/1/g23/s90 |
| play_fail_auto1 | AutoFree caption/overlay | Done/1/g25/s0 |
| play_fail_auto2 | Demo 任意键 abort | Done/2/skip1/g20/s0 |
| play_fail_multi | 同帧两个 DInput 事件 | Done/1/g23/s260 |
| play_fail_precise | Precise clock 两次运行确定性 | Done/1/g23/s260 |
| retry | RetryWait Enter | Play/g20/s0 |
| abort | Esc abort + Fade 幕布 | Done/2/skip1/g20/s0 |

同时修复 `srreplay` fixture runner 与 reader 的差异：
- 按键 down 设置 `anyKeyPressed`（支持 Demo 任意键 abort）；
- 只有 `autoFree == 0` 时 lane 键才进入 pending（Auto/Demo 不判定）。

## 回归

```text
12 个 C++ 测试（含 srheadless_test）       全过
fixture_reader_compare.py (24 用例)       0 失败（含逐帧 phase）
fixture_render_compare.py (6 用例)        0 失败
fixture_smoke.py (9 用例)                 0 失败
fixture_path_matrix.py (40 变体)          0 失败
fixture_144_check.py                      144.00 FPS / 0 mismatch / score match
```

## 剩余限制

- CLEAR/RETRY 新 stream-end 原版重跑在当前桌面导航环境下未进入 Play
  （窗口未出现，启动视频滞留）；其逐帧 phase 通过源录制日志对照，
  FAIL 已用新原版完整 fixture 日志验证 12876/12876。
- ABORT 旧原版 10 变体日志为修正 ms 单位前生成；新 ms 变体已通过
  reader/replay 自洽，原版重跑待桌面导航恢复。
- 精确 dirty-rect 合并状态、cursor、GDI 歌词仍未逐字段对齐。
