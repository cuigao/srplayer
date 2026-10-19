# D-2026-10-19-09 命中样本混音

- 状态：完成（初版）
- 关联阶段：Phase 1
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-19-08

## 目标

判定命中后播放标准包 `samples/` 中的样本，并与 `song.ogg` 音乐混合。

## 实现

`AudioClock` 新增：

```text
loadSamples(directory)
playSample(name)
sampleCount()
```

- 扫描 `samples/` 下的 `.ogg` / `.wav`；
- 样本名使用去扩展名的小写 stem；
- 样本解码后转换到音乐采样率/声道数；
- 播放设备回调同时混合：
  - 音乐播放光标；
  - 当前活动 sample voice；
- sample voice 结束后从列表移除；
- 使用互斥锁保护主线程触发与音频回调之间的 voice 队列。

`RhythmJudge` 现在返回：

```cpp
Judgement { Grade grade; std::string sample; }
```

命中、Auto Note 和自动 Miss 都会保留对应样本名；读谱器在判定后调用
`AudioClock::playSample()`。

## 验证

SR03 启动：

```text
audio: audio/song.ogg (44100 Hz, 155.992 s, 86 samples)
```

`srjudge_test: ok` 仍然通过。

## 未决

- 样本音量/声像/限幅未校准；
- 同一 tick 多个样本时没有做混音峰值限制；
- 样本播放与音频延迟仍未测量；
- Auto Note 的样本播放规则待动态确认；
- `Key.pak` 仍通过标准包 `samples/` 导入，不直接读取原包。
