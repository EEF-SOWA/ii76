#!/usr/bin/env python3
"""Reference gate for ii76: build probe.cpp, measure, compare to spec.json.

Writes a run record under quality/reference-1176/ and prints a Korean summary.
Exit 0 = every gate passed, 1 = a gate failed, 2 = tooling problem.

Evidence class: DSP core compiled from headers. No plugin build, no host, no
installed binary — that stays a separate gate.
"""

from __future__ import annotations

import datetime as dt
import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SPEC_PATH = HERE / "spec.json"
BUILD_DIR = ROOT / "build" / "reference-1176"
PROBE_BIN = BUILD_DIR / "probe"
RECORD_DIR = ROOT / "quality" / "reference-1176"


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    digest.update(path.read_bytes())
    return digest.hexdigest()


def git(*args: str) -> str:
    result = subprocess.run(["git", "-C", str(ROOT), *args], capture_output=True, text=True)
    if result.returncode != 0:
        raise SystemExit(f"git {' '.join(args)} failed: {result.stderr.strip()}")
    return result.stdout.strip()


def build() -> None:
    compiler = shutil.which("clang++")
    if compiler is None:
        raise SystemExit("clang++ not found")
    BUILD_DIR.mkdir(parents=True, exist_ok=True)
    cmd = [
        compiler, "-std=c++20", "-O2", "-Wall",
        "-I", str(ROOT / "plugin" / "Ee1176"),
        "-I", str(ROOT / "third_party" / "eon_dsp"),
        str(HERE / "probe.cpp"), "-o", str(PROBE_BIN),
    ]
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        raise SystemExit("probe build failed:\n" + result.stderr)


def measure() -> dict:
    result = subprocess.run([str(PROBE_BIN)], capture_output=True, text=True)
    if result.returncode != 0:
        raise SystemExit("probe run failed:\n" + result.stderr)
    try:
        return json.loads(result.stdout)
    except json.JSONDecodeError as exc:
        raise SystemExit(f"probe output is not JSON: {exc}\n{result.stdout[:2000]}")


def slope_ratio(group: dict) -> float:
    points = {round(p["in_peak_db"], 2): p for p in group["points"]}
    low, high = points[-6.0], points[0.0]
    delta_in = high["in_db"] - low["in_db"]
    delta_gr = high["gr_db"] - low["gr_db"]
    return 1.0 / (1.0 - delta_gr / delta_in)


def evaluate(spec: dict, payload: dict) -> list[dict]:
    gates = spec["gates"]
    linear_max = gates["linear_check_max_input_db"]
    checks: list[dict] = []

    for group in payload["static_curve"]:
        label = group["ratio"] + (" (all)" if group["all_buttons"] else "")
        measured = slope_ratio(group)
        if group["all_buttons"]:
            low, high = spec["parameters"]["ratio"]["all_buttons_range"]
            passed = low <= measured <= high
            target = f"{low}-{high}:1"
        else:
            target_value = float(group["ratio"].split(":")[0])
            rel = abs(measured - target_value) / target_value
            passed = rel <= gates["ratio_slope_relative_tolerance"]
            target = f"{target_value:.0f}:1 (+/-{gates['ratio_slope_relative_tolerance']:.0%})"
        checks.append({
            "gate": "ratio_slope", "case": label, "target": target,
            "measured": round(measured, 3), "pass": passed,
        })

        order = sorted(group["points"], key=lambda p: p["in_db"])
        for item in order:
            if item["in_db"] > linear_max:
                continue
            boost = item["out_db"] - item["in_db"]
            checks.append({
                "gate": "no_boost_near_threshold", "case": f"{label} @ {item['in_peak_db']:.0f} dB",
                "target": f"<= {gates['no_boost_db']} dB", "measured": round(boost, 3),
                "pass": boost <= gates["no_boost_db"],
            })
            meter_error = abs(item["gr_meter_db"] - item["gr_db"])
            checks.append({
                "gate": "meter_matches_audio", "case": f"{label} @ {item['in_peak_db']:.0f} dB",
                "target": f"<= {gates['meter_vs_audio_tolerance_db']} dB",
                "measured": round(meter_error, 3),
                "pass": meter_error <= gates["meter_vs_audio_tolerance_db"],
            })

        for previous, current in zip(order, order[1:]):
            drop = previous["gr_db"] - current["gr_db"]
            checks.append({
                "gate": "gr_monotonic",
                "case": f"{label} {previous['in_peak_db']:.0f}->{current['in_peak_db']:.0f} dB",
                "target": f">= -{gates['gr_monotonic_tolerance_db']} dB",
                "measured": round(drop, 3),
                "pass": drop <= gates["gr_monotonic_tolerance_db"],
            })

    reference_db = next(p["out_db"] for p in payload["frequency_response"] if p["hz"] == 1000.0)
    tolerance = gates["frequency_response_tolerance_db"]
    for item in payload["frequency_response"]:
        relative = item["out_db"] - reference_db
        checks.append({
            "gate": "frequency_response", "case": f"{item['hz']:.0f} Hz",
            "target": f"+/-{tolerance:g} dB vs 1 kHz", "measured": round(relative, 3),
            "pass": abs(relative) <= tolerance,
        })
    return checks


def main() -> int:
    if not SPEC_PATH.exists():
        print(f"missing spec: {SPEC_PATH}", file=sys.stderr)
        return 2
    spec = json.loads(SPEC_PATH.read_text())

    build()
    payload = measure()
    checks = evaluate(spec, payload)
    failed = [c for c in checks if not c["pass"]]

    reference = next(p["out_db"] for p in payload["frequency_response"] if p["hz"] == 1000.0)
    response = [
        {"hz": p["hz"], "db_rel_1k": round(p["out_db"] - reference, 2)}
        for p in payload["frequency_response"]
    ]

    RECORD_DIR.mkdir(parents=True, exist_ok=True)
    stamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    record_path = RECORD_DIR / f"run-{stamp}.json"
    record = {
        "schema_version": 1,
        "generated_at": stamp,
        "evidence_class": "dsp-core-offline",
        "sample_rate": payload["sample_rate"],
        "block_size": payload["block_size"],
        "probe_sha256": sha256(PROBE_BIN),
        "spec_sha256": sha256(SPEC_PATH),
        "git": {"commit": git("rev-parse", "HEAD"),
                "dirty_files": len(git("status", "--porcelain").splitlines())},
        "verdict": "pass" if not failed else "fail",
        "failed": len(failed),
        "checks": checks,
        "frequency_response": response,
        "measurements": payload,
    }
    record_path.write_text(json.dumps(record, indent=2) + "\n")

    print(f"기준표: {SPEC_PATH.relative_to(ROOT)}")
    print(f"실행 기록: {record_path.relative_to(ROOT)}")
    print(f"프로브 바이너리: {payload['probe']} sha256 {record['probe_sha256'][:16]}")
    print("")
    print("게이트:")
    for check in checks:
        if check["gate"] != "ratio_slope":
            continue
        mark = "OK  " if check["pass"] else "FAIL"
        print(f"  {mark} {check['case']:>15} 목표 {check['target']:>12} 측정 {check['measured']:6.3f}:1")
    print("")
    print(f"주파수 응답 (1 kHz 기준, 게이트 +/-{spec['gates']['frequency_response_tolerance_db']:g} dB):")
    print("  " + ", ".join(f"{p['hz']:.0f}Hz {p['db_rel_1k']:+.2f}dB" for p in response))
    print("")
    if failed:
        print(f"실패 {len(failed)}건:")
        for check in failed:
            print(f"  {check['gate']} {check['case']}: 목표 {check['target']} 측정 {check['measured']}")
        return 1
    print(f"통과: 게이트 {len(checks)}건")
    return 0


if __name__ == "__main__":
    sys.exit(main())
