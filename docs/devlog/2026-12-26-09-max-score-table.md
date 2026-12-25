# D-2026-12-26-09 曲目理论最高分文档与计算脚本

- 状态：完成
- 关联：`docs/specs/25-theoretical-max-score.md`、
  `tools/analysis/srplayer_max_score.py`

## 1. 计算脚本

新增 `tools/analysis/srplayer_max_score.py`（Python 标准库，仅读标准化歌曲包）：

- 读取 `<songs_dir>/<id>/song.json` 的 `charts.hard`（默认 `data/songs`）；
- lane 解析对齐 `src/core/chart.cpp::laneForChar`（含 `; + , < . > / ?`
  别名）；Normal/Easy 折叠 `lane % 10`（`>7` 减 5）；
- Easy 折叠后 lane `<2` 或 `>5` 的 Note 记为 Auto；显式 `auto=true` 同样
  Auto；
- 计分/气槽顺序对齐 `src/game/rhythm_judge.cpp::applyGrade/applyAuto`：
  初始 score=0/gauge=20；手动 Perfect `streak=min(streak+1,10)`，
  `points=20*streak+15`，**判分前** gauge==59 时 +96，之后 gauge+1；
  Auto 不加分/不改 streak/只 gauge+1；score 上限 999,999,999；
- 选项：`--songs-dir`（默认仓库 `data/songs`）、`--song`（可重复/逗号）、
  `--json`、`--markdown`；输出每首 Note 数、Hard/Normal/Easy 最高分、
  Easy 手动/Auto、bonus 次数/final gauge（JSON）。

## 2. 新文档

`docs/specs/25-theoretical-max-score.md`：

- 定义与前提（全 Perfect、Auto 正常、默认初始 gauge=20、无 cap 触发）；
- 计分顺序公式与推论（39 个处理后 Note 满槽，第 40 个起手动 Perfect +96；
  Hard/Normal 因 Normal 只折叠无 Auto 而最高分相同；Easy Auto 提前充槽）；
- 11 首仓库曲目 + demo 的 Hard/Normal/Easy 最高分表（由脚本 `--markdown`
  生成）；
- 与 `out/srv/clean_matrix_cloneorig_m10` 实际全 Perfect 运行的最终 score
  逐曲核对（11/11 完全一致，如 SR01 68441、SR05 124110、SR06 133440、
  SR10 74661、SR12 72173）；
- Release Steam 新源 SR10（254 notes）对比：Hard/Normal 74350、Easy 62628,
  Easy 手动/Auto 216/38；旧 archive 源 SR10 255 notes 对应 74661/62939，
  差值 311 = 被移除音符的 215+96，与 Vision 实测 score 74350 一致。

## 3. 其他更新

- `docs/README.md` 阅读顺序加入 specs/25；
- `docs/specs/23-core-rhythm-mechanics.md` 分数章节加入最高分文档/脚本链接；
- `docs/reference/formulas.md` 加入最高分表/脚本索引。

## 4. 验证

- `python -m py_compile tools/analysis/srplayer_max_score.py` 通过；
- 脚本表格输出与 §2 表一致；`--json`、`--markdown`、`--song`、
  `--songs-dir release/data/songs` 均测试通过；
- Hard 最高分与已有全 Perfect 实测 score 11/11 一致；
- 未改 C++ 运行时/判定/视觉演奏器。
