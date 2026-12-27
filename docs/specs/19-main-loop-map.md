# 19 主循环函数地图（Free Play 交互与判定）

- 状态：核心主循环/Free Play 判定完成；流程细节见 `specs/21`，C6–C8 见 `specs/18`
- 关联：`specs/03`、`specs/04`、`specs/18`、`specs/20-render-layers.md`、`reference/addresses.md`
- 证据标记：`[静态]` / `[实测]` / `[推导]` / `[未决]`
- 地址只对 `SR.exe` 1.0.0.3（base `0x400000`）有效

## 1. 主循环骨架 `[静态]`

```text
0x41E970 主循环
  ├─ WaitForSingleObject(*[form+314h], INFINITE) ; 主循环 mutex（不是事件）
  ├─ fps = [form+9Ch]
  │   if fps < 2: WaitForSingleObject([form+8Ch], 100ms) ; 30/15：等心跳事件
  │   else if [0x6c2190] == 2: Sleep(1)                  ; FULL/NOSYNC 可选 1ms
  ├─ frames = [form+318h] - [form+31Ch]
  ├─ time   = [form+320h] - [form+324h]
  ├─ FPSMode 门控：
  │     FULL/NOSYNC(2/3)：恒 pass
  │     30FPS(1)：需 frames > 0
  │     15FPS(0)：需 frames > 1
  │     不满足 → ReleaseMutex 后回到循环开头（不更新 +31C）
  ├─ pass 时提交 [form+31Ch] = [form+318h]、[form+324h] = [form+320h]
  ├─ 0x41E450                        ; 鼠标 enter/leave
  ├─ 0x41E550(delta, device)          ; step
  └─ ReleaseMutex(*[form+314h])       ; 0x41EB6B
```

`+318` 由 5/10ms 心跳 `0x41E3D0` 推进；`delta` 是“自上次主循环以来
新增的逻辑帧数”，因此 step 是**固定步长追帧**，不是可变 dt。

**唤醒源复核（2026-12-28 静态反汇编）**：

- `[form+314h]` 是 `0x424310` 用 `CreateMutexA(NULL, FALSE, NULL)` 创建的
  4 字节互斥量对象的指针；主循环 `0x41E9AC` 用
  `WaitForSingleObject(*[form+314h], INFINITE)` 加锁，`0x41EB6B` 用
  `ReleaseMutex` 解锁。它**不是事件**，无竞争时立即返回，不是 VSync/定时器唤醒源。
- `[form+8Ch]` 由 `0x41C4EA CreateEventW(NULL, FALSE, FALSE, NULL)` 创建，
  是 auto-reset 事件。全程序 `PulseEvent` 只有 3 处：
  - `0x41E43A`（心跳 `0x41E3D0`：`+318++` 每个 30Hz tick 后 pulse）；
  - `0x41CFF2`、`0x41D06A`（状态切换/退出路径，唤醒等待中的主循环）。
- FPSMode 分支精确语义：`fps < 2`（30/15）额外 `WaitForSingleObject([+8Ch], 100)`
  （等 30Hz 心跳事件或 100ms 超时）；`fps >= 2`（FULL=2、NOSYNC=3）**不等待事件**，
  仅当全局 `[0x6C2190] == 2` 时 `Sleep(1)`；否则主循环可忙转（动态 FULL 下
  `0x41E970` 约 582 次/秒与之一致）。
- gate 代码对应 `0x41EA32..0x41EA6C`：`fps==1` 且 `frames==0` 时不 pass；
  `fps==0` 且 `frames<=1` 时不 pass；`fps>=2` 恒 pass；只有 pass 才在
  `0x41EB1D` 提交 `+31C = +318`。
- 动态确认（2026-12-28，`D-2026-12-28-03`）：dev hook 强制写
  `[form+9Ch]` 后，30FPS 实测约 29.84 step/s（rawDelta≈1），15FPS 约
  15.01 step/s（rawDelta≈2）；FULL 60fps fixture 约 59.9 step/s
  （rawDelta 0/1 交替）。FULL 与 30FPS 的 `delta>0` judge tick 窗口同为
  中位约 40ms，15FPS 约 70ms；详见 `specs/04`。

## 2. step `0x41E550` 全貌 `[静态]`

```text
0x41E550(delta, device)
  ├─ if [form+84h] != 9:
  │     0x41E0A0()                         ; 事件泵（内部只处理 mode 3/5/6）
  ├─ if [form+84h] ∈ {3,4,5} && [form+88h]==0 && delta>0:
  │     lock [form+30Ch]
  │     for i in 0..delta-1: 0x49B190([form+308h])   ; 场景图 tick
  │     unlock
  ├─ if [form+84h] != 9 && [form+88h]==0:
  │     if [form+304h] != 0: 0x406450([form+304h], delta)      ; 输入设备
  │     if [form+2E8h] != 0: 0x423BC0(&[form+2E8h], delta, device)
  │          └─ 0x4042B0 → 0x432E50 → [app+28h] vtable+4        ; music update（2 参）
  │     if [form+2E4h] != 0: 0x409C40(&[form+2E4h], delta)
  │          └─ 0x4042B0 → 0x432E00 → [app+24h] vtable+4        ; 视图 update（1 参）
  ├─ if [form+84h]==9 && [form+88h]==0:
  │     … 加载进度 / 场景切换（[+288h]、[+290h]、[+294h]）
  └─ if delta>0:
        lock [form+2DCh]
        1× 0x41A3E0 (双图交叉淡化)
        1× 0x41A8A0 (单图淡出)
        [form+204h/208h/20Ch] 插值 → 0x418A60 → 目标 vtable+3Ch
        三者都归零且 [+220h]!=0 → 0x420B20
        unlock
```

要点：

- step 有 **两个参数**：`delta` 与 `device`（`ret 8`，调用点 `0x41EB49`）。
- `0x41E0A0` 在 mode 4 下也会被调用，但函数入口只放行 **3/5/6**。
- **Free Play 的视图委托是空的**：`0x4032F0` 先用 `0x432C60` 清 `[app+24h]`，
  再把 music 委托装到 `[app+28h]`。因此 step 的 `0x409C40` 在 Free Play 是 no-op，
  画面全部由 music unit 的 `0x44E730`/`0x451870` 更新。
- 只有 mode **3/4/5** 且未暂停才推进场景图；step 的输入/music/视图更新
  则是 **mode != 9** 且未暂停。
- **Free Play 的全局模式是 4**（`0x4032F0` → `0x422860`）。
- `[form+88h]` 是暂停/冻结标志（不是“场景类型”）。
- `0x41A3E0` / `0x41A8A0` 是带阻尼的 alpha 过渡（`value += 2*delta` 逼近
  `target*param/100`），用于背景/立绘淡入淡出，不是判定。

## 3. 事件泵 `0x41E0A0` `[静态]`

事件结构（从 `[form+158h]` 队列取出，共 `0x1C` 字节）：

| 偏移 | 用途（按 handler 参数推断） |
|---:|---|
| `+00` | 事件类型 `0..8` |
| `+04` | 参数 A（多为 x） |
| `+08` | 参数 B（多为 y） |
| `+0C` | 参数 C（句柄/节点 id） |
| `+10` | 参数 D（按键/按钮） |
| `+14` | 参数 E |
| `+18` | 参数 F（时间或状态） |

分发跳表 `0x41E2F0`（9 项）：

| type | handler | 调用参数 | 语义 |
|---:|---|---|---|
| 0 | `0x49AAA0` | C, A, B | 鼠标移动 |
| 1 | `0x49ABB0` | D, C, A, B | 鼠标按下 |
| 2 | `0x49ACC0` | D, C, A, B | 鼠标抬起 |
| 3 | `0x49AF10` | C, E, A, B, &out | 点击/拖动（带结果） |
| 4 | `0x49B000` | A, B | 点命中（坐标→节点） |
| 5 | `0x49B060` | — | 鼠标离开 |
| 6 | `0x49B0F0` | F, C | 键盘/焦点 |
| 7 | `0x49B140` | F, C | 键盘/焦点 |
| 8 | `0x49B0A0` | F | 键盘/焦点 |

- type 0..5 先检查 `[form+E4h] >= -1`（鼠标捕获/命中 id 门控）。
- 队列由 `0x41DFF0` 写入并 `PulseEvent([form+2E0h])`；
  `0x41E450` 检测鼠标 enter/leave 后投递 type 4/5。
- 每次分发后 `dec [queue+10h]` 并移动环形游标 `[queue+0Ch]`。

## 4. music unit 状态机 `0x44E730` `[静态]`

> 完整流程（入口/开始/结算/重试）见 `specs/21-freeplay-flow.md`。

`[music+138h]` 是状态（1..7），跳表 `0x44EEF0`：

| 状态 | 地址 | 作用 |
|---:|---|---|
| 1 | `0x44E8A5` | 开场：先等 `[+140h]>=0x3C`，再 21 tick 逐帧显示 `[+150h..]`，缩放 `[+0A0h]` |
| 2 | `0x44E9F5` | 开始检查 `0x452380`；成功后置 3、音频 `play`、`0x451530` 清键、清 `+1B30/34/38/3C/40` 与气槽 |
| 3 | `0x44EA9A` | **演奏中**：`delta>0` → `0x44F250`（谱号衰减）；→ `0x451870`；流结束 → 4 |
| 4 | `0x44EB5C` | 结算判定 `0x452410`；气槽 ≥ `0x28` → 5，否则显示失败 UI → 6 |
| 5 | `0x44EBF4` | 结算/歌词淡出（`[+150h]` 逐个隐藏）→ 交给菜单 |
| 6 | `0x44ECF2` | 重试/继续 `0x4524A0`：1=重开（回 3），0=结束（到 5） |
| 7 | `0x44EDBD` | 重装失败覆盖层→6；本版无写入 `state=7` |

**只有状态 3 调用 `0x451870`**，所以音符判定严格发生在演奏态。

## 5. `0x451870`：扫描 + 判定准备 + 视觉生成 `[静态]`

### 5.1 时钟

```text
if [music+25Ch] == 0:                  ; 无音频流时的墙钟回退
    words = [form+328h] * 88.1
else:
    words = ([audio vtable+18h]()) >> 1 ; 流位置 words，88,200 words/s

ms = words / 88.2
if delta == 0 && words == [music+1B30h]: return
```

`[+1B34h]` 保存 ms，`[+1B30h]` 保存上一帧 words，`[+1B38h]` 保存
“上一帧 words”（用于判断已过点），`[+1B3Ch]` 是下一个待生成视觉的音符索引。

### 5.2 音符数组

| 字段 | 含义 |
|---|---|
| `[+1B20h]` | 音符数组基址 |
| `[+1B24h]` | 音符数 |
| `+1B3Ch` / `+1B40h` | 扫描/生成游标 |
| 记录 stride | `0x1C`（28 字节） |

记录字段：

| 偏移 | 含义 |
|---:|---|
| `+00` | 时间（words） |
| `+04` | 第二时间/长度 |
| `+08` | 音色 id（`>=0` 才是可演奏音符；`-1` 为事件/休止） |
| `+0C` | lane（0..29；难度过滤后 0..7 或 2..5） |
| `+10` | 歌词索引（`>=0` 时更新歌词） |
| `+14` | 自动演奏标志（Auto） |
| `+15` | 自动子类型 |
| `+18` | 命中特效计时（5=命中，1=Miss，逐帧 -1） |

### 5.3 距离与分级

```text
if noteTime > [1B38h]:  dist = noteTime - words
else:                   dist = [1B38h] - noteTime + 1
```

| dist（words） | 等级 | 含义 |
|---:|---:|---|
| `<= 0x498`（1176） | 3 | Perfect（13.3ms） |
| `<= 0x1260`（4704） | 2 | Good（53.3ms） |
| `<= 0x24C0`（9408） | 1 | 过窗（按键仍判 Miss，106.7ms） |
| 更晚 | 0 | Miss |

- `0x451A09`：`dist <= 1176` 且音符未演奏 → `[+220h] = 3`（HitLamp）。
- `0x451A27`：`dist > 9408` 且音符仍在未来 → 停止扫描（数组有序）。
- `0x451BC1`：把当前可用等级写入 lane 表：
  - `[+2BD0h + lane*4]` = 等级
  - `[+2B58h + lane*4]` = 音符索引
  - 仅在 `laneTable[lane] < grade` 时覆盖，保证取最好等级。
- 已过点（grade 0）→ 自动 Miss：气槽清 0、气槽--、`[note+18h]=1`。

### 5.4 Auto 演奏

```text
if dist == 0 && [note+08h] >= 0 && [note+14h] != 0:
    0x451310(note+08h)     ; 播放音色
    气槽++
    [note+18h] = 5
    0x451670()
```

### 5.5 歌词

`[note+10h] >= 0` 时，用 `[+1B1Ch]` 的 UTF-16 表取文本，`0x47CBD0`
更新歌词对象；`[+1B18h]` 记录最近音色 id。

### 5.6 两路输入

**A. DirectInput 缓冲事件**（`0x451CEB`）

```text
0x406040([device], [music+2C48h], count)   ; GetDeviceData
for each event:
    if event.pressed:
        scan = event.scanCode
        lane = 0x670A10[(scan-0x1E)]        ; 0x1E..0x27 → 0..9
             / +0x0A if scan in 0x10..0x19
             / +0x14 if scan in 0x2C..0x35
        difficulty filter [music+268h]
        if auto [music+26Ch] != 0: 跳过
        0x452000(lane)
```

`0x670A10` = `[0,1,2,3,8,9,4,5,6,7]`，把三行键位映射成 30 个 lane。

**B. 8 键轮询**

```text
0x406450 更新 [device+290h..] 的键位位图
0x451570: [music+2D50h..2D57h] = 上次键位
          [music+2D48h..2D4Fh] = ((keyState[0x222/0x224/0x226/0x227/
                                     0x22D/0x22E/0x231/0x233]) >> 7)
for lane 0..7:
    if current[lane] && !previous[lane]: 0x452000(lane)
```

### 5.7 音符视觉生成

- `[+2B44h]` = 当前视觉条数，上限 `0x100`；每条 16 字节：
  `{x, y, type, lane}`。
- 从 `[+1B3Ch]` 遍历音符：

```text
y = noteTime/294 - words/294 + 0x7C
if y <= -0x1E:      [1B3Ch] = 下一个; 跳过
if y >= 0x3F5:      跳过
x    = 0x670AE0[lane % 10] (+4 if note+18h > 1)
type = 0x670A40[lane % 10]
0x49A6A0([music+0A4h], {x, y, x+0x29, y+0x63})
[+2B44h]++
```

`0x49A6A0` 向 `[music+0A4h]` 精灵层追加一条事件（`vtable 0x6855D4,
id 0x34`），即**音符条是每帧重建的精灵/矩形**，不是独立长寿命对象。

### 5.8 HitLamp

`[+220h]` 每 tick 递减；`[+11Ch]` 是灯对象：

```text
if [220h] > 0: 显示 (vtable+0x30); [220h]--
else:          隐藏 (vtable+0x34)
```

### 5.9 时间事件轨 `[静态/部分]`

`[+2D70h]` 指向一组变长记录（dword 数组），`[+2D74h]` 是当前
**dword 索引**，`[+2D78h/7Ch/80h/84h]` 是 4 条轨的结束索引。

记录布局：

```text
+00  len       ; 记录长度（dword），处理完 idx += len
+04  time      ; 事件时间（ms）
+08  type      ; 1..7
+0C  arg0
+10  arg1
+14  arg2
+18  arg3
```

处理（`0x452210`）：

| type | 调用 | 推测作用 |
|---:|---|---|
| 1 | `0x44FA70(arg0, arg1)` | 影片/BGA（index ≤0x1F） |
| 2 | `0x44FBC0(arg0, arg1)` | 图层/图片（index ≤7） |
| 3 | `0x44FE70(slot, image)` | BGA 槽 0..3 的图像 A（image ≤0x1F） |
| 4 | `0x44FF00(slot, image)` | BGA 槽 0..3 的图像 B |
| 5 | `0x4500B0(slot, x, y, dur)` | BGA 槽位置/时长（x<0x500、y<0x1C2） |
| 6 | `[+A6B4 + arg0*4] vtable+0x10(0)` | 停止某通道 |
| 7 | — | 轨结束，`[+2D74h] = -1` |

BGA 槽结构在 `[music+0xA594 + slot*0x44]`，`0x44FF80` 每帧把
4 个槽的矩形追加到 `[music+0x50h]`。type 3/4/5 只改背景层，
不影响判定。

`0x4521F0` 返回 `[base + idx*4 + 4]`，即当前记录的 `time`，用于
和 `[+1B34h]`（ms）比较。

### 5.10 音色播放 `0x451310` `[静态]`

16 声道环形复用：

| 字段 | 含义 |
|---|---|
| `[+1A98h + i*4]` | 第 i 声道的音色 id |
| `[+1AD8h]` | 环形索引 |
| `[+1298h + i*4]` | 取音色对象的方式（0/1） |
| `[+0A98h + i*4]` | 音色对象 |
| `[+290h + i*4]` | 正在播放的实例 |

```text
if [+280h] == 0: return
在 16 个槽中找空闲或同 id 的槽
0x409570 / 0x409630 取音色对象（由 [+1298h] 选择）
0x47E590 播放
复用槽前先 [实例 vtable+0x10](0) 停止旧音
```

这就是 Free Play 的“按键/音符发声”，与判定分开。

## 6. `0x452000`：按键消费与判定 `[静态]`

```text
grade = [music + lane*4 + 0x2BD0h]
if grade < 0: return
noteIdx = [music + lane*4 + 0x2B58h]
if noteIdx >= 0:
    note = notes + noteIdx*0x1C
    if note+08h >= 0:
        0x451310(note+08h)       ; 播放该音符音色
        [music+1B18h] = note+08h
    note+18h = 5
else if [music+1B18h] >= 0:
    0x451310([music+1B18h])

switch grade:
  0,1 → 0x45208A
  2   → 0x452102
  3   → 0x452174
[music + lane*4 + 0x2BD0h] = -1
```

跳表 `0x4521D8 = [0x45208A, 0x45208A, 0x452102, 0x452174]`：

| grade | 后果 |
|---:|---|
| 0/1 | 反馈 `[+218h]=0`；气槽--；Perfect 连击 `[+2D60h]=0`；HUD；`0x44FF80` |
| 2 | 反馈 `[+218h]=4`；分数 +8；`[+2D60h]=0`；分数重绘；气槽不低于 0 |
| 3 | 反馈 `[+218h]=6`；`0x451730(3)` 加分；气槽++；HUD |

### 6.1 计分 `0x451730`

```text
grade == 3:
    streak = min([+2D60h] + 1, 10); [+2D60h] = streak
    add = streak*20 + 15
    if 气槽 == 59: add += 0x60
grade == 2:
    [+2D60h] = 0; add = 8
else: add = 0
[+2D5Ch] = min([+2D5Ch] + add, 999999999)
0x4517D0()    ; 9 位分数精灵
```

### 6.2 HUD 精灵

- 气槽 `[+2D58h]`：`0x451670` 显示为 **5 个大段 + 10 个小段** 的条形；
  大段 `[+1B0h]`（7 帧），小段 `[+1C4h]`（2 帧），用 `vtable+0x58(帧号)`。
- 分数 `[+2D5Ch]`：`0x4517D0` 取 9 位 → `[+1ECh]` 的 9 个对象（18×29 数字）；
  逐位直接 `vtable+0x58(digit)`，**无滚动/缓动**；前导零隐藏，个位始终显示；
  `+2D6Ch` 是位数变化掩码，只写不读（仅作为 out 传出）。

## 7. 重绘链 `[静态]`

> 资源名、帧公式与层回调见 `specs/20-render-layers.md`。

```text
每帧 step(delta, device):
  0x423BC0(&[form+2E8h], delta, device)
    → [delegate+8] = 0x4042B0 → 0x432E50(2 参)
      → ecx = [app+28h]
      → [ecx vtable+4](delta, device)      ; Free Play = 0x44E730
  0x409C40(&[form+2E4h], delta)
    → [delegate+8] = 0x4042B0 → 0x432E00(1 参)
      → ecx = [app+24h]
      → [ecx vtable+4](delta)              ; Free Play = 0（no-op）
```

- 两个委托都是 `{vtable, target, fn}`，vtable+4 = `0x4042B0`
  （`target = [delegate+4]`，`jmp [delegate+8]`）。
- `0x41EFB0` 设置 `[form+2E4h]`（视图，1 参）；`0x41F050` 设置
  `[form+2E8h]`（music，2 参）。
- Free Play 入口 `0x4032F0`：
  `0x432C60([app+24h] = 0)` 清视图，创建 `0x44E730` 委托后
  `0x432D30([app+28h] = music 委托)`；随后 `0x422860` 置 **mode 4**。
- 因此 Free Play 没有独立的视图/渲染委托；画面、音符、BGA、HUD
  全部由 music unit 的 `0x44E730` → `0x451870` 更新。
- 音符条：`0x451870` 每帧向 `[music+0A4h]` 精灵层追加矩形。
- HUD/气槽/分数：精灵对象 `vtable+0x58(帧号)`。
- 背景/人物：`0x49B190` 场景图 tick（与 ADV 共用）。
- 谱号：`0x44F250`，仅在 `delta>0` 时衰减。

### 7.1 两个精灵层 `[静态/推导]`

| 层 | 归属 | 写入者 | 内容 |
|---|---|---|---|
| `[music+0x50h]` | 背景/立绘层 | `0x44FF80`、`0x44FA70`、`0x44FBC0` | BGA 图/影片、背景矩形 |
| `[music+0xA4h]` | 音符层 | `0x451870` 视觉段 | 音符条（41×99 矩形） |

`0x49A6A0` 的流程：

```text
0x49A6A0(layer, rect):
  if layer+20h/21h 未激活: return
  0x499640(layer, rect)                 ; 入列表
  构造事件 {vtable 0x6855D4, id 0x34}
  call [layer vtable+4](&event)         ; 交给节点处理
  0x499520(layer, rect)                 ; 收尾/排序
```

所以“重绘”不是逐个 draw call，而是**每帧向层里追加矩形事件**，
由层节点在自己的 tick/draw 中消费。

### 7.2 精灵对象 API `[推导]`

从调用点归纳（vtable slot）：

| slot | 推测作用 | 证据 |
|---:|---|---|
| `+0x30` | 显示/激活 | `0x451F79`、`0x44EC3B` |
| `+0x34` | 隐藏/停用 | `0x451F8E`、`0x44ECE2` |
| `+0x38` | 设置位置 `(x, y)` | `0x440784`、`0x4407A2` |
| `+0x3C` | 设置 alpha/缩放（float bits） | `0x41A444`、`0x41E7FD`；`0x418A60` 做 int→float |
| `+0x58` | 设置帧号/状态 | `0x4516AA`、`0x4517D0` 内 |

### 7.3 时间事件轨 `[静态/部分]`

`0x451F91` 在每帧扫描 `[+2D70h]` 的事件表，到点后：

```text
0x4521F0() → 取事件
0x452210(type) →
    type 1/2 → 0x44FA70(index, arg)    ; ≤0x1F：影片/BGA
             0x44FBC0(index, arg)    ; ≤7：图层/图片
```

`0x44FA70` 会创建媒体对象（`0x452CD0`）、设置目标 `0x500`、
启动播放；`0x44FF80` 则把背景对象矩形每帧追加到 `[+50h]`。

### 7.4 step 末尾的过渡 `[静态/推导]`

`[form+204h/208h/20Ch]` 是三个过渡/背景对象，`[+218h]/[+21Ch]` 是
平滑值，目标为 `[+210h]*[+17Ch]/100`；三者都归零且 `[+220h]!=0` 时
调 `0x420B20`：

```text
0x420B20: 停用并释放 [+204h/208h/20Ch]，清 [+214h]=-1、[+218h]=[+21Ch]=0
```

### 7.5 两层淡入淡出 `[静态]`

**A. 双图交叉淡化 `0x41A3E0`**

```text
slot = [ctrl+1Ch]                     ; 0/1
speed = [ctrl+10h] * delta / 100
alpha[slot] 追踪 speed；alpha[slot^1] -= 2*delta
inactive 到 0 → 0x41A160(slot^1) 释放旧图
alpha 通过对象+1Ch 的 vtable+3Ch 写入（0x418A60 int→float）
```

调用点：`0x41E748`，`ctrl = form+188h`，参数 `delta, [form+178h]`。

**B. 单图淡出 `0x41A8A0`**

```text
if [ctrl+10h] > 0: speed = [ctrl+4] * arg2 / 100
else:              speed = [ctrl+4] * arg1 / 100
[ctrl+14h] 追踪 speed；到 0 后走 vtable+30h/34h 显隐
```

调用点：`0x41E776`，`ctrl = form+1CCh`，参数 `[form+17Ch], [form+184h], delta`。

两者都是**背景/立绘的 alpha 过渡**，不是音符判定。

## 8. 交互元素与更新入口

| 元素 | 更新/重绘入口 |
|---|---|
| 音符位置/下落 | `0x451870` 视觉段 → `0x49A6A0` 精灵层 |
| 音符判定 | `0x452000`（按键）/ `0x451BC1`（自动 Miss） |
| 音色播放 | `0x451310`（16 声道轮转） |
| HitLamp | `0x451A09` / `0x451F64` |
| 气槽分段条 | `0x451670` |
| 分数数字 | `0x4517D0` |
| 谱号 | `0x44F250` |
| 歌词 | `0x451A8B`（`note+10h`） |
| BGA/影片 cue | `0x44FA70`（≤0x1F）/ `0x44FBC0`（≤7） |
| BGA 矩形层 | `0x44FF80` → `[music+50h]` |
| 场景/人物 | `0x49B190` |
| 鼠标 UI | `0x41E0A0` → `0x49AAA0..0x49B0A0` |
| 视图/场景 | `0x409C40` → `0x432E00` → `[app+24h]`（Free Play 为空） |
| music 更新 | `0x423BC0` → `0x432E50` → `[app+28h]` |

## 9. 字段表

| 字段 | 含义 |
|---|---|
| `[form+84h]` | 全局模式（3/4/5 场景播放；9 加载/菜单） |
| `[form+88h]` | 暂停/冻结 |
| `[form+9Ch]` | FPSMode（0=15，1=30，2=FULL） |
| `[form+A0h]` | 心跳周期（5/10ms） |
| `[form+A4h]` | 心跳子计数器 |
| `[form+318h]` / `[form+31Ch]` | 逻辑帧计数 / 上次 |
| `[form+320h]` / `[form+324h]` | 时间累加 / 上次 |
| `[form+328h]` | 墙钟 ms（无音频回退） |
| `[form+8Ch]` | 心跳事件 handle（CreateEventW auto-reset；30Hz 心跳 + 状态切换 PulseEvent） |
| `[form+314h]` | 主循环 mutex 对象指针（0x424310 → CreateMutexA；0x41E9AC 加锁 / 0x41EB6B ReleaseMutex） |
| `[form+2E0h]` | 事件泵等待事件 |
| `[form+158h]` | 事件队列 |
| `[form+308h]` | 场景根（`0x49B190`/`0x49B000`） |
| `[form+304h]` | 输入设备对象 |
| `[form+2E4h]` | 视图 update 委托（→ `0x432E00`，1 参） |
| `[form+2E8h]` | music update 委托（→ `0x432E50`，2 参） |
| `[app+24h]` | 视图委托目标（Free Play 清 0） |
| `[app+28h]` | music 委托目标（Free Play = `0x44E730`） |
| `[form+28Ch]` | 歌曲/路径字符串 |
| `[form+204h/208h/20Ch]` | 过渡/背景对象（`0x420B20` 释放） |
| `[form+218h/21Ch]` | 过渡平滑值 |
| `[form+220h]` | 过渡完成标志 |
| `[0x6C2190]` | 全局显示/窗口模式变量（FULL/NOSYNC 的 `Sleep(1)` 条件；==2 时生效） |
| `[form+188h]` | 双图交叉淡化控制器（`0x41A3E0`） |
| `[form+1CCh]` | 单图淡出控制器（`0x41A8A0`） |
| `[form+178h/17Ch/184h]` | 淡入淡出速度参数 |
| `[music+138h]` | 状态 1..7 |
| `[music+0A4h]` | 音符精灵层 |
| `[music+050h]` | 背景/立绘精灵层 |
| `[music+25Ch]` | 音频流缺失/回退标志 |
| `[music+1B20h]` | 音符数组 |
| `[music+1B24h]` | 音符数 |
| `[music+1B30h]` | 上帧 words |
| `[music+1B34h]` | 上帧 ms |
| `[music+1B38h]` | 上帧 words（过点判定） |
| `[music+1B3Ch]` | 视觉生成游标 |
| `[music+1B40h]` | 判定扫描游标 |
| `[music+2BD0h + lane*4]` | lane 当前最好等级 |
| `[music+2B58h + lane*4]` | 对应音符索引 |
| `[music+2D58h]` | 气槽（0..59） |
| `[music+2D5Ch]` | 分数 |
| `[music+2D60h]` | Perfect 连击 |
| `[music+2B44h]` | 当前音符视觉数 |
| `[music+220h]` | HitLamp 计时 |
| `[music+2D70h/74h]` | 时间事件数组/索引 |
| `[music+2D48h..2D57h]` | 8 键当前/上次 |

## 10. 未决

### 核心主循环：无

`0x41E970` / `0x41E550` / `0x41E0A0` / `0x44E730` 状态 3 /
`0x451870` / `0x452000` / HUD / 场景 tick 的机制已闭合。

### 外围仍未逐指令展开

1. **外层应用状态机 `0x466F50`**：状态 1..10 与
   `0x4676B0/0x4678F0/0x467AC0/0x467CE0/0x467F10/0x4683F0`
   的屏幕语义未完整命名；只确认 Free Play 入口 `0x4032F0` → mode 4。
2. **事件泵 handler**：`0x49AAA0..0x49B0A0` 的 type 0..8 细节仍以推断为主。
3. **music 状态 1/2/4/5/6/7**：开场、启动、结算、淡出、重试、清理的
   精确条件（`0x452380/0x452410/0x4524A0`）未逐指令。
4. **mode 9 加载进度**：`+288/+290/+294` 的切换条件未逐指令。
5. **`0x41A3E0`/`0x41A8A0`**：淡入淡出的目标值/释放条件只到机制级。
6. **`0x41E320` 模态等待、`0x41E450` 鼠标 enter/leave**：入口已知，细节未展开。
7. **线程/外壳**：`0x4020C0` 初始化、`0x432A40` 消息循环、`0x466F50`
   屏幕循环的调用关系未单独成图。

### 10.1 外层状态表（部分）

`0x466F50` 的 `[app+1Ch]` 分发：

| state | handler | 已知 |
|---:|---|---|
| 1 | `0x4676B0`（scene `a01`） | 未命名 |
| 2 | `0x4678F0` | 未命名 |
| 3 | `0x4676B0`（scene `t01`） | 未命名 |
| 4 | idle | — |
| 5 | `0x467AC0` | ADV/场景，创建 `0x6D0464` |
| 6 | `0x467CE0` | 未命名 |
| 7 | `0x467F10` | 调 `0x422540`（mode 3） |
| 8 | `0x4683F0` | 调 `0x468A60`/`0x432FE0` |
| 9 | idle | — |
| 10 | `0x466FF6` | shutdown |

Free Play 入口 `0x4032F0` → mode 4，但它在哪个 state 被调用仍未串起。

0x1025 事件 `[推导]`：`0x42E83F` 在切换动画帧后把同一 `{vtable
0x6855D4, id 0x1025}` 事件发给自己，故它是**帧推进/tick**事件，
不是独立业务消息。
