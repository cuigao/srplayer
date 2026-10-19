# D-2026-10-19-13 标定模式骨架

- 状态：完成（骨架）
- 关联阶段：Phase 1 / Phase 5 准备
- 关联规格：`specs/03-rhythm-rules.md`
- 关联记录：D-2026-10-19-12

## 目标

增加一个可进入的 Calibration 模式，但暂不实现实际标定测量。

## 实现

新增：

```text
--calibrate
```

行为：

- 不加载歌曲音频；
- 不初始化判定状态；
- 不响应音游键位；
- 显示 Calibration 窗口：
  - 当前 `--input-offset-ms`；
  - `Measurement is not implemented yet.`
  - 禁用的 `Start calibration (TODO)` 按钮；
  - `Exit` 按钮；
- `Esc` 退出。

Reader 模式保持原样。

## 验证

```text
srreader --calibrate
```

窗口启动正常，不进入歌曲、不触发判定、不修改 offset。

## 未决

- 节拍器；
- 30~50 次按键采样；
- median / trimmed mean / 标准差；
- 用户配置保存；
- 标定结果写回 `input_offset_ms`。

## 下一步

真正实现标定时，再接入音频节拍和统计；当前只保留入口和 UI 结构。
