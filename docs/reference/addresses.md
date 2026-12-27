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
| `0x4089A0` | 流对象 vtable+0x18：`IDirectSoundBuffer::GetCurrentPosition` + 回绕 | 高 |
| `0x408450` | 流启动：`SetCurrentPosition(0)` + `Play(0,0,1)` | 高 |
| `0x6811E8` | 流对象 vtable；`+0x18` → `0x4089A0` | 高 |
| `0x41E3D0` | 心跳回调：`+A4` 子计数（10ms 触发 3/6/10，5ms 触发 6/13/20；仅 10/20 回零；13=66.7ms 取整）、`+318++`、`PulseEvent([form+8Ch])`（0x41E43A） | 高 |
| `0x41E970` | 主循环：先 `WaitForSingleObject(*[form+314h], INFINITE)` 加 mutex（0x41E9AC），按 FPSMode 等 `[+8Ch]`/Sleep，gate 后 `delta = +318 - +31C`、`step`、`ReleaseMutex`（0x41EB6B） | 高 |
| `0x41EA32..0x41EA6C` | FPSMode 门控：FULL/NOSYNC 恒 pass；30FPS `frames>0`；15FPS `frames>1` | 高 |
| `0x424310` | 创建主循环 mutex 对象（`CreateMutexA(NULL,FALSE,NULL)`）；`[form+314h]` 指向它 | 高 |
| `0x41C4EA` | `CreateEventW(NULL,FALSE,FALSE,NULL)` 创建 `[form+8Ch]` auto-reset 心跳事件 | 高 |
| `0x41CFF2` / `0x41D06A` | 状态切换/退出路径 `PulseEvent([form+8Ch])` | 高 |
| `0x41E550` | 主循环 step（`delta, device`，`ret 8`） | 高 |
| `0x423BC0` | music update 包装（`[form+2E8h]`，2 参） | 高 |
| `0x4035EC` | 创建 `0x44E730` 委托（vtable `0x6700FC`） | 高 |
| `0x44E730` | 主循环 update 委托（`delta, device`） | 高 |
| `0x44EAA1` | `delta>0` 调 `0x44F250`；随后 `0x44EAAA` 调 `0x451870` | 高 |
| `0x451870` | 主循环 tick 更新/判定（`delta>0` 或音频时间变化时扫描） | 高 |
| `0x4856F4` | `timeSetEvent(5/10ms,0x485660,obj,TIME_PERIODIC)` | 高 |
| `0x485660` | 定时器回调 thunk → `0x4857C0` | 高 |
| `0x4857C0` | 定时器包装，调 `0x41E3D0` | 高 |
| `0x4042B0` | 委托 thunk：`ecx=[delegate+4]`，`jmp [delegate+8]` | 高 |
| `0x432E00` | 视图委托 → `[app+24h] vtable+4(delta)`（1 参） | 高 |
| `0x432E50` | music 委托 → `[app+28h] vtable+4(delta, device)`（2 参） | 高 |
| `0x41EFB0` | 安装 `[form+2E4h]` 视图委托 | 高 |
| `0x41F050` | 安装 `[form+2E8h]` music 委托 | 高 |
| `0x432C60` | 设置 `[app+24h]`（克隆委托） | 高 |
| `0x432D30` | 设置 `[app+28h]`（克隆委托） | 高 |
| `0x4032F0` | Free Play 运行：装 music 委托、`0x422860`（mode 4）、跑主循环 | 高 |
| `0x41A3E0` | 双图交叉淡化（`form+188h`；alpha 追踪 + 旧图释放） | 高 |
| `0x41A8A0` | 单图淡出（`form+1CCh`；alpha 追踪） | 高 |
| `0x49A6A0` | 向精灵层追加矩形/事件（id `0x34`） | 高 |
| `0x497E00` | 设置节点绘制委托 `[node+0x84h]` | 高 |
| `0x497B80` | 节点绘制分发：调用 `[node+0x84h]` | 高 |
| `0x452630` | 创建绘制委托 `{fn, target}` | 高 |
| `0x44F2B0` | 音符区绘制（`SongSheet.png`） | 高 |
| `0x450850` | 背景/BGA 绘制（`BGPanel`，4 槽） | 高 |
| `0x4511E0` | 歌词绘制（`WordP`） | 高 |
| `0x44EF10` | 谱号绘制（`SongGclef.png`，缩放/重画） | 高 |
| `0x416D40` / `0x416C80` | 谱号两个对象的缩放 blit | 高 |
| `0x493AA0` | 精灵 blit（裁剪 + 调 `0x491580`） | 高 |
| `0x4938B0` | 歌词第一遍：`0x491420`，平均/sub | 高 |
| `0x4936C0` | 歌词第二遍：`0x4912C0`，平均/add | 高 |
| `0x491420` / `0x4912C0` | 歌词合成分派（`0x6718B0`/`0x671910`、`0x671890`/`0x6718D0`/`0x6718F0`） | 高 |
| `0x49C890` | `psubusb` 饱和减 | 高 |
| `0x49B930` | 饱和加（LUT `0x6C3CB8`） | 高 |
| `0x49C5D0` / `0x49C020` | 平均混合 | 高 |
| `0x450E10..0x450EB6` | 歌词四邻域：4 次 `0x4936C0`，偏移 `(0,1)/(1,0)/(2,1)/(1,2)` | 高 |
| `0x450Fxx` | 歌词描边：边缘像素写 `0x44` | 高 |
| `0x703994` | 全局能力位；bit23 = MMX 支持 | 高 |
| `0x491580` | 核心 blit，`format 0..7` 选 blitter | 高 |
| `0x490A00` | 核心 blit（hook 点），`[self+0x20]` 查 `0x6716F4` | 高 |
| `0x4827A0` | 零键色拷贝（`src != key` 才写 dest） | 高 |
| `0x6716F4` | blitter 表：idx 4 → `0x4827A0` | 高 |
| `0x49DE70` / `0x49DC70` | blitter format 4/…：16bpp↔32bpp 像素扩展/压缩 | 高 |
| `0x492B20` | 背景/大块 blit | 高 |
| `0x44FF80` | 背景对象矩形 → `[music+50h]` 精灵层 | 高 |
| `0x44FA70` | 时间事件：影片/BGA（index ≤0x1F） | 高 |
| `0x44FBC0` | 时间事件：图层/图片（index ≤7） | 高 |
| `0x44FE70` | 时间事件 type 3：BGA 槽图像 A（slot 0..3） | 高 |
| `0x44FF00` | 时间事件 type 4：BGA 槽图像 B | 高 |
| `0x4500B0` | 时间事件 type 5：BGA 槽位置/时长 | 高 |
| `0x420B20` | 停用/释放过渡对象（`[form+204h/208h/20Ch]`） | 高 |
| `0x44E6D0` | 停止音频流/全局 BGM，状态归 0 | 高 |
| `0x41B815` | `timeGetTime` 调用点（帧时间） | 高 |
| `0x41E0A0` | 事件泵（消息队列 `[form+158h]`，跳表 `0x41E2F0`） | 高 |
| `0x41E320` | 模态等待（Wait `[form+2E0h]`） | 高 |
| `0x41E450` | 鼠标 enter/leave（GetCursorPos/WindowFromPoint） | 高 |
| `0x406130` | GetDeviceState（0x100 键状态）→ lane | 高 |
| `0x406320` | DInput acquire/GetDeviceData 辅助 | 高 |
| `0x406450` | 8 键轮询/输入设备更新 | 高 |
| `0x409C40` | 视图 update 包装（`[form+2E4h]`，1 参；Free Play 为空） | 高 |
| `0x451670` | 气槽分段条（5 大段 7 帧 + 10 小段 2 帧） | 高 |
| `0x4517D0` | 分数数字（9 个精灵） | 高 |
| `0x451310` | 音色播放（16 声道轮转） | 高 |
| `0x44E730` | music unit 状态机（1..7；状态 3 才判定） | 高 |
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
| `0x451730` | 计分：Perfect `streak*20+15`（气槽满 +0x60）；Good +8 | 高 |
| `0x4517D0` | 分数 9 位精灵刷新：直接切帧，无滚动/缓动 | 高 |
| `0x452000` | 按键判定入口（`ecx=TMusicUnit`，arg=lane） | 高 |
| `0x4032F0` | Free Play 入口：设置难度/Auto、加载、mode 4、跑主循环 | 高 |
| `0x452380` | state 2：track 1 事件轨（BGA/影片 cue） | 高 |
| `0x452410` | state 4：track 3 事件轨（结算 cue） | 高 |
| `0x4524A0` | state 6：结果倒计时/重试输入（1=重试，0=继续） | 高 |
| `0x467F10` | Free Play 播放：0x4032F0 后按结果码更新最高分并回选曲 | 高 |
| `0x468200` | 最高分更新：仅 CLEAR（result 0）且非 AutoFree | 高 |
| `0x477AF0` | 选曲菜单（state 0 委托，8 键导航） | 高 |
| `0x4683F0` | SongScore/Rank 菜单（state 8，需从选曲主动进入） | 中 |
| `0x451570` | 8 键边沿检测（`[+2D48h]` 当前 / `[+2D50h]` 上次） | 高 |
| `0x44EB6C` | 曲末气槽>=40 判断 | 高 |
| `0x44EF10` | 谱号缩放/重绘 | 高 |
| `0x44F250` | 谱号等级衰减 | 高 |
| `0x451A09` | HitLamp 距离判断（`<=0x498`=1176=Perfect 边界时置 3） | 高 |
| `0x451A27` | 同一函数用 `<=0x24c0`=9408=Good 边界做自动 Miss/可判定 | 高 |
| `0x451F64` | HitLamp 计数器递减/显隐 | 高 |
| `0x4521D8` | 判定等级→谱号等级跳表 `[0x45208A,0x45208A,0x452102,0x452174]` | 高 |
| `0x452093` | Good/Miss：`TMusicUnit+0x218 = 0` | 高 |
| `0x45210B` | Good：`TMusicUnit+0x218 = 4` | 高 |
| `0x45217D` | Perfect：`TMusicUnit+0x218 = 6` | 高 |
| `0x452000` | 判定入口（`ecx=TMusicUnit`, arg=lane；消费 `+lane*4+0x2bd0` 的 grade） | 高 |
| `0x451BD4` | 分级阈值 `0x498/0x1260/0x24C0` → grade 3/2/1/0 | 高 |
| `0x451570` | 8 键轮询（`[dev+0x222..0x233]`）→ lane 0..7 | 中 |
| `0x406040` | 取 DirectInput 缓冲事件（8 字节：键码 + pressed） | 高 |
| `0x420D20` | 系统 SE 播放：表 `0x6704E0`，4 通道轮转 | 高 |
| `0x420FB0` | 是否有 SE 正在播放（倒计时/结果等待用） | 高 |
| `0x408770` | 音乐流从 0 重开（重试回 state 3） | 高 |
| `0x44E6D0` | 停流 + 停 SE + `state=0` | 高 |
| `0x450320` | BGA/场景动画推进（按 delta，`0x49A6A0` 定位） | 中 |
| `0x4505B0` | 角色动画推进（按 delta） | 中 |

## 数据表

| 地址 | 内容 |
|---:|---|
| `0x6D0458` | Free Play `TMusicUnit` 单例 |
| `0x6D0440` | `TGameThread` 单例（vtable `0x6845FC`；`+1C` 状态/结果，`+20` 结束） |
| `0x670AE8` | ASCII→轨道索引表 |
| `0x670AE0` | 音符纵坐标表（10 项） |
| `0x670A40` | 音符类型表（10 项） |
| `0x670A10` | 扫描码列→lane 表 `[0,1,2,3,8,9,4,5,6,7]` |
| `0x6704E0` | 系统 SE 名表（14 项：OK/Page/Attention/Err/Click01-06/Rain01-04） |
| `0x683A38` | `SongCapAuto.png` 字符串 |
| `0x683A48` | `SongCapDemo.png` 字符串 |
| `0x6C3CD4` | AutoAdv ON/OFF（CONFIGMENU） |
| `0x6C3D00` | AutoFree ON/OFF（Free Play auto 参数） |
| `0x6C3CFC` | 难度：RankEasy=2 / RankNormal=0 / RankHard=1 |
| `0x6C3D04` | Word：0=OFF / 1=Normal / 2=HiQuality |
| `0x6C3D08` | Anime ON/OFF |

## 渲染资源名

从 `SR.exe` 字符串表读取（只记录名字，不导出图片）：

| 资源名 | 用途 |
|---|---|
| `MusicPanel` / `BGPanel` | 主面板 / 背景层 |
| `Curtain00..10` | 幕布/过渡 |
| `SongSheet.png` | 音符区底图（`[+A4h]`） |
| `SongNote.png` | 音符条图集 205×198 = 5×41, 2×99 |
| `SongAlphabet.png` | 字母图集 410×105 = 10×41, 3×35 |
| `SongHitLamp.bmp` | HitLamp 39×45，3 tick 显示窗口（`[+11Ch]`） |
| `SongGclef.png` | 谱号 84×232（level 2 基准，`[+120h]`、`[+210h]/[+214h]`） |
| `SongScoreFrame.png` | 分数框 267×270（`[+A8h]`） |
| `SongPopLarge.png` | 大数字/气槽图集（`[+ACh]`） |
| `PopBig01..` | 气槽大段（5 个位置，7 帧 34×38，`[+1B0h]`） |
| `PopSmall01..` | 气槽小段（10 个位置，2 帧 15×17，`[+1C4h]`） |
| `Score00..08` | 分数 9 位（9 个 18×29，`[+1ECh]`） |
| `WordP` | 歌词层 1152×38，GDI 文本（`[+124h]`） |
| `SongCount.png` | 800×2724 = 12×800×227，`240,60`；帧 0=CONTINUE，1..10=9..0，11=GAME OVER |
| `SongCountYN.png` | 816×426，`232,240`，`(Y/N)` 单图 |
| `ContinueCount` / `ContinueInfo` | 结果覆盖层面板（同上两张图） |
| `CaptionPanel` | 说明牌容器（`[+130]`） |
| `SongCapAuto.png` / `SongCapDemo.png` | Auto/Demo 说明牌，`caption` `512,60,256,72`，2 帧，0.5 s 闪 |

## TMusicUnit 字段

| 偏移 | 类型 | 含义 |
|---:|---|---|
| `+0x138` | i32 | 状态机 |
| `+0x268` | i32 | 难度：0=Normal, 1=Hard, 2=Easy |
| `+0x26C` | i32 | AutoFree：0=普通、1=Auto、2=Demo（任意键中止）；来自 `[0x6C3D00]` |
| `+0x270` | i32 | Word 模式：0=OFF、1=Normal、2=HiQuality |
| `+0x274` | u8 | Anime 开关副本；演奏中 OFF 时跳过 `0x450320` |
| `+0x275` | u8 | Anime 开关副本；演奏中 OFF 时跳过 `0x4505B0` |
| `+0x130` | obj | `SongCapAuto.png` / `SongCapDemo.png` 说明牌（0.5 s 闪） |
| `+0x1B20` | ptr | Note 数组 |
| `+0x1B24` | i32 | Note 数量 |
| `+0x1B2C` | ptr | 音频流对象 |
| `+0x1B30` | i32 | 当前时间窗上界 hi（words） |
| `+0x1B34` | i32 | 当前时间 ms |
| `+0x1B38` | i32 | 当前时间窗下界 lo（words）；判定距离到 [lo,hi] 最近边界 |
| `+0x1B3C` | i32 | 视觉生成游标 |
| `+0x1B40` | i32 | 判定扫描游标 |
| `+0x1B18` | i32 | 最近一次音色 id |
| `+0x2B44` | i32 | 显示列表数量（上限 0x100，每条 16B） |
| `+0x2D58` | i32 | 气槽（0..59，>=40 过关；Perfect++ / Miss--） |
| `+0x2D5C` | i32 | 分数（上限 999,999,999） |
| `+0x2D60` | i32 | Perfect 连击（<=10） |
| `+0x2D64` | u8 | 跳过/中止标志 |
| `+0x2D68` | i32 | Esc 长按计数（>30 tick = abort） |
| `+0x2D6C` | i32 | 分数位数变化掩码；只写不读（仅 out/存档） |
| `+0x2D70` | ptr | 时间事件数组 |
| `+0x2D74` | i32 | 时间事件索引 |
| `+0x1B0` | obj[5] | 气槽十位数字精灵 |
| `+0x1C4` | obj[10] | 气槽个位数字精灵 |
| `+0x1EC` | obj[9] | 分数数字精灵 |
| `+0x0A4` | obj | 音符区层（`SongSheet.png`，`0x44F2B0`） |
| `+0x050` | obj | 背景层（`BGPanel`，`0x450850`） |
| `+0x1A0` / `+0x1A4` | obj | `SongNote.png` 两张 |
| `+0x1A8` / `+0x1AC` | obj | `SongAlphabet.png` 两张 |
| `+0x11C` | obj | `SongHitLamp.bmp` |
| `+0x120` | obj | `SongGclef.png` 层 |
| `+0x210` / `+0x214` | obj | 谱号主体两张 |
| `+0x0B0` | obj[10] | `PopBig01..10` |
| `+0x0C4` | obj[10] | `PopSmall01..10` |
| `+0x0E8` | obj[10] | `Score00..09` |
| `+0x0A594` | obj[4] | BGA 槽，每个 0x44 字节（`0x44FE70`/`0x44FF00`/`0x4500B0`） |
| `+0x0A6B4` | obj[8] | 可停止通道（事件 type 6） |
| `+0x04E18` | obj | BGA 矩形源（`0x44FF80` 迭代） |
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
+0x15 u8  auto_subtype
+0x18 i32 hit_effect_timer   ; 5=hit, 1=miss, 每 tick -1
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
