# srvision — C++ 视觉演奏与观感一致性基线工具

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
- `trigger`：触发的 note/track/速度/`lead_px` 等；
- `key`：实际注入的 down/up；
- `score`：分数变化；
- `summary`：帧数、FPS、触发数、按键数、推理/帧间隔分位数、错误/停止原因。

实现要点：

- 推理/预处理/解码/追踪/触发条件与 `srpn-cpp` 默认行为一致：TorchScript
  `(confidence, class_probs)`、sigmoid 后 `conf>0.5`、`cls>0.06`、NMS
  `min_distance=24`/`max_pos_active=2`，轨迹回归/预测和触发区间在
  `src/tracker.cpp` 中并有 `tests/tracker_test.cpp`。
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

## 原版采集注意事项

- 原版必须 **WindowMode=ON**（窗口化 1:1 1280×720）；脚本只在该项不是 ON
  时临时修改 `SR.ini` 并在结束后恢复。独占全屏无法桌面复制，不在支持范围。
- 原版菜单会使用其存档中当前选中的歌曲/难度；`--song` 只是期望标签。脚本
  运行后用 `judge.hit.noteTime` 与 `data/songs/<song>/chart/hard.csv` 对照，
  不一致会输出 `WARNING: original song slot check failed` 并写
  `run.json` 的 `original_song_check`。
- 启动使用 `srhook_launcher.exe`（`SRHOOK_FLOW_WATCH=1`、
  `SRHOOK_JUDGE_WATCH=1`），不设置任何 fixture 环境变量，走真实播放路径。
- 不要同时运行两个采集；脚本有 `Local\srvision_verify_collect` 互斥量，
  且演奏器检查目标窗口前台。

## 实测结论（2026-12-24，SR01 Hard，原版 UI，1280×720）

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

## 局限

- 仅验证 1:1 1280×720 窗口化 + 原版 UI 的闭环演奏；不覆盖缩放全屏、
  默认重绘 UI 的素材差异。
- 验证可见画面相对判定时钟的一致性，不包含声卡输出到耳朵的绝对延迟、
  DWM 合成/显示器扫描输出延迟；原版窗口化与 clone 全屏桌面的呈现路径不同。
- 基线依赖本机 GPU/显示/系统负载；换机器或模型/代码后应重新采集基线。
- 缺少 LibTorch/模型/Interception/驱动时工具和脚本直接报错退出，不进入
  默认 C++ 测试或 `srplayer` 构建。
