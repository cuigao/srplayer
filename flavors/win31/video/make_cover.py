"""Generate 4:3 and 16:9 Win3.1 demo covers from the recorded capture."""

from __future__ import annotations

import argparse
import subprocess
from pathlib import Path

from PIL import Image
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[3]


def find_browser() -> str:
    for c in [
        r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Google\Chrome\Application\chrome.exe",
        r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe",
    ]:
        if Path(c).exists():
            return c
    raise SystemExit("Edge/Chrome not found")


COMMON = """
* { box-sizing: border-box; }
html, body { margin: 0; padding: 0; overflow: hidden; }
body { font-family: "Microsoft YaHei", "Segoe UI", sans-serif; background: #0d131c; }
img.game { display: block; image-rendering: pixelated; }
"""

RAIL = """
.cover { position: relative; width: 1920px; height: 1080px; overflow: hidden; background: #0d131c; }
.game { position: absolute; left: 0; top: 0; width: 1440px; height: 1080px; }
.rail {
  position: absolute; left: 1440px; top: 0; width: 480px; height: 1080px;
  padding: 48px 40px 36px 42px;
  background: linear-gradient(180deg, #101a28 0%, #0c121b 100%);
  border-left: 2px solid #2c3b52;
  display: flex; flex-direction: column;
}
.kicker { color: #e0b34f; font-size: 18px; font-weight: 700; letter-spacing: 0.14em; margin-bottom: 24px; }
.title { color: #f4f7fb; font-size: 46px; font-weight: 700; line-height: 1.12; letter-spacing: 0.005em; }
.sub { color: #e0b34f; font-size: 29px; font-weight: 600; margin-top: 14px; letter-spacing: 0.03em; }
.rule { width: 72px; height: 4px; background: #e0b34f; margin: 34px 0 30px 0; }
.spec { margin-bottom: 19px; }
.spec .label { color: #7f94ad; font-size: 16px; font-weight: 700; letter-spacing: 0.1em; margin-bottom: 4px; }
.spec .value { color: #d8e0eb; font-size: 21px; line-height: 1.35; overflow-wrap: anywhere; }
.spacer { flex: 1; }
.track { color: #e0b34f; font-size: 19px; font-weight: 600; letter-spacing: 0.03em; }
.foot { color: #64758c; font-size: 16px; margin-top: 8px; letter-spacing: 0.04em; }
"""

FULL = """
.cover { position: relative; width: 1600px; height: 1200px; overflow: hidden; background: #000; }
.game { position: absolute; left: 0; top: 0; width: 1600px; height: 1200px; }
.topshade {
  position: absolute; left: 0; top: 0; width: 1600px; height: 410px;
  background: linear-gradient(180deg, rgba(8,13,21,0.94) 0%, rgba(8,13,21,0.82) 42%, rgba(8,13,21,0) 100%);
}
.text { position: absolute; left: 56px; top: 46px; right: 56px; }
.kicker { color: #e0b34f; font-size: 20px; font-weight: 700; letter-spacing: 0.14em; margin-bottom: 14px; }
.title { color: #f4f7fb; font-size: 82px; font-weight: 700; line-height: 1.05; letter-spacing: 0.005em; }
.sub { color: #e0b34f; font-size: 38px; font-weight: 600; margin-top: 12px; letter-spacing: 0.03em; }
.line { color: #d8e0eb; font-size: 24px; margin-top: 16px; letter-spacing: 0.01em; }
.line b { color: #f4f7fb; font-weight: 600; }
.footer {
  position: absolute; left: 30px; bottom: 24px;
  color: #cbd5e1; font-size: 17px; letter-spacing: 0.03em;
  background: rgba(8,13,21,0.58); padding: 7px 12px;
}
"""


def html_16x9() -> str:
    return f"""<!doctype html><html lang="zh-CN"><head><meta charset="utf-8"><style>{COMMON}{RAIL}</style></head>
<body><div class="cover">
  <img class="game" src="cover_frame.png" alt="">
  <div class="rail">
    <div class="kicker">WIN31 / DEMO</div>
    <div class="title">Symphonic Rain</div>
    <div class="sub">Windows 3.1 移植</div>
    <div class="rule"></div>
    <div class="spec"><div class="label">平台</div><div class="value">Win16 NE · Open Watcom</div></div>
    <div class="spec"><div class="label">画面</div><div class="value">640×480 · 16 色 · Standard VGA</div></div>
    <div class="spec"><div class="label">运行</div><div class="value">DOSBox-X · Sound Blaster 2.0</div></div>
    <div class="spacer"></div>
    <div class="track">SR01 · BEYOND THE SKY</div>
    <div class="foot">flavors/win31</div>
  </div>
</div></body></html>"""


def html_4x3() -> str:
    return f"""<!doctype html><html lang="zh-CN"><head><meta charset="utf-8"><style>{COMMON}{FULL}</style></head>
<body><div class="cover">
  <img class="game" src="cover_frame.png" alt="">
  <div class="topshade"></div>
  <div class="text">
    <div class="kicker">WIN31 / DEMO</div>
    <div class="title">Symphonic Rain</div>
    <div class="sub">Windows 3.1 移植</div>
    <div class="line"><b>SR01 · BEYOND THE SKY</b> &nbsp; Win16 NE · 640×480 · 16 色</div>
  </div>
  <div class="footer">Win16 NE · Open Watcom · DOSBox-X · Sound Blaster 2.0 &nbsp;|&nbsp; flavors/win31</div>
</div></body></html>"""


def render(page, html_path: Path, width: int, height: int, out_png: Path):
    page.set_viewport_size({"width": width, "height": height})
    page.goto(html_path.resolve().as_uri(), wait_until="load")
    page.screenshot(path=str(out_png), full_page=False)
    Image.open(out_png).convert("RGB").save(out_png.with_suffix(".jpg"), quality=92, subsampling=0)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--capture", default="", help="capture AVI (default: largest under out/win31/video/capture)")
    ap.add_argument("--time", type=float, default=198.0, help="capture timestamp in seconds")
    ap.add_argument("--out-dir", default=str(ROOT / "out" / "win31" / "video"))
    args = ap.parse_args()

    out = Path(args.out_dir).resolve()
    out.mkdir(parents=True, exist_ok=True)
    if args.capture:
        cap = Path(args.capture).resolve()
    else:
        caps = list((out / "capture").glob("*.avi"))
        if not caps:
            raise SystemExit("no capture AVI found")
        cap = max(caps, key=lambda p: p.stat().st_size)
    frame = out / "cover_frame.png"
    subprocess.run([
        "ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
        "-ss", f"{args.time:.3f}", "-i", str(cap), "-frames:v", "1", str(frame),
    ], check=True)
    h16 = out / "cover_16x9.html"
    h43 = out / "cover_4x3.html"
    h16.write_text(html_16x9(), encoding="utf-8")
    h43.write_text(html_4x3(), encoding="utf-8")

    with sync_playwright() as p:
        browser = p.chromium.launch(executable_path=find_browser(), headless=True)
        page = browser.new_page(viewport={"width": 1920, "height": 1080}, device_scale_factor=1)
        render(page, h16, 1920, 1080, out / "cover_16x9.png")
        render(page, h43, 1600, 1200, out / "cover_4x3.png")
        browser.close()
    for name in ("cover_16x9.png", "cover_16x9.jpg", "cover_4x3.png", "cover_4x3.jpg"):
        p = out / name
        print(f"wrote {p} ({p.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
