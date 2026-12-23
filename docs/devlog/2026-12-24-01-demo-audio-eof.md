# D-2026-12-24-01 Demo 音频 EOF 卡死修复

- 状态：完成（demo 音频补足到 12s；Reader 有音频时以音频流时长为曲长，
  EOF 不再反复重启音频，正常进入 Track3/Fade/Done）
- 关联：`specs/21-freeplay-flow.md` §16、`tasks/freeplay-flow.md`、
  `roadmap.md`
- 证据：`docs/evidence/logs/2026-12-24-demo-audio-eof.txt`

## 1. 根因

`data/songs/demo` 原 `audio/song.wav` 为 44100Hz 单声道 16-bit、352800 帧
= **8.0 秒**；`chart/hard.csv` 最后两个音符在 9.0s 与 9.999989s。
Reader 原曲长计算为：
`duration = max(10, 9.999989 + 2, 8.0) = 11.999989s`。

播放到 8.0s 时 `AudioClock` 广播 EOF：`cursor=frameCount`、`playing=false`，
`positionSeconds()` 固定 8.0。Reader 音频分支判断
`8.0 >= 11.999 - 0.001` 为假，于是再次调用 `audio.play()`；音频回调已无剩余
帧，立刻又置 `playing=false`，形成每帧重试但 `view.timeSeconds` 永远停在
8.0。flow 的 `streamEnded` 永不成立，因此卡死在 8 秒且不推进。

## 2. 实现

- `src/reader/main.cpp`：
  - `if (audioReady) duration = audio.durationSeconds();`（有真实音频流时
    以解码音频流时长作为权威曲长；无音频保持 `max(10, 最后音符+2)`）；
  - 音频分支 EOF 防护：若 `positionSeconds() >= duration-0.001` 或
    `>= audio.durationSeconds()-0.001` 则置 `playing=false`，不再调用
    `audio.play()`；随后 `view.timeSeconds >= duration` 钳制到曲长并触发
    `streamEnded`。
- `data/songs/demo/audio/song.wav`：保留原 8 秒内容，使用稳定秒段
  （seconds 1..2，原文件中 seconds 1..7 逐字节一致）续接 4 秒至 12.0 秒
  （44100Hz mono 16-bit, 529200 帧），使最后 9s/10s 音符有完整音频覆盖并
  与 `last note + 2` 尾段一致；RIFF/data 尺寸同步修正。
- `tools/analysis/demo_audio_verify.py`（接入 `fixture_verify.py`）：真实
  音频跑 demo（`--auto-free 1 --gauge 40 --no-intro --play --quit-on-end
  --flow-trace`），等待 flow `Play→Track3→Fade→Done`、`flow: done, result 0`；
  无音频设备时跳过。

## 3. 验证

- `srvalidate data/songs/demo`：errors=0 warnings=0；新 WAV 12.0s。
- `python tools/analysis/demo_audio_verify.py`：
  elapsed=13.64s rc=0 timeout=False phases=['Play','Track3','Fade','Done']
  -> OK（修复前真实音频旧代码会在 8.0s 停住并超时）。
- 全量回归：见证据日志（16 C++ 测试、`fixture_verify.py --pixel` 含
  `demo_audio`、`menu_pixel_verify.py`、`fixture_pixel_verify.py --original
  --jobs 4`）。
