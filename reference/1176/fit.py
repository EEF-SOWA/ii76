#!/usr/bin/env python3
"""1176 피팅 루프: attack/release를 레퍼런스 깊이 곡선에 맞춘다.

왜 타이밍뿐인가: 정적 커브는 20 us/50 ms와 800 us/1.1 s 사이에서 0.04 dB만
움직인다(quality/reference-1176/run-20261026T075620Z.json). 타이밍을 드러내는
지표는 probe의 transient(스텝 응답 63% 도달 시간)뿐이다.

63 % 값은 GR 깊이의 함수라 같은 깊이에서 견줘야 한다. 목표의 condition(운전점)으로
probe를 돌리고, 그때 잰 peak_gr_db에서 레퍼런스 곡선을 보간해(target_builder.at_depth)
깊이를 맞춘 목표와 비교한다. 운전점이 곡선 밖이면 피팅을 멈춘다.

탐색은 좌표하강(곱셈 격자), 평가마다 지표 벡터 전체를 metrics.csv에 남긴다.
LLM은 이 루프에 없다 — 같은 입력에 같은 출력이어야 재현이 된다.

사용:
  python3 reference/1176/fit.py --target target.json --out quality/fit/<run-id>
  python3 reference/1176/fit.py --self-test
"""

from __future__ import annotations

import argparse
import csv
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import check  # 빌드 명령과 JSON 파싱을 다시 쓰지 않는다
from target_builder import at_depth  # 깊이 보간 규칙은 목표를 쓰는 쪽에 있다

# 타이밍에 반응하는 지표. 나머지는 손실에 넣지 않고 기록만 한다.
SENSED = ("attack_63pct_ms", "release_63pct_ms")
OPERATING = ("rest_db", "step_db", "input_db")  # probe가 받는 운전점 인자
STEPS = (1.40, 1.20, 1.08, 1.01)


def run_probe(attack_us: float, release_ms: float, condition: dict | None = None) -> dict:
    args = [str(check.PROBE_BIN), f"--attack-us={attack_us:.6g}", f"--release-ms={release_ms:.6g}"]
    args += [f"--{key.replace('_', '-')}={value:.6g}"
             for key, value in (condition or {}).items() if value is not None]
    result = subprocess.run(args, capture_output=True, text=True)
    if result.returncode != 0:
        raise SystemExit("probe failed: " + result.stderr.strip())
    return json.loads(result.stdout)


def flatten(payload: dict) -> dict:
    row: dict[str, float] = {}
    for group in payload["static_curve"]:
        label = group["ratio"] + ("(all)" if group["all_buttons"] else "")
        for point in group["points"]:
            tag = f"{label}|{point['in_peak_db']:.0f}"
            row[f"gr|{tag}"] = point["gr_db"]
            row[f"boost|{tag}"] = point["out_db"] - point["in_db"]
            row[f"meter_err|{tag}"] = point["gr_meter_db"] - point["gr_db"]
    for point in payload["frequency_response"]:
        row[f"fr|{point['hz']:.0f}"] = point["out_db"]
    for key in SENSED:
        row[key] = payload["transient"][key]
    row["peak_gr_db"] = payload["transient"]["peak_gr_db"]
    return row


def sensed(target: dict) -> tuple[str, ...]:
    """목표가 담고 있는 지표만 피팅한다. 안정성을 못 넘은 지표는 목표에서 빠진다."""
    return tuple(key for key in SENSED if target["fittable"].get(key))


def loss(target: dict, candidate: dict) -> float:
    return sum(abs(candidate[k] - target[k]) / max(abs(target[k]), 1e-9) for k in target)


def load_target(payload: dict) -> dict:
    """target_builder가 쓴 깊이 곡선 목표를 읽는다. 곡선·운전점·fittable만 쓴다."""
    if not payload.get("curve"):
        raise SystemExit("목표에 curve가 없다 — target_builder로 다시 만든다")
    condition = payload.get("condition") or {}
    return {"curve": payload["curve"],
            "condition": {key: condition.get(key) for key in OPERATING},
            "fittable": payload.get("fittable") or {key: True for key in SENSED}}


def evaluate(attack_us: float, release_ms: float, target: dict) -> tuple[dict, float]:
    payload = run_probe(attack_us, release_ms, target["condition"])
    try:
        matched = at_depth(target["curve"], payload["transient"]["peak_gr_db"])
    except ValueError as exc:
        raise SystemExit(f"피팅 중단: {exc} — 운전점(step/input)을 곡선 안으로 옮겨야 한다")
    return payload, loss({key: matched[key] for key in sensed(target)}, flatten(payload))


def fit(target: dict, start: dict, budget: int = 80) -> tuple[dict, list[dict]]:
    best = dict(start)
    payload, best_loss = evaluate(**best, target=target)
    history = [{"eval": 1, **best, "loss": best_loss, "payload": payload}]

    for step in STEPS:
        improved = True
        while improved and len(history) < budget:
            improved = False
            for key in ("attack_us", "release_ms"):
                trial_best, trial_loss = None, best_loss
                for factor in (1.0 / step, step):
                    if len(history) >= budget:
                        break
                    trial = dict(best)
                    trial[key] = best[key] * factor
                    payload, value = evaluate(**trial, target=target)
                    history.append({"eval": len(history) + 1, **trial, "loss": value, "payload": payload})
                    if value < trial_loss:
                        trial_best, trial_loss = trial, value
                if trial_best is not None:
                    best, best_loss, improved = trial_best, trial_loss, True
    return best, history


def write_run(out_dir: Path, target: dict, best: dict, history: list[dict]) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    with (out_dir / "params.csv").open("w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(("eval", "attack_us", "release_ms", "loss"))
        for item in history:
            writer.writerow((item["eval"], f"{item['attack_us']:.6g}",
                             f"{item['release_ms']:.6g}", f"{item['loss']:.6g}"))

    vectors = [flatten(item["payload"]) for item in history]
    keys = list(vectors[0])
    with (out_dir / "metrics.csv").open("w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(("eval", *keys))
        for item, row in zip(history, vectors):
            writer.writerow((item["eval"], *(f"{row[k]:.4f}" for k in keys)))

    final = vectors[min(range(len(history)), key=lambda index: history[index]["loss"])]
    matched = at_depth(target["curve"], final["peak_gr_db"])
    (out_dir / "best.json").write_text(json.dumps({
        "attack_us": best["attack_us"],
        "release_ms": best["release_ms"],
        "loss": min(item["loss"] for item in history),
        "evals": len(history),
        "sensed": list(sensed(target)),
        "condition": target["condition"],
        "probe_gr_db": round(final["peak_gr_db"], 4),
        "target_at_probe": {key: round(value, 4) for key, value in matched.items()},
        "probe_sha256": check.sha256(check.PROBE_BIN),
    }, indent=2) + "\n")

    lines = ["# 1176 피팅 실행", "",
             f"- 평가 {len(history)}회, 프로브 sha256 `{check.sha256(check.PROBE_BIN)[:16]}`",
             f"- 운전점 rest {target['condition']['rest_db']} dB / step {target['condition']['step_db']} dB"
             f" / Input {target['condition']['input_db']} dB",
             f"- 시작 attack {history[0]['attack_us']:.6g} us / release {history[0]['release_ms']:.6g} ms",
             f"- 종료 attack {best['attack_us']:.6g} us / release {best['release_ms']:.6g} ms", "",
             f"## 깊이 맞춘 목표 (우리 GR {final['peak_gr_db']:.3f} dB에서 보간)", "",
             "| 지표 | 목표 | 결과 |", "|---|---|---|"]
    for key in sensed(target):
        lines.append(f"| {key} | {matched[key]:.3f} | {final[key]:.3f} |")
    lines += ["", "## 손실", ""]
    lines += [f"- {item['eval']}: {item['loss']:.4f} (attack {item['attack_us']:.6g} us / release {item['release_ms']:.6g} ms)"
              for item in history]
    (out_dir / "report.md").write_text("\n".join(lines) + "\n")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--target")
    parser.add_argument("--out")
    parser.add_argument("--attack-us", type=float, default=300.0)
    parser.add_argument("--release-ms", type=float, default=300.0)
    parser.add_argument("--budget", type=int, default=80)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()

    check.build()

    if args.self_test:
        truth = {"attack_us": 300.0, "release_ms": 300.0}
        base = {"rest_db": -30.0, "input_db": 0.0}
        # 깊이 곡선은 진짜 probe 측정으로 만든다 — 보간·운전점·탐색을 한 번에 지난다.
        # knot 간격 1.5 dB, 운전점은 knot 사이(레퍼런스 곡선 5점의 실제 밀도와 같다).
        curve = []
        for step_db in (-12.0, -13.5, -15.0, -16.5, -18.0):
            transient = run_probe(**truth, condition={**base, "step_db": step_db})["transient"]
            curve.append({"peak_gr_db": transient["peak_gr_db"],
                          **{key: transient[key] for key in SENSED}})
        target = load_target({"curve": curve,
                              "condition": {**base, "step_db": -14.25, "sample_rate": 96000}})
        if set(target["condition"]) != set(OPERATING):
            raise SystemExit("load_target: 운전점 키만 남기지 못했다")
        start = {"attack_us": 380.0, "release_ms": 220.0}
        best, history = fit(target, start, args.budget)
        worst = max(abs(best["attack_us"] / truth["attack_us"] - 1.0),
                    abs(best["release_ms"] / truth["release_ms"] - 1.0))
        # 곡선 표본 간격(knot 1.5 dB, 운전점은 그 사이)이 2 % 안팎의 바닥을 만든다.
        # 이 값을 크게 넘으면 운전점 전달이나 보간이 깨진 것이다.
        print(f"자문 테스트: 정답 {truth} → 복원 {best}, 최대 오차 {worst:.2%}, 평가 {len(history)}회")
        final = flatten(min(history, key=lambda item: item["loss"])["payload"])
        matched = at_depth(curve, final["peak_gr_db"])
        for key in SENSED:
            print(f"  {key}: 목표 {matched[key]:.3f} 결과 {final[key]:.3f}")
        return 0 if worst <= 0.05 else 1

    if not args.target or not args.out:
        parser.error("--target and --out are required (or use --self-test)")
    target = load_target(json.loads(Path(args.target).read_text()))
    if not sensed(target):
        raise SystemExit("목표에 fittable 지표가 없다 — 피팅하지 않는다")
    start = {"attack_us": args.attack_us, "release_ms": args.release_ms}
    best, history = fit(target, start, args.budget)
    out_dir = Path(args.out)
    write_run(out_dir, target, best, history)
    print(f"실행 기록: {out_dir}")
    print(f"최적: attack {best['attack_us']:.6g} us / release {best['release_ms']:.6g} ms "
          f"(평가 {len(history)}회, 손실 {min(h['loss'] for h in history):.4f})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
