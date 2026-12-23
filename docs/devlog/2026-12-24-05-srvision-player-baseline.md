# D-2026-12-24-05 C++ 视觉演奏器移植与闭环基线

- 状态：完成（`tools/vision` 独立 C++ 子工程 + 复测脚本 + SR01 基线；
  并修复 clone legacy 实时输入丢键）
- 关联：`specs/07-validation-and-debugging.md`、`tools/vision/README.md`、
  `docs/evidence/logs/2026-12-24-srvision-baseline.txt`、
  `tools/vision/baselines/sr01_baseline.json`
- 上游：`D-2026-12-24-04`（缩放滤镜管线）

## 1. 目标与依赖边界

用 srplay 模型（`srpnv3/save/exported.pt`）做 C++ 闭环演奏，替代人工输入，
以同一套“抓屏→推理→追踪→驱动注入”链路分别跑原版与 clone，作为可重复的
观感/时序检测基线。

- 推理必须 C++：`tools/vision/src/detector.cpp` 直接用 LibTorch TorchScript
  (`torch::jit::load` on CUDA)；不采用 Python 推理。
- 依赖全部外部可配置、不入库：LibTorch（直接链接 `<root>/include` 与
  `lib/*.lib`，绕过 TorchConfig 无条件 enable CUDA 导致的 MSVC 工具链检测
  问题）、模型权重（`local/models/srplaynet/exported.pt`，记录 SHA-256
  `e07f6faf...951c7b`）、`interception.dll`（动态 `LoadLibrary`）。
- 主构建、`srplayer` 与 16 个 C++ 测试不依赖本工具。

## 2. 移植内容与清理

- 新子工程 `tools/vision`：
  - `capture_dxgi`：DXGI Desktop Duplication，按目标客户区动态裁剪；修复原
    `cap` 未初始化 `m_running`、忽略多显示器输出选择、ACCESS_LOST 静默退出、
    无边界检查、回调异常直接终止线程。
  - `detector`：BGRA→RGB、mean/std 预处理、TorchScript forward、CPU 端
    sigmoid + C++ NMS；无 OpenCV；`--detect-raw` 用于单帧对拍。
  - `tracker`：原 `key_tracker_t` 回归/预测/ID 关联与 legacy 触发条件；
    `NoteTracker::feed` 改用稳定 `unique_ptr` 容器，避免 vector 重分配使
    指针失效；`tests/tracker_test.cpp` 覆盖 legacy 触发、`lead_ms`、速度
    回归、丢失清理。
  - `injector`：原 30 键 Interception 注入；去掉原 `kbsim` 构造时阻塞等待
    真实按键；RAII/退出释放全部按下键；自动扫描键盘设备。
  - `main`：全部 magic number 进 profile（ROI、NMS/阈值、阈值线、
    `play_ofs_px`、`lead_ms`、`hold_frames`、丢失帧数、分数几何）；默认值
    复现 `srpn-cpp`；新增目标窗口前台检查（失去前台不再向别处注入，优雅
    停止）、目标关闭检测、QPC/每阶段耗时/触发/按键 JSONL 日志、warmup、
    `--dry-run`、`--max-seconds/frames`。
- 坐标核对（srplay 合成数据坐标 ↔ 客户区 ↔ clone 逻辑）：
  - 240×240 视野屏幕 `(360,487)` ↔ 客户区 `(352,456)` ↔ `sheet(267,450)+(85,6)`；
  - 模型输入 128×224 屏幕 `(360,503)` ↔ 客户区 `(352,472)` ↔
    `sheet+(85,22)`；
  - 分数段 0 屏幕 `(229,578)` ↔ 客户区 `(221,547)`（截图验证，非
    ui.json 的 213,545）；
  - 适配器用 `GetClientRect`+`ClientToScreen`，不依赖外框边框 (8,31)。
- 分数解析修成 9 位、可配置；只做日志不参与控制。

## 3. clone legacy 实时输入修复（复测发现）

原 `src/reader/main.cpp` 在 Original 时钟下每个 `shouldScan` 帧（含
`deltaTicks==0` 的 60fps 渲染帧）无条件 `pendingLanes.clear()`。真实 SDL
keydown 是边沿事件，落在 delta==0 帧的按键被永久丢弃：
- 修复前 clone SR01 复测出现 123 Perfect/113 Miss（legacy 60fps）；
- 原版同条件 235/235 命中；说明原版 keydown 保持跨帧状态、不会丢；
- 修复：真实 SDL 输入的 pending 在 delta==0 扫描帧保留到下一次 delta>0；
  fixtureMode 的原有回放语义保留不做改动；
- 修复后 clone SR01 legacy 235/235 命中（235 Perfect，score 68441）。

## 4. 参数调优

- `legacy.json`（`play_ofs_px=12`）原版整曲：221 Perfect/14 Great，
  score 54419（平均偏早，delta +9.7ms）。
- 改 `play_ofs_px=10.0`（约推迟 2px≈6.5ms）为 `baseline.json`，原版短前缀
  30/30 Perfect；整曲两次：233 Perfect/2 Great（66095）与 224 Perfect/
  11 Great（56228），0 Miss，clear。
- clone 用 `baseline.json` 两次整曲均 235 Perfect（68441），0 Miss，clear；
  legacy 下也满分。原版仍有 0–11 个 Great 的帧/DWM 抖动尾部，作为基线容差。
- 原始 offset 均值锚点不同（原版 cached/量化 now，clone legacy hiTick），
  不直接比较；基线以命中数/判定分布/分数为准。

## 5. 验证

- `16 tests OK`（含新增独立 `srvision_tracker_test OK`）；
- `fixture_verify.py --pixel` overall OK（19 个 section 全过，含 pixel、
  fullscreen_scale、fps144 等）；
- `srvision_verify.py check --baseline tools/vision/baselines/sr01_baseline.json`
  对 baseline 运行 OK；
- 基线 JSON：`tools/vision/baselines/sr01_baseline.json`（原版 2 局、clone
  2 局，SR01 Hard，原版 UI，GL，1280×720，模型哈希固定）。

## 6. 决定

- 采用 `tools/vision` 独立 C++ 视觉演奏验证工具，不作为 `srplayer` 运行时
  依赖；后续复测沿用 `srvision_verify.py collect-clone/original` +
  `compare/baseline/check`。
- 保留 `legacy.json` 复现 srpn-cpp 默认，`baseline.json` 用于当前本机基线；
  基线绑定设备/模型/版本，换环境重新采集。
- 只覆盖 1:1 1280×720 窗口化 + 原版 UI；不覆盖缩放全屏、default UI 重绘
  素材差异、声卡/显示器绝对延迟。
