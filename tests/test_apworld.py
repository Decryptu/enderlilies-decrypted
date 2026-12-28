"""Automated tests for apworld/enderlilies/ structure, data integrity, and AP 0.6.8+ generation."""

from __future__ import annotations

import json
import py_compile
import random
import re
import sys
import tempfile
from pathlib import Path
from zipfile import ZipFile

import pytest

ROOT = Path(__file__).resolve().parents[1]
APWORLD_DIR = ROOT / "apworld" / "enderlilies"
sys.path.insert(0, str(ROOT / "tools"))

from build_apworld import build_apworld  # noqa: E402


def test_archipelago_manifest() -> None:
    manifest_path = APWORLD_DIR / "archipelago.json"
    assert manifest_path.exists()
    data = json.loads(manifest_path.read_text(encoding="utf-8"))
    assert data["game"] == "Ender Lilies"
    assert data["minimum_ap_version"] == "0.6.8"
    assert isinstance(data["world_version"], str) and data["world_version"]
    assert data["compatible_version"] == 7
    assert data["version"] == 7


def test_all_world_python_files_compile() -> None:
    py_files = [p for p in sorted(APWORLD_DIR.rglob("*.py")) if p.name != "DataExtractor.py"]
    assert len(py_files) == 9
    for path in py_files:
        py_compile.compile(str(path), doraise=True)


def test_items_and_locations_ids_unique() -> None:
    items_src = (APWORLD_DIR / "Items.py").read_text(encoding="utf-8")
    locs_src = (APWORLD_DIR / "Locations.py").read_text(encoding="utf-8")

    item_codes = [int(m, 16) for m in re.findall(r"code=(0x[0-9a-fA-F]+)", items_src)]
    loc_addrs = [int(m, 16) for m in re.findall(r"address=(0x[0-9a-fA-F]+)", locs_src)]

    assert len(item_codes) >= 162
    assert len(item_codes) == len(set(item_codes)), "Duplicate item codes detected"
    assert len(loc_addrs) == 334
    assert len(loc_addrs) == len(set(loc_addrs)), "Duplicate location addresses detected"
    assert '"Stagnant Blight x10"' in items_src
    assert '"Progressive Dash"' in items_src


def test_no_deprecated_baseclasses_dict_import() -> None:
    options_src = (APWORLD_DIR / "Options.py").read_text(encoding="utf-8")
    assert "from BaseClasses import Item, Location, Dict" not in options_src
    assert "death_link: DeathLink" in options_src
    assert "dash_before_lance: DashBeforeLance" in options_src


def test_filler_item_is_valid() -> None:
    init_src = (APWORLD_DIR / "__init__.py").read_text(encoding="utf-8")
    assert 'return "nothing"' not in init_src
    assert 'return "Stagnant Blight x10"' in init_src


def test_starting_locations_and_names_consistency() -> None:
    names_ns: dict = {}
    exec((APWORLD_DIR / "Names.py").read_text(encoding="utf-8"), names_ns)
    names = names_ns["names"]

    sl_ns: dict = {}
    exec((APWORLD_DIR / "StartingLocations.py").read_text(encoding="utf-8"), sl_ns)
    starting_data = sl_ns["startingLocationsData"]

    assert len(starting_data) == 28
    for room_id, entry in starting_data.items():
        assert isinstance(room_id, int)
        assert entry.clientKey in names, f"Missing Names.py entry for {entry.clientKey}"
        for item_key in entry.earlyManeuverItems:
            assert item_key in names, f"Missing Names.py maneuver entry for {item_key}"


def test_build_apworld_archive() -> None:
    with tempfile.TemporaryDirectory(prefix="el_pytest_apworld_") as tmp:
        out = Path(tmp) / "enderlilies.apworld"
        build_apworld(APWORLD_DIR, out)
        assert out.exists() and out.stat().st_size > 10_000
        with ZipFile(out, "r") as zf:
            names = set(zf.namelist())
        assert "enderlilies/archipelago.json" in names
        assert "enderlilies/__init__.py" in names
        assert "enderlilies/docs/setup_en.md" in names
        assert not any("__pycache__" in n or n.endswith(".pyc") for n in names)
        assert "enderlilies/DataExtractor.py" not in names


def test_every_location_has_a_rule() -> None:
    import ast

    def dict_keys(path: Path, var_name: str) -> set[str]:
        tree = ast.parse(path.read_text(encoding="utf-8"))
        for node in ast.walk(tree):
            if isinstance(node, ast.AnnAssign) and getattr(node.target, "id", None) == var_name:
                return {k.value for k in node.value.keys if isinstance(k, ast.Constant)}
        return set()

    loc_keys = dict_keys(APWORLD_DIR / "Locations.py", "locations")
    rule_keys = dict_keys(APWORLD_DIR / "Rules.py", "locations_rules")
    assert loc_keys == rule_keys, f"Diff: missing={loc_keys - rule_keys}, extra={rule_keys - loc_keys}"
