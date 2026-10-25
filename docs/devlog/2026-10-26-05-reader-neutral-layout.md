# D-2026-10-26-05 reader 接入中立布局

- 状态：完成（节点 3）
- 关联阶段：Phase 3（精确布局）
- 关联规格：`specs/15-neutral-layout.md`
- 关联决策：`adr/0007-neutral-layout.md`
- 关联记录：D-2026-10-26-04

## 实现

UI pack 可以放一个可选的 `layout.json`（`sr-layout/1`）。加载顺序：

```text
loadUiPack(ui.json)           资源、精灵、字体、颜色、默认几何
      ↓  若 layout.json 存在
applyLayoutIfPresent()        用中立布局覆盖 11 个控件的矩形
```

覆盖范围：

```text
sheet score_frame hit_lamp clef lyrics title caption
frame_top frame_bottom frame_left frame_right
```

其它 id（幕布、数字格、pop 等）暂不影响现有绘制，留在布局里给后续用。

- `--no-layout` 可以强制忽略 `layout.json`，回到 `ui.json` 的几何；
- `srvalidate --ui` 会顺带校验 `layout.json`（存在时），解析失败按错误处理。

## 运行期移动的控件

`WordP`（歌词）在窗体里只有 `OffsetX`，`OffsetY` 由代码在运行时设置。这类控件不能
让运行时去"猜"，所以**导入器在导出时就把实测值写死**：

```cpp
// layout_import.cpp
if (form.name == "MusicUnit") {
    if (auto* lyrics = result.layout.find("lyrics"); lyrics != nullptr) {
        lyrics->rect.y = 375;   // 窗体里没有 OffsetY，运行时由代码设置
    }
}
```

这样 `layout.json` 是我们自己的**最终数据**，运行时不需要任何特例分支。

## 验证

同一时间点、同一配置，开/关 `layout.json` 逐像素比较：

```text
srreader --song data/songs/SR03 --ui assets/ui/original --no-audio --time 35.4 --language cn
  有 layout.json: layout: layout.json (11 widgets, id music)
  无 layout.json: layout: ui.json

max diff 0, mean 0.000, 像素差>8: 0
```

说明桥接是**无损**的：在当前数据下，中立布局给出的矩形与 `ui.json` 完全一致。

（`assets/ui/original/layout.json` 是本地生成的，已被 `.gitignore` 忽略；
 `assets/ui/default` 暂无 `layout.json`，走回退路径。）

## 校验

```text
srvalidate --ui assets/ui/original   errors=0 warnings=1 (frame_bottom 精灵缺失，既有问题)
srvalidate --ui assets/ui/default    errors=0 warnings=0
```

## 下一步

节点 4：用这份布局做精确复刻。优先处理：

1. `BGPanel` 450 vs `bg*.png` 454 的 4px 差异；
2. 19 条幕布按 `curtain.00..18` 排布 + 开场动画（需要 pre-roll）；
3. `frame_bottom` 目前不画，布局里已有权威数值；
4. 幕布组内 `cells=3` 与 `SongCurtain.png` 的对应关系。
