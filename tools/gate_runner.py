#!/usr/bin/env python3
"""자동 게이트 3종을 순서대로 돌리고 게이트별 기록을 남긴다.

순서는 docs/UAD-1176-SOUND-QUALITY-PLAN.md의 증거 순서 1~3번을 따른다.
Ableton Live 로드(4번)와 blind A/B(5번)는 사람이 닫는 게이트라 여기서 다루지
않고, 통과로 기록하지도 않는다.

사용:
  python3 tools/gate_runner.py --out quality/gates/2026-10-27
"""

from __future__ import annotations

import argparse
import hashlib
import json
import plistlib
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PLUGIN = ROOT / "plugin" / "Ee1176"
DEFAULT_BUNDLE = PLUGIN / "build-cmake" / "out" / "Ee1176.vst3"
INSTALLED_AU = Path.home() / "Library" / "Audio" / "Plug-Ins" / "Components" / "Ee1176.component"
MANUAL = ["Ableton Live 실제 로드·자동화·리콜·렌더", "레벨 매칭 UAD/ii76 blind A/B 청취"]


def newest_source() -> tuple[float, str]:
    newest = (0.0, "")
    for path in list(PLUGIN.rglob("*.h")) + list(PLUGIN.rglob("*.hpp")) + list(PLUGIN.rglob("*.cpp")):
        if any(part == "iPlug2" or part.startswith("build") for part in path.parts):
            continue
        mtime = path.stat().st_mtime
        if mtime > newest[0]:
            newest = (mtime, str(path.relative_to(ROOT)))
    return newest


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def auval_command(bundle: Path) -> tuple[list[str], str]:
    """auval은 설치된 컴포넌트만 본다. 빌드와 다르면 검증해 봐야 의미가 없다."""
    built = bundle.parent / "Ee1176.component"
    if not INSTALLED_AU.is_dir():
        return [], f"설치된 AU가 없다: {INSTALLED_AU}"
    if not built.is_dir():
        return [], f"빌드된 AU가 없다: {built}"
    if sha256(built / "Contents" / "MacOS" / "Ee1176") != sha256(INSTALLED_AU / "Contents" / "MacOS" / "Ee1176"):
        return [], "설치된 AU가 빌드와 다르다 — 재설치 전에는 auval 결과를 빌드의 증거로 쓸 수 없다"
    with (INSTALLED_AU / "Contents" / "Info.plist").open("rb") as handle:
        component = plistlib.load(handle)["AudioComponents"][0]
    return ["auval", "-v", component["type"], component["subtype"], component["manufacturer"]], ""


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", required=True)
    parser.add_argument("--bundle", default=str(DEFAULT_BUNDLE))
    parser.add_argument("--strictness", type=int, default=10)
    args = parser.parse_args()

    bundle = Path(args.bundle)
    binary = bundle / "Contents" / "MacOS" / "Ee1176"
    if not binary.is_file():
        raise SystemExit(f"바이너리가 없다: {binary}")

    # 오래된 번들로 SUCCESS를 받아 두는 사고를 막는다.
    built = binary.stat().st_mtime
    newest, newest_path = newest_source()
    if newest > built:
        raise SystemExit(f"빌드가 소스보다 오래됐다: {newest_path} 가 "
                         f"{time.strftime('%m-%d %H:%M', time.localtime(newest))} 에 바뀌었고 "
                         f"바이너리는 {time.strftime('%m-%d %H:%M', time.localtime(built))} 것이다. 먼저 빌드하라.")

    # Ninja 빌드의 링커 서명은 Live 스캐너가 거부한다. 해시와 검증 전에 서명한다.
    subprocess.run([str(ROOT / "scripts" / "sign-adhoc.sh")], check=True, cwd=ROOT)
    built = binary.stat().st_mtime

    auval_cmd, auval_reason = auval_command(bundle)
    steps = [
        ("dsp-tests", [str(ROOT / "dsp-tests" / "run-all.sh")], ""),
        ("pluginval", ["pluginval", "--strictness-level", str(args.strictness),
                       "--validate-in-process", str(bundle)], ""),
        ("auval", auval_cmd, auval_reason),
    ]

    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    records, failed = [], []
    for index, (name, cmd, reason) in enumerate(steps, start=1):
        if reason:
            records.append({"gate": name, "command": cmd, "passed": False, "reason": reason})
            failed.append(name)
            print(f"{name:10s} FAIL    {reason}")
            continue
        started = time.time()
        result = subprocess.run(cmd, capture_output=True, text=True, cwd=ROOT)
        elapsed = round(time.time() - started, 1)
        log = out_dir / f"{index}-{name}.log"
        log.write_text(result.stdout + result.stderr)
        passed = result.returncode == 0
        records.append({"gate": name, "command": cmd, "exit": result.returncode,
                        "passed": passed, "seconds": elapsed, "log": log.name})
        if not passed:
            failed.append(name)
        print(f"{name:10s} {'PASS' if passed else 'FAIL'}  {elapsed:6.1f}s  {log}")

    (out_dir / "gates.json").write_text(json.dumps({
        "schema_version": 1,
        "generated_at": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
        "binary": {"path": str(binary.relative_to(ROOT)), "sha256": sha256(binary),
                   "built_at": time.strftime("%Y-%m-%dT%H:%M:%S%z", time.localtime(built))},
        "strictness": args.strictness,
        "gates": records,
        "manual_gates": MANUAL,
        "note": "자동 게이트만 기록한다. manual_gates는 이 파일로 통과가 아니다.",
    }, indent=2, ensure_ascii=False) + "\n")

    print(f"\n기록: {out_dir / 'gates.json'}")
    print("사람이 닫아야 하는 게이트: " + ", ".join(MANUAL))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
