#!/usr/bin/env python3
"""decider의 제안을 evidence JSON으로 확정한다.

판단은 decider가 하고 이 스크립트는 옮겨 적기만 한다. 소스 파일의 sha256을
함께 남기므로 다음 세션은 같은 숫자를 다시 세지 않고 근거를 확인할 수 있다.
같은 이름의 파일은 덮어쓰지 않는다 — 대체 관계는 --supersedes로만 표현한다.

사용:
  python3 tools/recorder.py --gate step-timing --proposal proposal.json \
      --source quality/reference-1176/target.json --source quality/fit/best.json \
      [--supersedes quality/reference-1176/timing-law-20261026.json]
  python3 tools/recorder.py --self-test
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT_DIR = ROOT / "quality" / "reference-1176"
DECISIONS = ("adopt-target", "keep-spec", "measure-more")
REQUIRED = ("decision", "rationale", "condition", "numbers", "rollback")


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def check(proposal: dict) -> None:
    missing = [key for key in REQUIRED if key not in proposal]
    if missing:
        raise SystemExit(f"제안에 빠진 항목: {', '.join(missing)}")
    if proposal["decision"] not in DECISIONS:
        raise SystemExit(f"결정은 {' / '.join(DECISIONS)} 중 하나여야 한다: {proposal['decision']}")


def compose(gate: str, proposal: dict, sources: list[Path], supersedes: Path | None, now: str) -> dict:
    check(proposal)
    # shortcut: numbers는 제안에서 그대로 옮긴다(출처 해시만 남긴다). decider가
    # 숫자를 잘못 옮기는 사고가 실제로 나면 그때 sources에서 다시 계산한다.
    return {
        "schema_version": 1,
        "generated_at": now,
        "evidence_class": "decision-record",
        "gate": gate,
        **{key: proposal[key] for key in REQUIRED},
        "sources": [{"path": str(path), "sha256": sha256(path)} for path in sources],
        "supersedes": {"path": str(supersedes), "sha256": sha256(supersedes)} if supersedes else None,
        "note": "수치는 sources에서 다시 셀 수 있다. 이 파일이 고정하는 것은 결정과 근거뿐이다.",
    }


def write(record: dict, gate: str, out_dir: Path, stamp: str) -> Path:
    # 같은 게이트에 같은 날 두 결정이 날 수 있다(예: attack 유지 + release 채택).
    path = out_dir / f"{gate.replace('/', '-')}-{record['decision']}-{stamp}.json"
    if path.exists():
        raise SystemExit(f"이미 있는 evidence 파일이다: {path} — 대체하려면 --supersedes로 새 이름을 쓰고 옛 파일을 가리켜라")
    path.write_text(json.dumps(record, indent=2, ensure_ascii=False) + "\n")
    return path


def self_test() -> int:
    good = {"decision": "measure-more", "rationale": "예시", "condition": {"sample_rate": 48000},
            "numbers": {"attack_63pct_ms": 1.6}, "rollback": "cp a b"}
    check(good)
    for bad, label in (({**good, "decision": "maybe"}, "잘못된 결정"),
                       ({key: value for key, value in good.items() if key != "numbers"}, "빠진 항목")):
        try:
            check(bad)
        except SystemExit:
            continue
        raise SystemExit(f"자문 테스트 실패: {label}을 통과시켰다")

    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        source = tmp / "best.json"
        source.write_text('{"loss": 0.0919}')
        old = tmp / "old.json"
        old.write_text("{}")
        record = compose("step-timing", good, [source], old, "2026-10-27T00:00:00+0900")
        if len(record["sources"][0]["sha256"]) != 64 or record["supersedes"]["path"] != str(old):
            raise SystemExit("자문 테스트 실패: source/supersedes 기록이 틀렸다")
        path = write(record, "step-timing", tmp, "20261027")
        if path.name != "step-timing-measure-more-20261027.json":
            raise SystemExit(f"자문 테스트 실패: 파일명이 {path.name}")
        try:
            write(record, "step-timing", tmp, "20261027")
        except SystemExit:
            pass
        else:
            raise SystemExit("자문 테스트 실패: 있는 evidence 파일을 덮어썼다")

    print("자문 테스트 통과")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--gate", required=False)
    parser.add_argument("--proposal")
    parser.add_argument("--source", action="append", default=[])
    parser.add_argument("--supersedes")
    parser.add_argument("--out-dir", default=str(OUT_DIR))
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()

    if args.self_test:
        return self_test()
    if not (args.gate and args.proposal and args.source):
        parser.error("--gate, --proposal, --source are required")

    proposal = json.loads(Path(args.proposal).read_text())
    sources = [Path(item) for item in args.source]
    missing = [str(path) for path in sources if not path.is_file()]
    if missing:
        raise SystemExit(f"근거 파일이 없다: {', '.join(missing)}")
    supersedes = Path(args.supersedes) if args.supersedes else None
    if supersedes and not supersedes.is_file():
        raise SystemExit(f"대체 대상 파일이 없다: {supersedes}")

    record = compose(args.gate, proposal, sources, supersedes,
                     time.strftime("%Y-%m-%dT%H:%M:%S%z"))
    path = write(record, args.gate, Path(args.out_dir), time.strftime("%Y%m%d"))
    print(f"{record['decision']} 기록: {path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
