---
status: verified
confidence: high
evidence: [D-2026-10-26-03]
---

# 14 引擎窗体（"DFM"）格式

`SR.exe` 里嵌着界面定义文本，格式接近 Delphi 的 `.dfm`，但**不是**二进制 `TPF0`，
而是带 UTF-8 BOM 的纯文本，按窗体分块、块间用 0 填充。

本文只记录"能读出来什么"；把它归一化成我们自己的布局数据见 `specs/15-neutral-layout.md`。

## 定位

```text
共 16 个窗体，0 个解析失败，0 行无法理解
```

| 窗体 | 类 | 控件数 | 文件偏移 |
|---|---|---:|---|
| `DlgUnit` | `TDlgUnit` | 6 | `0x2c941b` |
| `MovieUnit` | `TMovieUnit` | 2 | `0x2c9abb` |
| `ConfigMenu` | `TConfigMenu` | 60 | `0x2c9bc3` |
| `SaveMenu` | `TSaveMenu` | 40 | `0x2ccfc3` |
| `SubWinUnit` | `TSubWinUnit` | 48 | `0x2d0ac3` |
| `StageUnit` | `TStageUnit` | 21 | `0x2d4243` |
| `AvgUnit` | `TAvgUnit` | 2 | `0x2d524b` |
| `MapUnit` | `TMapUnit` | 13 | `0x2d5363` |
| `EndingUnit` | `TEndingUnit` | 2 | `0x2d6460` |
| `MusicUnit` | `TMusicUnit` | 59 | `0x2d6588` |
| `TitleMenu` | `TTitleMenu` | 17 | `0x2d9713` |
| `AlbumMenu` | `TAlbumMenu` | 32 | `0x2daf50` |
| `SoundMenu` | `TSoundMenu` | 35 | `0x2dd268` |
| `SongSelectMenu` | `TSongSelectMenu` | 9 | `0x2deff0` |
| `NameEntryMenu` | `TNameEntryMenu` | 54 | `0x2df9f0` |
| `SongScoreMenu` | `TSongScoreMenu` | 50 | `0x2e2d03` |

## 语法

```text
object <Name>: <Class>
  <Key> = <Value>
  object <ChildName>: <ChildClass>
    ...
  end
end
```

- 缩进只是排版，解析时不依赖；
- 行尾 `CRLF`；
- 键可以是点号路径（`Font.Name`、`Font.Style`）；
- 值有 5 类：

| 类别 | 例子 |
|---|---|
| 整数 | `Left = 482`、`Width = -3` |
| 布尔 | `Visible = False`、`MouseControl = True` |
| 标识符 | `Font.Charset = SHIFTJIS_CHARSET`、`Font.Pitch = fpFixed` |
| 字符串 | `Font.Name = 'ＭＳ ゴシック'`（`''` 转义为 `'`） |
| 集合 | `Font.Style = []`、`= [fsBold]` |

二进制值（`{ ... }`）在现有 16 个窗体里没有出现。

## 边界判定

- 窗体起点：`object ` 前 3 字节是 `EF BB BF`（BOM），或前 1 字节是 `00`；
- 行内出现的 `object `（例如错误字符串 `... Event object does not match.`）不算起点；
- 窗体在 `end` 配对归零处结束；
- 一行里出现 `00` 视为二进制噪声，整个候选作废；
- 解析成功后跳过整个窗体，避免把子控件当成顶层窗体。

## 设计期坐标 vs 运行期坐标

`Left` / `Top` 是 IDE 里的摆放位置（同一窗体里常出现 52/56/100/144 这类整齐值），
**不参与运行期布局**。真正生效的是：

```text
OffsetX, OffsetY   相对父控件的像素偏移（缺省 0）
SizeX, SizeY       控件尺寸
Parent             父控件名（缺省为窗体根）
```

`MusicUnit` 的实测值（全部来自窗体文本）：

| 控件 | Parent | OffsetX | OffsetY | SizeX | SizeY | 其它 |
|---|---|---:|---:|---:|---:|---|
| `MusicPanel` | — | 0 | 0 | 1280 | 720 | |
| `BGPanel` | MusicPanel | 0 | 0 | 1280 | **450** | `OnDraw=BGPanelDraw` |
| `SheetP` | MusicPanel | **267** | **450** | 1013 | 270 | |
| `ScoreFrameP` | MusicPanel | 0 | **450** | 267 | 270 | |
| `HitLamp` | MusicPanel | **392** | **450** | **39** | **45** | `Visible=False` |
| `GClef` | MusicPanel | **261** | **412** | **126** | **348** | |
| `WordP` | MusicPanel | **64** | 0 | 1152 | **38** | `Visible=False` |
| `TitleP` | MusicPanel | 361 | 137 | 562 | 220 | `Visible=False` |
| `ContinueCount` | MusicPanel | 240 | 60 | 800 | 227 | `NumBlock=12` |
| `Curtain00..18` | MusicPanel | 0 | 0 | 1280 | **24** | `NumBlock=3`（19 条） |
| `Score00..08` | ScoreFrameP | 213 | 95 | **18** | **29** | `NumBlock=10` |
| `FrameBottom` | MusicPanel | 46 | 434 | 1185 | 16 | |
| `FrameLeft` / `FrameRight` / `FrameTop` | MusicPanel | … | … | … | … | |

与已有实测的交叉验证：

- `SheetP 267,450,1013×270` —— 与 `assets/ui/*/ui.json` 完全一致；
- 幕布 **19 条 × 24px、`NumBlock=3`** —— 与录屏量出的"19 步 × 24px / 33.3ms"、
  `SongCurtain.png` 3×24px 完全一致；
- `BGPanel` 是 **450** 高，而 `bg*.png` 是 **454** 高 —— 4px 差异待定（`[待确认]`）。

## 字体

窗体文本里出现的字体全部是 `ＭＳ ゴシック`（MS Gothic）：

```text
SaveMenu       Font.Height = 28 / 34
SubWinUnit     Font.Height = 32
TitleMenu      Font.Height = -16
```

`MusicUnit` 本身没有 `Font` 属性——歌词是 `WordP` 自己 `OnDraw` 里画的，
字体由代码决定，仍需动态确认。

## 工具

```text
srdfm list    <SR.exe>              列出全部窗体
srdfm dump    <SR.exe> <form>       输出窗体全文（可 -o 存文件）
srdfm widgets <SR.exe> <form>       只列一级控件的 name/class/offset/size
```

## 运行时约束

**运行时不得读取 `SR.exe`，也不得出现 `THyRGB*` 这类引擎类名。**
窗体文本只在导入期使用，产物是 `specs/15-neutral-layout.md` 定义的 `sr-layout/1`。

## 未决

- `BGPanel` 450 与图片 454 的关系；
- `GClef` 的 126×348 是否被父面板裁剪（412+348=760 > 720）；
- `MusicUnit` 歌词字体的实际来源；
- 二进制属性值（`{ ... }`）的格式（当前语料没有样本）。
