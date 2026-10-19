# D-2026-10-20-02 输入偏移配置持久化

- 状态：完成
- 关联阶段：Phase 1 / Phase 5 准备
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-20-01

## 目标

把标定得到的 `input_offset_ms` 保存到本地配置，并在下次启动时自动读取。

## 实现

配置文件：

```text
local/config.json
```

格式：

```json
{
  "input_offset_ms": 12.5
}
```

读取规则：

- 启动时读取 `local/config.json`；
- `--input-offset-ms` 显式提供时优先于配置；
- 配置缺失/损坏时静默回退到 0。

保存入口：

- Calibration 面板的 `Use offset`；
- Reader 面板的 `Save offset`。

## 验证

手动写入：

```json
{"input_offset_ms":12.5}
```

启动后输出：

```text
input offset: 12.5 ms
```

Calibration 音频仍正常：

```text
calibration audio: 120 BPM, 4 samples
```

## 未决

- 配置目前相对当前工作目录，建议后续改到用户配置目录；
- 没有版本号/迁移机制；
- 没有保存其他设置（音量、难度、UI pack）。
