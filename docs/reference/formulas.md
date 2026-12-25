# 公式速查

## 时间

```text
1 word = 1/88200 s
1 px   = 294 words
speed  = 300 px/s
```

## 音符位置

```text
x = 124 + (t_note - t_now) / 294
```

`x` 为 SheetP 内部坐标；屏幕 x 再加 267。

## 判定

```text
ad = abs(t_note - t_now)

Perfect: ad <= 1176   (13.33 ms)
Great:   ad <= 4704   (53.33 ms)
Good:    ad <= 9408   (106.67 ms)
Miss:    ad >  9408
```

## 分数

```text
Perfect:
  n = min(perfect_streak + 1, 10)
  perfect_streak = n
  points = 20*n + 15
  if gauge == 59:
      points += 96

Great:
  points = 8
  perfect_streak = 0

Good/Miss:
  points = 0
  perfect_streak = 0

score = min(score + points, 999999999)
```

单 Note 最高 311。

各曲目（Hard/Normal/Easy）的理论最高分表与计算说明见
`specs/25-theoretical-max-score.md`；可运行
`python tools/analysis/srplayer_max_score.py` 从歌曲包谱面重新计算。

## 气槽

```text
initial = 20
max     = 59
Perfect: +1
Great:    0
Good/Miss:-1

pass at end: gauge >= 40
```

## 显示

```text
大圆数量 = gauge / 10
小圆数量 = gauge % 10
```

满分 59 = 5 大 + 9 小。

## Auto

```text
gauge += 1
score += 0
perfect_streak 不变
```

（静态推断，待实测。）

## 谱号动画

```text
level: 6=Perfect, 4=Great, 0=Good/Miss, 2=Idle
每次 update 调用 delta=1；每 4 次调用向 2 移动一档
60fps 渲染下每档 8 帧 => 30Hz 谱号反馈逻辑

delta = 6 - level
width  = 2 * (63  - (delta * 42)  / 8)
height = 2 * (174 - (delta * 116) / 8)

level: 0   1   2   3   4    5    6
w    : 64  74  84  96  106  116  126
h    :174 204 232 262 290  320  348

center = (324, 586)
left = 324 - width/2
top  = 586 - height/2
```

## 难度折叠

```text
if difficulty != Hard:
    lane = lane % 10
    if lane > 7:
        lane -= 5
```
