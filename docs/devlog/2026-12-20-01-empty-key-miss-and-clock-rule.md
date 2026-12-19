# D-2026-12-20-01 空按扣气槽：原版 0x452000 的每扫描 lane 消费与 Miss 扣槽

- 状态：完成（反汇编确认、单测、SR09 逐帧逻辑与原版捕获像素均对齐）
- 关联：`specs/03-rhythm-rules.md`、`specs/06-difficulty-and-input.md`、`docs/tasks/clock-chain.md`
- 结论标记：`[实测]` 来自原版反汇编、hook trace 与 framebuffer/GDI 捕获

## 1. 规则结论

原版 `0x451870` 每次扫描先重置 30 个 lane 的 pending grade 为 0、
best note index 为 -1，再扫描窗口内 Note 并写入当前 lane 的最佳 grade。
随后 DInput 缓冲 keydown 与 8 键边沿都调用 `0x452000(lane)`：

1. `lane` 先经难度过滤（`0x451D54..0x451D78`）；被过滤的物理键不会调用
   `0x452000`，因此**无惩罚**。
2. `0x452000` 对每个 lane 只消费一次：处理结尾把该 lane 的 pending grade
   置为 -1，同一扫描中同一 lane 的后续 keydown 直接返回；不同 lane 各自独立。
3. 如果该 lane 没有可命中的候选（无 Note、Note 尚未入窗、超过 Good 窗口、
   Note 已被判过、或该 Note 是 Auto），pending grade 保持初始值 0，进入
   `0x45208A`（Miss/Good 同档）：
   - `gauge = max(0, gauge - 1)`；
   - `perfect_streak = 0`；
   - 触发谱号 Miss（若状态原本已是 0 则不重置 counter）；
   - `score` 不变，不消耗任何 Note，不写 Note timer，不播放命中样本；
   - `judge.hit` 记录一条 `grade=0, noteIdx=-1, noteTime=0` 的空按记录。
4. 下一次更新扫描会重新初始化 pending grade，所以之后的 keydown 可再次扣槽。

因此之前 `specs/03`/`06` 的“无 Note 或未进窗口忽略按键”结论作废。

## 2. 实现

- `RhythmJudge::beginInputFrame()` 对应一次 `0x451870` 输入扫描，清空
  per-lane consumed；`handleKeyWindow` 在难度过滤与折叠后标记/检查该 lane。
  `handleKeyWindow` 也会在窗口 `[lo,hi]` 变化时自动重置 consumed，单 tick
  的 `handleKey` 可在训练器/Precise 中连续使用。
- 无候选时返回空按 `Judgement{Miss, "", false, npos}`，调用 `applyGrade(Miss)`，
  并追加 `HitRecord{noteTick=0, lane, Miss, offset=0, noteIndex=npos}`；
  `judgedCount` 与 `hitOffsets` 不增加（没有对应 Note/偏移）。
- `srreader` 与 `srreplay` 在每次处理待判按键前调用 `beginInputFrame()`；
  `applyJudgement` 只在样本名非空时播放样本，fixture 的 `hit` 输出使用刚追加
  的 HitRecord，因此空按也会输出 `hit,index,lane,0,Miss`，与原版 hook 相同。
- 空按仍触发 `triggerClef(..., Miss)`，与原版 `[music+0x218]=0` / counter 复位一致。

## 3. 验证

### 3.1 反汇编

- `0x451978`：循环 30 次把 `[esi+0x2B58..]` 置 -1、`[esi+0x2BD0..]` 置 0；
- `0x4519E2..0x451C96`：扫描窗口内 Note，仅非零 grade 写入 per-lane pending；
- `0x451D05..0x451D88`：DInput 缓冲 keydown 逐个映射/过滤后调用 `0x452000`；
- `0x451DD0..0x451DF0`：8 键轮询仅在 `down && !prev_down` 时调用 `0x452000`；
- `0x452000` 开头 `pendingGrade<0` 返回，结尾写入 `-1`；
- `0x45208A`：Miss/Good 路径 `gauge--`、清零 streak、状态置 0。

### 3.2 单测（`srjudge_test`，12 个 C++ 测试全过）

新增断言覆盖：

- 第一个 Note 前空按：返回 Miss、gauge 20→19、score=0、judgedCount=0、
  HitRecord 为 `noteTick=0, noteIndex=npos`，且之后的 Note 仍可命中；
- 错误 lane 在 Note 时刻按下扣槽，但同扫描正确 lane 仍能 Perfect；
- 同扫描同 lane 第二次 keydown 忽略，不同 lane 仍各自扣槽，
  `beginInputFrame()` 后同 lane 再次扣槽；
- Auto 轨道上的 keydown 是空按 Miss，随后 Auto Note 仍在自己的时钟触发；
- 被难度过滤的物理 lane（Normal lane 8）不扣槽；
- Good 窗口外 `dist==9409` 不再返回 nullopt，而是空按 Miss 且不消费 Note。

### 3.3 原版逻辑与像素

原版 `out/game-run/flow_probe_sr09g3.log` 是 SR09 + `out/fixture_trace2`
输入（trace2 来自 SR01，落在 SR09 上绝大多数是无候选空按）：

```text
原版 judge.hit 75 条，其中 74 条 grade=0/noteIdx=-1，1 条 grade=3/noteIdx=123
clone srreader 同 fixture：75 条逐项 (fixture,lane,noteTime,grade) 全部相等
重叠 6597 帧的 phase/gauge/score 与 flow.trace 对照：0 mismatch
```

新增原版像素用例 `sr09_empty_press`（`flow_probe_sr09g1.log` /
`fb_probe_sr09g1`，SR09，WordNormal，fixture 676..734 共 30 帧；此时气槽已被
先前空按压到 16，且覆盖 697 的再次空按与谱号回落）：

```text
original pixel sr09_empty_press: frames=30 tolerance=1 col1279<=2
  diff_pixels=0 gt1=0 max=2 -> OK
```

`fixture_smoke.py` 的 `play_fail_multi` 原先依赖“额外 S 键被忽略”得到
`g23/s260`；按原版规则该 S 在 A 音符同帧形成一次空按 Miss，并把后续 Perfect
连击清零，现期望改为 `hits=5 / g22 / s200`，reader 与 replay 逐行一致。

### 3.4 回归

- 12 个 C++ 测试全部 OK；
- `fixture_verify.py --pixel`：smoke 9、reader_compare 24、render 12、
  path_matrix 40、jitter、fps144、离线像素 A/B+baseline 全部 OK；
- 原版像素用例现有 16 个；本轮新增 `sr09_empty_press` 已单独重跑通过，
  其余 15 个在后续全量 `--original` 回归中复核。

## 4. 涉及文件

```text
src/game/rhythm_judge.{h,cpp}
src/reader/main.cpp
src/cli/replay_main.cpp
tests/rhythm_judge_test.cpp
tools/analysis/fixture_pixel_verify.py
tools/analysis/fixture_smoke.py
docs/devlog/2026-12-20-01-empty-key-miss-and-clock-rule.md
docs/devlog/INDEX.md
docs/specs/03-rhythm-rules.md
docs/specs/06-difficulty-and-input.md
docs/roadmap.md
```
