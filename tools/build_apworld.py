"""Package apworld/enderlilies/ into an Archipelago .apworld archive."""

from __future__ import annotations

import argparse
from fnmatch import fnmatchcase
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "apworld" / "enderlilies"
DEFAULT_OUTPUT = ROOT / "dist" / "enderlilies.apworld"


def load_ignore_patterns(source: Path) -> list[str]:
    apignore = source / ".apignore"
    if not apignore.exists():
        return []
    patterns: list[str] = []
    for raw_line in apignore.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        patterns.append(line.lstrip("/"))
    return patterns


def is_ignored(rel_posix: str, patterns: list[str]) -> bool:
    parts = rel_posix.split("/")
    for pattern in patterns:
        if pattern.endswith("/"):
            dir_name = pattern.rstrip("/")
            if rel_posix.startswith(pattern) or dir_name in parts[:-1]:
                return True
        elif fnmatchcase(rel_posix, pattern) or fnmatchcase(parts[-1], pattern):
            return True
    return False


def build_apworld(source: Path = SOURCE, output: Path = DEFAULT_OUTPUT) -> Path:
    if not source.exists():
        raise SystemExit(f"World package directory does not exist: {source}")

    patterns = load_ignore_patterns(source)
    output.parent.mkdir(parents=True, exist_ok=True)

    file_count = 0
    with ZipFile(output, "w", ZIP_DEFLATED) as archive:
        for path in sorted(source.rglob("*")):
            if not path.is_file():
                continue
            rel_posix = path.relative_to(source).as_posix()
            if is_ignored(rel_posix, patterns):
                continue
            archive.write(path, f"enderlilies/{rel_posix}")
            file_count += 1

    print(f"Built {output} ({file_count} files)")
    return output


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--output",
        type=Path,
        default=DEFAULT_OUTPUT,
        help="Destination path for enderlilies.apworld (default: dist/enderlilies.apworld)",
    )
    args = parser.parse_args()
    build_apworld(SOURCE, args.output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
