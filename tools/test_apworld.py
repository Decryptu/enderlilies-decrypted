"""Build and validate apworld/enderlilies/ (syntax, archive layout, and optional AP 0.6.8+ generation)."""

from __future__ import annotations

import argparse
import os
import py_compile
import shutil
import subprocess
import tempfile
from pathlib import Path
from zipfile import ZipFile

from build_apworld import SOURCE, build_apworld

DEFAULT_AP_DIR = Path(r"C:\ProgramData\Archipelago")

SAMPLE_YAMLS = {
    "player1_standard.yaml": """name: LilyStandard
game: Ender Lilies
description: Standard Ending C solo/multiworld test
Ender Lilies:
  progression_balancing: 50
  accessibility: full
  starting_spirit: umbral
  starting_location: start
  goal: ending_c
""",
    "player2_progressive_tablets.yaml": """name: LilyProgressive
game: Ender Lilies
description: Progressive dash, regional tablets, unused items, all priority, death link
Ender Lilies:
  progression_balancing: 50
  accessibility: full
  starting_spirit: any_main_spirit
  starting_location: cathedral_cloister
  goal: ending_a
  item_pool_priority: all
  stone_tablets_placement: region
  add_unused_items: true
  dash_before_lance: true
  death_link: true
  start_chapter: 3
  max_chapter: 2
""",
    "player3_entrance_rando.yaml": """name: LilyEntranceRando
game: Ender Lilies
description: Entrance randomizer with alternate start and local early maneuver
Ender Lilies:
  progression_balancing: 50
  accessibility: full
  starting_spirit: any_sub_spirit
  starting_location: ossuary
  goal: any_ending
  early_maneuver: local
  entrance_randomizer: true
  shuffle_slots: true
  shuffle_enemies: true
  shuffle_upgrades: true
  shuffle_bgm: true
  balance_enemies: true
""",
}


def check_python_syntax(source: Path) -> None:
    py_files = sorted(source.rglob("*.py"))
    if not py_files:
        raise SystemExit(f"No Python files found in {source}")
    for path in py_files:
        if path.name == "DataExtractor.py":
            continue
        py_compile.compile(str(path), doraise=True)
    print(f"[ok] Python syntax valid ({len(py_files) - 1} world modules)")


def check_archive(apworld_path: Path) -> None:
    with ZipFile(apworld_path, "r") as zf:
        names = set(zf.namelist())
    required = {
        "enderlilies/archipelago.json",
        "enderlilies/__init__.py",
        "enderlilies/Items.py",
        "enderlilies/Locations.py",
        "enderlilies/Options.py",
        "enderlilies/Regions.py",
        "enderlilies/Rules.py",
        "enderlilies/Names.py",
        "enderlilies/StartingLocations.py",
        "enderlilies/EntranceRandomizer.py",
    }
    missing = sorted(required - names)
    if missing:
        raise SystemExit(f"Missing required files in archive: {missing}")
    bad = [n for n in names if "__pycache__" in n or n.endswith(".pyc")]
    if bad:
        raise SystemExit(f"Unexpected cache files in archive: {bad}")
    print(f"[ok] Archive structure valid ({len(names)} entries)")


def run_ap_generate(apworld_path: Path, ap_dir: Path) -> int:
    exe = ap_dir / "ArchipelagoGenerate.exe"
    if not exe.exists():
        print(f"[skip] ArchipelagoGenerate.exe not found at {exe}")
        return 0

    custom_worlds = ap_dir / "custom_worlds"
    installed = custom_worlds / "enderlilies.apworld"
    backup: Path | None = None

    with tempfile.TemporaryDirectory(prefix="el_apworld_test_") as tmp:
        tmp_path = Path(tmp)
        players_dir = tmp_path / "players"
        output_dir = tmp_path / "output"
        players_dir.mkdir()
        output_dir.mkdir()
        for filename, content in SAMPLE_YAMLS.items():
            (players_dir / filename).write_text(content, encoding="utf-8")

        if installed.exists():
            backup = tmp_path / "enderlilies.apworld.bak"
            shutil.copy2(installed, backup)

        try:
            custom_worlds.mkdir(parents=True, exist_ok=True)
            shutil.copy2(apworld_path, installed)
            try:
                proc = subprocess.run(
                    [
                        str(exe),
                        "--player_files_path",
                        str(players_dir),
                        "--outputpath",
                        str(output_dir),
                        "--seed",
                        "1",
                    ],
                    cwd=str(ap_dir),
                    stdin=subprocess.DEVNULL,
                    capture_output=True,
                    text=True,
                    timeout=180,
                )
            except subprocess.TimeoutExpired as exc:
                print("[fail] ArchipelagoGenerate.exe timed out:")
                if exc.stdout:
                    print(exc.stdout)
                if exc.stderr:
                    print(exc.stderr)
                return 1
            if proc.returncode != 0:
                print("[fail] ArchipelagoGenerate.exe failed:")
                if proc.stdout:
                    print(proc.stdout)
                if proc.stderr:
                    print(proc.stderr)
                return proc.returncode
            zips = list(output_dir.glob("*.zip"))
            if not zips:
                print("[fail] ArchipelagoGenerate.exe produced no output archive")
                return 1
            print(f"[ok] ArchipelagoGenerate.exe succeeded ({zips[0].name})")
            return 0
        finally:
            if backup and backup.exists():
                shutil.copy2(backup, installed)
            elif installed.exists():
                installed.unlink()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--generate",
        action="store_true",
        help="Also run ArchipelagoGenerate.exe against the built apworld",
    )
    parser.add_argument(
        "--ap-dir",
        type=Path,
        default=Path(os.environ.get("ARCHIPELAGO_DIR", str(DEFAULT_AP_DIR))),
        help="Path to local Archipelago installation",
    )
    args = parser.parse_args()

    check_python_syntax(SOURCE)
    with tempfile.TemporaryDirectory(prefix="el_apworld_build_") as tmp:
        apworld_path = Path(tmp) / "enderlilies.apworld"
        build_apworld(SOURCE, apworld_path)
        check_archive(apworld_path)
        if args.generate:
            return run_ap_generate(apworld_path, args.ap_dir)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
