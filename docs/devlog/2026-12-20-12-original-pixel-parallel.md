# D-2026-12-20-12 原版像素回归并行化与全量复核

- 状态：完成（`--jobs` 并行；20 个原版捕获用例全过）
- 关联：`tools/analysis/fixture_pixel_verify.py`、`tasks/render-layers.md`、`roadmap.md`
- 结论标记：`[实测]` 本地全量回归

## 改动

`tools/analysis/fixture_pixel_verify.py`：

- 抽出线程安全的 `run_original_case(name)`：每个用例只读写自己的
  `out/pixel_verify/original/<name>/{clone,diff,report.json}` 与
  `out/logs/original_<name>_*.log`，无共享路径；
- `run_original(case_names, jobs)` 用 `ThreadPoolExecutor` 并行执行各用例的
  clone 渲染（`srplayer --pixel-dump`）和 `pixel_compare.py` 子进程；
- 结果按用例顺序汇总输出，错误信息格式保持原样；
- 新增 `--jobs N`（默认 4；`N=1` 退回串行）；离线 default UI 基线仍先执行；
- 不改变容差：默认 `tolerance=1`，仅指定用例允许 `x=1279` 单列 ≤2。

## 验证

```text
python tools/analysis/fixture_pixel_verify.py --original --jobs 4
seconds = 118.6
offline pixel play/auto: A/B=0 OK
20 个原版捕获用例全部:
  diff_pixels=0, gt1=0, max<=2
  (allow_columns x=1279 仅 hit/trans/trans12_full2/trans4/lyrics/lyricend/
   sr09_bganim*/sr09_cycle/sr09_empty_press/sr03_echar/sr03_lyric_empty*)
pixel verify: OK
```

用例帧数核对：abort 13 / capdemo 91 / clear 8 / fail 5 / fail_overlay 12 /
hit 19 / lyricend 10 / lyrics 7 / retry 12 / sr03_echar 172 /
sr03_lyric_empty 24 / sr03_lyric_empty_hq 24 / sr09_bganim 70 /
sr09_bganim_early 30 / sr09_bganim_end 21 / sr09_cycle 225 /
sr09_empty_press 30 / trans 20 / trans12_full2 64 / trans4 24。

此前串行全量 >300s（工具 shell 超时但子进程仍跑完）；并行 4 路实测 118.6s。
证据日志：`docs/evidence/logs/2026-12-20-original-parallel.txt`。
