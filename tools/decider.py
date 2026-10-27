#!/usr/bin/env python3
"""피팅 결과를 세 갈래 제안(proposal.json)으로 바꾼다. 상수는 건드리지 않는다.

규칙이 먼저다. 규칙 밖의 판단은 사람이 하고, 그때도 근거는 여기 남은 수치다.
출력은 tools/recorder.py가 그대로 받는 제안서다.

사용:
  python3 tools/decider.py --target target.json --run quality/fit/<id> \
      --spec reference/1176/spec.json --out proposal.json
  python3 tools/decider.py --self-test
"""

from __future__ import annotations

import argparse
import csv
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "reference" / "1176"))
from target_builder import at_depth  # 깊이 보간 규칙은 목표를 쓰는 쪽에 있다

SENSED = ("attack_63pct_ms", "release_63pct_ms")
# 관측값 -> 그 값을 만드는 피팅 파라미터. 인쇄 스펙은 오른쪽(파라미터) 단위다.
PARAM_OF = {"attack_63pct_ms": "attack_us", "release_63pct_ms": "release_ms"}
STABILITY_LIMIT = 1.3   # target_builder와 같은 값. 한쪽만 바꾸면 게이트가 갈라진다.
ADOPT = 0.05            # 두 지표 모두 5% 이내면 목표에 붙었다고 본다


def rows(run: Path) -> list[dict]:
    metrics = {row["eval"]: row for row in csv.DictReader((run / "metrics.csv").open())}
    params = {row["eval"]: row for row in csv.DictReader((run / "params.csv").open())}
    return [{**params[eval_], "measured": {k: float(metrics[eval_][k]) for k in SENSED},
             "peak_gr_db": float(metrics[eval_]["peak_gr_db"])}
            for eval_ in params if eval_ in metrics]


def pick(run: Path, curve: list[dict]) -> dict | None:
    """우리 GR에서 곡선을 보간한 목표와 가장 가까운 행을 고른다. 곡선 밖 행은
    깊이를 맞출 수 없으므로 비교하지 않는다."""
    best, best_worst = None, None
    for row in rows(run):
        try:
            matched = at_depth(curve, row["peak_gr_db"])
        except ValueError:
            continue
        gap = [abs(row["measured"][k] - matched[k]) / matched[k] for k in SENSED]
        score = (max(gap), sum(gap))  # 최악 지표 우선, 동률이면 합계 — best.json과 같은 행을 고른다
        if best_worst is None or score < best_worst:
            best, best_worst = row, score
    return best


def limits(spec: dict) -> dict:
    """인쇄 스펙은 노브(= 디텍터 tau) 단위다. 관측값인 63 % 도달 시간과 단위가
    다르므로 견줄 대상은 피팅이 제안한 파라미터다. binding이 false인 항목은
    레퍼런스 자체가 인쇄값을 넘어서므로 게이트로 쓸 수 없다(spec.json의 이유)."""
    return {key: {"bounds": (spec["parameters"][key]["min"], spec["parameters"][key]["max"]),
                  "binding": spec["parameters"][key].get("binding", True)}
            for key in PARAM_OF.values()}


def decide(target: dict, row: dict, spec: dict) -> dict:
    measured = row["measured"]
    gap = {k: measured[k] / target[k] - 1.0 for k in SENSED}
    spread = target.get("stability") or {}
    stability = max(spread.values()) if spread else None
    peers = target.get("repeated_levels")
    bounds = limits(spec)
    fitted = {key: float(row[key]) for key in PARAM_OF.values()}
    # 안정성을 통과한 지표만 피팅 대상이다. 흔들리는 지표는 어차피 채택 못 하므로
    # 그 지표가 만드는 파라미터는 스펙 판정에서도 뺀다(값이 시작점 그대로다).
    given = target.get("fittable") or {}
    fittable = {k: bool(given.get(k, spread.get(k, 0.0) <= STABILITY_LIMIT)) for k in SENSED}
    live = [k for k in SENSED if fittable[k]]
    outside = [PARAM_OF[k] for k in live
               if bounds[PARAM_OF[k]]["binding"]
               and not bounds[PARAM_OF[k]]["bounds"][0] <= fitted[PARAM_OF[k]]
               <= bounds[PARAM_OF[k]]["bounds"][1]]
    worst = max((abs(gap[k]) for k in live), default=float("inf"))
    # 한 run이 두 노브를 함께 재므로, 전체 결정이 보수적으로 내려가도 어느 쪽이
    # 채택 가능했는지는 남긴다.
    per_metric = {k: ("not-fittable" if not fittable[k]
                      else "keep-spec" if PARAM_OF[k] in outside
                      else "adopt-target" if abs(gap[k]) <= ADOPT else "measure-more")
                  for k in SENSED}
    numbers = {
        "target": {k: round(target[k], 4) for k in SENSED},
        "measured": {k: round(measured[k], 4) for k in SENSED},
        "gap_pct": {k: round(v * 100, 2) for k, v in gap.items()},
        "per_metric": per_metric,
        "stability": round(stability, 3) if stability else None,
        "repeated_levels": peers,
        "fittable": fittable,
        "fitted": {k: round(v, 4) for k, v in fitted.items()},
        "spec": {k: {"bounds": list(v["bounds"]), "binding": v["binding"]}
                 for k, v in bounds.items()},
    }

    if not stability or not peers or peers < 2:
        decision = "measure-more"
        why = (f"같은 레벨을 두 번 이상 잰 run이 {peers or 0}개뿐이라 안정성을 알 수 없다"
               f"(반복이 없으면 stability는 항상 1.0이다). 같은 레벨로 한 번 더 렌더해야 한다.")
    elif not live:
        decision = "measure-more"
        why = (f"같은 레벨의 반복 측정이 {stability:.2f}배 흔들려(기준 {STABILITY_LIMIT}배) "
               f"안정성을 통과한 지표가 없다. 같은 조건에서 같은 값을 재는지 먼저 확인해야 한다.")
    elif outside:
        names = ", ".join(f"{k} {fitted[k]:.4g}(허용 {bounds[k]['bounds'][0]:.4g}~{bounds[k]['bounds'][1]:.4g})"
                          for k in outside)
        decision = "keep-spec"
        why = (f"피팅이 제안한 값이 인쇄 스펙 밖이다: {names}. 스펙을 넘겨 맞추면 하드웨어 재현이라는 "
               f"전제가 깨지므로 지금 상수를 유지한다.")
    elif worst <= ADOPT:
        decision = "adopt-target"
        why = (f"목표 안정성 {stability if stability else '미기록'}, 잔차 최대 {worst * 100:.2f}%로 "
               f"{ADOPT * 100:.0f}% 안쪽이다. 인쇄 스펙 안이므로 피팅값을 채택 후보로 올린다.")
    else:
        decision = "measure-more"
        why = (f"잔차 최대 {worst * 100:.2f}%가 채택 기준 {ADOPT * 100:.0f}%를 넘고 스펙 위반도 아니다. "
               f"예산을 늘리거나 probe가 다루는 파라미터를 넓혀 다시 재야 한다.")

    return {
        "decision": decision,
        "rationale": why,
        "condition": target.get("condition", {}),
        "numbers": numbers,
        "rollback": "제안 단계 — 상수를 바꾸지 않았다. 적용할 때 별도 evidence에 롤백 명령을 남긴다.",
    }


def self_test() -> int:
    # 실제 스펙 파일을 쓴다. binding 플래그를 테스트에 복사하면 둘이 갈라진다.
    spec = json.loads((ROOT / "reference" / "1176" / "spec.json").read_text())
    inside = {"attack_63pct_ms": 0.75, "release_63pct_ms": 400.0, "repeated_levels": 3,
              "stability": {"attack_63pct_ms": 1.0, "release_63pct_ms": 1.0}, "condition": {}}
    measured = {"attack_63pct_ms": 0.745, "release_63pct_ms": 396.0}
    def row(attack_us=400.0, release_ms=300.0):
        return {**measured, "measured": measured, "attack_us": attack_us, "release_ms": release_ms}

    shake = {"attack_63pct_ms": 2.57, "release_63pct_ms": 1.27}
    cases = (
        (inside, row(), "adopt-target"),
        (inside, row(attack_us=1152.0), "keep-spec"),          # 인쇄 어택 상한 800 us
        (inside, row(release_ms=2171.0), "adopt-target"),      # 릴리즈는 binding=false
        (inside, row(release_ms=20.0), "adopt-target"),        # 하한도 게이트가 아니다
        ({**inside, "stability": shake}, row(), "adopt-target"),  # 어택만 흔들린다
        ({**inside, "stability": shake}, row(attack_us=1152.0), "adopt-target"),  # 안 흔들리는 지표만 판정
        ({**inside, "stability": {k: 2.57 for k in shake}}, row(), "measure-more"),
        ({**inside, "repeated_levels": 1}, row(), "measure-more"),
        ({key: value for key, value in inside.items() if key != "stability"}, row(), "measure-more"),
        ({**inside, "fittable": {"attack_63pct_ms": True, "release_63pct_ms": False}},
         row(release_ms=2171.0), "adopt-target"),
    )
    for target, params, expected in cases:
        got = decide(target, params, spec)["decision"]
        if got != expected:
            raise SystemExit(f"자문 테스트 실패: {params} → {got}, 기대 {expected}")
    numbers = decide(inside, row(), spec)["numbers"]
    if "attack_63pct_ms" not in numbers["gap_pct"]:
        raise SystemExit("자문 테스트 실패: 지표별 잔차가 빠졌다")
    mixed = decide(inside, row(attack_us=1152.0), spec)["numbers"]["per_metric"]
    if mixed != {"attack_63pct_ms": "keep-spec", "release_63pct_ms": "adopt-target"}:
        raise SystemExit(f"자문 테스트 실패: 지표별 판정 {mixed}")
    dropped = decide({**inside, "stability": shake}, row(), spec)["numbers"]["per_metric"]
    if dropped != {"attack_63pct_ms": "not-fittable", "release_63pct_ms": "adopt-target"}:
        raise SystemExit(f"자문 테스트 실패: 흔들리는 지표가 남았다 {dropped}")
    print("자문 테스트 통과")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--target")
    parser.add_argument("--run")
    parser.add_argument("--spec", default=str(ROOT / "reference" / "1176" / "spec.json"))
    parser.add_argument("--out")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()

    if args.self_test:
        return self_test()
    if not (args.target and args.run and args.out):
        parser.error("--target, --run, --out are required")

    target = json.loads(Path(args.target).read_text())
    if not target.get("curve"):
        raise SystemExit("목표에 curve가 없다 — target_builder로 다시 만든다")
    row = pick(Path(args.run), target["curve"])
    if row is None:
        raise SystemExit(f"run에서 곡선 범위 안의 행을 못 읽었다: {args.run}")

    # 판정은 깊이를 맞춘 두 숫자와 목표의 재현성 기록을 함께 본다.
    resolved = {**at_depth(target["curve"], row["peak_gr_db"]),
                **{key: target.get(key)
                   for key in ("condition", "stability", "fittable", "repeated_levels")}}
    proposal = decide(resolved, row, json.loads(Path(args.spec).read_text()))
    Path(args.out).write_text(json.dumps(proposal, indent=2, ensure_ascii=False) + "\n")
    print(f"{proposal['decision']}: {proposal['rationale']}")
    print(f"제안: {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
