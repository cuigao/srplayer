# Clock Loop Diagrams

- `timer-loop.mmd` / `timer-loop.svg`: 5ms/10ms heartbeat timer + `+A4` counter.
- `main-loop.mmd` / `main-loop.svg`: main loop → `delta` → `step` → update/render.
- `mermaid-config.json`: font/theme for the renderer.

Regenerate (needs Node.js; the SVG is committed so reading docs does not):

```powershell
powershell -ExecutionPolicy Bypass -File tools/docs/render_diagrams.ps1
```

The Mermaid CLI is downloaded on first use via `npx --yes @mermaid-js/mermaid-cli`.
If Chinese glyphs render as boxes, adjust `themeVariables.fontFamily` in
`mermaid-config.json` to a font installed on the render machine.
