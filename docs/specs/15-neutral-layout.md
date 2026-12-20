---
status: verified
confidence: high
evidence: [D-2026-10-26-04]
---

# 15 中立 UI 布局（sr-layout/1）

运行时**只读这个格式**。它不包含引擎类名、不包含 `Parent`/`Offset`/`Left`/`Top`，
也没有设计期坐标——这些全部在导入期消化掉。

## 为什么单独一层

```text
<GAME_DIR>/SR.exe          只在导入期读（srdfm export）
      │
      ▼
sr-layout/1 (JSON)         我们的数据格式
      │
      ▼
srplayer                   只认 id / kind / rect / cells / visible
```

游戏换版本、换语言、甚至换成别的引擎，只要导入器能产出 `sr-layout/1`，运行时不用改。

## 格式

```json
{
  "format": "sr-layout/1",
  "id": "music",
  "canvas": { "w": 1280, "h": 720 },
  "widgets": [
    { "id": "bg", "kind": "image", "rect": [0, 0, 1280, 450] },
    { "id": "curtain.00", "kind": "strip_group", "rect": [0, 0, 1280, 24], "cells": 3 },
    { "id": "sheet", "kind": "image", "rect": [267, 450, 1013, 270] },
    { "id": "score_frame", "kind": "group", "rect": [0, 450, 267, 270],
      "children": [
        { "id": "score_digit.00", "kind": "image", "rect": [213, 545, 18, 29], "cells": 10 }
      ]
    },
    { "id": "hit_lamp", "kind": "image", "rect": [392, 450, 39, 45], "visible": false }
  ]
}
```

| 字段 | 含义 |
|---|---|
| `format` | 固定 `sr-layout/1` |
| `id` | 布局标识（`music`、`title`…） |
| `canvas` | 逻辑画布尺寸 |
| `widgets` | 顶层控件，坐标是**绝对矩形** `[x, y, w, h]` |
| `kind` | `group` / `image` / `button` / `digits` / `strip_group` / `text` / `unknown` |
| `rect` | 绝对像素矩形，左上原点 |
| `visible` | 缺省 `true`，只有 `false` 才写出；语义是**序列化初始状态**
| `cells` | 精灵图集格数，缺省 1；`strip_group` 表示竖直重复条带 |
| `children` | 嵌套控件（坐标同样是绝对坐标，不需要累加） |

`kind` 是我们的词汇，描述**怎么画**，不描述"它原来是什么类"。

## 导入映射

只在 `src/import/layout_import.cpp` 里出现引擎知识：

### 层级

**不能按缩进判断父子。** 窗体文本里的缩进是 IDE 设计器布局，
真正的父子关系由 `Parent = 名字` 决定（值是不带引号的标识符）：

```text
object MusicUnit: TMusicUnit
  object MusicPanel: THyRGBPanel   <- 和 BGPanel 同级
  end
  object BGPanel: THyRGBPanel
    Parent = MusicPanel            <- 真正挂在 MusicPanel 下
  end
```

所以导入器先收集全部节点，再按 `Parent` 重建树。

### 画布

`Parent` 指向窗体根、且尺寸 ≥ 1280×720 的那个面板作为画布（`MusicPanel`），
它本身不导出，它的子控件成为顶层。

### 语义 id

| 原名 | 中立 id |
|---|---|
| `BGPanel` | `bg` |
| `SheetP` | `sheet` |
| `ScoreFrameP` | `score_frame` |
| `HitLamp` | `hit_lamp` |
| `GClef` | `clef` |
| `WordP` | `lyrics` |
| `TitleP` | `title` |
| `ContinueCount` / `ContinueInfo` | `continue_count` / `continue_info` |
| `CaptionPanel` | `caption` |
| `FrameTop/Left/Right/Bottom` | `frame_top` … |
| `Curtain00..18` | `curtain.00` … `curtain.18` |
| `Score00..08` | `score_digit.00` … |
| `PopBig00..04` / `PopSmall00..09` | `pop_big.00` … / `pop_small.00` … |
| 其它 | 名字转 snake_case |

### 类型

| 判定顺序 | kind |
|---|---|
| 有子控件 | `group` |
| 类名含 `Btn` / `Program` | `button` |
| 类名含 `Num` | `digits` |
| 类名含 `Text` / `Label` | `text` |
| 类名含 `Panel` 且名字以 `Curtain` 开头 | `strip_group` |
| 类名含 `Panel` | `image` |
| 其它 | `unknown` |

### 属性

| 原名 | 中立字段 |
|---|---|
| `OffsetX` / `OffsetY` + 父矩形 | `rect.x/y` |
| `SizeX` / `SizeY` | `rect.w/h` |
| `Visible` | `visible` |
| `NumBlock` | `cells` |
| `Left` / `Top` | 丢弃（设计期坐标） |
| 其余（`OnDraw`、`MouseControl`…） | 丢弃 |

## 语料验证

`MusicUnit`：

```text
widgets  57
canvas   1280x720
warnings 0
顶层     33（bg + 19 幕布 + title + sheet + score_frame + 4 边框 + hit_lamp + clef
              + lyrics + continue_count + continue_info + caption）
```

与现有 `assets/ui/original/ui.json` 逐项对比：

| id | 导出 | ui.json | |
|---|---|---|---|
| `sheet` | 267,450,1013,270 | 267,450,1013,270 | 一致 |
| `score_frame` | 0,450,267,270 | 同 | 一致 |
| `hit_lamp` | 392,450,39,45 | 同 | 一致 |
| `clef` | 261,412,126,348 | 同 | 一致 |
| `title` | 361,137,562,220 | 同 | 一致 |
| `frame_top` | 46,0,1185,59 | 同 | 一致 |
| `frame_left` | 0,0,46,459 | 同 | 一致 |
| `frame_right` | 1231,0,49,459 | 同 | 一致 |
| `caption` | 512,60,256,72 | 同 | 一致 |
| `lyrics` | 64,0,1152,38 | 64,375,1152,38 | **不一致** |
| `frame_bottom` | 46,434,1185,16 | 缺 | **待补** |

`lyrics` 的差异是已知的：`WordP` 在窗体里只有 `OffsetX`，`OffsetY` 由代码在运行时设置
（`specs/05` 记录过），所以 **DFM 值不能直接覆盖这类运行期移动的控件**。

## 中性检查

`srddfm_test` 会检查导出的 JSON：

```text
不含 "THyRGB"（引擎类名）
不含 "Parent"（父子引用）
不含 "OffsetX" / "SizeX"（DFM 字段）
```

并且 `toJson → fromJson` 往返后矩形、`cells` 保持。

## 运行时接入

UI pack 里放一个可选的 `layout.json`（与本文件同格式）。加载顺序：

```text
ui.json          资源、精灵、字体、颜色、默认几何
layout.json      存在时覆盖 11 个控件的矩形
--no-layout      强制忽略 layout.json
```

已桥接的 id：`sheet` `score_frame` `hit_lamp` `clef` `lyrics` `title` `caption`
`frame_top` `frame_bottom` `frame_left` `frame_right`。
其它 id（`curtain.*`、`score_digit.*`、`pop_*`）留在数据里，供后续绘制使用。

运行期被引擎移动的控件，由导入器在导出时写成最终值，运行时不需要特例分支：

```text
lyrics        y = 375        （窗体里没有 OffsetY，代码在运行时设置）
curtain.NN    y = NN * 24    （19 条在窗体里 OffsetY 全是 0，运行时按 24px 堆叠）
```

`visible` 只是序列化时的初始状态：`FrameTop/Left/Right/Bottom` 在窗体里都是
`Visible = False`，但运行时会显示。读谱器自己决定这些控件的可见性。

`srvalidate --ui <pack>` 会校验 `layout.json`（存在时）。

## 工具

```text
srdfm export <SR.exe> <form> [--id NAME] [-o layout.json]
srdfm check  <SR.exe> <form>          # 控件数、画布、导入警告
```

## 未决

- 运行期移动的控件（`lyrics`、`hit_line` 等）需要"布局 + 运行期覆盖"两层；
- `frame_bottom` 目前没有对应的 UI 资源/绘制，需确认是否要补；
- 其它 15 个窗体的语义 id 还未定（当前走 snake_case 回退）。
