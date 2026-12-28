"""Host-side unit tests for the Win3.1 importer and low-color style helpers."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
WIN31 = ROOT / "flavors" / "win31"
sys.path.insert(0, str(WIN31 / "tools"))
sys.path.insert(0, str(WIN31 / "importer"))

import art_style  # noqa: E402
import win31_import  # noqa: E402


class ArtStyleTests(unittest.TestCase):
    def test_demo_raw_size_and_roundtrip(self):
        rows = art_style.demo_indexes()
        self.assertEqual(len(rows), 240)
        self.assertTrue(all(len(r) == 320 for r in rows))
        self.assertTrue(all(0 <= v < 16 for r in rows for v in r))
        raw = art_style.pack4bpp(rows, bottom_up=True)
        self.assertEqual(len(raw), 38400)
        # bottom-up: first raw row is screen row 239
        first = raw[0] >> 4
        self.assertEqual(first, rows[239][0])
        back = art_style.unpack4bpp(raw, bottom_up=True)
        self.assertEqual(back, rows)


class CgStyleTests(unittest.TestCase):
    def test_vector_mode_outputs_valid_indexes(self):
        from PIL import Image
        sys.path.insert(0, str(WIN31 / "importer"))
        import win31_cg_style
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "sample.png"
            img = Image.new("RGB", (64, 32), (120, 80, 40))
            img.save(src)
            rows = win31_cg_style.stylize_cg(
                src, 320, 150, mode="vector", posterize=8, outline=1)
            self.assertEqual(len(rows), 150)
            self.assertTrue(all(len(r) == 320 for r in rows))
            self.assertTrue(all(0 <= v < 16 for r in rows for v in r))
            rows2 = win31_cg_style.stylize_cg(
                src, 320, 150, dither="selective", dither_strength=0.22)
            self.assertEqual(len(rows2), 150)
            rows3 = win31_cg_style.stylize_cg(
                src, 320, 150, dither="fs", dither_strength=0.55,
                unsharp=0.5, edge_mode="adaptive", edge_percentile=0.85,
                min_edge=6, raster_outline=1, forbid_palette=[9],
                chroma_weight=1.2)
            self.assertEqual(len(rows3), 150)
            self.assertTrue(all(len(r) == 320 for r in rows3))
            self.assertTrue(all(0 <= v < 16 for r in rows3 for v in r))
            self.assertTrue(all(9 not in r for r in rows3))


class ImporterTests(unittest.TestCase):
    def test_demo_pack(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            result = win31_import.build_pack(
                ROOT / "data" / "songs" / "demo", out, 60.0, False, "auto",
                0.55, 1.05)
            self.assertEqual(result["notes"], 10)
            self.assertEqual(result["lanes"], 8)
            ini = (out / "PACK.INI").read_text(encoding="ascii")
            for key in ("ID=DEMO", "TITLE=DEMO PRACTICE", "NOTES=10",
                        "LANES=8", "CG=CG.SCR", "UI=BOTTOM.DAT",
                        "AUDIO=AUDIO.WAV"):
                self.assertIn(key, ini)
            chart = (out / "CHART.TXT").read_text(encoding="ascii").splitlines()
            self.assertEqual(len(chart), 10)
            self.assertEqual(chart[0], "1000,65,0")   # a -> VK_A, lane 0
            self.assertEqual(chart[4], "5000,74,4")   # j -> VK_J, lane 4
            self.assertEqual(chart[7], "8000,186,7")  # ; -> VK_OEM_1, lane 7
            self.assertEqual((out / "BOTTOM.DAT").stat().st_size, 14400)
            self.assertEqual((out / "NOTE.DAT").stat().st_size, 2080)
            self.assertEqual((out / "CLEF.DAT").stat().st_size, 812)
            self.assertEqual((out / "LAMP.DAT").stat().st_size, 224)
            self.assertEqual((out / "CG00.DAT").stat().st_size, 24000)
            self.assertEqual((out / "CG.SCR").read_text(encoding="ascii"),
                             "0,CG00.DAT,0\n")
            with wave.open(str(out / "AUDIO.WAV"), "rb") as w:
                self.assertEqual(w.getnchannels(), 1)
                self.assertEqual(w.getsampwidth(), 1)
                self.assertEqual(w.getframerate(), 11025)
                self.assertEqual(w.getnframes(), 132300)

    def test_short_song_without_audio_or_bg(self):
        with tempfile.TemporaryDirectory() as tmp:
            song = Path(tmp) / "SONG"
            (song / "chart").mkdir(parents=True)
            (song / "song.json").write_text(json.dumps({
                "format": "sr-song/1",
                "id": "TINY",
                "title": {"en": "Tiny Song"},
                "charts": {"hard": "chart/hard.csv"},
                "audio": {"file": "audio/song.ogg"},
                "background": {"base": ""},
            }), encoding="utf-8")
            (song / "chart" / "hard.csv").write_text(
                "tick,time,sample,key,lane,auto\n"
                "88200,1.0,click1,a,,\n"
                "882000,10.0,click2,;,,\n",
                encoding="utf-8")
            out = Path(tmp) / "pack"
            result = win31_import.build_pack(
                song, out, 5.0, False, "auto", 0.55, 1.05)
            # max-seconds=5 drops the second note
            self.assertEqual(result["notes"], 1)
            ini = (out / "PACK.INI").read_text(encoding="ascii")
            self.assertIn("AUDIO=\n", ini)
            self.assertIn("CG=CG.SCR", ini)
            self.assertIn("UI=BOTTOM.DAT", ini)
            self.assertFalse((out / "AUDIO.WAV").exists())
            self.assertEqual((out / "CHART.TXT").read_text(encoding="ascii"),
                             "1000,65,0\n")


if __name__ == "__main__":
    unittest.main()
