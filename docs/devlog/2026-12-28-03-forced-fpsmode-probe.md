# D-2026-12-28-03 原版 FPSMode 强制 patch 实测（FULL / 30 / 15）

- 状态：完成（原版 `SR.exe` 强制写 `[form+0x9C]`，fixture 对照 + 61 note 早/晚偏移矩阵）
- 关联：`D-2026-12-28-02`、`tools/win32/hook/hook.cpp`、
  `tools/analysis/fpsmode_probe.py`、`tools/analysis/make_fixture_fps.py`
- 结论：
  - 30FPS 实测约 30Hz step（rawDelta≈1），判定窗口与 FULL 的 `delta>0`
    judge tick 相同（中位 30/40ms）；按键在 judge tick 到达时，FULL 与
    30FPS 的 grade 分布完全一致（61/61 同结果）。
  - 15FPS 实测约 15Hz step（rawDelta≈2），`[lo,hi]` 窗口中位约 70ms
    （50–90ms）；同一批早/晚按键下 Perfect 由 14/61 增至 28/61，
    Great/Good 相应减少，没有增加 Miss。判定更宽松，但输入量化延迟
    最长约 66.7ms，扫描/反馈节奏也降到约 15Hz。
  - 这是内部字段强制 patch 实验，不是原版正常设置；原版正常游玩仍为 FULL。

## 实验工具

### `SRHOOK_FPSMODE`

`tools/win32/hook/hook.cpp` 新增 dev-only 开关（不设置时完全不动原版字段）：

```text
SRHOOK_FPSMODE=15 | 30 | full | nosync
```

- 在 `HookedPresent` 中读取 `[0x6D0430]` 的 form 指针，把
  `[form+0x9C]` 强制写成 0/1/2/3；若被原版写回则下一帧重写；
- 日志：`fpsmode.force`（启动解析）、`fpsmode.patch`（old/new/form/
  global_6c2190）、`fpsmode.hold`（每 300 Present 帧确认仍保持）；
- `fixture.frame` / `flow.trace` 增加 `rawDelta`（主循环 gate 传入的
  真实 `delta`）；`delta` 仍为 fixture 覆盖后的有效值。
- 实测 patch 日志示例（15FPS）：
  `fpsmode.patch old=2 new=0 global_6c2190=2`，全程 `fpsmode.hold mode=0`。

### `make_fixture_fps.py` 精度修正

原实现用 epoch ms 浮点差算 30Hz tick，60fps 采样时会出现偶发 `0/0/1/1`
漂移、15fps 出现 `1/3/2` 循环。改为整数精确公式
`tick = (i * 30) // fps` 后，30fps 每帧 delta=1，15fps 每帧 delta=2；
已有 fixture 语义不变，新生成 fixture 的 delta 与采样率一致。

## 1. 门控 / 速率实测

方法：从 `archive/out-archive/game-run/dinput_trace2.log` 用
`make_fixture_fps.py` 生成 30s 的 60/30/15fps fixture，原版
`srhook_launcher` + `original_fixture_run.py` 进入 SR01 Play；
MODE=full 不设 `SRHOOK_FPSMODE` 且 `--fps 60` 限 Present，MODE=30/15
分别设置 `SRHOOK_FPSMODE=30/15` 并消费同采样率 fixture。

| 模式 | step 频率 | rawDelta 分布 | 有效 delta | judge 窗口（`hi-lo`） |
|---|---:|---|---|---:|
| FULL（60fps fixture） | 59.9/s | 0:900, 1:899, 2:2 | 0/1（60Hz 采样） | 30/40/50ms（中位 40ms） |
| 30FPS patch | 29.84/s | 1:896, 2:4, 3:1 | 1（每帧） | 30/40/50/60ms（中位 40ms） |
| 15FPS patch | 15.01/s | 2:449, 3:2 | 2（每帧） | 60/70/80/90ms（中位 70ms） |

说明：

- FULL 与 30FPS 的 `rawDelta>0` judge tick 都是约 30Hz；FULL 多出的
  `delta=0` update 只跟随 10ms 音频量子更新扫描/视觉，不增加判定窗口；
- 15FPS 的窗口约为 30FPS/FULL 的 2 倍，且每个 step 消费一次按键，
  输入被量化到约 66.7ms 网格。

## 2. 61 note 早/晚偏移矩阵（原版 judge 实测）

`tools/analysis/fpsmode_probe.py`：

- 60s fixture（60/30/15fps 各自采样率），SR01 谱面选 61 个同键邻接
  >280ms 的音符，避开跨音符误判；
- 偏移循环分配 `[-100,-60,-30,0,+30,+60,+100] ms`，每个偏移 8–9 个
  note；在每个偏移目标时刻后的下一个 judge tick（fixture `delta>0` 行）
  注入 key-down，下一行释放；
- 原版强制 patch 后记录 `judge.hit` grade 与对应 `[lo,hi]` 窗口。

结果（P=Perfect，G=Great，gd=Good，M=Miss）：

| 目标偏移 | FULL P/G/gd/M | 30FPS P/G/gd/M | 15FPS P/G/gd/M |
|---:|---:|---:|---:|
| -100ms | 0 / 0 / 9 / 0 | 0 / 0 / 9 / 0 | 0 / 3 / 6 / 0 |
| -60ms | 0 / 7 / 2 / 0 | 0 / 7 / 2 / 0 | 2 / 5 / 2 / 0 |
| -30ms | 2 / 7 / 0 / 0 | 2 / 7 / 0 / 0 | 6 / 3 / 0 / 0 |
| 0ms | 9 / 0 / 0 / 0 | 9 / 0 / 0 / 0 | 9 / 0 / 0 / 0 |
| +30ms | 3 / 6 / 0 / 0 | 3 / 6 / 0 / 0 | 5 / 4 / 0 / 0 |
| +60ms | 0 / 7 / 1 / 0 | 0 / 7 / 1 / 0 | 6 / 2 / 0 / 0 |
| +100ms | 0 / 0 / 8 / 0 | 0 / 0 / 8 / 0 | 0 / 3 / 5 / 0 |
| 合计 | 14 / 27 / 20 / 0 | 14 / 27 / 20 / 0 | 28 / 20 / 13 / 0 |

窗口实测：

- FULL / 30FPS：中位 30ms（分布 10–50ms）；
- 15FPS：中位 70ms（分布 50–90ms）。

## 结论与注意

- **30FPS 对判定难易几乎无变化**：按键仍在约 30Hz 的 `delta>0` tick
  判定，`[lo,hi]` 窗口与 FULL 同级；差异主要是 FULL 的 `delta=0` 帧里
  10ms 级扫描/视觉/自动 Miss 更新在 30FPS 下消失。
- **15FPS 判定明显更宽松（尤其早/晚偏差都被更宽的窗口和更粗的输入
  量化吸收）**：同一批偏移下 Perfect 翻倍，Good 从 20 降到 13，未出现
  额外 Miss。但输入延迟/操作粒度变成约 66.7ms，Auto/Miss 扫描和
  谱号/HitLamp 反馈也降到约 15Hz；这是“判定宽松但手感滞后”，不是简单
  变难或变准。
- FULL/30FPS 在该矩阵中完全一致，是因为 probe 把按键对齐到下一个
  judge tick；FULL 中落在 `delta=0` 且触发 update 的按键属于另一条
  输入 drain 路径，不改变判定窗口阈值结论。
- 原版无正常 UI/INI 入口进入 30/15；这些数据只用于分析内部模式差异，
  不能把 FULL 的 Vision profile/lead 直接套用到 30/15 实机验证。

## 复现

```powershell
# 构建 32 位 hook
cmake -S tools/win32 -B build-win32 -G "Visual Studio 17 2022" -A Win32
cmake --build build-win32 --config Release

# 61 note 偏移矩阵 + 三模式原版运行（约 3–4 分钟）
python tools/analysis/fpsmode_probe.py --seconds 60 `
  --offsets=-100,-60,-30,0,30,60,100 --modes full,30,15

# 只重分析已有日志
python tools/analysis/fpsmode_probe.py --seconds 60 `
  --offsets=-100,-60,-30,0,30,60,100 --modes full,30,15 --skip-run
```

输出：`out/fpsmode/probe_<mode>.log`、`probe_<mode>/schedule.csv`、
`out/fpsmode/probe_results.csv`。
