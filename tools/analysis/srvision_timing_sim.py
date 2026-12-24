#!/usr/bin/env python3
"""Multi-clock timing model and Monte Carlo simulator for srvision.

This is an analysis-only tool (no game dependency). It extracts measured
distributions from matrix_v2 / instrumented timing probes, then simulates the
shared vision trigger error chain and the three judge models:

  * original       : retail window [loWords, nowWords] with 10 ms quantized clock
  * clone_legacy   : clone --clock original window [loWords, hiWords]
  * clone_precise  : clone --clock precise single point lo == hi == words(event)

Run:
  python tools/analysis/srvision_timing_sim.py --matrix out/srv/matrix_v2 \
      --out-json docs/evidence/logs/2026-12-24-srvision-timing-sim.json \
      --out-txt docs/evidence/logs/2026-12-24-srvision-timing-sim.txt
"""

from __future__ import annotations

import argparse
import csv
import json
import math
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
SAMPLE_RATE = 88200.0
WORDS_PER_MS = SAMPLE_RATE / 1000.0
PERFECT_MS = 1176.0 / WORDS_PER_MS       # 13.333 ms
GREAT_MS = 4704.0 / WORDS_PER_MS         # 53.333 ms
GOOD_MS = 9408.0 / WORDS_PER_MS          # 106.667 ms
SONGS = ["SR01", "SR02", "SR03", "SR04", "SR05", "SR06", "SR07", "SR08", "SR09", "SR10", "SR12"]


# --------------------------------------------------------------------------
# Measured data extraction
# --------------------------------------------------------------------------
def q(values, probs=(0.0, 0.01, 0.05, 0.5, 0.95, 0.99, 1.0)):
    if len(values) == 0:
        return {str(p): None for p in probs}
    return {str(p): float(np.quantile(values, p)) for p in probs}


def summarize(values):
    values = np.asarray(values, dtype=float)
    if values.size == 0:
        return {}
    return {
        "n": int(values.size),
        "mean": float(np.mean(values)),
        "std": float(np.std(values)),
        "min": float(np.min(values)),
        "max": float(np.max(values)),
        "quantiles": q(values),
    }


def grade_name(distance_ms):
    if distance_ms <= PERFECT_MS:
        return "Perfect"
    if distance_ms <= GREAT_MS:
        return "Great"
    if distance_ms <= GOOD_MS:
        return "Good"
    return "Miss"


def load_measured(matrix_root: Path):
    measured = {"runs": {}, "vision": {"frame_dt": [], "infer": [], "schedule_margin": []}}
    for profile in ("original", "clone_original", "clone_precise"):
        offsets = []
        grades = []
        windows = []
        deltas = []
        dists = []
        early_err = []
        late_err = []
        for song in SONGS:
            run = matrix_root / profile / song / "r1"
            if not run.exists():
                continue
            vision = run / "vision.jsonl"
            if vision.exists():
                for line in vision.open(encoding="utf-8", errors="replace"):
                    if '"type":"frame"' not in line:
                        continue
                    try:
                        o = json.loads(line)
                    except json.JSONDecodeError:
                        continue
                    if o.get("frame", 0) > 1:
                        measured["vision"]["frame_dt"].append(float(o.get("dt_ms", 0.0)))
                        measured["vision"]["infer"].append(float(o.get("infer_ms", 0.0)))
            if profile == "original":
                log = run / "original.log"
                if log.exists():
                    for line in log.open(encoding="utf-8", errors="replace"):
                        if '"op":"judge.hit"' not in line:
                            continue
                        try:
                            h = json.loads(line)
                        except json.JSONDecodeError:
                            continue
                        if h.get("op") != "judge.hit":
                            continue
                        grade = {3: "Perfect", 2: "Great", 1: "Good", 0: "Miss"}.get(h.get("grade"), "?")
                        grades.append(grade)
                        deltas.append(h["delta"] / WORDS_PER_MS)
                        dists.append(h["dist"] / WORDS_PER_MS)
                        lo, hi, n = h["nowLo"], h["now"], h["noteTime"]
                        if hi > lo:
                            windows.append((hi - lo) / WORDS_PER_MS)
                        else:
                            windows.append(0.0)
                        if n > hi:
                            early_err.append((n - hi) / WORDS_PER_MS)
                        elif n < lo:
                            late_err.append((n - lo) / WORDS_PER_MS)
            else:
                judge = run / "clone_judge.csv"
                live = run / "clone_live_judge.csv"
                path = judge if judge.exists() else live
                if path.exists():
                    with path.open(newline="", encoding="utf-8-sig") as f:
                        for row in csv.DictReader(f):
                            try:
                                offsets.append(int(row["offset_words"]) / WORDS_PER_MS)
                                grades.append(row["grade"])
                                if row.get("lo_words") and row.get("hi_words"):
                                    windows.append((int(row["hi_words"]) - int(row["lo_words"])) / WORDS_PER_MS)
                            except Exception:
                                continue
        entry = {"grades": {}, "offset": summarize(offsets), "delta": summarize(deltas),
                 "distance": summarize(dists), "window": summarize(windows)}
        for g in grades:
            entry["grades"][g] = entry["grades"].get(g, 0) + 1
        entry["total"] = len(grades)
        entry["early_outside"] = summarize(early_err)
        entry["late_outside"] = summarize(late_err)
        measured["runs"][profile] = entry
    measured["vision"]["frame_dt"] = summarize(measured["vision"]["frame_dt"])
    measured["vision"]["infer"] = summarize(measured["vision"]["infer"])
    return measured


def load_timing_probes():
    probes = {}
    for name in ("timing_clone_legacy_probe", "timing_clone_precise_probe"):
        path = ROOT / "out" / "srv" / name / "clone_live_judge.csv"
        windows = []
        offsets = []
        if path.exists():
            with path.open(newline="", encoding="utf-8-sig") as f:
                for row in csv.DictReader(f):
                    try:
                        offsets.append(int(row["offset_words"]) / WORDS_PER_MS)
                        windows.append((int(row["hi_words"]) - int(row["lo_words"])) / WORDS_PER_MS)
                    except Exception:
                        continue
        probes[name] = {"window": summarize(windows), "offset": summarize(offsets)}
    return probes


# --------------------------------------------------------------------------
# Model parameters (all latencies in ms)
# --------------------------------------------------------------------------
DEFAULT_PARAMS = {
    # shared vision trigger error components (positive = press early)
    "v_px_s": 305.0,
    "x_half_px": 0.5,
    "sigma_predict": 1.44,
    "sigma_capture": 1.44,
    "sigma_input": 1.04,
    "sigma_infer": 0.20,
    "sigma_scheduler": 0.15,
    # bounded multi-clock phase beat residual (not Gaussian)
    "phase_half_ms": 4.0,
    "tail_prob": 0.0015,
    "tail_sigma": 15.0,
    # per-target trigger/profile bias (positive early)
    "bias_precise": 0.9,
    "bias_legacy": 6.3,
    "bias_original": 6.1,
    # 原版 hook 的 cached now 滞后实际 raw hi 的均值/抖动（用于把同一物理
    # raw error 换算为 hook judge.hit.delta，不改变判定模型）
    "hook_cached_lag_mean_ms": 6.1,
    "hook_cached_lag_sigma_ms": 1.0,
    # clone precise event-timestamp/anchor phase residual (bounded) + Gaussian
    # (historical D-09 mapping used by matrix_v2)
    "precise_phase_half_ms": 6.0,
    "precise_clock_sigma": 0.8,
    # Default precise mapping since D-10: high-rate QPC poll + audio-callback
    # cursor anchor; residual is the poll detection delay (~0.6 ms std) plus
    # callback-anchor stamping jitter, measured over SR01+SR08 full runs.
    "bias_precise_fixed": 1.9,
    "precise_fixed_sigma": 0.5,
    "precise_fixed_measured_mean_ms": 1.90,
    "precise_fixed_measured_std_ms": 3.46,
    "precise_fixed_measured_notes": 545,
    # clone legacy measured window distribution (probe: 30ms 59%, 40ms 41%)
    "legacy_windows_ms": [30.0, 40.0],
    "legacy_window_probs": [0.59, 0.41],
    # occasional narrow frame window / scheduling anomaly in legacy clock
    "legacy_narrow_prob": 0.001,
    "legacy_narrow_windows_ms": [0.0, 10.0, 20.0],
    "legacy_narrow_probs": [0.25, 0.35, 0.40],
    # 原版与 clone legacy 使用同一物理判定窗口（30/40ms）与同一 1176 words
    # 阈值；原版 hook 的 now-nowLo 是 cached 10ms 量化对，不是实际窗口宽度。
    "original_windows_ms": [30.0, 40.0],
    "original_window_probs": [0.59, 0.41],
    "original_perfect_ms": 13.333333333333332,
}


def simulate_vision_error(rng, p, n, scale=1.0, overrides=None):
    """Return signed timing error e (ms, positive early) and component matrix."""
    sig = {
        "x_quant": 1.0,
        "predict": p["sigma_predict"],
        "capture": p["sigma_capture"],
        "input": p["sigma_input"],
        "infer": p["sigma_infer"],
        "scheduler": p["sigma_scheduler"],
    }
    if overrides:
        for key, value in overrides.items():
            if key in sig:
                sig[key] = value
    # integer pixel quantisation: uniform in [-0.5, 0.5] px -> ms
    px_ms = 1000.0 / p["v_px_s"]
    comp = np.empty((n, len(sig) + 2), dtype=np.float64)
    comp[:, 0] = rng.uniform(-p["x_half_px"], p["x_half_px"], n) * px_ms * scale
    for idx, key in enumerate(["predict", "capture", "input", "infer", "scheduler"], start=1):
        comp[:, idx] = rng.normal(0.0, sig[key] * scale, n)
    # Bounded phase residual (frame/clock beat) generated by uniform phase.
    comp[:, -2] = rng.uniform(-p["phase_half_ms"], p["phase_half_ms"], n) * scale
    tail_mask = rng.random(n) < p["tail_prob"]
    comp[:, -1] = np.where(tail_mask, rng.normal(0.0, p["tail_sigma"] * scale, n), 0.0)
    return comp.sum(axis=1), comp, sig


def sample_discrete(rng, values, probs, n):
    return rng.choice(np.asarray(values, dtype=float), size=n, p=np.asarray(probs, dtype=float))


def grades_from_distance(distance, rng, perfect_ms=PERFECT_MS):
    distance = np.abs(distance)
    grades = np.where(distance <= perfect_ms, "Perfect",
            np.where(distance <= GREAT_MS, "Great",
            np.where(distance <= GOOD_MS, "Good", "Miss")))
    return grades


def simulate_judges(rng, p, n, scale=1.0, overrides=None):
    e, comp, sig = simulate_vision_error(rng, p, n, scale, overrides)
    out = {}

    # clone precise: single point lo == hi == press words -> |error|.
    ep = (e + p["bias_precise"]
          + rng.uniform(-p["precise_phase_half_ms"], p["precise_phase_half_ms"], n) * scale
          + rng.normal(0.0, p["precise_clock_sigma"] * scale, n))
    gp = grades_from_distance(ep, rng, PERFECT_MS)
    out["clone_precise"] = {"error": ep, "raw": ep, "grades": gp}

    # clone legacy: window [hi-W, hi]; raw offset = note - hi.
    w = sample_discrete(rng, p["legacy_windows_ms"], p["legacy_window_probs"], n)
    narrow = rng.random(n) < p["legacy_narrow_prob"]
    if narrow.any():
        w[narrow] = sample_discrete(rng, p["legacy_narrow_windows_ms"], p["legacy_narrow_probs"],
                                    int(narrow.sum()))
    wait = rng.uniform(0.0, w, n)
    raw = (e + p["bias_legacy"]) - wait
    dist = np.where(raw > 0.0, raw, np.where(raw < -w, -raw - w, 0.0))
    gl = grades_from_distance(dist, rng, PERFECT_MS)
    out["clone_legacy"] = {"error": dist, "raw": raw, "window": w, "grades": gl}

    # original: measured now-nowLo window width and uniform key arrival phase.
    wo = sample_discrete(rng, p["original_windows_ms"], p["original_window_probs"], n)
    wait_o = rng.uniform(0.0, wo, n)
    raw_o = (e + p["bias_original"]) - wait_o
    dist_o = np.where(raw_o > 0.0, raw_o, np.where(raw_o < -wo, -raw_o - wo, 0.0))
    lag_o = rng.normal(p["hook_cached_lag_mean_ms"], p["hook_cached_lag_sigma_ms"] * scale, n)
    delta_hook = raw_o + lag_o
    go = grades_from_distance(dist_o, rng, p["original_perfect_ms"])
    out["original"] = {"error": dist_o, "raw": raw_o, "hook_delta": delta_hook,
                       "window": wo, "grades": go}
    return out, e, comp, sig


def metrics_from(errors, grades, total_notes=None):
    errors = np.asarray(errors, dtype=float)
    counts = {"Perfect": 0, "Great": 0, "Good": 0, "Miss": 0}
    for g in grades:
        counts[g] = counts.get(g, 0) + 1
    n = len(grades)
    return {
        "n": int(n),
        "grades": counts,
        "perfect_rate": counts["Perfect"] / n if n else 0.0,
        "great_rate": counts["Great"] / n if n else 0.0,
        "mean": float(np.mean(errors)),
        "std": float(np.std(errors)),
        "min": float(np.min(errors)),
        "max": float(np.max(errors)),
        "abs_p95": float(np.quantile(np.abs(errors), 0.95)),
        "abs_p99": float(np.quantile(np.abs(errors), 0.99)),
        "abs_max": float(np.max(np.abs(errors))),
    }


def run_sim(p, n, seed):
    rng = np.random.default_rng(seed)
    results = {}
    for scale in (0.0, 0.5, 1.0, 1.5, 2.0, 3.0):
        rr = np.random.default_rng(seed + int(scale * 1000))
        judges, e, comp, sig = simulate_judges(rr, p, n, scale=scale)
        entry = {"scale": scale, "vision": metrics_from(e, np.where(np.abs(e) <= PERFECT_MS, "Perfect",
                                                                   np.where(np.abs(e) <= GREAT_MS, "Great", "Good")))}
        for system, data in judges.items():
            if system == "original":
                # Report hook-observable delta (raw + cached-now lag) as the
                # comparison metric; theoretical raw error is kept separately.
                entry[system] = metrics_from(data["hook_delta"], data["grades"])
                raw_m = metrics_from(data["raw"], data["grades"])
                entry[system]["theoretical_raw_mean"] = raw_m["mean"]
                entry[system]["theoretical_raw_std"] = raw_m["std"]
            else:
                entry[system] = metrics_from(data["raw"], data["grades"])
            if system == "clone_legacy":
                entry[system]["window_mean"] = float(np.mean(data["window"]))
            if system == "original":
                entry[system]["window_mean"] = float(np.mean(data["window"]))
        results[str(scale)] = entry
    return results


def audio_trigger_table(p, n=100000, seed=20261225):
    """Audio-cue key model: ideal audio clock vs external precise mappings."""
    rows = []
    for sigma in (0.0, 0.5, 1.0, 2.0, 3.0, 4.0, 6.0, 8.0):
        rng = np.random.default_rng(seed + int(sigma * 1000))
        ideal = rng.normal(0.0, sigma, n)
        ideal_p = float(np.mean(np.abs(ideal) <= PERFECT_MS))
        # External audio-triggered harness still passes through clone precise
        # event timestamp/anchor mapping and the shared long tail. Report both
        # the historical D-09 mapping and the D-10 QPC-poll/callback-anchor one.
        tail_mask = rng.random(n) < p["tail_prob"]
        tail = np.where(tail_mask, rng.normal(0.0, p["tail_sigma"], n), 0.0)
        ext = (ideal
               + rng.uniform(-p["precise_phase_half_ms"], p["precise_phase_half_ms"], n)
               + rng.normal(0.0, p["precise_clock_sigma"], n)
               + tail)
        ext_p = float(np.mean(np.abs(ext) <= PERFECT_MS))
        ext_fixed = (ideal
                     + rng.normal(0.0, p["precise_fixed_sigma"], n)
                     + tail)
        ext_fixed_p = float(np.mean(np.abs(ext_fixed) <= PERFECT_MS))
        rows.append({
            "sigma_audio_ms": sigma,
            "ideal_precise_perfect_rate": ideal_p,
            "ideal_song444_all_perfect_prob": ideal_p ** 444,
            "external_precise_perfect_rate": ext_p,
            "external_song444_all_perfect_prob": ext_p ** 444,
            "external_mean_ms": float(np.mean(ext)),
            "external_std_ms": float(np.std(ext)),
            "external_fixed_perfect_rate": ext_fixed_p,
            "external_fixed_song444_all_perfect_prob": ext_fixed_p ** 444,
            "external_fixed_mean_ms": float(np.mean(ext_fixed)),
            "external_fixed_std_ms": float(np.std(ext_fixed)),
        })
    return rows


def precise_fixed_model(p, n, seed):
    """Model the D-10 default precise clock (shared vision + callback anchor)."""
    rng = np.random.default_rng(seed)
    e, _, _ = simulate_vision_error(rng, p, n, 1.0)
    err = e + p["bias_precise_fixed"] + rng.normal(0.0, p["precise_fixed_sigma"], n)
    grades = grades_from_distance(err, rng, PERFECT_MS)
    metrics = metrics_from(err, grades)
    metrics["song444_all_perfect_prob"] = metrics["perfect_rate"] ** 444
    return metrics


def source_sensitivity(p, n, seed):
    """One-at-a-time component sigma sweep at 0..4 ms (baseline others unchanged)."""
    sources = ["x_quant", "predict", "capture", "input", "infer", "scheduler"]
    out = {}
    for source in sources:
        rows = []
        for value in (0.0, 0.5, 1.0, 2.0, 4.0):
            # Baseline value for x_quant is handled as px uniform; use supplied
            # half-width for px, sigma for Gaussian components.
            overrides = {source: value} if source != "x_quant" else {}
            rng = np.random.default_rng(seed + len(rows))
            if source == "x_quant":
                pp = dict(p)
                pp["x_half_px"] = value  # value interpreted as half pixel width
                e, _, _ = simulate_vision_error(rng, pp, n, 1.0)
                _, _, _ = simulate_vision_error(rng, p, 1, 1.0)
                judges, e, _, _ = simulate_judges(rng, pp, n, 1.0)
            else:
                judges, e, _, _ = simulate_judges(rng, p, n, 1.0, overrides=overrides)
            row = {"value": value, "vision_abs_p95": float(np.quantile(np.abs(e), 0.95)),
                   "vision_abs_max": float(np.max(np.abs(e)))}
            for system, data in judges.items():
                counts = {"Perfect": 0, "Great": 0, "Good": 0, "Miss": 0}
                for g in data["grades"]:
                    counts[g] += 1
                row[system + "_perfect_rate"] = counts["Perfect"] / n
                row[system + "_great_rate"] = counts["Great"] / n
            rows.append(row)
        out[source] = rows
    return out


def theoretical_bounds(p):
    """Deterministic best / worst first-order bounds (ms, positive early)."""
    # Sum of independent 3-sigma component bounds plus one tail excursion.
    worst_vision = (p["x_half_px"] * 1000.0 / p["v_px_s"]
                    + 3.0 * (p["sigma_predict"] + p["sigma_capture"] + p["sigma_input"]
                             + p["sigma_infer"] + p["sigma_scheduler"])
                    + p["phase_half_ms"])
    worst_tail = worst_vision + 3.0 * p["tail_sigma"]
    return {
        "perfect_half_window_ms": PERFECT_MS,
        "worst_vision_no_tail_ms": worst_vision,
        "worst_vision_with_3sigma_tail_ms": worst_tail,
        "best_case_error_ms": 0.0,
        "average_case_note": "Monte Carlo mean/std over uniform phase and Gaussian/tail components",
        "precise_worst_grade": grade_name(worst_tail + abs(p["bias_precise"])),
        "legacy_worst_grade": grade_name(abs(worst_tail + p["bias_legacy"])),
        "original_worst_grade": grade_name(abs(worst_tail + p["bias_original"])),
    }


def render_text(measured, probes, sim, bounds, sensitivity, audio_rows, fixed_model):
    lines = []
    lines.append("srvision multi-clock timing model / Monte Carlo report")
    lines.append("=" * 72)
    lines.append("")
    lines.append("Measured (matrix_v2, 3147 notes per target/clock):")
    for profile in ("original", "clone_original", "clone_precise"):
        m = measured["runs"].get(profile, {})
        g = m.get("grades", {})
        off = m.get("offset") or m.get("delta") or {}
        lines.append(f"  {profile}: grades={g} "
                     f"offset_mean={off.get('mean', 0):.2f}ms std={off.get('std', 0):.2f}ms "
                     f"min={off.get('min', 0):.2f} max={off.get('max', 0):.2f}")
        if m.get("window", {}).get("n"):
            w = m["window"]
            lines.append(f"    window width mean={w['mean']:.2f}ms std={w['std']:.2f} "
                         f"min={w['min']:.2f} max={w['max']:.2f}")
    v = measured.get("vision", {})
    if v.get("infer", {}).get("n"):
        lines.append(f"  vision frame_dt mean={v['frame_dt']['mean']:.2f}ms p95={v['frame_dt']['quantiles']['0.95']:.2f}ms; "
                     f"infer mean={v['infer']['mean']:.2f}ms p95={v['infer']['quantiles']['0.95']:.2f}ms")
    for name, pr in probes.items():
        if pr.get("window", {}).get("n"):
            w = pr["window"]
            lines.append(f"  probe {name}: window mean={w['mean']:.2f}ms std={w['std']:.2f} "
                         f"min={w['min']:.2f} max={w['max']:.2f}; offset_mean={pr['offset']['mean']:.2f}ms")
    lines.append("")
    lines.append("Simulated jitter sweep (scale multiplies all stochastic sigmas; tail prob fixed):")
    lines.append("  scale  system           Perfect%  Great%   mean_ms  std_ms   |abs|p95  |abs|max")
    for scale in ("0.0", "0.5", "1.0", "1.5", "2.0", "3.0"):
        entry = sim[scale]
        lines.append(f"  {scale:>4}  vision          {entry['vision']['perfect_rate']*100:7.2f}  "
                     f"{entry['vision']['great_rate']*100:6.3f}  {entry['vision']['mean']:7.2f}  {entry['vision']['std']:6.2f}  "
                     f"{entry['vision']['abs_p95']:7.2f}  {entry['vision']['abs_max']:7.2f}")
        for system in ("clone_precise", "clone_legacy", "original"):
            r = entry[system]
            lines.append(f"         {system:<15} {r['perfect_rate']*100:7.2f}  {r['great_rate']*100:6.3f}  "
                         f"{r['mean']:7.2f}  {r['std']:6.2f}  {r['abs_p95']:7.2f}  {r['abs_max']:7.2f}")
    lines.append("")
    lines.append("Simulated vs measured at nominal (scale=1.0):")
    nom = sim["1.0"]
    for system, key in (("clone_precise", "clone_precise"), ("clone_legacy", "clone_original"),
                        ("original", "original")):
        m = measured["runs"].get(key, {})
        g = m.get("grades", {})
        total = max(m.get("total", 1), 1)
        sim_g = nom[system]["grades"]
        sim_total = max(nom[system]["n"], 1)
        lines.append(f"  {key}: measured Perfect {g.get('Perfect',0)}/{total} ({100*g.get('Perfect',0)/total:.2f}%), "
                     f"Great {g.get('Great',0)}/{total} ({100*g.get('Great',0)/total:.3f}%); "
                     f"sim Perfect {sim_g['Perfect']}/{sim_total} ({100*sim_g['Perfect']/sim_total:.2f}%), "
                     f"Great {sim_g['Great']}/{sim_total} ({100*sim_g['Great']/sim_total:.3f}%)")
    lines.append("")
    lines.append("Audio-trigger key model (ideal audio clock vs external harness;")
    lines.append("444-note song all-perfect; old=D-09 mapping, fixed=D-10 QPC-poll/anchor):")
    lines.append("  sigma_ms  ideal Perfect%  444-all%   old Perfect%  444-all%  fixed Perfect%  444-all%  fixed std")
    for row in audio_rows:
        lines.append(f"  {row['sigma_audio_ms']:8.1f}  {row['ideal_precise_perfect_rate']*100:10.5f}  "
                     f"{row['ideal_song444_all_perfect_prob']*100:9.5f}  "
                     f"{row['external_precise_perfect_rate']*100:10.5f}  "
                     f"{row['external_song444_all_perfect_prob']*100:9.5f}  "
                     f"{row['external_fixed_perfect_rate']*100:11.5f}  "
                     f"{row['external_fixed_song444_all_perfect_prob']*100:9.5f}  "
                     f"{row['external_fixed_std_ms']:5.2f}")
    lines.append("")
    lines.append("D-10 precise mapping fix (measured full SR01 235/235 + SR08 310/310")
    lines.append("all Perfect, 545 notes, mean ~1.9 ms, std ~3.46 ms, |err| max 10.02 ms;")
    lines.append("poll detection delay mean ~1.17 ms std ~0.59 ms):")
    lines.append(f"  modeled fixed precise: Perfect {fixed_model['perfect_rate']*100:.4f}%  "
                 f"Great {fixed_model['great_rate']*100:.4f}%  "
                 f"mean {fixed_model['mean']:.2f} std {fixed_model['std']:.2f} ms  "
                 f"444-all {fixed_model['song444_all_perfect_prob']*100:.4f}%")
    lines.append("")
    lines.append("Deterministic theoretical bounds:")
    for k, val in bounds.items():
        lines.append(f"  {k}: {val}")
    lines.append("")
    lines.append("One-at-a-time sensitivity (Perfect% at component value 0/0.5/1/2/4 ms or px):")
    for source, rows in sensitivity.items():
        vals = ", ".join(f"{r['value']:g}:{r['clone_precise_perfect_rate']*100:.2f}%"
                         f"/{r['clone_legacy_perfect_rate']*100:.2f}%/{r['original_perfect_rate']*100:.2f}%"
                         for r in rows)
        lines.append(f"  {source:<10} precise/legacy/original = {vals}")
    lines.append("")
    lines.append("Note: original hook delta is anchored at cached 10ms now; the")
    lines.append("simulator grades both original and legacy with the same [lo,hi]")
    lines.append("window and 13.33ms Perfect threshold, and reports original")
    lines.append("hook delta = theoretical raw error + cached-now lag (~6.1ms).")
    lines.append("Clone legacy raw offset = note.tick-hiTick; clone precise raw")
    lines.append("offset is the signed single-point error; means are not cross-")
    lines.append("comparable except through the modeled physical error.")
    return "\n".join(lines) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--matrix", default=str(ROOT / "out" / "srv" / "matrix_v2"))
    ap.add_argument("--n", type=int, default=200000)
    ap.add_argument("--seed", type=int, default=20261224)
    ap.add_argument("--out-json", default=str(ROOT / "docs" / "evidence" / "logs" / "2026-12-24-srvision-timing-sim.json"))
    ap.add_argument("--out-txt", default=str(ROOT / "docs" / "evidence" / "logs" / "2026-12-24-srvision-timing-sim.txt"))
    args = ap.parse_args(argv)
    matrix_root = Path(args.matrix)
    measured = load_measured(matrix_root)
    probes = load_timing_probes()
    p = dict(DEFAULT_PARAMS)
    sim = run_sim(p, args.n, args.seed)
    bounds = theoretical_bounds(p)
    sensitivity = source_sensitivity(p, min(args.n, 50000), args.seed + 7)
    audio_rows = audio_trigger_table(p, min(args.n, 100000), args.seed + 9)
    fixed_model = precise_fixed_model(p, args.n, args.seed + 11)
    report = {"params": p, "measured": measured, "probes": probes, "simulated": sim,
              "bounds": bounds, "sensitivity": sensitivity, "audio_trigger": audio_rows,
              "precise_fixed_model": fixed_model}
    out_json = Path(args.out_json)
    out_txt = Path(args.out_txt)
    out_json.parent.mkdir(parents=True, exist_ok=True)
    out_txt.parent.mkdir(parents=True, exist_ok=True)
    out_json.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    text = render_text(measured, probes, sim, bounds, sensitivity, audio_rows, fixed_model)
    out_txt.write_text(text, encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
