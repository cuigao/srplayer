# tools/win32 · 原版运行时分析工具（开发期）

32 位注入器 + hook DLL，用于记录 `SR.exe` 的 D3D9/GDI/GDI+/DirectSound/WinMM
调用，并读取软件 framebuffer。**只用于分析，不进入 `srplayer`，不随发布包分发。**

## 构建

```powershell
cmake -S tools/win32 -B build-win32 -G "Visual Studio 17 2022" -A Win32
cmake --build build-win32 --config Release
```

产物：

```text
build-win32/Release/srhook_launcher.exe
build-win32/Release/srhook.dll
```

`SR.exe` 是 32 位，必须用 `-A Win32`；x64 构建会被 CMake 拒绝。

## 运行

```powershell
$env:SRHOOK_LOG = "$PWD\out\game-run\trace.log"
$env:SRHOOK_VERBOSE = "0"
.\build-win32\Release\srhook_launcher.exe `
  --log "$PWD\out\game-run\trace.log" `
  --cwd "$PWD\out\game-run" `
  "$PWD\out\game-run\SR.exe"
```

- `--seconds N`：到时结束进程；`0`/省略表示等待退出。
- `--cwd DIR`：目标工作目录（游戏数据目录）。
- `SRHOOK_LOG`：JSONL 输出路径；启动器也会用 `--log` 设置。
- `SRHOOK_VERBOSE=1`：额外记录 render/sampler state。
- `SRHOOK_FB_DUMP=<dir>` + `SRHOOK_FB_EVERY=<frames>`（默认 60）：在
  `Present` 时把锁定中的 1280x720 软件 framebuffer 写成 `fb_<frame>.raw`
  （BGRA，alpha 为 0，按 RGB 使用）。默认最多 32 帧。
- 像素捕获协议（与 clone `--pixel-dump` 对齐）：
  - `SRHOOK_FB_FIXTURE_ONLY=1`：只在 fixture 驱动的呈现帧 dump；
  - `SRHOOK_FB_INDICES=0,5,10`：只抓这些 fixture 下标，并把最大 dump 数
    设为列表长度（环境变量缓冲 2048 字节，`--pixel-indices` 用同一列表）；
  - `fb_dump` 日志中的 `fixture` 是 `presentedFixture = g_fixtureIndex - 1`，
    与 clone 输出的 `fb_<fixture>.raw` 一一对应；`render.blit` 的 `fixture`
    是下一帧下标（比较工具里已 `-1` 对齐）；
  - `path` 字段的 Windows 反斜杠在 JSON 中做双反斜杠转义；解析日志时
    用 `--original-dir --original-log --clone-dir` 交给 `pixel_compare.py`。

## 软件合成器写点（F10）

在游戏内按 `F10` 开/关 framebuffer 的 `PAGE_GUARD`（4 个页面，每帧每页一次）。
命中记录为 `watch.hit`，含 `EIP`、fault 地址和栈；`Present` 后自动重新武装，
4 帧后关闭。

- 第一次命中可能来自 `igd9trinity32.dll` / `d3d9.dll`（Present 读纹理），
  不是合成器；过滤含这些模块的栈。
- 曲目画面的合成器命中示例：`SR.exe+0x90BB6`（8-bit 拷贝），
  调用链 `SR+0x92C11 → 0x21D1C → 0x1EB93 → 0x32AE2 → …`。
- 核心 blit：`SR.exe` file VA `0x490A00`，thiscall，8 个栈参数，
  `this+0x20` 索引 `0x6716F4` 的 blitter 表（`0x482430..0x4827A0`）。

## 一层 blit（F11）

在游戏内按 `F11`，对 `0x490A00` 开一帧记录（`Present` 后自动关闭）。
参数：

```text
[dstX, dstY, width, height, srcBits, srcPitch, 0, 0]
```

示例（t=99.7）：

```text
音符 5 条 (22/47 x 99) -> sheet buffer 0A0E6020
光标 32x32 (640,660)   -> framebuffer 054C0000
音符 5 条              -> framebuffer 054C0000
```

这确认原版是**脏矩形合成**：静态背景/人物只在变化时画一次，每帧只重画
动态层。`dest` 与 `blit.trace` 里的 `scene` 相同即为最终 framebuffer。
歌词是例外：`TextOutW` **每帧**都会命中，歌词每帧重新栅格化。

## 歌词颜色条读命中（F9）

在游戏内按 `F9` 对歌词颜色条（`CreateDIBSection` 的 1152x38 32bpp）设
**硬件数据断点**（DR0..DR3，read/write，4 字节），命中时记录
`rva/dr6/slot/ebp/a1..a4`、`inScene`、`qbase/qtype` 和栈。为什么不用
`PAGE_GUARD`：

```text
CreateDIBSection 内存是 MEM_MAPPED + PAGE_READWRITE，
VirtualProtect(..., PAGE_GUARD) 返回 ERROR_INVALID_PARAMETER (87)
```

`SRHOOK_MASK_WATCH=1` 改为监视 2304x76 8bpp mask（4 个中心 dword）。
`SRHOOK_LAYER_WATCH=1`：减命中后记住 layer 指针，并在 Present 抓
`layer_present.raw`（应看到白字 + 黑描边）。
`SRHOOK_JUDGE_WATCH=1`：第一个 note blit 后对 `0x452000` 设执行断点，
逐条记录 `judge.hit`（lane/grade/noteIdx/now/nowLo/noteTime/delta）；
并在 Present 记录 `judge.trace`（每 lane 的 grade/noteIdx 变化 + 距离）。
`SRHOOK_JUDGE_ARM=1`：不依赖首个 note blit，在 state 1..3 的 Present 直接
arm `0x452000`。注意原版 **AutoFree 不走 `0x452000`**（实测 0 命中），
AutoFree 的逐 note 判定仍需要手动输入或内部事件注入。

歌词换行时会命中 `SR.exe` 的 MMX 混合原语：

```text
0x49C510  paddusb   dst = sat(dst + src)
0x49C5D0  位运算     dst = (dst + src + 1) / 2   (50% 平均)
0x49C890  psubusb   dst = sat(dst - src)
```

`0x4936C0` 分派，`0x450Dxx/0x451xxx` 是歌词更新函数。合成不是单一
alpha/key/additive，而是对颜色条做多次 **±1 行平移**后饱和加/减。

饱和减写进的是**私有 1280 宽 layer**（不是 tex1），首次命中时 dump
`blend_dst.raw`（24 行 x pitch 5120）；画面里是背景 + 黑色字形。
Present 时 layer 变为白字 + 黑描边，说明减后还有一次按 key 的白色 add。
随后把 layer 第 408 行起的 1280x48 拷到 tex1（kind4 blit）。

mask 侧：`0x4959F0` 每帧清零 mask（caller `0x450B81`），
`0x450CC0` 的 2x2 循环读 mask 写颜色条。

VEH 在 MMX 函数内触发时 x87 栈被占用，所以 `watch.hit` 用整数 `tms`
（`GetTickCount64`）而不是浮点 `t`。

## 滚动缓冲与自动抓取

`HookedBlit` 始终把 blit 压入内存环形缓冲（14000 条），F11 或自动条件触发时
dump 最近 4 帧。自动触发：

```text
kind 3  bg    宽>=320 高>=240 且不是 1280x720 全屏 present
kind 4  text  宽>=1000, y 350..435, 高<=60（歌词条）
30 帧冷却，最多 40 次
```

实测：

```text
歌词条   [0,408,1280,42]  -> layer，再 [0,408,1280,48] -> framebuffer
clef     [261,412,126,38]（dirty band；clef 本身是单张最近邻缩放）
HitLamp  [392,450,39,45]
音符     22/47 x 99
```

`[392,450,39,45]` 会 dump 3 路源（`hitlamp_src_<frame>_<n>.raw`）；
其中 pitch=156 的那路就是灯的原图，与 `ui/original/textures/hit_lamp.bmp`
逐像素一致（无 tint/多帧）。

clef 的每次 blit（`x==261 && w==126 && 412<=y<760`）都记 `clef.blit`，
含 `a[]/idx/special/dest/pitch`，用来观察 dirty band 序列。

clef 的每次 blit（`x==261 && w==126 && 412<=y<760`）都记 `clef.blit`，
含 `a[]/idx/special/dest/pitch`，用来观察 dirty band 序列。

歌词文字是 GDI `TextOutW`（不是 ExtTextOutW）：`Microsoft YaHei`、lfHeight=72、
charset 134、quality 4、白色、bk 透明。真实目标是 **1152x38 颜色条 +
2304x76 8bpp 二值 mask（2x）**；1920x1080 只是 window/compatible DC 的
`GetDeviceCaps`（显示器分辨率），不是缓冲区/资源。下采样是 **2x2 box**：
1152x38 颜色条只有 0/63/127/191/255 五级，白字 bbox 393x28，黑底为 key。
32bpp 下采样循环在 file VA `0x450CC0`（24bpp 变体 `0x450D90`）。
2x mask 下采样到 1x，文字 bbox 约 391x26.5。
白字 + 描边由 `0x49C510`(`paddusb`) / `0x49C890`(`psubusb`) 多次平移叠加，
不是单一 alpha 公式。reader 使用 YaHei 30 + `lyricY=15`（ink top 约 393）。

## 记录内容

- D3D9：`Direct3DCreate9/Ex`、`CreateDevice/Ex`、`Reset`、`Present`、`CreateTexture`、
  `SetTexture`、`SetSamplerState`、`SetRenderState`、`SetScissorRect`、
  `DrawPrimitive*`、`UpdateSurface/Texture`、`StretchRect`、
  `IDirect3DTexture9::LockRect/UnlockRect`；`Reset` 记录
  `d3d9.reset.before/after`（present 参数、screen、adapter_mode）；
  `SRHOOK_VERBOSE=1` 额外记录 `d3d9.sampler_state`；
- GDI/GDI+：`CreateDIBSection`、`BitBlt/StretchBlt`、`AlphaBlend/TransparentBlt`、
  `ExtTextOutW`、`TextOutW/A`、`GetGlyphOutlineW`、`CreateFontIndirectW/A`、`GdipCreateBitmap*`、
  `GdipDrawImageRectI`、`GdipSetInterpolationMode`；
- DirectSound：`DirectSoundCreate8`、`CreateSoundBuffer`、`Play/Stop/Seek/Frequency`；
- WinMM：`timeSetEvent`、`timeBeginPeriod`、`timeGetTime`；
- 调用方 `module+RVA`（可识别 `quartz.dll` 等动态模块）；
- 模块列表（启动时）。

## 时钟 / 输入 trace（`SRHOOK_CLOCK_WATCH=1`）

```powershell
$env:SRHOOK_CLOCK_WATCH = '1'
$env:SRHOOK_JUDGE_WATCH = '1'
$env:SRHOOK_DSOUND_POS = '1'   # 需要 dsound.pos；默认 0，避免影响歌曲时钟
```

新增 op：

```text
clock.sample   每 Present：now/lo、流对象位置、DSound play/write
dsound.pos     游戏调用 IDirectSoundBuffer::GetCurrentPosition 时
winmm.timegettime  timeGetTime 的 value + caller
dinput.event   GetDeviceData 的 ofs/value/stamp/seq（需 SRHOOK_DINPUT_TRACE=1）
dinput.state   GetDeviceState 的新按下键（需 SRHOOK_DINPUT_TRACE=1）
judge.unit     首次键按下时捕获的 TMusicUnit 指针
```

注意：

- 从 hook 线程直接对游戏缓冲调用 `GetCurrentPosition` 会返回
  `DSERR_PRIOLEVELNEEDED (0x88780046)`；`clock.sample` 改为读
  `[TMusicUnit+0x1B2C]` 的流对象（vtable +0x18）。
- DInput 时间戳单独用 `SRHOOK_DINPUT_TRACE=1`（不需要 CLOCK_WATCH）：
  它在 `CreateDevice` 和设备的 `GetDeviceState/GetDeviceData/Poll` 入口做
  5 字节 detour，保留对象 vtable，所以不会再破坏 `CreateDevice`。
  `dinput.event.stamp` 是 `DIDEVICEOBJECTDATA.dwTimeStamp`（ms，与
  `tms`/`GetTickCount64` 同基准）。实现与 A/B 见
  `devlog/2026-12-15-06-dinput-event-trace-and-judge-window.md`。
- `judge.hit` 同时记录 `now`（hi）、`nowLo`（lo）、`delta = note - now`、
  `deltaLo = note - nowLo` 和 `dist`（到 `[nowLo,now]` 的距离）。
  **grade 用 `[nowLo, now]` 窗口判定，不是 `delta`。**
- 分析脚本：`python tools/analysis/clock_chain.py <trace.log>`；
  `python tools/analysis/clock_window_compare.py <trace.log>`；
  `python tools/analysis/dinput_event_compare.py <trace.log>`；
  `python tools/analysis/judge_replay_compare.py <trace.log> <chart.csv>`；
  `python tools/analysis/make_fixture.py`、
  `python tools/analysis/make_fixture_fps.py`；
  本机 jitter 矩阵：`python tools/analysis/fixture_jitter_matrix.py`。
- `GetCurrentPosition` 的 vtable hook 默认关闭（`SRHOOK_DSOUND_POS=0`）。
  早期版本只保存一个全局真实函数指针，可能对歌曲流用错实现，导致
  `TMusicUnit+0x1B30` 一直为 0（谱面空白、gauge 不动）。现在每个 buffer
  保存自己的 `realGetPos`；只有时钟分析时才显式开启。
- `SRHOOK_DSOUND_HOOK=0` 可完全关闭 DirectSound vtable patch。

## C2 更新循环 trace（`SRHOOK_TICK_WATCH=1`）

```powershell
$env:SRHOOK_TICK_WATCH = '1'
$env:SRHOOK_TICK_SET = '1'   # update/clefcall/input/lamp
# 2: automiss/scan/judge/clefdec
# 3: event/judgeret/grade/panel
# 4: mainloop/update/panel/clefdec（机制自检）
# 5: heartbeat/mainloop/step/update（C2 链）
# 6: heartbeat/update/result/abort（Free Play flow trace）
```

- 在 `0x451870`、`0x44EAA1`、`0x451CEB`、`0x451F64` 等入口设执行断点；
- 每次命中记 `clock.tick`：`fn/rva/ret/self/now/lo/ecx/esi/edi`；
- `tick.arm` 在首个 Present 装载，之后每 120 帧重装，覆盖后建线程；
- 分析脚本：`python tools/analysis/clock_cadence.py <tick.log>`。

**C2 实际链（静态，D-2026-12-09-16）**：

```text
timeSetEvent(5/10ms) -> 0x41E3D0 心跳（+A4/+318/PulseEvent）
  -> 主循环 0x41E970（delta = +318 - +31C）
  -> 0x41E550(delta) -> 0x423BC0 -> 0x4042B0 -> 0x44E730(delta, device)
```

注意：

- x86 只有 4 个调试寄存器；每次只能测 4 个函数；
- 5ms/10ms 定时器回调是 `0x41E3D0`（心跳），**不是** `0x44E730`；
- 多媒体定时器/主循环线程上的硬件断点可能不命中，`clock.tick` 可能为空；
  C2 的最终确认以静态反汇编为准（`D-2026-12-09-16`）；
- 开 `SRHOOK_TICK_WATCH` 时会禁用歌词颜色/掩码的硬件断点，避免互相覆盖。

## Free Play 流程 trace（`SRHOOK_FLOW_WATCH=1`）

```powershell
$env:SRHOOK_FLOW_WATCH = '1'
$env:SRHOOK_FLOW_DETOUR = '1'   # 推荐：完整覆盖 state 4/5/6
# 可选，只为了 heartbeat/clock.tick：
# $env:SRHOOK_TICK_WATCH = '1'
# $env:SRHOOK_TICK_SET = '6'
```

- `flow.trace`（detour）：
  `state/sub/count/gauge/score/skip/result/done/now/lo/delta`；
  `now/lo` 是 `music+0x1B30/+0x1B38`（DSound play cursor）；
- 断点模式额外带 `f318/f31c`，但 state 4/5/6 可能丢失；
- `flow.result`：`0x44ECDD`（正常结果）或 `0x44E83C`（abort），
  detour 还会在调用后比较 `[TGameThread+0x1C]`；
- `heartbeat` / `clock.tick`：仅在开 `SRHOOK_TICK_WATCH=1` 时记录；
- 摘要：`python tools/analysis/flow_summary.py <trace.log|csv>`；
- 对比：`python tools/analysis/flow_compare.py <clone.csv> <original.log>`。

`SRHOOK_FLOW_DETOUR=1` 把 `0x44E730` 入口 5 字节改成全局 `jmp`
（trampoline 复制原 prologue），在任何线程上都能记录完整 state 1..7
（`"src":"detour"`）。流程 trace 不需要 tick watch；tick watch 的硬件断点
只用于心跳/更新节奏分析。`SRHOOK_FLOW_POLL=1` 是备选：4 ms 轮询
`[0x6D0458]` 的 music unit，但该指针在 state 3 结束时被清空，看不到
state 4/5/6。`count`（`+140`）是 state 6 的逻辑 tick，`sub`（`+13C`）是
CONTINUE 覆盖层帧号。

`0x44E843` 不适合作为硬件执行断点（实测会崩），使用 `0x44E83C`。

## 自动化输入（测试用）

原版演奏/倒计时输入走 DirectInput，`keybd_event`/`SendInput` 生成的输入
不会被 DirectInput 看到。用 Interception 驱动在键盘设备栈注入即可：

```powershell
# 需要 Interception 驱动 + interception.dll（见 tools/win32/input/inject_keys.py）
python tools\win32\input\inject_keys.py --device 1 enter:80
python tools\win32\input\inject_keys.py --device 1 y:80
python tools\win32\input\inject_keys.py --device 1 esc:1500   # 长按 abort
```

- 输入路径不需要 `SRHOOK_DINPUT_HOOK`（已删除）。旧的 vtable patch 会让
  原版 `CreateDevice(GUID_SysKeyboard)` 失败（`0x80070057`），演奏键盘
  不可用；现在只在显式 `SRHOOK_DINPUT_TRACE=1` 时对函数入口做 detour，
  对象 vtable 不动。
- state 6 倒计时接受 Enter（`Y` / `Space` / `Enter` 同义）；
  `flow_retry4.log` 实测 `6→3`，gauge/score 清零、音频 seek 0。
- lane 键注入已实测：按 SR01 谱面前 60 s 注入 75 个键，得到 75 条
  `judge.hit`；用 `[nowLo,now]` 窗口回放 clone，grade 75/75、
  score 6267 完全一致。
- 旧的 Esc hook（`SRHOOK_ESC_HOLD_MS`）仍可用，但不再需要；它直接改
  music update 的输入对象字节（`+0x19` 是 DIK Esc）：
  `SRHOOK_ESC_HOLD_MS = '1500'`。
- AutoFree：`SRHOOK_AUTOFREE=0|1|2` 每帧写 `[0x6C3D00]`（0=off、1=Auto、2=Demo）；`0` 用于把上次保存的 AutoFree 压回关闭。启动日志的 `flow.autofree` 行可用于确认取值生效。
  AutoFree 下原版自动 Perfect，气槽升到 59、分数保持 0。
- Word：`SRHOOK_WORD_MODE=0|1|2` 每帧写 `[0x6C3D04]`（0=WordOFF、
  1=WordNormal 36px 非抗锯齿 + 0x44 四邻域描边、2=WordHiQuality
  72px 抗锯齿 2x mask + 2x2 box + 四向饱和描边），日志行 `flow.wordmode`
  可确认取值。抓像素前显式设置，避免沿用原版上次保存的 Word 模式。
- FPSMode（dev-only，原版无正常配置入口）：`SRHOOK_FPSMODE=15|30|full|nosync`
  在 `Present` 中把 `[[0x6D0430]+0x9C]` 强制写成 0/1/2/3；不设置时不改
  原版字段。日志 `fpsmode.force`/`fpsmode.patch`（old/new/form/
  global_6c2190）/`fpsmode.hold`。`fixture.frame` 与 `flow.trace` 额外记录
  `rawDelta`（主循环 gate 传入的真实 delta），用于核对 30/15FPS 门控。
  实验脚本：`python tools/analysis/fpsmode_probe.py`（见
  `D-2026-12-28-03`）。
- 原版正常退出时可能把 AutoFree 配置落盘；测试用 launcher 超时终止，
  避免写配置。

## Fixture 回放（`SRHOOK_FIXTURE_*`）

用录制日志生成确定性的音频/输入 fixture：

```powershell
python tools\analysis\make_fixture.py out\game-run\dinput_trace2.log out\fixture_trace2
$env:SRHOOK_FIXTURE_FRAMES = "$PWD\out\fixture_trace2\frames.csv"
$env:SRHOOK_FIXTURE_INPUTS = "$PWD\out\fixture_trace2\inputs.csv"
$env:SRHOOK_FIXTURE_FPS = '30'   # 可选：Present 节拍 30/60/144（144 本机 cap ~60）
```

- `frames.csv`：`index,audio,delta`，audio 是每个 update 读取的 stream
  position（words）；delta 是 update 的逻辑 delta。
- `inputs.csv`：`index,dik,value`，value 0x80=按下。
- hook 在 state 3 每个 update 用 fixture 的 audio/delta，替换流对象的
  `vtable+0x18` 返回 fixture 位置，并用 `GetDeviceData` 注入按键事件；
- fixture 模式会自动启用 DInput 安全 detour；每个 update 只服务一次事件。
- `frames.csv` 第 4 列 `state` 用于虚拟化 stream-end：hook 在 update 前把
  `[stream+4]` 置 0/1，并在 `state==3 && next.state==4` 的 update 触发
  `Play→Track3`，不再依赖真实音频时长。
- `SRHOOK_FIXTURE_RENDER=1`：fixture active 期间把每个核心 blit 写成
  `render.blit`（含 fixture index 和 `a=[dstX,dstY,w,h,...]`），用于
  `fixture_render_compare.py` 对照 headless draw cue。
- `SRHOOK_FIXTURE_NOPRESENT=1`：fixture 模式下跳过真实 D3D9 Present，
  仅保留 QPC 节拍；用于突破窗口 DWM ~60 FPS cap、实测真正 144 FPS
  fixture（不交换 backbuffer，不用于截图）。
- clone 侧回放：

```powershell
srreplay --song data\songs\SR01 --frames out\fixture_trace2\frames.csv `
  --fixture-inputs out\fixture_trace2\inputs.csv
```

当前 POC 覆盖 state 3（Play）+ state 4/6/5 失败超时/结果 + state 6
Retry 输入 + CLEAR（AutoFree，`srreplay --auto-free 1`）+ ABORT（Esc，skip）；
audio/input 偏移参数可用于抖动扫描。
base 与 audio +882 words（10 ms）两种 fixture 下，原版/clone 都是逐 hit
0 mismatch（score 5541 / 1718）；`flow_retry2` 失败 fixture 也复现了
`3→4→6→5` 与 result 1。见 `devlog/2026-12-16-02-fixture-poc.md`。
`SRHOOK_FIXTURE_FPS=30/60` 是真正的 wall-time 运行（实测 30.0/60.0 FPS），
原版与 clone hit/grade/score 一致；144 在本机被 DWM/游戏限帧 cap 在 ~60 FPS。
见 `devlog/2026-12-16-03-fixture-render-rate.md`。
jitter 矩阵（audio ±1/2/5/10 ms、input ±1/2 帧）13 个变体全部逐 hit/score
0 mismatch。见 `devlog/2026-12-16-04-fixture-jitter-matrix.md`。

## 渲染 blit 分析（`render_blits.py`）

`blit.ring` / `blit` / `clef.blit` 记录可直接看层内顺序：

```powershell
python tools/analysis/render_blits.py out/game-run/clef.log --tag clef
python tools/analysis/render_blits.py out/game-run/hitlamp.log --tag lamp
python tools/analysis/render_blits.py out/game-run/blit.log --tag note
python tools/analysis/render_blits.py out/game-run/clef.log --frame 2701
```

输出每帧的 `note/clef/lamp/bg` 序列、坐标、尺寸和 caller，
用于确认 z 序和裁剪（例如谱号 < 音符 < HitLamp）。

## 音频时钟步进（`clock_steps.py`）

```powershell
python tools/analysis/clock_steps.py out/game-run/trace.log --op judge.trace
```

统计 `now` 的唯一步进；当前结果是全部为 882 words（10ms）的整数倍，
没有 1/2 words 步进。

## 关键注意

- D3D9 设备 vtable 必须**原地**改 `VirtualProtect` 后的槽位；替换对象 vtable
  指针会让 D3D9 内部 `Clear` 走到 `0xFFFFFFFF`。
- 曲目画面是软件合成：`tex1` 只 `LockRect` 一次，引擎保留 `pBits` 后每帧直接写；
  不要期待每帧 `LockRect`/`DrawPrimitive` 精灵。
- 菜单/开场是 `quartz.dll` 的 DirectStream 视频路径，和曲目画面不同。
- 所有 trace、raw framebuffer、截图都含游戏数据，**只留本地**（`.gitignore`
  已覆盖 `traces/`、`refs/`、`out/`、`fontprofiles/`）。
