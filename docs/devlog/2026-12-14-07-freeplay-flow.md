# D-2026-12-14-07 Free Play 完整流程

- 状态：完成（静态）；暂停/中止未决
- 关联：`specs/21-freeplay-flow.md`、`specs/19`、`reference/addresses.md`

## 目标

补 Free Play 的 `入口 → 开场 → 演奏 → 结算 → 重试/退出` 流程。

## 结果

### 入口 `0x4032F0`

- 设置 `TMusicUnit` 的难度 `+268`、Auto `+26C`、附加 `+284`；
- 加载 `0x447480`；
- 清视图委托、装 `0x44E730` 到 `[app+28]`；
- `0x422860` → mode 4；
- `0x432A40` 跑主循环；
- 结束后读 `+2D58` 气槽、`+2D5C` 分数、`+2D6C`。

### 状态机

```text
1 开场 21 tick
2 track 1（0x452380）→ 完成
3 演奏（0x451870）→ 流结束
4 track 3（0x452410）→ 完成
  ├─ 气槽>=40 → 5
  └─ 失败 → 6
5 淡出/交还菜单
6 0x4524A0 倒计时：1=重试回 3，0=继续到 5
7 清理
```

### 结算/重试 `0x4524A0`

- `0x15`/`0x39`/`0x1C` → 重试；
- `0x31`/`0x01` → 继续/退出；
- 无输入约 10 秒倒计时；
- 返回 `1/0/-1`。

## 未决

- 失败文本/结果 UI 的完整对象（已确认 SongCount/SongCountYN）。

## 暂停/中止

- `[+2D64]` = 输入/跳过标志；
- 开场/启动阶段按键 → skip + abort（结果码 2）；
- 演奏中按键 → `+2D64=1`，结束到 state 5，结果码 2；
- `[form+88]` = 冻结/暂停标志；
- state 5 按 `+2D64`/气槽设置结果码 2/0/1。

## 结果 UI

```text
[+128] = SongCount.png      倒计时数字
[+12C] = SongCountYN.png    YES/NO 提示
```


## 产出

- `specs/21-freeplay-flow.md`
- `diagrams/freeplay-flow.mmd` + SVG
- `specs/19`、`addresses.md` 更新
