# 19 主循环函数地图（Free Play 交互与判定）

- 状态：草案（静态为主，逐步补动态）
- 关联：`specs/03`、`specs/04`、`specs/18`、`reference/addresses.md`
- 证据标记：`[静态]` / `[实测]` / `[推导]` / `[未决]`

## 1. 主循环骨架 `[静态]`

```text
0x41E970 主循环
  ├─ Wait [form+314h] INFINITE        ; FPSMode = FULL
  │  或 Wait [form+8Ch] 100ms         ; FPSMode = 30/15
  ├─ frames = [form+318h] - [form+31Ch]
  ├─ time   = [form+320h] - [form+324h]
  ├─ [form+31Ch] = [form+318h]
  ├─ [form+324h] = [form+320h]
  ├─ FPSMode 门控（FULL 恒 step；30FPS 需 frames>0；15FPS 需 frames>1）
  ├─ 0x41E450                        ; 鼠标 enter/leave
  └─ 0x41E550(delta)                 ; step
```

## 2. step `0x41E550` `[静态]`

```text
0x41E550(delta)
  ├─ if mode != 9: 0x41E0A0          ; 事件泵（mode 3/5/6）
  ├─ if mode ∈ {3,4,5} && !paused:
  │     for i < delta: 0x49B190      ; 场景图 tick
  ├─ if mode != 9 && !paused:
  │     0x406450(delta)              ; 8 键轮询/输入设备
  │     0x423BC0(&[form+2E8], delta, device)
  │        └─ 0x4042B0 -> 0x44E730   ; music unit update
  │     0x409C40(&[form+2E4], delta)  ; 场景/渲染
  └─ return
```

## 3. 函数表

| 地址 | 角色 | 关键证据 | 置信度 |
|---|---|---|---|
| `0x41E970` | 主循环 | wait、`+318-+31C`、FPSMode 门控、step | `[静态]` |
| `0x41E3D0` | 5/10ms 心跳 | `+A4++`、6/13/20 触发 `+318++`/`PulseEvent`、20 回零 | `[静态+实测]` |
| `0x41E450` | 鼠标 enter/leave | `GetCursorPos`/`WindowFromPoint`/`ScreenToClient`；0..0x4FF/0..0x2D0；`0x41DFF0` 事件 4/5 | `[静态]` |
| `0x41E0A0` | 事件泵 | Wait `[form+2E0]`；消息队列 `[form+158]`；跳表 `0x41E2F0`；`0x49AAA0` 场景鼠标 | `[静态]` |
| `0x41E320` | 模态等待 | Wait `[form+2E0]`；`[form+168]` 计数 | `[静态]` |
| `0x41E550` | step | 场景 tick、输入、music update、场景/渲染 | `[静态]` |
| `0x49B190` | 场景图 tick | 子节点递归 + `vtable+24` → `0x4993B0` | `[静态]` |
| `0x406450` | 8 键输入轮询 | `0x406130` GetDeviceState(0x100)、`0x406320` acquire/GetDeviceData；lane 位 | `[静态]` |
| `0x423BC0` | music update 包装 | `[form+2E8]` vtable+4 → `0x44E730` | `[静态]` |
| `0x44E730` | music unit update | 排空 DInput；`delta>0` 调 `0x44F250`；调 `0x451870` | `[静态]` |
| `0x409C40` | 场景/渲染包装 | `[form+2E4]` vtable+4，参数 `delta` | `[静态]` |
| `0x451870` | 扫描/判定 | `0x4519E2`、`0x451BD4`、`0x451CEB`、`0x451D05`、`0x451D7F` | `[静态+实测]` |
| `0x4519E2` | 距离计算 | note 到 `[lo,hi]` 最近边界 | `[实测]` |
| `0x451BD4` | 分级 | 1176/4704/9408 → grade | `[实测]` |
| `0x451CEB` | GetDeviceData | DInput 缓冲事件 | `[实测-静态]` |
| `0x451D05` | 事件处理 | scan code/pressed/timestamp → lane | `[实测-静态]` |
| `0x451D7F` / `0x451DE7` | 调判定入口 | `0x452000` | `[静态]` |
| `0x451A09` | 灯触发 | note 距离 ≤1176 置 3 | `[静态]` |
| `0x451A27` | 自动 Miss | 9408 边界 | `[静态]` |
| `0x451F64` | 灯递减 | 每 tick -1 | `[静态]` |
| `0x451670` | 分数/气槽面板刷新 | 判定/事件后刷新 HUD | `[静态]` |
| `0x452000` | 判定入口 | 消费 lane grade | `[实测]` |
| `0x4521D8` | grade→谱号跳表 | 6/4/0 | `[实测]` |
| `0x451730` | 加分 | Perfect/Great | `[实测]` |

## 4. Free Play 交互/判定链

```text
心跳 +318 (30Hz)
  -> 主循环 delta
    -> step 0x41E550
      -> 0x406450  8 键轮询 -> lane 位
      -> 0x423BC0 -> 0x44E730
           -> 排空 DInput 缓冲事件
           -> 0x451870:
                ├─ 读音频流 -> [lo,hi]
                ├─ 0x4519E2 距离 / 0x451BD4 分级
                ├─ 0x451A09 灯 / 0x451A27 自动 Miss / 0x451F64 灯递减
                ├─ 0x451CEB/0x451D05 处理 DInput 事件
                ├─ 0x451D7F/0x451DE7 -> 0x452000 判定
                └─ 0x451670 HUD 刷新
      -> 0x49B190  场景图 tick（BGA/人物，不是判定）
      -> 0x409C40  场景/渲染
```

## 5. 状态字段

| 字段 | 含义 |
|---|---|
| `[form+84h]` | 全局模式（3/4/5 场景播放；9/10 菜单/加载） |
| `[form+88h]` | 暂停/激活标志 |
| `[form+9Ch]` | FPSMode（0=15FPS，1=30FPS，2=FULL） |
| `[form+A0h]` | 心跳周期（5/10ms） |
| `[form+A4h]` | 心跳子计数器 |
| `[form+318h]` / `[form+31Ch]` | 逻辑帧计数 / 上次 |
| `[form+320h]` / `[form+324h]` | 时间累加 / 上次 |
| `[form+328h]` | 时间累加（另一份） |
| `[form+8Ch]` | 帧/定时事件 |
| `[form+314h]` | 主循环等待事件 |
| `[form+2E0h]` | 事件泵等待事件 |
| `[form+158h]` | 事件队列 |
| `[form+308h]` | 场景根（`0x49B190`/`0x49B000`） |
| `[form+2E4h]` | 场景/渲染对象（`0x409C40`） |
| `[form+2E8h]` | music update 委托（`0x423BC0`） |
| `[form+28Ch]` | 歌曲路径/ID 字符串 |

## 6. 未决

- `0x409C40` 目标对象 vtable+4 的具体绘制内容；
- `0x41E0A0` 跳表 `0x41E2F0` 各 handler 的语义；
- `0x41E450` 的 `0x41DFF0` 事件 4/5（mouse enter/leave）后续动作；
- `0x1025` 场景 tick 事件语义；
- Free Play 启动时全局模式（3 或 5）。
