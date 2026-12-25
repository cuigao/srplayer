---
status: verified
confidence: high
evidence: [D-2026-10-18-04]
---

# 03 判定、分数、气槽

## 时间与坐标

```text
单位：88,200 words/s
滚动：1 px = 294 words = 300 px/s
判定线：SheetP 内部 x = 124
x = 124 + (t_note - t_now) / 294
可见：-30 <= x < 1013
```

## 判定窗口

| 判定 | 阈值（words） | 时间 |
|---|---:|---:|
| Perfect | ≤ 1176 | ±13.33 ms |
| Great | ≤ 4704 | ±53.33 ms |
| Good | ≤ 9408 | ±106.67 ms |
| Miss | > 9408 | 自动 Miss |

判定采用“note 到判定时间窗的距离”，而不是简单把 `note - now` 当等级
距离：`clone precise` 为单点窗口 `lo=hi=按键对应 words`；`original` 与
`clone legacy` 为两次 update 之间累计的 `[lo,hi]`（见 `specs/22` §1/§2）。
窗口内距离为 0，窗口外按左右边界累计。

**空按/未命中按键不会被静默忽略**：没有匹配候选 Note 的 key-down 仍进入
`0x45208A` 的 Miss 结果路径（气槽 -1、Perfect 连击清零、分数不变、不消费
Note；详见证 D-2026-12-20-01 与下文“输入”）。只有不在该扫描窗口内的 Note
不会被这次按键消费。

分级在 `0x451BD4`：`0x498`→3(Perfect)、`0x1260`→2(Great)、
`0x24C0`→1(Good)、否则 0(Miss)。`0x452000` 按 grade 走 `0x4521D8`
跳表 `[0x45208A,0x45208A,0x452102,0x452174]`：**Good 与 Miss 同档**
（都进 0x45208A，分数/气槽/谱号后果相同），只有 Great/Perfect 分开。
见 D-2026-12-09-10。

## 分数

```text
Perfect:
  n = min(perfect_streak + 1, 10)
  perfect_streak = n
  score += 20*n + 15
  if gauge == 59:
      score += 96

Great:
  score += 8
  perfect_streak = 0

Good / Miss:
  score += 0
  perfect_streak = 0
```

单 Note 最高 311；总分上限 999,999,999。

## 气槽

| 项 | 值 |
|---|---:|
| 初始 | 20 |
| 上限 | 59 |
| Perfect | +1 |
| Great | 0 |
| Good/Miss | -1 |
| 曲末通过 | ≥40 |
| 满槽奖励 | 每个 Perfect +96 |

气槽满 59 时，后续 Perfect 额外 +96；一旦降到 58，奖励消失。

气槽**归零不会立即失败**，可以继续打；只有曲末 `0x44EB6C` 的
`gauge >= 40` 判通过/失败（`[TMusicUnit+0x2D58]`）。

## Auto

- `Note+0x14 = 1`：自动演奏。
- 自动音符在音符时间播放样本、气槽 +1。
- **已动态确认**：不加分、不增加 Perfect 连击、不触发谱号反馈。

## 过关/重试 `[静态]`

- 曲末 `gauge >= 40`：CLEAR（结果码 0），淡出后回选曲；
- `< 40`：CONTINUE → 9..0 → GAME OVER（结果码 1）；
- 演奏中长按 Esc 1 s 或 Demo（`+26C==2`）任意键：abort（结果码 2）；
- 成功/超时后都回选曲；重试从 0 重开流；
- 帧表、14 s 倒计时、按键与结果码详见 `specs/21` §4/§7/§10。

## 输入

- 只处理 key-down；长按不重复。
- 难度过滤在判定入口之前：Hard 接受全部 30 lane；Normal/Easy 拒绝物理
  lane 8/9，Easy 另只接受折叠后的 2..5；被过滤的键**不扣槽**。
- 每次 `0x451870` 扫描把 30 个 lane 的 pending grade 重置为 0、候选 index
  重置为 -1；扫完窗口内 Note 后，每个 keydown 调 `0x452000(lane)`。
  `0x452000` 处理后把该 lane pending grade 置 -1，因此**同一扫描同一 lane
  只消费第一次 keydown**；不同 lane 独立。
- pending grade >0（当前窗口内可命中的 Note）：按时间差给
  Perfect/Great/Good，消费该 Note，播放样本，更新分数/气槽/谱号。
- pending grade 保持初始 0（无 Note、未入窗、已过 Good 窗口、Note 已被判过、
  Note 为 Auto）：仍进入 `0x45208A` 的 **Miss** 路径：
  - `gauge = max(0, gauge - 1)`，`perfect_streak = 0`；
  - `score` 不变、不消费 Note、不写 Note timer、不播放样本；
  - 触发谱号 Miss（`+0x218=0`；本来已是 0 时不重置 `+0x2B4C` counter）；
  - 原版 `judge.hit` 记录 `grade=0 / noteIdx=-1 / noteTime=0`；
  - 下一次扫描 pending grade 重新初始化，后续 keydown 可再次扣槽。
- 超过 Good 窗口：自动 Miss，气槽 -1，Perfect 连击清零。
- 自动 Miss 时序（`D-2026-12-19-02`）：`0x451870` 自动路径只在
  `deltaTicks>0` 时扫描；比较上一提交窗口 `committedTick`（`loWords`）：
  `committedTick - note.tick >= 9408 + grace`。Auto 音符仍按 `autoTick`
  在任意帧触发。`srplayer`（flow + Original 时钟）与 `srreplay` 使用
  `RhythmJudge::updateWithClock`。
- 空按精确规则与证据见 `D-2026-12-20-01`；`RhythmJudge::beginInputFrame()`
  对应一次扫描的 per-lane consumed 重置。

## 参考实现伪代码

```cpp
int64_t dt = now_words - note.time_words;
int64_t ad = std::llabs(dt);

Grade grade =
    ad <= 1176 ? Grade::Perfect :
    ad <= 4704 ? Grade::Great :
    ad <= 9408 ? Grade::Good :
                 Grade::Miss;
```

## 当前实现

`srplayer` 初版已实现 Hard 的 key-down 判定、Perfect/Great/Good/Miss、
分数、Perfect 连击和气槽更新；判定时间使用音频光标转成的整数 words。
自动 Miss / Auto 更新固定到 30Hz tick；key-down 使用当前音频 tick 立即判定。
标准包 `samples/` 已接入命中样本混音；曲末按 `gauge >= 40` 显示 CLEAR/FAILED，
`R` 可重试。`--input-offset-ms` 提供输入延迟补偿参数（初版，默认 0）；
`--calibrate` 提供 120 BPM 节拍、按键 phase 采样和 median；结果保存到用户配置
（Windows 为 `%APPDATA%\srplayer\config.json`），启动时自动读取，命令行
`--input-offset-ms` 可覆盖。用户配置还保存难度、UI pack、音乐/样本音量和
Option/ConfigMenu `option` 块（出厂默认与边界见 `specs/21`、D-2026-12-20-16）；
菜单已提供 Rank 难度选择与持久化：有 hard 谱面的包若缺 normal/easy CSV，
按原版规则由 hard 派生 Normal/Easy 并视为可用，菜单/一次性 `--play`/Reader
配置难度均直接使用请求的 Normal/Easy（显式 `--difficulty` 同样保持请求值；
D-2026-12-23-01）；
原版 Continue/结算画面规范已完成（`specs/21`）。
`srplayer` 已接入 `FreePlayFlow`（Intro→Play→Retry/Fade→结果码），
Continue/GAME OVER 覆盖层与 Auto/Demo 说明牌由 UI pack 绘制；
BGA/口型动画和歌词字号可用 `--anime` / `--word` 切换。训练器已支持 A-B 循环、
0.25x~2.0x 播放速度（当前变速会改变音高）、判定计数和偏移直方图。

## 待实测

- （暂无）

## 已确认

- 气槽归零不会立即失败，可继续；只有曲末 `gauge >= 40` 判通过。
- 多键/和弦同 tick：按到达顺序入队；同扫描同 lane 仅第一次 keydown 生效、
  不同 lane 独立（`fixture_smoke` 重复 lane/多 lane 用例，D-2026-12-20-13）。
- 气槽 ≥40 时大段 7 帧爆闪每 8 次更新换帧、状态 3 映射 1；分数 9 位直接重算，
  无滚动动画，前导零隐藏（D-2026-12-20-13）。
- Auto 不加分、不加 Perfect 连击、不加谱号；加气槽、播放样本。
- 判定窗口：
  - `original` 扫描使用 `[lo,hi]`：`lo` 为上次提交窗口/逻辑 tick，`hi`
    为当前 raw words（见 D-2026-12-15-06、D-2026-12-24-08、D-2026-12-25-05）。
    短采样（SR01 58 notes）窗口宽度 30ms（59%）/ 40ms（41%），均值
    34.12ms、std 4.93ms；**10ms 是音频量子/ cached-now 量化粒度，不是
    `[lo,hi]` 的物理窗口宽度**。
  - `clone precise` 使用 `lo=hi=wordsAt(event)`，距离为
    `|note.tick - words|`，没有窗口容差。
  - `clone legacy` 真实 SDL 输入在 `deltaTicks==0` 的扫描帧保留
    `pendingLanes`，到下一次 `deltaTicks>0` 扫描才按 `[lo,hi]` 消费；
    fixture 回放保持旧语义（D-2026-12-24-05）。
- 窗口阈值可配置（D-2026-12-25-06）：
  `RhythmJudge::setWindowConfig(perfectWords, greatWords, goodWords, scanPadWords)`
  与 reader CLI `--judge-perfect-ms` / `--judge-great-ms` /
  `--judge-good-ms` / `--judge-scan-pad-ms`；默认 `1176/4704/9408 words`、
  scan pad `0` 不变。`scanPadWords` 只扩展 original-clock
  `handleKeyWindow` 的 `[lo,hi]`，precise 的单 tick `handleKey` 不受影响。
- 启动相位锁相 `--start-phase-ms` / `--lock-start-phase` 只重锚定 30Hz
  heartbeat 的启动相位（Play 首个音频回调锚点后一次），**不改变判定阈值/
  窗口宽度/等级规则**；具体相位与实测漂移见 `specs/22` §2.5/§4.6 与
  D-2026-12-25-06。
- 当前最终三 profile 的全册 clean 结果与误差预算见
  `specs/22-timing-model.md` 与 `specs/24-vision-verification-summary.md`。
