"""Integration checks for data/, tracker/, site/, and mod/ build configuration."""

from __future__ import annotations

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_world_data_json_in_sync() -> None:
    data_json = ROOT / "data" / "world_data.json"
    site_json = ROOT / "site" / "world_data.json"
    assert data_json.exists()
    assert site_json.exists()
    assert data_json.read_text(encoding="utf-8") == site_json.read_text(encoding="utf-8")

    payload = json.loads(data_json.read_text(encoding="utf-8"))
    assert payload["game"] == "Ender Lilies"
    assert payload["minimum_ap_version"] == "0.6.8"
    assert len(payload["items"]) == 163
    assert len(payload["locations"]) >= 333
    assert len(payload["options"]) >= 20


def test_poptracker_pack_integrity() -> None:
    tracker = ROOT / "tracker"
    manifest = json.loads((tracker / "manifest.json").read_text(encoding="utf-8"))
    assert manifest["game_name"] == "Ender Lilies"
    assert (tracker / "scripts" / "init.lua").exists()
    assert (tracker / "scripts" / "autotracking" / "archipelago.lua").exists()
    item_map = (tracker / "scripts" / "autotracking" / "item_mapping.lua").read_text(encoding="utf-8")
    assert "progressive_dash" in item_map
    assert "0x717287" in item_map or str(0x717287) in item_map


def test_site_files_present() -> None:
    for rel in ("site/index.html", "site/style.css", "site/app.js", "site/world_data.json"):
        assert (ROOT / rel).exists(), f"Missing {rel}"


def test_mod_cmake_drops_shared_memory() -> None:
    cmake = (ROOT / "mod" / "CMakeLists.txt").read_text(encoding="utf-8")
    assert "SharedMemory.cpp" not in cmake
    assert "ApClient.cpp" in cmake
    assert "Overlay.cpp" in cmake
    assert "SaveManager.cpp" in cmake
    assert "PatternScan.cpp" in cmake
    assert not (ROOT / "mod" / "SharedMemory.cpp").exists()
