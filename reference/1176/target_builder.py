#!/usr/bin/env python3
"""soundcraft run에서 fit.py 목표(target.json)를 만든다 — GR 깊이별 곡선.

63 % 도달 시간은 (tau, GR 깊이)의 함수다. 같은 입력 신호가 두 유닛에서 같은
깊이를 만들지 않으므로(UADx 8.4~18.1 dB 대 Ee 7.0~16.0 dB), 목표는 점 하나가
아니라 (GR, attack, release) 점들이다. 피팅과 판정은 우리 GR에서 곡선을 보간해
같은 깊이로 견준다 — 그 규칙은 at_depth() 하나에 있고 fit.py와 decider.py가
같이 쓴다.

stability는 같은 레벨(같은 입력 신호)을 여러 run에서 반복 측정한 값의 최대/최소
비다. repeated_levels는 그렇게 두 번 이상 잰 레벨의 수다. 반복이 2개 레벨
미만이면 재현성을 알 수 없어 모든 지표를 fittable=false로 적는다.

사용:
  python3 reference/1176/target_builder.py --ref RUN [RUN ...] --ee RUN \
      --input-db 9.3 --out target.json
  python3 reference/1176/target_builder.py --self-test
"""

from __future__ import annotations

import argparse
import json
import math
import statistics
import sys
from pathlib import Path

SENSED = ("attack_63pct_ms", "release_63pct_ms")
STABILITY_LIMIT = 1.3


def rows(run: Path) -> list[dict]:
    report = json.loads((run / "report.json").read_text())
    plan = {s["id"]: s for s in json.loads((run / "eonqc-run.json").read_text())["scenarios"]}
    return [{**plan[s["id"]], "measured": s["result"]["measured"],
             "run_id": report.get("run_id"), "binary_sha256": report.get("binary_sha256")}
            for s in report["scenarios"]]


def level_key(row: dict) -> tuple[float, float]:
    signal = row["signal"]
    return (float(signal["low_db"]), float(signal["high_db"]))


def drop_outliers(rows_: list[dict]) -> tuple[list[dict], list[str]]:
    """중앙값에서 10배 넘게 떨어진 행은 측정 실패로 보고 뺀다. 실제로 uadx gr_03은
    release를 0.042 ms로 냈고(다른 행은 75~95 ms), 그 한 행이 안정성 통계를
    2282배로 만들었다."""
    keep = [True] * len(rows_)
    for key in SENSED:
        values = [row["measured"][key] for row in rows_]
        middle = statistics.median(values)
        for index, value in enumerate(values):
            keep[index] &= middle / 10.0 <= value <= middle * 10.0
    return ([row for row, ok in zip(rows_, keep) if ok],
            [row["id"] for row, ok in zip(rows_, keep) if not ok])


def stability(groups: dict) -> dict[str, float]:
    """같은 레벨을 여러 run에서 잰 값의 최대/최소 비. 반복이 없으면 1.0이고
    아무것도 보증하지 않는다 — 그 구분은 repeated_levels가 한다."""
    repeated = [group for group in groups.values() if len(group) >= 2]
    return {key: max(max(row["measured"][key] for row in group) /
                     max(min(row["measured"][key] for row in group), 1e-9)
                     for group in repeated) if repeated else 1.0
            for key in SENSED}


def at_depth(curve: list[dict], gr_db: float) -> dict[str, float]:
    """우리 GR과 같은 깊이에서 레퍼런스의 63 % 두 값을 곡선에서 선형 보간한다.
    곡선 밖이면 ValueError — 깊이를 못 맞춘 비교는 하지 않는다."""
    points = sorted(curve, key=lambda point: point["peak_gr_db"])
    low, high = points[0]["peak_gr_db"], points[-1]["peak_gr_db"]
    if not low <= gr_db <= high:
        raise ValueError(f"GR {gr_db:.2f} dB가 레퍼런스 곡선({low:.2f}~{high:.2f} dB) 밖이다")
    for a, b in zip(points, points[1:]):
        if gr_db <= b["peak_gr_db"]:
            span = b["peak_gr_db"] - a["peak_gr_db"]
            t = 0.0 if span <= 0.0 else (gr_db - a["peak_gr_db"]) / span
            # 시간은 양수이고 dB 폭이 좁다. 로그 보간이 실제 곡선에서 선형보다 오차가
            # 절반이다(loocv: attack 2.7 % -> 1.5 %, release 0.2 % -> 0.1 %).
            return {key: math.exp(math.log(a[key]) + t * math.log(b[key] / a[key])) for key in SENSED}
    return {key: points[-1][key] for key in SENSED}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--ref", nargs="+")
    parser.add_argument("--ee")
    parser.add_argument("--input-db", type=float)
    parser.add_argument("--out")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()

    if args.self_test:
        steady = {"level": [{"measured": {"attack_63pct_ms": 1.60, "release_63pct_ms": 77.0}},
                            {"measured": {"attack_63pct_ms": 1.55, "release_63pct_ms": 76.0}}]}
        drifting = {"level": [{"measured": {"attack_63pct_ms": 4.42, "release_63pct_ms": 77.0}},
                              {"measured": {"attack_63pct_ms": 1.72, "release_63pct_ms": 76.0}}]}
        if max(stability(steady).values()) > STABILITY_LIMIT:
            raise SystemExit("self-test: 안정한 목표를 거절했다")
        if max(stability(drifting).values()) <= STABILITY_LIMIT:
            raise SystemExit("self-test: 흔들리는 목표를 받아들였다")
        curve = [{"peak_gr_db": 10.0, "attack_63pct_ms": 2.0, "release_63pct_ms": 80.0},
                 {"peak_gr_db": 14.0, "attack_63pct_ms": 1.0, "release_63pct_ms": 90.0}]
        mid = at_depth(curve, 12.0)
        if (abs(mid["attack_63pct_ms"] - 2.0 ** 0.5) > 1e-9
                or abs(mid["release_63pct_ms"] - (80.0 * 90.0) ** 0.5) > 1e-9):
            raise SystemExit(f"self-test: 깊이 보간이 틀렸다 {mid}")
        if at_depth(curve, 10.0)["attack_63pct_ms"] != 2.0:
            raise SystemExit("self-test: 곡선 끝점을 못 읽는다")
        try:
            at_depth(curve, 9.0)
        except ValueError:
            pass
        else:
            raise SystemExit("self-test: 곡선 밖 깊이를 통과시켰다")
        print("자문 테스트 통과")
        return 0

    if not all((args.ref, args.ee, args.out)) or args.input_db is None:
        parser.error("--ref, --ee, --input-db, --out are required")

    ref = [row for path in args.ref for row in rows(Path(path))]
    ee = rows(Path(args.ee))
    ref, dropped = drop_outliers(ref)
    if not ref:
        raise SystemExit("레퍼런스에서 살아남은 측정이 없다")
    # 노브가 섞이면 깊이 곡선이 성립하지 않는다(한 노브를 여러 레벨로 잰 것만 곡선이다).
    knobs = {json.dumps(row["params_normalized"], sort_keys=True) for row in ref}
    if len(knobs) > 1:
        raise SystemExit(f"레퍼런스 run들의 노브 설정이 {len(knobs)}가지다 — 한 설정만 넘겨야 한다")

    groups: dict[tuple, list[dict]] = {}
    for row in ref:
        groups.setdefault(level_key(row), []).append(row)
    curve = [{"rest_db": low,
              "level_db": high,
              "peak_gr_db": round(statistics.median([r["measured"]["peak_gr_db"] for r in group]), 3),
              **{key: round(statistics.median([r["measured"][key] for r in group]), 3) for key in SENSED},
              "renders": len(group)}
             for (low, high), group in sorted(groups.items())]
    curve.sort(key=lambda point: point["peak_gr_db"])
    if len(curve) < 2:
        raise SystemExit(f"곡선 점이 {len(curve)}개뿐이다 — 레벨이 다른 run을 더 넘겨야 보간할 수 있다")

    rates = {row["measured"]["sample_rate"] for row in ref + ee}
    if len(rates) > 1:
        raise SystemExit(f"샘플레이트가 섞였다 {sorted(rates)} — 같은 레이트로 렌더해야 한다")
    spread = stability(groups)
    repeated = sum(1 for group in groups.values() if len(group) >= 2)
    fittable = {key: repeated >= 2 and spread[key] <= STABILITY_LIMIT for key in SENSED}
    if not any(fittable.values()):
        detail = json.dumps({k: round(v, 3) for k, v in spread.items()}, ensure_ascii=False)
        raise SystemExit(f"목표 기각: 같은 레벨 반복이 {repeated}개뿐이거나 값이 {detail}배 움직인다 "
                         f"(기준 {STABILITY_LIMIT}배)")

    mid = curve[len(curve) // 2]
    target = {
        "schema_version": 2,
        "condition": {"sample_rate": rates.pop(),
                      "rest_db": mid["rest_db"],
                      "step_db": mid["level_db"],
                      "input_db": args.input_db},
        "reference": {"run_ids": sorted({row["run_id"] for row in ref}),
                      "binary_sha256": sorted({row["binary_sha256"] for row in ref}),
                      "params_normalized": json.loads(knobs.pop()),
                      "baseline_run": ee[0]["run_id"] if ee else None},
        "curve": curve,
        "stability": {key: round(value, 3) for key, value in spread.items()},
        "repeated_levels": repeated,
        "dropped_outliers": dropped,
        "fittable": fittable,
    }
    Path(args.out).write_text(json.dumps(target, indent=2, ensure_ascii=False) + "\n")
    print(f"목표: {args.out} — 곡선 {len(curve)}점, GR {curve[0]['peak_gr_db']:.2f}~"
          f"{curve[-1]['peak_gr_db']:.2f} dB, 운전점 {mid['rest_db']:+.0f}→{mid['level_db']:+.0f} dBFS "
          f"@ Input {args.input_db:+.1f} dB, 반복 레벨 {repeated}, "
          f"fittable {[k for k, v in fittable.items() if v]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
