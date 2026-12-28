#!/usr/bin/env python3
"""Clone or update upstream reference repositories into local/reference/.

The local/ directory is gitignored so upstream source trees stay local and
easy to inspect without bloating this repository.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REFS_DIR = ROOT / "local" / "reference"

REPOS: dict[str, dict[str, str]] = {
    "EnderLilies.Archipelago": {
        "url": "https://github.com/Trexounay/EnderLilies.Archipelago.git",
        "branch": "enderlilies",
        "purpose": "Upstream Archipelago world (worlds/enderlilies/, tag enderlilies-v0.8)",
    },
    "EnderLilies.Randomizer": {
        "url": "https://github.com/Trexounay/EnderLilies.Randomizer.git",
        "branch": "",
        "purpose": "Upstream UE4 xinput1_3.dll C++ game mod (EnderLilies.Game/) and LiveSplit AP client",
    },
    "ender-lilies-poptracker": {
        "url": "https://github.com/lurch9229/ender-lilies-poptracker.git",
        "branch": "",
        "purpose": "Community PopTracker pack & map coordinates reference",
    },
}


def run(cmd: list[str], cwd: Path | None = None) -> int:
    print(f"$ {' '.join(cmd)}")
    proc = subprocess.run(cmd, cwd=cwd)
    return proc.returncode


def sync_repo(name: str, url: str, branch: str, full: bool) -> bool:
    target = REFS_DIR / name
    if target.exists() and (target / ".git").exists():
        print(f"Updating {name} in {target} ...")
        return run(["git", "-C", str(target), "pull", "--ff-only"]) == 0

    cmd = ["git", "clone"]
    if not full:
        cmd.extend(["--depth", "1"])
    if branch:
        cmd.extend(["--branch", branch])
    cmd.extend([url, str(target)])
    print(f"Cloning {name} into {target} ...")
    return run(cmd) == 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Fetch upstream reference repos into local/reference/.")
    parser.add_argument(
        "--only",
        nargs="+",
        choices=sorted(REPOS.keys()),
        help="Fetch only the listed reference repositories.",
    )
    parser.add_argument(
        "--full",
        action="store_true",
        help="Perform a full clone instead of a shallow (--depth 1) clone.",
    )
    args = parser.parse_args()

    REFS_DIR.mkdir(parents=True, exist_ok=True)
    selected = args.only or list(REPOS.keys())

    failed: list[str] = []
    for name in selected:
        info = REPOS[name]
        print(f"\n=== {name} ===")
        print(f"Purpose: {info['purpose']}")
        if not sync_repo(name, info["url"], info["branch"], full=args.full):
            failed.append(name)

    if failed:
        print(f"\nFailed to sync: {', '.join(failed)}", file=sys.stderr)
        return 1

    print("\nAll selected reference repositories are up to date.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
