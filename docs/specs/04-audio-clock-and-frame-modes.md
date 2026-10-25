---
status: draft
confidence: high (静态) / medium (延迟)
evidence: [D-2026-10-18-05]
---

# 04 音频、时钟与帧率

## 音频资源

| 文件 | 内容 |
|---|---|
| `song.ogg` | 44.1kHz 立体声 16-bit，歌曲/伴奏 |
| `Key.pak` | 该曲按键样本 OGG，按谱面 `sample` 字段索引 |
| `EvSE.pak` / `Game.pak` | 系统 SE |

样本触发：

- 命中 Perfect/Great/Good：播放样本。
- Miss：不播放。
- Auto：在音符时间播放。
- 静态代码未发现样本变调参数；倾向原速播放，待试听确认。

## 主时钟

```text
1 frame = 2 words
88,200 words/s
t_now = 已播放的 16-bit word 数
```

判定、滚动、自动演奏全部使用 `t_now`。

## 播放速度与时间伸缩（训练器）

训练器支持 `0.25x`–`2.0x` 播放速度，并且保持音高。

```text
rate = 1.0            直接 memcpy，零延迟、零处理
rate != 1.0           Signalsmith Stretch 做时间伸缩，音高不变
依赖缺失              退回线性重采样（会变调），UI 显示提示
```

实现要点：

- 每个音频回调输出 `N` 帧，向伸缩器输入 `round(N * rate)` 帧，因此**消耗的输入帧数就是流逝的歌曲时间**，时钟仍为 `cursor / sampleRate`；
- 跳转（seek / A-B 循环 / 速度切换）用 `outputSeek()` 重新对齐，保证输出与目标位置对齐；
- 伸缩器只在音频线程访问，UI 通过原子 `seekRequest` 请求重新对齐；
- 参数栈：输入/输出使用平面缓冲，最大块按需扩容。

```text
Push 依赖：local/deps/signalsmith-stretch + local/deps/signalsmith-linear
许可证：MIT
```

验证：`srtimestretch_test` 用 440 Hz 正弦在 `0.5 / 0.75 / 1.5 / 2.0` 四档测试，输出频率保持 440 Hz（±15 Hz），seek 后立刻有声音，游标走完全曲。

## 原版 FPSMode

| 配置 | 内部值 | 行为 |
|---|---:|---|
| `NOSYNC` | 3 | 立即 Present，不锁帧 |
| `FULL` | 2 | VSync，跟随显示器刷新率（默认） |
| `30FPS` | 1 | VSync + 30FPS 限帧 |
| `15FPS` | 0 | VSync + 15FPS 限帧 |

默认值来自构造函数：`FULL`。

## 复刻程序模式

| 模式 | 说明 |
|---|---|
| `FULL` | 默认，VSync，跟随显示器 |
| `NOSYNC` | 不锁帧 |
| `30FPS` | 30FPS 限帧 |
| `15FPS` | 15FPS 限帧 |
| `FIXED60` | 固定 60Hz 输入/逻辑更新，训练器用 |

当前 `srreader` 初版使用 miniaudio + stb_vorbis 解码音频，以播放光标作为
谱面时间源；输入/判定尚未接入。

## 帧率对行为的影响

- 音符位置、判定窗口：**不受影响**（音频时钟）。
- 输入采样：每帧一次，60Hz 约 16.7ms，144Hz 约 6.9ms。
- 逐帧动画：HitLamp、气槽颜色等按帧计数，FPS 越高实际时长越短。

## 复刻要求

- 默认 `FULL`，与原版一致。
- `FIXED60` 只用于训练器，UI 明确标注。
- 调试面板显示：
  - 实际 FPS；
  - 音频缓冲帧数；
  - 输入采样间隔；
  - `t_now` 与最近一次判定的差值。

## 待实测

- DirectSound 缓冲大小。
- 输入事件与音频位置的对应关系。
- 是否存在固定音频延迟补偿。
- `FULL` 在 60/120/144Hz 下的实际表现。
