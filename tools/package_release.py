"""Package matched release artifacts into dist/ with SHA256SUMS.txt."""

from __future__ import annotations

import hashlib
import shutil
from pathlib import Path

from build_apworld import build_apworld
from build_tracker_pack import generate_tracker_sources, package_tracker
from export_world_data import main as export_world_data_main

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    DIST.mkdir(parents=True, exist_ok=True)
    export_world_data_main()

    apworld_out = build_apworld(output=DIST / "enderlilies.apworld")

    import json

    world_data = json.loads((ROOT / "data" / "world_data.json").read_text(encoding="utf-8"))
    generate_tracker_sources(world_data)
    tracker_out = package_tracker(DIST / "enderlilies-poptracker.zip")

    artifacts = [apworld_out, tracker_out]

    for candidate in (
        ROOT / "build" / "mod" / "xinput1_3.dll",
        ROOT / "build" / "mod" / "Release" / "xinput1_3.dll",
    ):
        if candidate.exists():
            dll_out = DIST / "xinput1_3.dll"
            shutil.copy2(candidate, dll_out)
            artifacts.append(dll_out)
            break

    sums_lines = [f"{sha256_file(p)}  {p.name}" for p in artifacts]
    (DIST / "SHA256SUMS.txt").write_text("\n".join(sums_lines) + "\n", encoding="utf-8")
    print("Packaged release artifacts:")
    for line in sums_lines:
        print(f"  {line}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
