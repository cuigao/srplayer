# D-2026-12-27-04 归档 archive/Symphonic Rain 中的 hook 调试 raw

- 状态：完成
- `archive/Symphonic Rain/` 根目录残留 5577 个原版 hook 调试 `.raw`（4365.5 MB）：
  `fb_lyric_*.raw` 945 个（3483.6 MB）、`lyric_*.raw` 2105 个（388.6 MB）、
  `panel_cur_*.raw` / `panel_prev_*.raw` 各 945 个（各 304.8 MB）、
  `hitlamp_src_*.raw` 636 个（95.6 MB）、`blend_*.raw` 1 个。
- 这些是早年以 `archive/Symphonic Rain` 为 cwd 跑原版 + srhook 时写出的调试中间帧，
  当前构建/导入/训练器/Vision/fixture/pixel 回归均不读取。
- 打包为 `archive/symphonic-rain-hook-dumps.7z`（7z LZMA2 `-mx=5`，solid）：
  4365.5 MB → 217 MB（20.1×），校验 5577 个条目；
  同目录生成 `archive/symphonic-rain-hook-dumps.manifest.json` 记录文件名/大小；
  删除游戏目录下全部 `.raw`，`archive/Symphonic Rain` 只保留游戏本体数据。
- 验证（清空 `out/` 后）：`song_import_verify.py`、`ui_pack_verify.py` 全部 OK。
