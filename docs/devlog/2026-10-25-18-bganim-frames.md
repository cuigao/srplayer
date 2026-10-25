# D-2026-10-25-18 BGANIM 组内帧循环与切组淡入

- 状态：完成（机制；间隔待实测）
- 关联阶段：Phase 3
- 关联规格：`specs/05-rendering-and-layout.md`
- 关联记录：D-2026-10-19-05（BGANIM 接入，只取首帧）

## 现状

之前 `drawBackground` 只取活动组的 `images.front()`。D-2026-10-19-05 把"BGANIM 帧间隔与转场未解"列为遗留。

## 先量一下：这些帧真的不同吗

用 SHA-256 比对每首歌 `bg*.png` 的实际内容：

```text
SR03  4 张 / 2 个不同
SR05  4 张 / 2 个不同
SR07  4 张 / 2 个不同
SR09  8 张 / 5 个不同
```

SR03/05/07 每组的两帧是**完全相同的文件**（`bg00` 与 `bg01` 的 SHA-256 一致），
所以"只画第一帧"在这些曲目里本来就没有视觉差别。只有 SR09 的 group 3
（`bg06`/`bg07`）是真正会动的。

## 实现

`drawBackground` 现在按时间计算组内帧号：

```text
index = floor((t - cueTime) * 1000 / frameMs) % images.size()
```

`frameMs = 0` 时退回第一帧，保持旧行为（默认）。

组切换：

```text
fade = 0            瞬时切换（默认）
fade > 0            先画上一组最后一帧，再用 alpha = elapsed / fade 叠当前组
```

CLI：

```text
--bganim-frame-ms <ms>
--bganim-fade-ms <ms>
```

## 验证（SR09 group 3，bg06 ≠ bg07）

```text
区域：bg06/bg07 的差异包围盒 x=433..839, y=62..453

--bganim-frame-ms 200
  t=99.0  -> 与 bg07 距离 9.08（index 1）
  t=99.2  -> 与 bg06 距离 9.04（index 0）

不开（默认静态）
  t=99.0  -> bg06（index 0）
  t=99.2  -> bg06（index 0）
  两张截图在该区域完全相同（diff 0.000）
```

也就是说：默认行为不变，开启参数后帧号确实按时间切换。

## 发现：`BGANIM` 可以带额外参数

SR09 的 `Anime_en.txt`：

```text
BGANIM,   3, bg0[6-7].png ,40 ,30
```

之前导入器只取 `args[0]`（组号）和 `args[1]`（文件名模式），后面的 `40, 30` 被丢弃。
现在原样保存在 `anime.json` 的 `groups[].extra`。

含义未定：可能是位置、间距或其它参数。所有 `bg*.png` 都是 1280×454 全屏图，
所以不太像简单的坐标偏移。

## 仍然缺的

- **帧间隔的真实值**：没有 SR09 的录屏，无法像嘴型那样从画面反推；
- 组切换的**淡入时长**与 `transition`（0~4）的对应关系；
- `extra` 参数的含义。

要把这三项定下来，需要一段 SR09 在 `T98.000–T106.500`（group 3 活动）期间的录屏。
测量方法已经具备：按上面的方式逐帧比对 bg06/bg07 即可得到帧序列与周期。
