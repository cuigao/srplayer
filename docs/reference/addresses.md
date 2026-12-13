# 地址速查

## 基线

```text
SR.exe SHA-256:
AF6884E8790D52F9830B5F28D690F579C785ECB26DE969BC4B72BD015F92B01B

版本: 1.0.0.3
Image base: 0x400000
```

> 地址仅对本 build 有效。换 build 必须重新核对。

## 音游函数

| 地址 | 作用 | 置信度 |
|---:|---|---|
| `0x446090` | `TMusicUnit` 构造/初始化附近 | 中 |
| `0x44AB00` | 开局初始化（气槽=20 等） | 高 |
| `0x44BF70` | 谱面加载 | 高 |
| `0x44C2E0` | 谱面解析循环 | 高 |
| `0x451870` | 主循环 tick 更新/判定（`delta>0` 或音频时间变化时扫描） | 高 |
| `0x41E3D0` | 心跳回调：`+A4` 子计数、`+318++`、`PulseEvent` | 高 |
| `0x41E970` | 主循环：`delta = +318 - +31C` | 高 |
| `0x41E550` | 主循环 step（`delta`） | 高 |
| `0x423BC0` | `&[form+2E8]` 委托包装 | 高 |
| `0x4035EC` | 创建 `0x44E730` 委托（vtable `0x6700FC`） | 高 |
| `0x44E730` | 主循环 update 委托（`delta, device`） | 高 |
| `0x44EAA1` | `delta>0` 调 `0x44F250`；随后 `0x44EAAA` 调 `0x451870` | 高 |
| `0x4856F4` | `timeSetEvent(5/10ms,0x485660,obj,TIME_PERIODIC)` | 高 |
| `0x485660` | 定时器回调 thunk → `0x4857C0` | 高 |
| `0x4857C0` | 定时器包装，调 `0x41E3D0` | 高 |
| `0x4042B0` | 委托 thunk → `0x44E730` | 高 |
| `0x41B815` | `timeGetTime` 调用点（帧时间） | 高 |
| `0x41E0A0` | 事件泵（消息队列 `[form+158h]`，跳表 `0x41E2F0`） | 高 |
| `0x41E320` | 模态等待（Wait `[form+2E0h]`） | 高 |
| `0x41E450` | 鼠标 enter/leave（GetCursorPos/WindowFromPoint） | 高 |
| `0x406130` | GetDeviceState（0x100 键状态）→ lane | 高 |
| `0x406320` | DInput acquire/GetDeviceData 辅助 | 高 |
| `0x406450` | 8 键轮询/输入设备更新 | 高 |
| `0x409C40` | 场景/渲染包装（`[form+2E4h]` vtable+4） | 高 |
| `0x451670` | 分数/气槽面板刷新 | 高 |
| `0x49AAA0` | 场景鼠标事件处理 | 高 |
| `0x41E2F0` | 事件泵跳表 | 高 |
| `0x49B190` | 场景图递归 tick（子节点 + `vtable+0x24`） | 高 |
| `0x4993B0` | 场景节点事件派发（`0x1025` 事件） | 高 |
| `0x49B000` | 场景图点命中（坐标→子节点） | 高 |
| `0x440A71` | 场景启动：复制全局模式到 `[scene+0x88]` | 高 |
| `0x440C90` | 按 `[scene+0x88]` 选择 mode 3/4/5/7/8 | 高 |
| `0x422540` | 置全局 mode 3 | 高 |
| `0x422860` | 置全局 mode 4 | 高 |
| `0x422920` | 置全局 mode 5 | 高 |
| `0x451730` | 加分 | 高 |
| `0x452000` | 按键命中 | 高 |
| `0x451670` | 气槽/分数面板刷新 | 高 |
| `0x451570` | 读取 8 个键状态 | 中 |
| `0x44EB6C` | 曲末气槽>=40 判断 | 高 |
| `0x44EF10` | 谱号缩放/重绘 | 高 |
| `0x44F250` | 谱号等级衰减 | 高 |
| `0x451A09` | HitLamp 距离判断（`<=0x498`=1176=Perfect 边界时置 3） | 高 |
| `0x451A27` | 同一函数用 `<=0x24c0`=9408=Good 边界做自动 Miss/可判定 | 高 |
| `0x451F64` | HitLamp 计数器递减/显隐 | 高 |
| `0x4521D8` | 判定等级→谱号等级跳表 `[0x45208A,0x45208A,0x452102,0x452174]` | 高 |
| `0x452093` | Good/Miss：`TMusicUnit+0x218 = 0` | 高 |
| `0x45210B` | Great：`TMusicUnit+0x218 = 4` | 高 |
| `0x45217D` | Perfect：`TMusicUnit+0x218 = 6` | 高 |
| `0x452000` | 判定入口（`ecx=TMusicUnit`, arg=lane；消费 `+lane*4+0x2bd0` 的 grade） | 高 |
| `0x451BD4` | 分级阈值 `0x498/0x1260/0x24C0` → grade 3/2/1/0 | 高 |
| `0x451570` | 8 键轮询（`[dev+0x222..0x233]`）→ lane 0..7 | 中 |
| `0x406040` | 取 DirectInput 缓冲事件 | 高 |

## 数据表

| 地址 | 内容 |
|---:|---|
| `0x670AE8` | ASCII→轨道索引表 |
| `0x670AE0` | 音符纵坐标表（10 项） |
| `0x670A40` | 音符类型表（10 项） |
| `0x670A10` | 扫描码列→lane 表 `[0,1,2,3,8,9,4,5,6,7]` |

## TMusicUnit 字段

| 偏移 | 类型 | 含义 |
|---:|---|---|
| `+0x138` | i32 | 状态机 |
| `+0x268` | i32 | 难度：0=Normal, 1=Hard, 2=Easy |
| `+0x26C` | i32 | Auto 标志 |
| `+0x274` | u8 | 自动播放/音效相关 |
| `+0x1B20` | ptr | Note 数组 |
| `+0x1B24` | i32 | Note 数量 |
| `+0x1B2C` | ptr | 音频流对象 |
| `+0x1B30` | i32 | 当前时间窗上界 hi（words） |
| `+0x1B38` | i32 | 当前时间窗下界 lo（words）；判定距离到 [lo,hi] 最近边界 |
| `+0x2B44` | i32 | 显示列表数量 |
| `+0x2D58` | i32 | 气槽 |
| `+0x2D5C` | i32 | 分数 |
| `+0x2D60` | i32 | Perfect 连击 |
| `+0x120` | ptr | GClef 面板/缓冲对象 |
| `+0x218` | i32 | 谱号反馈等级（6/4/0/2） |
| `+0x21C` | i32 | 上次绘制的谱号等级 |
| `+0x2B4C` | i32 | 谱号 4-tick 衰减计数器 |
| `+0x220` | i32 | HitLamp 计数器；音符距离 <= 1176 words 时设为 3 |
| `+0x11C` | ptr | HitLamp 高亮对象 |

## Note 结构

```text
+0x00 u32 time_words
+0x04 f32 seconds
+0x08 i32 sample_index
+0x0C i32 lane
+0x10 i32 lyric_index
+0x14 u8  auto
+0x15 u8  colored
+0x18 i32 state
```

大小 `0x1C`。

## KGO 脚本 VM

| 地址 | 作用 | 置信度 |
|---:|---|---|
| `0x427A4B` | VM 派发循环主体 | 高 |
| `0x427B10` | `PeekOpcode(ip)`，`u16[ip]`，含边界检查 | 高 |
| `0x670908` | handler 表，opcode `0x00–0x3F`（`+op*4`） | 高 |
| `0x670708` | handler 表，opcode `0x40–0xBF`（`0x670608 + op*4`） | 高 |

派发规则：

```text
length = 2
if op == 0x01:                 length = 6
elif (op - 3) <= 2:            length = 6      # 0x03 0x04 0x05
handler = table[op];  null -> 非法 opcode
```

实现 133 个 opcode（`0x00–0x98`）。完整 `opcode -> handler` 映射见 `docs/evidence/logs/2026-10-25-kgo-handlers.txt`。

## FPSMode

| 配置 | 内部值 |
|---|---:|
| NOSYNC | 3 |
| FULL | 2 |
| 30FPS | 1 |
| 15FPS | 0 |

默认 `FULL`。

配置映射代码约 `0x41F3DF`；默认值 `0x41C0FF`；Present/VSync 约 `0x41DBFB`；主循环约 `0x41E970`。
