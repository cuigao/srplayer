# D-2026-10-18-05 帧率模式与音频时钟

- 状态：完成（部分待动态实测）
- 关联阶段：Phase 0/1
- 关联规格：`specs/04-audio-clock-and-frame-modes.md`
- 关联决策：`ADR-0002`

## 目标

确认原版游戏的帧率限制方式，以及音游使用的主时钟。

## 1. FPSMode

字符串表：

```text
FPSMode
NOSYNC
FULL
30FPS
15FPS
```

配置读取代码把字符串映射到内部值：

| 配置 | 内部值 |
|---|---:|
| NOSYNC | 3 |
| FULL | 2 |
| 30FPS | 1 |
| 15FPS | 0 |

构造函数默认：

```asm
mov dword ptr [esi + 0x9c], 2
```

即默认 `FULL`。

`FULL` 在 Present 参数中设置等待 VSync（`[ebx+0x9c] != 3` 时对应字段为 1），因此帧率跟随显示器刷新率。`NOSYNC` 立即 Present，不锁帧；`30FPS`/`15FPS` 使用定时器限帧。

当前 rip 未发现游戏自己的配置文件；首次运行按默认 `FULL`。

## 2. 音频时钟

音游更新时间在 `0x451870`。

若存在音频流对象 `TMusicUnit+0x1B2C`：

```asm
mov ecx, [esi + 0x1b2c]
mov eax, [ecx]
call dword ptr [eax + 0x18]   ; 取流位置
mov ebx, eax
shr ebx, 1                    ; bytes -> 16-bit words
```

否则使用 `TMusicUnit+0x1B30` 的计时值。

`ebx` 作为当前时间，与 Note 的时间字段比较：

- 单位：88,200 words/s；
- 立体声 44.1kHz 的 16-bit word 计数；
- 与谱面第一列同单位。

因此：

- 音符位置、判定窗口、自动演奏都基于音频位置；
- 帧率不影响音符时间/判定窗口；
- 帧率影响输入采样粒度和逐帧动画。

## 3. 输入采样

原版是 DirectInput，每帧读取键状态。`0x451570` 读取 8 个键状态字节，`0x451D05` 处理按键事件队列并映射到轨道。

因此：

- 60Hz 下输入量化约 16.7ms；
- 144Hz 下约 6.9ms；
- Perfect 窗口 ±13.3ms，帧率会明显影响实际可命中的边界。

## 4. 对复刻的要求

- 默认 `FULL`，等待 VSync；
- 主时钟用音频已播放 word 数，不用墙钟；
- 每帧读取一次输入，用该帧的音频位置判定；
- 训练器提供 `FIXED60`，固定 16.667ms 输入采样；
- 调试面板显示 FPS、音频缓冲、输入采样间隔。

## 证据

- `FPSMode` 字符串与配置映射代码：约 `0x41F3DF`。
- 默认值：`0x41C0FF`。
- Present/VSync：约 `0x41DBFB`。
- 主循环：约 `0x41E970`。
- 音频位置：`0x4518A7`。

## 结论

原版默认跟随显示器刷新率，不是固定 60。复刻程序必须把“音频时钟”和“帧率模式”分开实现。

## 未决

- DirectSound 缓冲大小与音频延迟。
- 输入是否真的每帧轮询，还是事件驱动 + 帧末处理。
- `FULL` 下具体 Present 参数与显示器刷新率的关系，需动态确认。
- 原版配置文件路径与 `FPSMode` 实际值。

## 下一步

- 运行原版，用 API Monitor/Process Monitor 确认配置文件和 DirectSound 缓冲。
- 用 x32dbg 记录一帧内的音频位置与输入处理顺序。
