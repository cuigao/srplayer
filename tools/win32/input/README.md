# 驱动级键盘注入（测试用）

原版《Symphonic Rain》的演奏/倒计时输入走 DirectInput。
`keybd_event` / `SendInput` 生成的输入在 Raw Input 之后才进入系统，
DirectInput 看不到；Interception 在键盘设备栈内注入，原版会把它当作
真实按键。这个目录只是测试工具，不是运行时的一部分。

## 依赖

1. 安装 Interception 驱动（<https://github.com/oblitum/Interception>）。
   驱动安装后 `keyboard.sys` / `mouse.sys` 服务应为 Running。
2. 编译 `interception.dll`（和 Python 解释器位数一致）：

```bat
call "<VS>\VC\Auxiliary\Build\vcvars64.bat"
cl /nologo /LD /DINTERCEPTION_EXPORT /D_CRT_SECURE_NO_WARNINGS ^
   /I "path\to\Interception\library" ^
   "path\to\Interception\library\interception.c" ^
   /Fe:interception.dll
```

把 DLL 路径放到 `INTERCEPTION_DLL` 或 `--dll`。

> 不要用 `interception-python` 包自带的 `KeyStroke`（12 字节）。本机实测
> 它的 4 字节兼容层和 12 字节结构都不能让原版收到按键；必须用 upstream
> C 库的 8 字节 `InterceptionKeyStroke`（`code`/`state`/`information`）。

## 用法

```powershell
python tools\win32\input\inject_keys.py --device 1 enter:80
python tools\win32\input\inject_keys.py --device 1 y:80
python tools\win32\input\inject_keys.py --device 1 esc:1500
python tools\win32\input\inject_keys.py --device 1 a:24 sleep:200 s:24
```

- `--device`：官方 API 的键盘编号 1..10；本机 1 = 内置 PS/2，
  3 = USB HID 键盘。注入到 1 即可被 DirectInput 看到。
- `key:hold_ms`：`hold_ms` 是按下到抬起的毫秒数，默认 50。
- `sleep:ms`：等待，不发送。
- 原版 state 6 的 CONTINUE 接受 `Y` / `Space` / `Enter`；
  `N` / `Esc` 是继续（不重试）。

## 注意

- 游戏必须在前台（DirectInput 前台协作级别）；本工具不会切窗口。
- 旧的 `SRHOOK_DINPUT_HOOK` 已删除；输入路径不需要额外开关。若要做
  DInput 事件时间戳 trace，用 `SRHOOK_DINPUT_TRACE=1`（函数入口 detour，
  不会破坏 `CreateDevice`）。详见
  `docs/devlog/2026-12-15-06-dinput-event-trace-and-judge-window.md`。
- 用 WinForms TextBox 验证注入时，把 `ImeMode` 设为 `Disable`，否则
  中文输入法会吞掉按键。


## SDL2 / DirectInput 延时探针（test-only）

在 Interception 驱动可用时，可以构建最小探针并测驱动注入到用户态 API 可读延时：

```powershell
cmake -S tools/win32/input -B build-input-probe -G "Visual Studio 17 2022" -A x64
cmake --build build-input-probe --config Release
python tools\analysis\input_latency_probe.py
```

- `srinput_probe.exe --mode sdl|dinput --poll spin|30|60|144 --key a --trials N`
  用 QPC 记录注入前后与 `SDL_PollEvent`/`GetDeviceData` 读取时刻；
- `--keys a,s` 测同帧和弦，`--sweep` 扫全部 30 个游戏键位；
- 依赖本地 Interception DLL/驱动，不参与 `srplayer` 构建和运行；结果写入
  `out/input_latency_probe/`，缺依赖时脚本跳过。
