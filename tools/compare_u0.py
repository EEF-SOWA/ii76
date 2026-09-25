#!/usr/bin/env python3
"""Compare hash-bound soundcraft reports for the U0 UAD/ii76 fixture pair.

The first U0 pass uses matched normalized knob positions. Output levels are
reported separately and an external RMS gain-match is calculated for context;
it is never applied to THD, harmonic, IMD, or alias metrics because those
ratios are already level invariant.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path


INVARIANT_METRICS = (
    "thd_plus_noise_percent",
    "harmonic_2_dbc",
    "harmonic_3_dbc",
    "harmonic_4_dbc",
    "nonharmonic_residual_dbc",
    "imd_percent",
)


def load_report(path: Path) -> dict:
    payload = json.loads(path.read_text())
    if payload.get("status") != "pass":
        raise SystemExit(f"report is not a pass: {path}")
    return payload


def scenario_map(report: dict) -> dict[str, dict]:
    return {item["id"]: item["result"]["measured"] for item in report["scenarios"]}


def provenance_value(report: dict, key: str) -> object:
    if key in report:
        return report[key]
    return report.get("provenance", {}).get(key)


def delta(ee_value: object, uad_value: object) -> float | None:
    if ee_value is None or uad_value is None:
        return None
    return float(ee_value) - float(uad_value)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--uad-report", type=Path, required=True)
    parser.add_argument("--ee-report", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()

    uad = load_report(args.uad_report)
    ee = load_report(args.ee_report)
    uad_scenarios = scenario_map(uad)
    ee_scenarios = scenario_map(ee)
    if set(uad_scenarios) != set(ee_scenarios):
        raise SystemExit("UAD and ii76 scenario sets differ")

    rows = []
    for scenario_id in uad_scenarios:
        uad_values = uad_scenarios[scenario_id]
        ee_values = ee_scenarios[scenario_id]
        uad_rms = uad_values.get("rms_db")
        ee_rms = ee_values.get("rms_db")
        gain_match = None
        matched_peak = None
        if uad_rms is not None and ee_rms is not None:
            gain_match = float(uad_rms) - float(ee_rms)
            if ee_values.get("peak_db") is not None:
                matched_peak = float(ee_values["peak_db"]) + gain_match

        row = {
            "id": scenario_id,
            "uad_rms_db": uad_rms,
            "ee1176_rms_db": ee_rms,
            "external_rms_gain_match_db": gain_match,
            "ee1176_peak_db_after_external_match": matched_peak,
            "ee1176_minus_uad": {
                metric: delta(ee_values.get(metric), uad_values.get(metric))
                for metric in INVARIANT_METRICS
            },
            "uad_dc_offset": uad_values.get("dc_offset"),
            "ee1176_dc_offset": ee_values.get("dc_offset"),
            "uad_non_finite": uad_values.get("non_finite"),
            "ee1176_non_finite": ee_values.get("non_finite"),
        }
        rows.append(row)

    result = {
        "schema_version": 1,
        "comparison": "u0_matched_normalized_positions",
        "interpretation": "diagnostic_only; no sonic_pass_verdict",
        "uad": {
            "report": str(args.uad_report),
            "binary_sha256": uad.get("binary_sha256"),
            "host_sha256": provenance_value(uad, "host_sha256"),
            "run_id": uad.get("run_id"),
            "sample_rates": sorted({values.get("sample_rate") for values in uad_scenarios.values()}),
        },
        "ee1176": {
            "report": str(args.ee_report),
            "binary_sha256": ee.get("binary_sha256"),
            "host_sha256": provenance_value(ee, "host_sha256"),
            "run_id": ee.get("run_id"),
            "sample_rates": sorted({values.get("sample_rate") for values in ee_scenarios.values()}),
        },
        "scenarios": rows,
    }
    args.out.write_text(json.dumps(result, indent=2) + "\n")

    print("scenario\trms_match_db\tTHD_delta_pct\tH2_delta_dbc\tH3_delta_dbc\talias_delta_dbc")
    for row in rows:
        deltas = row["ee1176_minus_uad"]
        values = (
            row["id"],
            row["external_rms_gain_match_db"],
            deltas["thd_plus_noise_percent"],
            deltas["harmonic_2_dbc"],
            deltas["harmonic_3_dbc"],
            deltas["nonharmonic_residual_dbc"],
        )
        print("\t".join("NA" if value is None else str(value) for value in values))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
