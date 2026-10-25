# D-2026-10-25-17 保持音高的时间伸缩

- 状态：完成
- 关联阶段：Phase 5
- 关联规格：`specs/04-audio-clock-and-frame-modes.md`
- 关联记录：D-2026-10-20-07（0.25x–2.0x 初版，会变调）

## 问题

初版变速是**线性重采样**：`0.5x` 不但变慢，还降低一个八度。训练器慢放时听到的音高和原曲完全不同，不利于跟练。

## 选型

| 方案 | 结论 |
|---|---|
| 自己写 WSOLA | 无依赖，但 0.25x 附近音质明显变差，且要自己调参 |
| SoundTouch | LGPL，需要引入库 |
| **Signalsmith Stretch** | MIT、header-only、C++11、质量好 → 采用 |

依赖放在 `local/deps/`（不入库），由 `tools/fetch_deps.ps1` 下载：

```text
signalsmith-stretch   单头文件
signalsmith-linear    它的 STFT 依赖
```

CMake 在头文件存在时定义 `SR_HAVE_TIMESTRETCH`，否则退回重采样并在 UI 上提示。

## 实现

新增 `src/audio/time_stretch.{h,cpp}`，封装成与平台无关的类：

```cpp
bool prepare(channels, sampleRate);
void seek(start, source, frames, rate);                       // outputSeek 预对齐
void process(cursor, source, frames, rate, out, outFrames, gain);
```

关键点：**输入帧数 = 输出帧数 × rate**。

```text
process:  输出 N 帧 -> 消耗 round(N * rate) 帧输入
```

所以"消耗的输入帧数"就是流逝的歌曲时间，`positionSeconds()` 仍然是 `cursor / sampleRate`，与变速前完全一致，不需要改判定或滚动。

`AudioClock` 侧：

- `load()` 后 `prepare()`；
- `rate == 1.0` 走原来的 memcpy 快路径（零延迟）；
- `rate != 1.0` 走伸缩器；
- `seekSeconds()` 和**速度变化**都写一个原子 `seekRequest`，由音频线程调用 `seek()` 重新对齐（`outputSeek` 会把预卷算好，保证输出对齐目标位置）；
- 新增 `isPitchPreserving()` 给 UI 用。

速度变化去重：`setPlaybackRate` 每帧都会被调用，只有在数值真正变化时才请求重新对齐，否则会每个回调都 reset。

## 测试

新增 `srtimestretch_test`：

```text
440 Hz 正弦，48 kHz 立体声，2 秒
rate = 0.5 / 0.75 / 1.5 / 2.0
每档检查：
  1. seek 之后立刻有声音（outputSeek 对齐）
  2. 中段 1 秒的过零率换算频率仍是 440 Hz（±15 Hz）
  3. 游标走完整首（误差 < 2%）
```

结果：

```text
time_stretch_test: ok
```

集成冒烟：

```text
srreader --speed 1.5 --time 2 --screenshot ...
exit=0（音频设备运行 2 秒，无崩溃）
```

## 局限

- 0.25x 时瞬态会有轻微涂抹（STFT 类算法的通病）；
- 变速瞬间会重新对齐，可能有极短的相位跳变；
- 依赖缺失时仍会退化成变调重采样，UI 会显示 "stretch unavailable"。

## 后续

- 如果慢放音质不够，可以调 `presetDefault` 之外的分块/窗口参数，或按 rate 选择预设；
- A-B 循环的循环点接缝仍可能有轻微爆音，可加短交叉淡入。
