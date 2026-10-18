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

## 难度折叠

```text
if difficulty != Hard:
    lane = lane % 10
    if lane > 7:
        lane -= 5
```
