# D-2026-10-26-07 开场幕布与 pre-roll

> 更正：本文的时序/资源在 D-2026-10-26-08 用 `SR.exe` 逆向确认后已修正
> （`intro=2.7s`、`openStart=intro-20/30`、`curtain_xx.png`、主体平铺）。
> 下文保留当时的推断过程。

- 状态：完成（初版，已被 D-08 修正）
- 关联阶段：Phase 3（精确布局）
- 关联规格：`specs/15-neutral-layout.md`、`specs/05-rendering-and-layout.md`
- 关联记录：D-2026-10-25-20（幕布测量）、D-2026-10-26-06（布局数据）

## 时序设计（不能影响正常播放）

```text
--intro <秒>     开场 pre-roll 长度，默认 1.0
--no-intro       等价于 --intro 0
```

规则：

- 只在**交互模式、非标定、从 0 开始**时启用；`--screenshot` 与 `--time > 0` 一律跳过；
- pre-roll 期间音频保持暂停，`view.timeSeconds = -introRemaining`（从 -1.0 到 0）；
- pre-roll 结束时 `audio.seekSeconds(0)` + `audio.play()`，之后完全走原来的音频时钟；
- 判定在 pre-roll 期间**不更新**（`judge.update` 被跳过），不会误判 Miss；
- `resetTo(time)` 只在 `time <= 0` 时重放开场，A-B 循环与跳转一律清零。

验证：同一时间点开/关 intro：

```text
t=35.4   max diff 0   mean 0.000
```

也就是说正常播放路径一个像素都没变。

## 画面

数据全部来自中立布局与既有资源：

```text
curtain.00..18   1280x24，y = 0..432          （布局）
SongCurtain.png  1280x72，上部红绒 + 下部金边  （UI pack 精灵 "curtain"）
songtitle_xx.png 528x216，按首像素做色键       （标准包 bg/）
```

绘制：

- 幕布主体：取纹理第 4..23 行（纯红绒）纵向拉伸到当前高度；
- 底部 52px：贴纹理第 20..71 行（扇贝边 + 金边）；
- 裁剪到背景区 `0..450`，不会压到谱面；
- 标题：画在 `title` 面板位置，每隐藏一条幕布上移 24px，`hidden > 5` 后不再绘制。

## 节奏

实测（`specs/05`）：

```text
song -0.721s  开始收幕
每 1/30s      隐藏一条 24px
song -0.188s  完全打开
```

实现里 `hidden = floor((elapsed - (intro-0.721)) / (1/30)) + 1`，首帧就少一条
（对应实测第一步 450→428）。尾部比实测早 2 帧左右，暂记为 `[待确认]`。

`songtitle` 的位置来自两帧对照（12.30 文字在 y≈95，12.40 已经移出），
取"每条 24px"的线性上移；`hidden > 5` 后隐藏。

## 验证

```text
srreader --song data/songs/SR03 --ui assets/ui/original --no-audio \
         --time -0.52 --language cn --screenshot ...
```

与录屏 12.400（song -0.521）逐块对比：

- 幕布下沿、金边形状、顶部装饰条一致；
- 主体比原版略暗、纵向褶皱更强（原版可能有独立的幕布主体纹理，我们只有 72px 边条，
  只能拉伸近似）——记为已知差异；
- 标题在 `hidden<=5` 时可见，位置与参考同量级。

## 遗留

- 幕布主体纹理（原版可能有更长的竖向纹理）；
- 标题精确轨迹（只有两帧样本）；
- pre-roll 期间按空格暂停不会冻结倒计时以外的动画（当前无动画）；
- 训练器的 A-B 循环从中间开始时不显示开场（符合预期）。
