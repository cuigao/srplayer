# 2026-12-28-08 曲目选择界面重绘（SR 风格 + 原版曲绘卡片）

- 状态：完成并实机通过（Win3.1 DOSBox-X 640×480 16 色）
- 参考：原版 `ui.json screens.select`（ssel_bg/ssel_frame/song_card/
  song_data/ssel_btn_*）与 `songtitle_en.png` 曲绘/标题图
- 实现：`src/render.c:render_select`，320×240 16 色：
  - 顶部金条标题 `SONG SELECT` + `01/12`；
  - 左侧木/金/酒红面板 7 行曲目列表（选中行深蓝底+黄白字+金色上下边，
    自动滚动，`^`/`v` 指示）；
  - 右侧金框卡片：`CARD.DAT` 176×72（由 `songtitle_en.png` 等原版曲绘
    按 CG 管线 16 色化）+ 曲名/副标题/NOTES/LENGTH/CG/TRACK；
  - 底部黑条金黄分隔线 + `UP/DOWN: SELECT  ENTER: PLAY` / `ESC: BACK`；
- 每首歌 `CARD.DAT` 6336 字节（176×72 4bpp bottom-up raw），由
  `build_card()` 生成；无曲绘时程序化 fallback；
- 原版 ornate 面板/按钮不直接缩图，按原版配色重绘清晰像素框；
- 实机：12 首曲目列表滚动、选中切换（SR01→SR02 卡片/信息刷新）、
  Enter 进入 Play、ESC 返回 Select 均正常；截图在本地 `out/win31/smoke/`。
