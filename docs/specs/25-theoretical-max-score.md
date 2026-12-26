---
status: verified
confidence: high
evidence: [D-2026-12-24-05, D-2026-12-25-05, D-2026-12-26-01]
---

# 25 曲目理论最高分

本文给出仓库当前 `data/songs` 各曲目在 **Hard / Normal / Easy** 下的理论
最高分，以及可重复计算该表的脚本。

- 计算脚本：`tools/analysis/srplayer_max_score.py`
- 规则来源：`specs/03-rhythm-rules.md`、`specs/06-difficulty-and-input.md`、
  `src/game/rhythm_judge.cpp`、`src/core/chart.cpp`
- 实现验证：计算得到的 Hard 最高分与 `out/srv/clean_matrix_cloneorig_m10`
  实际全 Perfect 运行的最终 score 逐曲完全一致（见 §4）。

## 1. 理论最高分的定义与前提

“理论最高分”指在当前 `srplayer` / 原版规则下，一局满足以下条件的得分：

- 所有可手动判定的 Note 都命中 **Perfect**（无 Great/Good/Miss）；
- 所有 Auto Note 都正常由自动演奏处理；
- 初始 `score = 0`、`gauge = 20`（默认开局，不用调试用初始值覆盖）；
- 分数上限 `999,999,999` 未触发（当前曲目最大仅 133,440）；
- 曲末 `gauge >= 40` 必然满足（全 Perfect 下最终 gauge = 59，CLEAR）。

## 2. 计分与气槽顺序

`RhythmJudge::applyGrade` / `applyAuto` 的精确定义：

```text
初始: score = 0, gauge = 20, perfect_streak = 0

手动 Perfect:
    perfect_streak = min(perfect_streak + 1, 10)
    points = 20 * perfect_streak + 15
    if gauge == 59:              # 注意：判分前的气槽
        points += 96
    score = min(999999999, score + points)
    gauge = min(59, gauge + 1)

Auto Note:
    score 不变
    perfect_streak 不变（不增加也不清零）
    gauge = min(59, gauge + 1)
```

推论：

- 手动 Perfect 的单音得分序列为 `35, 55, 75, ..., 195, 215, 215, ...`
  （第 10 个起封顶 215）；满槽奖励 +96 在判分时 `gauge` 已为 59 才加；
- 从初始 20 开始，每处理一个 Note（手动 Perfect 或 Auto）气槽 +1，
  处理完 39 个 Note 后 `gauge == 59`，**第 40 个被处理的 Note 起**手动
  Perfect 带 +96 奖励（在无 Auto 的 Hard/Normal 下即第 40 个 scored note，
  奖励数 = `N - 39`（N >= 40））；
- Easy 的 Auto Note 不加分、不改变 perfect streak，但会增加气槽，因此会
  提前到达满槽并改变 +96 奖励覆盖的手动 Perfect 数量；脚本按谱面 Note
  顺序逐 Note 模拟（与 `RhythmJudge::load` 保持的顺序一致）；
- 当前 `hard.csv` 的 `auto` 列均为空；Easy 的 Auto 全部来自折叠后
  lane `< 2` 或 `> 5` 的 Note。Normal 只折叠 lane（`lane % 10`，`>7`
  减 5），不会产生 Auto Note，因此 **Hard 与 Normal 的理论最高分相同**
  （Note 数和手动 Perfect 数相同）。

## 3. 各曲目理论最高分（以仓库 `data/songs` 为准）

> 由 `python tools/analysis/srplayer_max_score.py --markdown` 生成。

| 曲目 | Note 数 | Hard 最高分 | Normal 最高分 | Easy 最高分 | Easy 手动/Auto |
|---|---:|---:|---:|---:|---:|
| SR01 | 235 | 68441 | 68441 | 49140 | 168 / 67 |
| SR02 | 247 | 72173 | 72173 | 59591 | 205 / 42 |
| SR03 | 276 | 81192 | 81192 | 64617 | 219 / 57 |
| SR04 | 212 | 61288 | 61288 | 34166 | 118 / 94 |
| SR05 | 414 | 124110 | 124110 | 76270 | 254 / 160 |
| SR06 | 444 | 133440 | 133440 | 72392 | 244 / 200 |
| SR07 | 203 | 58489 | 58489 | 34089 | 123 / 80 |
| SR08 | 310 | 91766 | 91766 | 46702 | 158 / 152 |
| SR09 | 304 | 89900 | 89900 | 69470 | 238 / 66 |
| SR10 | 255 | 74661 | 74661 | 62939 | 217 / 38 |
| SR12 | 247 | 72173 | 72173 | 59591 | 205 / 42 |
| demo | 10 | 1250 | 1250 | 260 | 4 / 6 |

说明：

- Hard/Normal 最高分相同（见 §2）：例如 SR06 444 notes 全 Perfect：
  前 9 个音符得分 `35+55+...+195`，之后 435 个 215，其中 405 个 Perfect
  带满槽 +96 → `1035 + 435*215 + 405*96 = 133440`；
- Easy 最高分较低，因为折叠后 lane 0/1/6/7 的 Note 变为 Auto Note
  （零分但加气槽）；Easy 的满槽奖励次数由脚本按 Note 顺序模拟；
- `demo` 为仓库自带试玩曲，10 notes 不足以达到满槽（最终 gauge=30），
  所有 10 个 Perfect 都是基础分：`35+55+75+...+215 = 1250`；Easy 仅 4 个
  手动 Perfect，`35+55+75+95 = 260`。

## 3.1 训练器面板显示

Trainer 面板顶部（`Song` / `Flow` 下方、`Difficulty` 上方）显示当前难度的
理论最高分：

```text
Theoretical max: 68441
```

该值由 `RhythmJudge::load()` 按当前难度和曲目包谱面直接计算
（`RhythmJudge::theoreticalMaxScore()`），与本节表格及
`tools/analysis/srplayer_max_score.py` 使用同一规则；切换难度时随
`judge.load()` 更新，暂停、时间拖动和 A-B 循环不改变整曲理论最高分。

## 4. 脚本与验证

### 4.1 用法

```powershell
python tools\analysis\srplayer_max_score.py                # 表格（全部曲目）
python tools\analysis\srplayer_max_score.py --markdown     # Markdown 表
python tools\analysis\srplayer_max_score.py --json         # JSON 明细
python tools\analysis\srplayer_max_score.py --song SR01,SR10 --markdown
python tools\analysis\srplayer_max_score.py --songs-dir release\data\songs
```

脚本读取每个包 `song.json` 的 `charts.hard`（缺省 `chart/hard.csv`），
lane 解析支持 `chart.cpp` 的完整键位映射（含 `; + , < . > / ?` 别名），
并使用与 `RhythmJudge` 相同的折叠/Auto/Perfect/气槽顺序。`--json` 输出包含
每首每难度的 `score`、`manual_notes`、`auto_notes`、`bonus_notes`、
`final_gauge`。

### 4.2 与真实全 Perfect 运行的交叉核对

`out/srv/clean_matrix_cloneorig_m10/clone_original`（旧仓库源，全部
3147/3147 Perfect）的 `clone_flow.csv` 最终 score 与脚本 Hard 最高分逐曲
一致：

| 曲目 | 实际全 Perfect score | 脚本 Hard 最高分 |
|---|---:|---:|
| SR01 | 68441 | 68441 |
| SR02 | 72173 | 72173 |
| SR03 | 81192 | 81192 |
| SR04 | 61288 | 61288 |
| SR05 | 124110 | 124110 |
| SR06 | 133440 | 133440 |
| SR07 | 58489 | 58489 |
| SR08 | 91766 | 91766 |
| SR09 | 89900 | 89900 |
| SR10 | 74661 | 74661 |
| SR12 | 72173 | 72173 |

### 4.3 另一游戏来源谱面的差异

`release/data/songs` 来自 Steam 版资源，SR10 hard 比仓库旧 archive 源少
1 个音符（255 → 254；少 tick 3735525 `flut1002/e`）。按同一脚本计算：

```powershell
python tools\analysis\srplayer_max_score.py --songs-dir release\data\songs --song SR10 --markdown
```

| 曲目/来源 | Note 数 | Hard 最高分 | Normal 最高分 | Easy 最高分 | Easy 手动/Auto |
|---|---:|---:|---:|---:|---:|
| SR10（仓库 archive 源） | 255 | 74661 | 74661 | 62939 | 217 / 38 |
| SR10（release Steam 源） | 254 | 74350 | 74350 | 62628 | 216 / 38 |

差值 311 = 被移除音符的满槽 Perfect 得分（215 基础 + 96 奖励）；这与
2026-12-26 Vision 复测的 SR10 254/254 Perfect 实际 score=74350 一致
（clone_original 与 clone_precise 均相同）。其他曲目在两来源的 Note 数
和 Hard 谱面一致，Hard 最高分同上表；扩展本地化资源（ko/ru/vi 图片/歌词）
不改变分数。
