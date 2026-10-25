# D-2026-10-26-04 中立布局 sr-layout/1

- 状态：完成（节点 2）
- 关联阶段：Phase 3（精确布局）
- 关联规格：`specs/15-neutral-layout.md`
- 关联决策：`adr/0007-neutral-layout.md`
- 关联记录：D-2026-10-26-03

## 目标

把 `specs/14` 解析出来的引擎窗体，变成**运行时可用的、与引擎无关**的布局数据，
并且用现有 `ui.json` 做交叉验证。

## 一个关键发现：缩进不是父子关系

第一版按文本缩进建树，导出的顶层控件只有 `music_panel` 一个。看窗体文本才发现：

```text
object MusicUnit: TMusicUnit
  object MusicPanel: THyRGBPanel    <- 和 BGPanel 同级（IDE 里的摆放）
    SizeX = 1280
    SizeY = 720
  end
  object BGPanel: THyRGBPanel
    Parent = MusicPanel             <- 真正的挂载关系在这里
  end
```

也就是说 `Parent` 才是权威，缩进只是 Delphi 设计器的布局。改成"先收集全部节点、
再按 `Parent` 重建树"后，顶层变成 33 个，和预期一致。

顺带说明：`Parent` 的值是**不带引号的标识符**，第一版只认字符串，所以一条警告都没报出来
（漏检），修正后按 `Ident | String` 两种都接受。

## 中立格式

见 `specs/15`。核心取舍：

- 坐标在导入期展开成绝对矩形，运行时不需要父子链；
- 只有 `id / kind / rect / cells / visible / children`；
- 引擎类名、`Parent`、`OffsetX/SizeX`、设计期 `Left/Top` 全部丢弃；
- 语义 id 的映射表只在导入器里。

`srddfm_test` 会断言导出的 JSON 里不出现 `THyRGB`、`Parent`、`OffsetX`、`SizeX`。

## 交叉验证

`MusicUnit`：57 个控件、33 个顶层、0 条导入警告。

与现有 `assets/ui/original/ui.json` 对比，10 项里 9 项完全一致：

```text
sheet        267,450,1013,270    OK
score_frame    0,450,267,270     OK
hit_lamp     392,450,39,45       OK
clef         261,412,126,348     OK
title        361,137,562,220     OK
frame_top     46,0,1185,59       OK
frame_left     0,0,46,459        OK
frame_right 1231,0,49,459        OK
caption      512,60,256,72       OK
lyrics        64,0,1152,38       与 ui.json 的 64,375 不同
frame_bottom  46,434,1185,16     ui.json 里没有
```

`lyrics` 的差异是**已知且合理**的：`WordP` 在窗体里只有 `OffsetX`，`OffsetY` 由代码在
运行时设置（`specs/05` 早就记录过）。这条差异说明导入器不能无条件相信 DFM 的坐标，
运行期移动的控件需要"布局 + 覆盖"两层。

`frame_bottom` 是我们之前没画的一条边框，现在有了权威数值。

## 工具

```text
srdfm export <SR.exe> <form> [--id NAME] [-o layout.json]
srdfm check  <SR.exe> <form>
```

## 测试

```text
srdfm_test
  - 合成 MusicUnit：画布 1280x720、Parent 建树、Curtain00 的 cells=3
  - SheetP 的 OffsetX/Y 展开成绝对矩形
  - 导出 JSON 不含引擎类名 / Parent / OffsetX / SizeX
  - toJson → fromJson 往返后 rect 与 cells 不变
```

## 下一步

节点 3：让 reader 读 `layout.json`（先做开关，对比确认后再默认启用），
并把 `lyrics` 这类运行期移动的控件保留为"布局值 + 覆盖值"。
