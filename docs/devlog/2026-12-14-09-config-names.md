# D-2026-12-14-09 三项未决：分数动画、Word、Anime

- 状态：完成（静态）
- 关联：`specs/21-freeplay-flow.md`、`specs/19-main-loop-map.md`、`reference/addresses.md`
- 解决：D-08 的 3 个未决项

## 1. 分数没有滚动动画

`0x4517D0` 每次加分后按当前分数重算 9 位：

```text
for i = 0..8:
    q = score / 10^i
    if i > 0 and q == 0: hide digit[i]
    else:                show digit[i]; frame = q % 10
```

结论：

- **逐位瞬时切换，没有速率/缓动**；
- 前导零隐藏，个位始终显示；
- `+2D6C` 变化位掩码只写不读，本模块内无动画消费者；
  仅作为 out2 → `0x468200` → 存档表 `0x6D0D78`，该字段也无读取点。

## 2. `+270` = Word 模式

CONFIGMENU 的三个按钮：

```text
WordNormal     -> [0x6C3D04] = 1
WordHiQuality  -> [0x6C3D04] = 2
WordOFF        -> [0x6C3D04] = 0
```

所以 `+270`：

| 值 | 含义 | 歌词 |
|---:|---|---|
| 0 | WordOFF | 不绘制 |
| 1 | WordNormal | 36px / 3 行 |
| 2 | WordHiQuality | 72px / 4 行 |

## 3. `+274/+275` = Anime 开关

`AnimeON` / `AnimeOFF` 按钮写 `[0x6C3D08]`：

```text
AnimeON  -> 1
AnimeOFF -> 0
```

`0x4032F0` 把该字节复制到 `+274` 和 `+275`：

- `+274` 控制 `0x450320`（BGA/场景动画更新）；
- `+275` 控制 `0x4505B0`（角色动画更新）；
- 条件：`state != 0 && delta > 0 && (Anime || state != 3)`；
  即 **演奏中**只有 Anime ON 才更新，非演奏状态总是更新。

它们与 Auto 无关；Auto 是另外两个全局：

| 全局 | 选项 |
|---|---|
| `0x6C3CD4` | AutoAdv ON/OFF |
| `0x6C3D00` | AutoFree ON/OFF（`0x4032F0` 的 auto 参数） |

## 字段偏移映射方法

`0x43B5xx` 是 CONFIGMENU 的对象创建表：

```text
push <name string>
call 0x42C490
mov [esi+field], eax
```

逐项解出：

| 字段 | 对象 | 点击处理 |
|---:|---|---|
| `+0x104` | AutoAdvON | `0x43F8xx` |
| `+0x108` | AutoAdvOFF | `0x43F8xx` |
| `+0x10C` | AutoFreeON | `0x43F910` |
| `+0x110` | AutoFreeOFF | `0x43F970` |
| `+0x114` | RankEasy | `0x43F9D0` (difficulty=2) |
| `+0x118` | RankNormal | `0x43F9F0` (difficulty=0) |
| `+0x11C` | RankHard | `0x43FA10` (difficulty=1) |
| `+0x120` | WordNormal | `0x43FA30` (Word=1) |
| `+0x124` | WordHiQuality | `0x43FA50` (Word=2) |
| `+0x128` | WordOFF | `0x43FA70` (Word=0) |
| `+0x12C` | AnimeON | `0x43FA90` (Anime=1) |
| `+0x130` | AnimeOFF | `0x43FAF0` (Anime=0) |

## 产出

- `specs/21` 第 14/16 节、`specs/19` 6.2
- `reference/addresses.md`：配置全局、字段、资源名修正

## 遗留

- 结果码 0/1/2 在外层菜单的表现（C8），与本三项无关。
