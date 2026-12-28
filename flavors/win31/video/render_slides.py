"""Render the right-rail slide cards (480x1080 PNG) with local Edge/Chrome."""

from __future__ import annotations

import argparse
import json
from pathlib import Path

from playwright.sync_api import sync_playwright

HERE = Path(__file__).resolve().parent


def find_browser() -> str:
    candidates = [
        r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Google\Chrome\Application\chrome.exe",
        r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe",
    ]
    for c in candidates:
        if Path(c).exists():
            return c
    raise SystemExit("Edge/Chrome not found")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out-dir", default=str(HERE.parents[2] / "out" / "win31" / "video" / "slides"))
    ap.add_argument("--width", type=int, default=480)
    ap.add_argument("--height", type=int, default=1080)
    args = ap.parse_args()

    slides = json.loads((HERE / "slides" / "slides.json").read_text(encoding="utf-8"))
    out_dir = Path(args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    page_url = (HERE / "slides" / "rail.html").resolve().as_uri()
    browser_path = find_browser()
    with sync_playwright() as p:
        browser = p.chromium.launch(executable_path=browser_path, headless=True)
        page = browser.new_page(viewport={"width": args.width, "height": args.height}, device_scale_factor=1)
        page.goto(page_url)
        for i, slide in enumerate(slides):
            page.evaluate("([s, i, n]) => window.setSlide(s, i, n)", [slide, i, len(slides)])
            info = page.evaluate("() => window.overflowInfo()")
            if info["contentScroll"] > info["contentClient"] + 1:
                print(f"WARN overflow {slide['id']}: content {info['contentScroll']} > {info['contentClient']}")
            out = out_dir / f"{i:02d}_{slide['id']}.png"
            page.locator("#rail").screenshot(path=str(out))
            print(f"rendered {out.name} content={info['contentScroll']}/{info['contentClient']}")
        browser.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
