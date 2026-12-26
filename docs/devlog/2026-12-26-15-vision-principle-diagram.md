# D-2026-12-26-15 展示视频 Vision 页原理框图

- 状态：完成
- 修改 `tools/video/showcase/section2e.html`：
  - 标题下新增跨全宽原理框图（5 节点）：
    待测游戏（SR.exe / srplayer）→ DXGI 抓屏（LastPresentTime 帧时钟）→
    AI 推理（LibTorch/CUDA）→ 过线预测（12 帧 OLS fit_x/v，scheduled → due）→
    Interception 注入；底部回路：按键回到 DirectInput8（原版）/ SDL（复刻）输入，
    走同一套扫描 / 判定规则；
  - 括注 `srvision_player` 独立进程：只看画面、不读取游戏内存 / 状态、只发按键事件；
  - 结果表 / 审计数据更新为最新回归：offset std 10.40 / 11.44 / 1.64ms，
    min margin 0.431ms（SR06）/ 6.553ms（SR01），gaps 40 / 8 / 6；
  - 页面时长 16.0s → 19.0s，总片长 166.5s → 169.5s；
  - 重新渲染 section2e 570 帧（30fps）并编码 60fps，重新拼接成片；音频脚本
    `build_showcase_audio.py` 总长改为 169.5s、淡出改为相对片尾（164.5–169.0s），
    重新生成音轨并 remux（视频流 copy）；README 时长表更新。
- 输出：`out/video/SymphonicRain_showcase_1080p60.mp4`（1920×1080@60，2:49.5）。
