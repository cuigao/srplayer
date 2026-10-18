# ADR-0001：跨平台 C++ 实现栈

- 状态：Accepted
- 日期：2026-10-18
- 关联：`devlog/2026-10-18-01-docs-and-decisions.md`

## 背景

最终程序要求精确复刻原版音游的时序、判定、音频和画面。Python 在音频回调、线程调度和输入采样上难以保证稳定，故最终实现采用 C++。

原版为 Windows-only，使用 Direct3D9 / DirectInput8 / DirectSound。复刻程序需要：

- 能精确控制音频帧时钟；
- 能按物理键位处理输入；
- 能按 1280×720 逻辑坐标绘制原版贴图；
- 保留平台兼容层，便于以后移植。

## 决策

采用：

```text
C++20
CMake
SDL2（或 SDL3）
OpenGL 3.3 Core
miniaudio（WASAPI/DirectSound 后端）
stb_image + stb_vorbis
Dear ImGui（仅调试/训练器）
```

平台层接口：

```cpp
class IPlatformWindow;
class IInputBackend;
class IAudioBackend;
class IFileSystem;
class IClock;
```

Windows 上优先验证；其他平台通过同一接口实现。

## 理由

- C++ 可用整数音频帧计数，避免浮点/调度漂移。
- SDL 提供窗口、输入、线程、文件等跨平台基础。
- OpenGL 3.3 足够做 2D 贴图、alpha 混合、整数缩放；以后可替换 D3D11。
- miniaudio 单头文件，支持 WASAPI/DirectSound，便于选择低延迟后端。
- ImGui 非常适合调试面板和训练器，但不参与正式 HUD，避免字体/像素偏差。

## 备选方案

| 方案 | 取舍 |
|---|---|
| Python + pygame | 原型快，但音频回调/线程时序不够稳；只用于验证 |
| C# + MonoGame/FNA | 可行，音频与输入控制较好；跨平台生态不如 C++/SDL 直接 |
| C++ + D3D11 + DirectSound | 最接近原版 Windows 行为；但跨平台性差 |
| Web + WebAudio/Canvas | 分发方便，但音频延迟和输入调度不可控 |

## 后果

- 需要自己实现 HyPack/Cocotte 解码器（可从 Python 原型移植）。
- 需要维护平台层接口，但换来跨平台和可测试性。
- 正式 HUD 必须用贴图绘制，ImGui 只做工具。

## 约束

- 游戏资源不随复刻程序分发；运行时从用户自己的游戏目录加载。
- 所有时序核心使用 `int64_t` word 计数，单位 88,200 words/s。
- 输入使用物理键位映射，不依赖当前系统键盘布局的字符。
