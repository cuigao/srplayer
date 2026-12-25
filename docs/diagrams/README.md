# Clock Loop & Timing Diagrams

- `timer-loop.mmd` / `timer-loop.svg`: 原版 5ms/10ms heartbeat timer + `+A4` counter。
- `main-loop.mmd` / `main-loop.svg`: 原版主循环 → `delta` → `step` → update/render。
- `timeline-overview.mmd` / `timeline-overview.svg`: 原版 C1–C8 时钟线总览。
- `freeplay-flow.mmd` / `freeplay-flow.svg`: 原版 Free Play 状态机流程。
- `continue-countdown.mmd` / `continue-countdown.svg`: 原版 Continue/结算倒计时。
- `render-layers.mmd` / `render-layers.svg`: 曲目画面渲染层与层序。
- **`timing-model.mmd` / `timing-model.svg`**: 当前多时钟协同时序图（音频流、
  AudioClock 回调锚点、30Hz heartbeat/启动锁相、60Hz Present/DXGI
  LastPresentTime、srvision 视觉闭环 scheduled trigger，以及原版 /
  clone legacy / clone precise 三条输入→统一判定路径）；对应
  `docs/specs/22-timing-model.md`、`docs/specs/23-core-rhythm-mechanics.md`。
- `mermaid-config.json`: font/theme for the renderer.

Regenerate all `*.mmd` under `docs/diagrams` (auto-enumerated; needs Node.js /
npx; SVG is committed so reading docs does not need Node):

```powershell
powershell -ExecutionPolicy Bypass -File tools/docs/render_diagrams.ps1
```

The Mermaid CLI is downloaded on first use via
`npx --yes @mermaid-js/mermaid-cli`. If Chinese glyphs render as boxes, adjust
`themeVariables.fontFamily` in `mermaid-config.json` to a font installed on the
render machine.
