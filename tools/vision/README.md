# srvision — C++ 视觉演奏与观感一致性基线工具

> **问题→修正→最终效果总汇**：`docs/specs/24-vision-verification-summary.md`
> （本文件保留下面的用法/参数/profile 与按时间追加的验证记录；当前最终
> 多时钟口径见 `docs/specs/22-timing-model.md` §1.2/§2.5/§4.6）。

主仓库的 `srplayer` 不依赖本工具。`tools/vision` 是独立 CMake 子工程，
把 srplay 的 C++ 推理演奏器（TorchScript/CUDA + DXGI + Interception）
移植成可复测、可调参的测试工具，用来验证 clone 与原版在真实运行时的
视觉/音频/判定一致性。

## 依赖边界（均不入库）

| 依赖 | 获取方式 | 本机存放示例（gitignored） |
|---|---|---|
| LibTorch/CUDA | `-DSR_LIBTORCH_DIR=...` / `SR_LIBTORCH_DIR` | `D:/temp/libtorch` 或 `local/libtorch` |
| 模型权重 `exported.pt` | `--model` / `SR_SRPLAYNET_MODEL` | `local/models/srplaynet/exported.pt` |
| `interception.dll`（x64） | `--interception-dll` / `INTERCEPTION_DLL` | `local/vision-deps/interception.dll` |
| Interception 驱动 | 本机已安装并运行 | — |

模型哈希、输入尺寸、预处理 mean/std、阈值等写入运行日志和基线 JSON。
本工具不依赖 OpenCV（原 srpn-cpp 的 Mat 只用于裁剪/BGRA→RGB/读像素，已改为
直接操作 DXGI staging buffer）；也不把 torch 放进 `srplayer` 或默认构建。

## 构建

`CMakeLists.txt` 直接链接 LibTorch 的 `include/` 与 `lib/*.lib`，不调用
`find_package(Torch)`（TorchConfig 会无条件启用 CUDA 语言，在新版 MSVC
工具链上会因 CUDA host compiler 检测失败，而本工具不需要编译任何 CUDA 源）。

在 VS 2022 x64 开发者环境（或先调用 `vcvars64.bat`）中：

```powershell
cmake -S tools/vision -B build-vision -G Ninja -DCMAKE_BUILD_TYPE=Release `
      -DSR_LIBTORCH_DIR=D:/temp/libtorch
cmake --build build-vision
```

产物：

- `build-vision/srvision_player.exe`
- `build-vision/srvision_tracker_test.exe`（不需要 LibTorch）

运行时需要让 `torch_cpu.dll` 等 DLL 可搜索；`srvision_verify.py` 会自动把
`<libtorch>/lib` 与 `<libtorch>/bin` 前置到子进程 PATH。手工运行时：

```powershell
$env:PATH = "D:\temp\libtorch\lib;D:\temp\libtorch\bin;$env:PATH"
.\build-vision\srvision_player.exe --help
```

## 坐标（已与合成数据核对）

原版窗口化 1:1 时，srplay 假设窗口外框在 `(0,0)`、客户区偏移 `(8,31)`。
换算到客户区/ clone 逻辑坐标（1280×720 客户区）：

| 用途 | srplay 屏幕坐标 | 客户区坐标 | 说明 |
|---|---:|---:|---|
| 240×240 视野 | `(360,487)` | `(352,456)` | `sheet` 内 `(85,6)` |
| 模型输入 128×224 | `(360,503)` | `(352,472)` | `sheet(267,450)+(85,22)` |
| 分数个位段 A | `(229,578)` | `(221,547)` | `ui.json` 的 score_layout 经实际截图验证 |

`srvision_player` 用 `GetClientRect` + `ClientToScreen` 动态获取客户区原点，
不依赖外框位置/边框宽度；默认 profile 直接取客户区 ROI `(352,472,128,224)`。
要求客户端为 1280×720（`--allow-any-client-size` 可放宽，模型 ROI 仍必须
128×224）；非 1:1 的缩放全屏不在该模型适用范围。

## 用法

```powershell
# 1) 采集（原版或 clone；同一时间只允许一个采集，脚本有单实例互斥）
$env:SR_LIBTORCH_DIR = "D:/temp/libtorch"
python tools/analysis/srvision_verify.py collect-clone --run out/srv/clone_01 `
    --song SR01 --duration 215 --renderer gl --profile tools/vision/profiles/baseline.json
python tools/analysis/srvision_verify.py collect-original --run out/srv/orig_01 `
    --song SR01 --duration 225 --profile tools/vision/profiles/baseline.json

# 2) 对比 / 基线 / 回归检查
python tools/analysis/srvision_verify.py compare --run out/srv/orig_01 --run out/srv/clone_01
python tools/analysis/srvision_verify.py baseline --out tools/vision/baselines/sr01_baseline.json `
    --run out/srv/orig_01 --run out/srv/orig_02 --run out/srv/clone_01 --run out/srv/clone_02
python tools/analysis/srvision_verify.py check `
    --baseline tools/vision/baselines/sr01_baseline.json --run out/srv/orig_new --run out/srv/clone_new
```

### `srvision_player.exe`

```text
--model <exported.pt>
(--pid <pid> | --title <substr> | --hwnd <hex>)
--profile <profile.json>       # 默认内置参数等价 legacy.json
--log <events.jsonl>
--device cuda|cpu             # 默认 cuda
--interception-dll <dll>      # 或环境变量 INTERCEPTION_DLL
--input-device N              # 默认 0=自动扫描，脚本默认传 1
--dry-run                     # 只推理/写日志，不注入按键
--max-seconds S / --max-frames N
--warmup N / --client-roi x,y,w,h / --no-score
--focus                       # 可选：把目标窗口置前
--detect-raw <bgra.raw>       # 离线检测单帧 128x224 BGRA，用于模型/预处理对拍
```

`--log` 为 JSONL，每行一个事件：

- `meta`：目标窗口客户区/ROI、模型 SHA-256、profile 全参数、Interception 设备；
- `capture`：DXGI 输出分辨率/原点；
- `frame`：帧号、QPC、相对时间、帧间隔、推理耗时、分数、检测结果；
- `trigger`：触发的 note/track/速度/`lead_px`；定时模式还记录
  `planned_due_qpc`、`due_qpc`、`late_commit_ms`、`time_to_line_ms`、`fit_x`、
  `fit_v`、`fit_rmse`、`fit_inliers`，用于区分预测误差与逾期补触发；
- `key`：实际注入的 down/up；
- `score`：分数变化；
- `summary`：帧数、FPS、触发数、`late_commits`、按键数、推理/帧间隔分位数、
  错误/停止原因。

实现要点：

- 推理/预处理/解码/追踪/触发条件与 `srpn-cpp` 默认行为一致：TorchScript
  `(confidence, class_probs)`、sigmoid 后 `conf>0.5`、`cls>0.06`、NMS
  `min_distance=24`/`max_pos_active=2`，轨迹回归/预测和触发区间在
  `src/tracker.cpp` 中并有 `tests/tracker_test.cpp`。
- 帧间关联在正常相邻帧保持原 `nextX()` 判别；仅当实际帧间隔超过
  1.5 个标称帧周期时，用 OLS 拟合线按当前帧时间外推位置。这样丢帧后的
  位移不会被拆成新的 `x0 < start_min_x` 轨迹（D-2026-12-25-04）。
- scheduled 触发使用同一 OLS 模型在当前帧的拟合位置 `fit_x` 计算过线时刻，
  而不是原始整像素 `x`；速度和位置来自同一拟合所以无模型偏移。clean 宿主
  上 precise SR01 的误差 std 从 raw-x/h22 的 3.85ms 降到 1.95ms（D-25-05）。
  LMS/Theil-Sen 等改变速度/裁剪样本的稳健回归实验仍保持回退。
- 按下/保持/释放改为按帧计时并在捕获停止/按键丢失后强制释放，避免原
  `key_inst_t` 在检测丢失时卡住按键；默认 `hold_frames=2` 与原逻辑等价。
- 目标窗口失去前台时不再向其他程序注入，停止并写 `stop_reason=foreground_lost`。
- 分数解析修正为 9 位、可配置阈值与位置；只用于日志，不参与按键控制。
- 修复原 `cap.cpp` 的未初始化 `m_running`、忽略多显示器输出选择、
  `DXGI_ERROR_ACCESS_LOST` 静默退出等。

### 参数与调优

`tools/vision/profiles/legacy.json` 是原 `srpn-cpp` 的硬编码值
（`play_ofs_px=12`、`lead_ms=0`、`hold_frames=2` 等）。
`tools/vision/profiles/baseline.json` 是当前本机校准后的基线 profile
（`play_ofs_px=10.0`，其余同 legacy）。

调参可直接复制 profile 改字段后以 `--profile` 传入（`lead_ms` 为正表示
按预测速度提前触发，负值推迟）：

```json
"trigger": { "play_ofs_px": 10.0, "lead_ms": 0.0, "hold_frames": 2 }
```

可用短前缀快速观察（clone 分数可从日志 `score` 事件看到；原版 hook 仍记录
`judge.hit`），最终用整曲 `collect-*` + `check` 验证。

### 跨曲目 profile 与全曲矩阵（2026-12-24 更新）

当前跨曲目验证使用三套独立 profile（每套固定用于全部 11 个可玩槽位，
不允许按曲目覆盖）：

- `profiles/srvision_original.json`：原版；`pre_lookahead=false`、
  `scheduled_trigger=true`、`play_ofs_px=18`、`lead_ms=-35.2`、
  `schedule_horizon_ms=30`、`hold_ms=33.34`、warmup 10；
- `profiles/srvision_clone_original.json`：clone `--clock original`；
  同上但 `lead_ms=-30.7`（2026-12-26 由 -35.7 微调：旧 profile 在 SR02
  出现 1G 13.435ms，数据分析提前 5ms 后 SR02 247P 余量 8.22ms）、
  `schedule_horizon_ms=30`（BGA 预热后按全矩阵重新校准，D-2026-12-25-03；
  D-2026-12-25-04 将 horizon 从 22 提到 30，消除一帧间隔+推理耗时造成的
  逾期补触发）；
- `profiles/srvision_clone_precise.json`：clone `--clock precise`；
  同上但 `lead_ms=-22.0`、`schedule_horizon_ms=30`（D-2026-12-25-05：
  horizon30 消除 late clamp，OLS `fit_x` 去除逐帧像素量化，lead -22 居中；
  SR01/SR10 均全 Perfect，SR10 mean +0.15ms/std 1.48ms）。

新增机制：

- `trigger.pre_lookahead=false`：关闭 `x<high OR x_pre<pre` 双分支，只保留
  单触发线；`legacy.json` 默认仍为 true。
- `trigger.use_present_qpc=true`：使用 DXGI `LastPresentTime` 作为帧内容
  时钟（tracker feed 与 `dueQpc` 预测；present 非法时自动回退 acquire QPC），
  剔除抓屏/获取时间戳滞后；在 `srvision_*`、`baseline.json`、`legacy.json`
  中显式启用（D-2026-12-24-11）。原版短前缀实测 acquire-present
  mean0.98ms/std1.65ms/max12.09ms；原版整曲 SR01 235/235 Perfect。
- `trigger.scheduled_trigger=true`：不再等下一张抓屏帧才按键；根据拟合的
  常速轨迹计算通过触发线的 QPC 时刻，由独立 TIME_CRITICAL 线程在预测时刻
  注入（`lead_ms` 为毫秒级提前/推迟）。`schedule_horizon_ms` 是相对**最终
  触发时刻**的锁定提前量，不是相对触发线的距离；它必须覆盖一帧捕获间隔
  加推理延迟（约 24ms），否则正常帧步进就会把目标锁定成已过期并退回
  “立即按键”。实验期 SR03 在 horizon=22 时 276 次触发中 111 次逾期补触发，
  horizon=30 时为 0；锁定后实际 keydown 相对 planned due 偏差
  mean0.019ms/std0.069ms。后续宿主抖动期同一最终逻辑复测 late 数会变化，
  但已过期目标无法靠 lead 修正。`hold_ms` 是实际按住时长。
- 进程/抓屏线程高优先级、`timeBeginPeriod(1)`；脚本对原版和 clone 目标
  进程统一设 HIGH_PRIORITY_CLASS。
- clone 启动相位锁相（D-2026-12-25-06）：`--start-phase-ms <ms>` /
  `--lock-start-phase` 在 Play 首个音频回调锚点处对 30Hz heartbeat 网格
  重锚定一次（`--no-lock-start-phase` 回退自由运行）；不做持续 PLL/重采样。
  `--phase-trace <csv>` 逐帧记录 present/audio cursor/anchor/
  `deltaTicks`/扫描窗口；结束时输出漂移 ppm、anchor age、delta 直方图和
  窗口宽度统计。`tools/analysis/srvision_phase_report.py` 离线汇总活跃期
  漂移（ppm）与按 `RhythmJudge` 距离规则计算的 Perfect 余量。
  clone_precise 默认锁相（偏移0）；clone_original 默认保持自由运行，
  可通过启动参数显式锁相（SR01 实测偏移0/-10 均可全 Perfect）。
- 判定窗口可配置（D-2026-12-25-06）：`RhythmJudge::setWindowConfig`
  支持 Perfect/Great/Good 阈值（words）和 original 扫描窗口 pad；
  trainer CLI 提供 `--judge-perfect-ms`、`--judge-great-ms`、
  `--judge-good-ms`、`--judge-scan-pad-ms`。默认仍为 1176/4704/9408
  words 与 pad=0；基准/测试不传这些参数，玩家/训练场景可放宽。
- 新增 `tools/analysis/srvision_lead_sweep.py`，按 lead_ms 列表生成固定
  profile 并驱动矩阵，输出 `lead_sweep.csv`，用于 original 与
  clone_original 劣化曲线对比。
- 原版 `--select-next N`（正 NEXT/负 BEFORE，原版每次启动从 SR01 槽位开始）；
  矩阵脚本 `tools/analysis/srvision_matrix.py` 按 `SR01..SR10,SR12` 逐曲
  选择并校验 `original_song_check`。
- clone 新增 test-only `--live-judge-trace <csv>` 流式 judge 输出（逐 note
  flush），用于短前缀扫描；完整运行仍写 `--judge-trace`。
- clone `--clock precise` 在 Windows 默认启用高频输入时间戳 + 音频回调
  锚点（D-2026-12-24-10）：1kHz Win32 QPC poll（检测延迟约 1.17ms±0.59ms）
  与 `AudioClock` dataCallback 发布的 cursor/steady_clock 锚点，替代 SDL
  事件泵时间戳与 60Hz 帧观察锚点；`--no-precise-input-poll` 可回退旧路径，
  fixture/截图/校准模式不启用。SR01+SR08 整曲实测 545/545 Perfect；
  D-10 后定时阈值保持不变（`lead_ms=-19`）。旧 `matrix_v2` 中
  `clone_precise` 的 13 个 Great 是修复前映射结果，保留为历史基线。

全 11 个可玩槽位已导入 `data/songs/`（本地忽略）：`SR01–SR10、SR12`；
其中 SR02/SR12 谱面相同。全曲矩阵命令：

```powershell
$env:SR_LIBTORCH_DIR = "D:/temp/libtorch"
python tools/analysis/srvision_matrix.py --root out/srv/matrix_v2 `
  --profiles original tools/vision/profiles/srvision_original.json `
  --profiles clone_original tools/vision/profiles/srvision_clone_original.json `
  --profiles clone_precise tools/vision/profiles/srvision_clone_precise.json `
  --original-current-slot SR01
```

2026-12-24 第二轮矩阵结果（11 曲 × 3 profile，各 1 次完整整曲；
共 9441 个 note 判定；汇总 JSON 见
`baselines/sr_all_v2_matrix.json`）：

| profile | 全 Perfect 曲目 | 总 Perfect | 总 Great | 总 Miss | 备注 |
|---|---:|---:|---:|---:|---|
| original | 10/11 | 3146/3147 | 1 | 0 | SR01 孤立 1 Great（晚 -57.6ms delta，触发帧正常） |
| clone_original | 9/11 | 3145/3147 | 2 | 0 | SR06/SR08 各 1 个晚向 Great；SR05 已由 -22.7ms 修复 |
| clone_precise | 5/11 | 3134/3147 | 13 | 0 | SR01/02/03/04/12 全 Perfect；其余 1–4 个越界 Great |

结论与失败分析：

- v1（上一轮）原版在 9/11 曲有 1–7 个偏晚 Great，将 `lead_ms` 从 -42
  调到 -35.2 后系统偏差消失，仅剩 SR01 一个孤立 outlier；同一 profile
  单独复跑 SR01 曾 235/235 Perfect，矩阵运行中 SR01 为 234/235，说明是
  运行期偶发相位/调度抖动，不是曲目固定偏差。
- `clone_original` v1 仅 SR05 2 个偏早 Great（+18.98/+15.07ms），改为
  `lead_ms=-22.7`、horizon=22 后 SR05 414/414 Perfect；但 SR06/SR08 出现
  各 1 个孤立晚向 Great（-23.65/-74.01ms），触发帧 dt 16.5ms、实际注入
  与 due 误差 <0.01ms，属于离散时钟/事件窗口抖动，单向前后移不可同时覆盖。
- `clone_precise` 无窗口容差（±13.33ms 原始误差），v2 的 13 个 Great 中
  多数是 +13.4..+20ms 的偏早边界/近线触发（x=75/76、schedule margin
  1.7–5.1ms），另有个别晚向异常（-34.6ms，x=63/v=-127.7 的异常速度预测）；
  mean 接近 0 但峰峰值仍超过 26.66ms，且存在 ±0.5–3ms 级随机事件时间戳抖动。
- 多时钟时序模型、抖动分类与仿真：见 `docs/specs/22-timing-model.md`
  与 `tools/analysis/srvision_timing_sim.py`（读取 matrix_v2 实测日志做
  0–3× 抖动扫描、单因素敏感度和最优/平均/最差分析；D-2026-12-24-08
  统一原版/legacy 物理判定窗口与 13.333ms 阈值后，两者敏感度一致）。
- 在上述 D-25-04 之前的状态下，任意单套跨曲目 profile 都不能稳定保证全部
  11 曲 0 Great；最接近的是 original（10/11 全 Perfect，1 Great）与
  clone_original（9/11，2 Great），而 precise 最好为 matrix_v3 的 10/11、
  1 Great。D-2026-12-25-05 通过 clean 误差分解把精确模式改为
  horizon30 + 同一 OLS 的 `fit_x` + lead -22 后，整曲矩阵已首次达到
  **11/11 全 Perfect、3147/3147、0 Great/Good/Miss**（详见末尾更新）。
- D-2026-12-24-10 已修复 clone precise 默认映射；使用固定
  `srvision_clone_precise.json` 复测 SR01 235/235、SR08 310/310 全
  Perfect（545/545，mean 1.90ms/std3.46ms/max |err|10.02ms）。完整 11 曲
  矩阵尚未用新默认映射重跑，上述 `matrix_v2` 保留为修复前历史基线。
- D-2026-12-25-01：`matrix_v3_precise` 全 11 曲实测 **10/11 曲全 Perfect、
  3146/3147 Perfect、1 Great、0 Miss**（唯一 Great 在 SR10 +21.85ms 早，
  轨迹单帧跳变）；长程动态重排实验（horizon60 + 逐帧更新 generation +
  xFit + max_update_ms）在整曲矩阵中因掉帧/像素跳变退化（v4 62G；
  v5 12G+2Miss），已全部回退，保留静态 D-10/D-11 配置。
- `srvision_verify.py::focus_window` 修复测试机 IME 抢占输入导致 SDL 收不到
  合成 WM_KEYDOWN 的问题（发送 en-US `WM_INPUTLANGCHANGEREQUEST`），
  clone original 短测恢复 21/21、66/66 Perfect。
- D-2026-12-25-03 BGA 预热：clone trainer 启动时预热全部 BGPIC/BGANIM/
  角色 mouth 纹理（`--no-preload-bga` 可关闭），输出 `preload: ...ms`；
  clone_original 掉帧 71→6，固定 profile `lead_ms=-35.7` 后 matrix_v7
  **8/11 曲全 Perfect、3144/3147 Perfect、2 Great（晚向边界）、1 Miss**
  （修前 3129/17G/1M、5/11）。证据
  `docs/evidence/logs/2026-12-25-bga-preload.txt`。

## 原版采集注意事项

- 原版必须 **WindowMode=ON**（窗口化 1:1 1280×720）；脚本只在该项不是 ON
  时临时修改 `SR.ini` 并在结束后恢复。独占全屏无法桌面复制，不在支持范围。
- 原版菜单使用其存档/启动时的当前选中槽位（本机每次启动为 SR01）；`--song`
  只是期望标签。需要跨曲时用 `--select-next N` 选择，脚本运行后用
  `judge.hit.noteTime` 与 `data/songs/<song>/chart/hard.csv` 对照，不一致会
  输出 `WARNING: original song slot check failed` 并写 `run.json` 的
  `original_song_check`。
- 启动使用 `srhook_launcher.exe`（`SRHOOK_FLOW_WATCH=1`、
  `SRHOOK_JUDGE_WATCH=1`），不设置任何 fixture 环境变量，走真实播放路径。
- 不要同时运行两个采集；脚本有 `Local\srvision_verify_collect` 互斥量，
  且演奏器检查目标窗口前台。

## 历史 SR01 单项基线与首轮复测（legacy/baseline profile）

| 运行 | profile | 判定 | 分数 | 说明 |
|---|---|---|---:|---|
| 原版 | legacy (`ofs=12`) | 221 Perfect / 14 Great | 54419 | 提前偏多 |
| 原版 | baseline (`ofs=10`) | 233 Perfect / 2 Great | 66095 | 两次重复之一 |
| 原版 | baseline (`ofs=10`) | 224 Perfect / 11 Great | 56228 | 两次重复之二（原版帧/DWM 抖动） |
| clone | legacy (`ofs=12`) | 235 Perfect | 68441 | 修正 legacy 实时输入丢键后 |
| clone | baseline (`ofs=10`) | 235 Perfect | 68441 | 两次重复均满分 |

- 所有整曲运行均 235/235 命中、0 Miss、气槽 59、result 0 clear。
- 推理/抓屏/注入链路一致，双方 FPS≈60，单帧推理平均约 7.6–8.1 ms
  （T600 Laptop GPU，含抓屏后预处理/解码）。
- 原版 `judge.hit.delta` 与 clone `offset_words` 的锚点/时钟不同
  （原版量化窗口 cached `now`，clone legacy 窗口 `hiTick`），原始偏移均值
  不应直接跨游戏比较；以命中数、判定等级分布、分数为回归依据。
- `legacy` 配置下原版出现 14 个 Great，而 clone 在 `ofs=10` 与 `ofs=12`
  下都保持 235 Perfect；说明 clone 在该窗口/硬件上的触发相位与原版存在
  差异，后续如追求同样分数尾部应继续调 clone 呈现/判定相位，而不是
  针对 clone 单独改视觉演奏器提前量。

### 顺带修复的 clone legacy 实时输入问题

原 `reader/main.cpp` 在 `clockMode=Original` 的每个扫描帧（包括
`deltaTicks==0` 的 60fps 渲染帧）无条件清空 `pendingLanes`，导致采用短促
33ms 注入的真实 SDL keydown 有约一半落在 `delta==0` 帧被丢弃（修复前
legacy 60fps 复测出现 123 Perfect/113 Miss；同条件原版 235/235 命中）。
现在 real SDL 输入在 `delta==0` 扫描帧保留 pending，下一次 `delta>0` 再判定；
`fixtureMode` 仍保留原有回放语义（fixture 测试不变）。修复后 legacy clone
235/235 命中、235 Perfect。`--clock precise` 作为备选仍可用（同条件
208 Perfect/27 Great，时钟语义不同）。

### D-2026-12-25-05 clean 突破

- 误差预算工具 `tools/analysis/srvision_error_budget.py`：精确模式满足
  `-offset = plan_err + key_err + poll_lat`，实测恒等误差 <0.01ms。
- 关键修正：同一 OLS 模型的 `fit_x`（不是另做稳健速度）+ horizon30 消除
  late clamp + 固定 lead 居中。clean precise SR01 的 std 3.85→1.68ms；
  SR10 1.48ms。
- 全矩阵结果（clean 宿主）：
  - `clone_precise`（最终 profile lead -22/h30）：**11/11 曲全 Perfect、
    3147/3147、0G/0M、0 late**；offset mean +0.493ms、std1.675ms、
    range -5.62…+5.82ms，最坏距 ±13.333ms 边界 7.51ms。
  - `original`（lead -35.2/h30）：**11/11 曲全 Perfect、3147/3147、
    0G/0M**；记录到46次>25ms视觉间隙（最大118.6ms）仍全 Perfect。
  - `clone_original`（lead -35.7/h30）：**10/11 曲全 Perfect、3146/3147、
    1G、0M、0 late**；SR06 初跑因外部失焦无效，单独重跑444/444 Perfect；
    SR01 唯一 Great(-43.59ms) 是 legacy 30Hz delta tick 相位边界，窗口
    距离 13.62ms 超阈值0.3ms，属于输入消费语义而非视觉/调度误差。
- 稳健回归（LMS/Theil-Sen）仍不回退使用；其改变速度的版本此前已证明会
  制造 precise 早向尾部。后续提升 clone_original 到 11/11 需要针对
  legacy delta0/tick 消费语义做专门方案并保持 original 对照，不应调 lead。

### D-2026-12-25-06 启动相位与可配置窗口

- `clone` 启动锁相：Play 首个音频回调锚点处一次性重锚定 30Hz heartbeat，
  `--start-phase-ms <ms>` / `--lock-start-phase` 可调，`--no-lock-start-phase`
  回退自由运行；不做持续 PLL/重采样。precise 默认开启（偏移0），
  clone_original 默认自由运行（显式传参才锁相）。
- 每轮自动写 `phase_trace.csv`（present/audio cursor/anchor/deltaTicks/扫描
  窗口/漂移），结束输出 `phase: summary`；`srvision_phase_report.py` 汇总
  活跃期漂移和按 judge 距离规则计算的最坏 Perfect 余量。
- SR01 实测：旧无锁相 1 Great(-43.59ms) → 锁相 0ms 235/235 Perfect
  （最小余量5.78ms）；-10ms 两次均全 Perfect（余量 9.70/3.65ms）；SR10
  -10ms 255/255 Perfect（余量3.73ms）。活跃期漂移约 -1.4～-1.95ppm，
  整首约 -0.28～-0.39ms；anchor age 约4.9±2.9ms。启动锁相消除主要
  相位差，但逐帧调度抖动仍会使单轮余量变化。
- precise 默认锁相后 SR01/SR10 仍全 Perfect；全矩阵10/11曲全 Perfect，
  SR06一次39.3ms宿主present stall覆盖33.3ms hold造成1G+1M，单独重跑
  444/444 Perfect。这是剩余宿主stall/hold期风险，不是锁相或精确映射回归。
- 判定窗口可配置：CLI `--judge-perfect-ms/--judge-great-ms/
  --judge-good-ms/--judge-scan-pad-ms`；默认值仍为1176/4704/9408 words、
  pad0，fixture/基准行为不变；训练/玩家模式可后续绑定同一配置。
- 新增 `srvision_lead_sweep.py`；SR05 pilot：lead -25/-35 时 original 与
  clone_original 均 414/414 Perfect；-45 时 clone_original 378P/36G、
  original 389P/25G，偏移均值同步晚移约10ms，定性支持窗口容差相似
  （clone_original 更窄/更快劣化）。
- D-2026-12-26-01 同版本全册（性能口径 stall 审计：只把造成 non-Perfect
  的 stall 视为需要重试）：`clone_original` 固定 phase -10 全11曲
  3147/3147 Perfect（13非致命gap，最小余量0.79ms）；`clone_precise`
  默认 phase0 全11曲 3147/3147 Perfect（std1.694ms，最小余量5.68ms）；
  `original` 全11曲 3147/3147 Perfect（35次gap，SR07启动崩溃后重试）。
  合计 9441/9441 Perfect；phase0 会让 clone_original SR02 出2个确定性
  Great，故 clone_original 全册使用固定 phase -10。证据
  `docs/evidence/logs/2026-12-26-clean-full-suite.txt`。
- SR05 细化晚侧 sweep（414 notes，单次）：clone_original
  phase -10 在 -25/-35 全P、-40 起1G、-45 58G、-50 122G；original
  在 -25/-35/-40 全P、-45 25G、-50 84G；到 -50 仍无 Good/Miss。
  两者均值约每5ms lead 晚移5ms，std保持~10ms；clone_original 更快劣化。
- D-2026-12-26-13 视频后回归（binary a8cfd27）：旧 lead -35.7 下
  clone_original SR02 出现 1G（tick 14369244 lane 15，窗口 30ms，距离
  13.435ms，audit real_nonperfect）；解析全册 3147 notes 后把 lead 提前
  5ms 到 -30.7。候选 SR02 247P 余量 8.22ms（clean late0）、-28.7 余量
  10.05ms（late1）未采用。SR04 首跑 host_stall 后重跑 clean；全册复测
  clone_original 11/11 3147/3147 Perfect（min margin 0.431ms SR06，
  8 gaps，late2），original 11/11 3147/3147 Perfect（40 gaps，late1），
  clone_precise 11/11 3147/3147 Perfect（mean/std +0.533/1.635ms，
  min margin 6.553ms）；三 profile 合计 9441/9441 Perfect。证据
  `docs/evidence/logs/2026-12-26-regression-lead-retune.txt`。

## 局限

- 仅验证 1:1 1280×720 窗口化 + 原版 UI 的闭环演奏；不覆盖缩放全屏、
  默认重绘 UI 的素材差异。
- 验证可见画面相对判定时钟的一致性，不包含声卡输出到耳朵的绝对延迟、
  DWM 合成/显示器扫描输出延迟；原版窗口化与 clone 全屏桌面的呈现路径不同。
- 基线依赖本机 GPU/显示/系统负载；换机器或模型/代码后应重新采集基线。
- 缺少 LibTorch/模型/Interception/驱动时工具和脚本直接报错退出，不进入
  默认 C++ 测试或 `srplayer` 构建。
