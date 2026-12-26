# D-2026-12-27-02 清理 out 与 build，归档本地快照并加路径回退

- 状态：完成
- 背景：`out/` 累计约 26.3 GB 的探针抓帧/中间产物与测试输出；`archive/` 已 gitignore。
- 归档到 `archive/out-archive/`（按 `out/` 相对路径镜像，作为锁定快照）：
  - `video/`：成片、4 张封面、`contact_final.png`、`assets/`、
    `preview/{sr01_preview_video.mp4,.trace.csv,sr01_preview_audio.wav,sr01_preview.json,sr01_preview.mp4}`、
    `regression_clean_matrix*.log`（丢弃 `build/`、`stills/`、预览抽帧与测试文件）；
  - `fixture_trace2` / `fixture_trace2_nokey` / `fixture_path_matrix` /
    `fixture_fps144_30` / `fixture_fps60`、`traces/`；
  - 8 张 menu pixel 参考图（`p1_*.png`、`config_*.png`）；
  - `game-run/`：20 个 `fixture_pixel_verify.py --original` 使用的
    `fb_pixel_*` / `fb_probe_*` 原版像素抓帧目录、27 个直接引用的日志，
    其余 248 个日志压缩为 `game-run/other-logs.zip`；
  - 补回 fixture 回归所需：从 `other-logs.zip` 解出 36 个 `flow_fixture*` /
    `render_*` / `flow_retry2|clear1|abort5` / `fixture_jitter_*` 日志；按原配方重新
    生成并归档 `fixture_fps30`、`fixture_fail`、`fixture_clear`、
    `fixture_retry4_enter`、`fixture_abort`、`fixture_rate10_30/60/144`、
    `fixture_jitter`（17 变体）；
  - 整个 `out/srv` 压缩为 `srv-vision-runs.zip`（299.6 MB）。
- 路径解析：
  - 新增 `tools/analysis/out_paths.py`：输入优先 `out/<rel>`，缺失时回退
    `archive/out-archive/<rel>`，支持 `--archive` / `SR_OUT_ARCHIVE` 覆盖；
  - `fixture_pixel_verify.py`、`fixture_verify.py`、`menu_pixel_verify.py`、
    `fixture_reader_compare.py`、`fixture_render_compare.py`、`fixture_path_matrix.py`、
    `fixture_jitter_matrix.py` 接入回退并新增 `--archive`；输出目录仍在 `out/`；
  - 归档日志中的 `out/game-run/...` 绝对路径由 `pixel_compare.py` 自动映射回
    `out/` 或快照；`make_fixture*.py`、`judge_replay_compare.py`、
    `dinput_event_compare.py`、`clock_window_compare.py` 默认输入也接入回退；
  - `tools/video/build_showcase_audio.py` 输入先 `out/video/preview/` 后快照，
    输出仍写 `out/video/build/`；`render_frames.py` 渲染前从快照补齐缺失的
    `out/video/assets/`；
  - `tools/video/README.md` 增加快照说明。
- 清理：删除整个 `out/`（约 22.4 GB 剩余部分），以及 `build/`、`build-win32/`、
  `build-input-probe/`、`build-cmake/import/`（共约 468 MB）。保留 `build-cmake/Release`
  与 `build-vision/`。注：`build-win32`（srhook 钩子）与 `build-input-probe` 可由
  `tools/win32` / `tools/win32/input` 的 CMake 指令重建。
- 验证（清空 `out/` 后）：
  - `fixture_verify.py --pixel` 除既有环境失败 `menu_transition title_press_hold`
    （SDL/GL 各一条）外全部通过（smoke/reader_compare 24/render_compare 12/
    path_matrix 40/jitter_offline 17/其他 pixel 测试/144 等）；
  - `menu_pixel_verify.py` 从快照参考图读取并全部 OK；
    `fixture_pixel_verify.py --original-case hit` 从快照原始帧/日志读取并 OK；
  - `build_showcase_audio.py` 从快照 preview 生成 169.5s 音轨成功；
    `render_frames.py --page cover_16x9.html` 自动补齐 `out/video/assets/` 并渲染 1920×1080。
- 验证产生的 `out/` 测试输出在完成后再次清空。
