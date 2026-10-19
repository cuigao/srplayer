# D-2026-10-20-03 用户配置与音量/限幅

- 状态：完成
- 关联阶段：Phase 1 / Phase 5 准备
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-20-02

## 目标

把单一 `input_offset_ms` 配置升级为完整用户配置，并加入音乐/样本音量与混音限幅。

## 配置

默认路径：

```text
Windows: %APPDATA%\srplayer\config.json
Linux:   $XDG_CONFIG_HOME/srplayer/config.json 或 ~/.config/srplayer/config.json
macOS:   ~/Library/Application Support/srplayer/config.json
```

旧 `local/config.json` 仍作为迁移来源读取。

格式：

```json
{
  "format": "sr-config/1",
  "audio": {
    "music_volume": 1.0,
    "sample_volume": 1.0
  },
  "input": {
    "offset_ms": 0.0,
    "difficulty": "hard"
  },
  "ui": {
    "pack": "default"
  }
}
```

## 优先级

```text
命令行参数 > 用户配置 > 默认值
```

`--input-offset-ms`、`--difficulty`、`--ui` 显式提供时覆盖配置。

## 音量与限幅

`AudioClock` 新增：

```text
setMusicVolume()
setSampleVolume()
```

- 音乐在回调中乘 music gain；
- 样本 voice 在混音时乘 sample gain；
- 最终输出 clamp 到 `[-1, 1]`，避免和弦样本叠加削波。

Reader 面板新增：

```text
Music volume
Sample volume
Save settings
```

## 验证

写入 `%APPDATA%\srplayer\config.json`：

```json
{"input":{"offset_ms":12.5,"difficulty":"easy"},"audio":{"music_volume":0.8,"sample_volume":0.7}}
```

启动输出：

```text
input offset: 12.5 ms
calibration audio: 120 BPM, 4 samples
```

## 未决

- 配置保存的 UI 自动化测试；
- 音量曲线是否与原版一致；
- 配置 schema 校验/版本迁移；
- UI pack 切换需要重新加载资源，当前只保存名字。
