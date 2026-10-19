# D-2026-10-19-10 Normal / Easy / Auto

- 状态：完成（初版）
- 关联阶段：Phase 1
- 关联规格：`specs/06-difficulty-and-input.md`
- 关联记录：D-2026-10-19-09

## 目标

在 Hard 判定基础上接入 Normal/Easy 的 lane 折叠和 Auto Note。

## 规则

非 Hard：

```text
lane = lane % 10
if lane > 7:
    lane -= 5
```

- Normal：物理 lane 8/9 组输入忽略；
- Easy：只接受折叠后的 2..5 输入；
- Easy 中折叠后不在 2..5 的 Note 标记为 Auto；
- Auto Note：播放样本、气槽 +1，不加分、不增加 Perfect 连击、不触发谱号反馈。

## 实现

`RhythmJudge`：

- `load(package, difficulty)` 保存难度；
- `noteLane()` 按难度折叠；
- `handleKey()` 先做物理键过滤，再折叠输入 lane；
- `Judgement` 增加 `autoPlay`；
- Auto 事件在 `update()` 中产生。

读谱器：

- 新增 `--difficulty hard|normal|easy`；
- `ReaderView.difficulty` 控制音符 lane 折叠和 Auto tint；
- 字母 cell 使用折叠后的 lane；
- Auto 事件不触发谱号，只播放样本和加气槽。

## 验证

```text
srjudge_test: ok
```

覆盖：

- Normal 忽略物理 lane 8/9 组输入；
- Normal lane 8 折叠到 lane 3；
- Easy lane 0 不接受输入，作为 Auto；
- Auto 只增加气槽，不加分。

## 未决

- Normal/Easy 的字母显示是否应使用原 lane 还是折叠 lane 还需原版截图确认；
- Auto 是否应触发 HitLamp/谱号仍需动态验证；
- 难度选择 UI 仍未做，目前仅命令行；
- 失败/结算流程未接入。
