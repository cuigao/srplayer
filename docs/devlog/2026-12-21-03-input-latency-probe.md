# D-2026-12-21-03 SDL2 与 DirectInput 键盘路径延时/行为探针

- 状态：完成（本机 Interception 驱动级注入 + 最小 SDL2/DirectInput 探针，
  各 300 次单键 spin、200 次 30/60/144Hz 轮询、100 次 A+S 和弦、30 键扫描；
  行为/顺序/映射一致，驱动到 API 可读延时同一量级）
- 关联：`specs/04`、`specs/06`、`tasks/clock-chain.md`、`roadmap.md`、
  `tools/win32/input/README.md`、`src/render/text*` 无关

## 1. SDL2 与 DirectInput 路径差异

- SDL2：键盘事件经 Windows 输入子系统/窗口消息队列，由 `SDL_PumpEvents`
  /`SDL_PollEvent` 生成 `SDL_KEYDOWN/UP`；`event.key.keysym.scancode` 为物理
  scancode，`event.key.timestamp` 是 SDL 毫秒 tick（不是硬件时间戳），系统
  可产生 `repeat` 标志。
- DirectInput8：`CreateDevice(GUID_SysKeyboard)`、`SetDataFormat(c_dfDIKeyboard)`、
  前台非独占协作级别 + `Acquire()`；应用通过缓冲 `GetDeviceData` 排空
  `DIDEVICEOBJECTDATA`（`dwOfs` 扫描码、`dwData`、`dwTimeStamp`、`dwSequence`）。
  原版每次 30Hz 更新排空并只用扫描窗口判定，事件时间戳不参与分级。
- `SendInput`/`keybd_event` 合成的 Win32 输入不被 DirectInput 缓冲看到，因此
  对比测试使用 Interception 在键盘驱动栈注入同一类按键。

## 2. 最小探针（本地测试工具，不进入 srplayer）

- `tools/win32/input/srinput_probe.cpp`：单可执行程序支持
  `--mode sdl|dinput`、`--poll spin|30|60|144`、`--key <name>`、
  `--keys a,s`、`--sweep`、`--trials N`，动态加载 Interception DLL。
  - 发送前后记录 QPC（`send_before_us/send_after_us`），读取点记录
    `recv_us`/`latency_us`；
  - cadence 模式在每次 trial 前等待确定性的伪随机相位，使采样覆盖完整
    轮询周期（0..frame 间隔）；
  - SDL 记录 scancode/timestamp/repeat；DInput 记录 `dwOfs`/timestamp/sequence。
- `tools/win32/input/CMakeLists.txt`：x64 构建，链接 SDL2、dinput8、dxguid、
  winmm，并复制 SDL2.dll。
- `tools/analysis/input_latency_probe.py`：运行单键（spin/30/60/144Hz）、
  A+S 和弦和 30 键 sweep，统计 min/median/p95/max、timeout/mismatch/repeat，
  写 `out/input_latency_probe/summary.json`；缺少探针/DLL/驱动时跳过。

构建/运行：

```powershell
cmake -S tools/win32/input -B build-input-probe -G "Visual Studio 17 2022" -A x64
cmake --build build-input-probe --config Release
python tools\analysis\input_latency_probe.py
```

## 3. 实测结果（本机，Interception device 1，QPC 微秒）

单键 A（`--gap-ms 12 --hold-ms 3`）：

| 后端 | 轮询 | n | min | median | p95 | max | timeouts/mismatch/repeat |
|---|---|---:|---:|---:|---:|---:|---|
| SDL | spin | 300 | 251 | 744 | 1561 | 3419 | 0 / 0 / 0 |
| DInput | spin | 300 | 188 | 691 | 1511 | 2742 | 0 / 0 / 0 |
| SDL | 30Hz | 200 | 552 | 17177 | 31913 | 33571 | 0 / 0 / 0 |
| DInput | 30Hz | 200 | 539 | 17302 | 32023 | 33699 | 0 / 0 / 0 |
| SDL | 60Hz | 200 | 320 | 8757 | 16163 | 17149 | 0 / 0 / 0 |
| DInput | 60Hz | 200 | 361 | 8747 | 16136 | 17070 | 0 / 0 / 0 |
| SDL | 144Hz | 200 | 295 | 4004 | 7085 | 7823 | 0 / 0 / 0 |
| DInput | 144Hz | 200 | 248 | 3950 | 7017 | 7896 | 0 / 0 / 0 |

- spin 下 SDL 与 DirectInput 的驱动→API 可读延时几乎相同（中位差 ~53us，
  p95 差 ~50us），均约 0.2–3.4ms；
- 固定轮询下两者均由轮询周期主导，30/60/144Hz 的分布与原版 30Hz 排空
  （0/15/16/31–32ms）量级一致；
- 重复/unmatched/timeout 全为 0。

A+S 和弦（spin，100 trial）：

| 后端 | 完整收到两键 | A先于S顺序 | arrival delta median / p95 / max |
|---|---:|---:|---|
| SDL | 100/100 | 100/100 | 2us / 753us / 998us |
| DInput | 100/100 | 100/100 | 368us / 748us / 968us |

30 键扫描（spin）：SDL 与 DirectInput 均 30/30 匹配、0 timeout、0 mismatch。

## 4. 结论与边界

- SDL 路径在当前实现下不引入显著的额外驱动→API 可读延时；同轮询周期下
  SDL 与 DirectInput 延时分布一致。
- 双键/和弦在两路径都能同时收到且保持发送顺序；输入映射 30 键全部一致。
- 探针测的是 Interception 注入调用（驱动栈）到用户态 API 读取的延时，
  **不包含**物理键盘硬件→驱动、也不包含声卡输出延迟；Interception 自身
  IOCTL/调度开销包含在注入侧。
- 因此原版绝对硬件输入/输出延迟仍保持环境依赖记录；SDL/DirectInput 相对
  行为与可读延时已可按本探针复现。

证据：`docs/evidence/logs/2026-12-21-input-latency-probe.txt`。
