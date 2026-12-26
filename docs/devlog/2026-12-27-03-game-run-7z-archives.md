# D-2026-12-27-03 game-run 原始帧与冷日志 7z 压缩

- 状态：完成
- 背景：`archive/out-archive/game-run` 中 20 个原版像素抓帧目录约 3.80 GB，
  仅 `fixture_pixel_verify.py --original/--original-case` 使用；对应冷日志
  `flow_pixel_*` / `flow_probe_*` 约 137 MB 也只在像素原版回归读取。
- 实测（临时目录对比，已删）：
  - 32 MB `fb_pixel_fail`：zip 12.45 MB（2.57×），7z LZMA2 1.50 MB（21.4×）；
  - 24 MB `flow_retry2.log`：zip 0.96 MB（24.9×），7z 0.69 MB（34.7×）；
  - 7z `-mx=5/-mx=7/-mx=9` 压缩率几乎相同（1.53/1.50/1.50 MB）。
- 执行：
  - 20 个 case 各自打包为 `archive/out-archive/game-run/7z/<case>.7z`
    （`-t7z -mx=5 -mmt=on`，同一 case 的 `fb_*` 目录 + 冷日志 solid 归档），
    并写入 `7z/manifest.json`（case → archive + 成员路径）；
  - 压缩结果合计 3933.8 MB → 189.5 MB（20.8×），4 并发约 130 s；逐包校验条目数后
    删除原 `fb_*` 目录与 20 个冷日志；
  - 热日志（fixture/render/path/jitter/dinput/clock 等 43 个，约 243 MB）与
    `other-logs.zip` 保持明文/原状，保证 `fixture_verify.py --pixel` 无解压开销。
- 路径解析：
  - `tools/analysis/out_paths.py` 新增 `ensure_from_7z()`：当请求的 `game-run/...`
    路径在 `out/` 与快照明文都不存在时，按 `manifest.json` 找到所属 case 7z，
    解压到 `out/game-run/` 后返回明文路径；自动查找 `C:\Program Files\7-Zip\7z.exe`；
  - `fixture_pixel_verify.py` 对原版日志/帧目录调用 `ensure_from_7z()`，
    `pixel_compare.py` 归档日志路径映射同样走 7z 按需解压。
- 结果：`archive/out-archive/game-run` 由约 4.2 GB 降到 453 MB；
  `fixture_pixel_verify.py --original-case hit --jobs 1` 从干净 `out/` 自动解压并通过，
  之后 `out/` 可整个删除。
