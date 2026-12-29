"""Integration checks for data/, tracker/, site/, and mod/ build configuration."""

from __future__ import annotations

import json
import subprocess
import sys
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
    assert len(payload["locations"]) == 334
    assert any(loc["name"] == "Starting Spirit" for loc in payload["locations"])
    assert len(payload["options"]) >= 20


def test_procedural_map_geometry_and_atlas() -> None:
    geom_path = ROOT / "data" / "map_geometry.json"
    meta_path = ROOT / "site" / "assets" / "maps" / "maps_meta.json"
    png_path = ROOT / "site" / "assets" / "maps" / "landsend.png"
    assert geom_path.exists()
    assert meta_path.exists()
    assert png_path.exists() and png_path.stat().st_size > 10_000

    geom = json.loads(geom_path.read_text(encoding="utf-8"))
    assert geom["summary"]["rooms"] == 168
    assert geom["summary"]["mapped_checks"] >= 333
    assert geom["summary"]["edges"] >= 190

    res = subprocess.run(
        [sys.executable, str(ROOT / "tools" / "render_maps.py"), "--check"],
        capture_output=True,
        text=True,
        check=False,
    )
    assert res.returncode == 0, res.stdout + res.stderr


def test_poptracker_pack_integrity() -> None:
    tracker = ROOT / "tracker"
    manifest = json.loads((tracker / "manifest.json").read_text(encoding="utf-8"))
    assert manifest["game_name"] == "Ender Lilies"
    assert (tracker / "scripts" / "init.lua").exists()
    assert (tracker / "scripts" / "autotracking" / "archipelago.lua").exists()
    assert (tracker / "maps" / "maps.json").exists()
    assert (tracker / "images" / "maps" / "landsend.png").exists()
    item_map = (tracker / "scripts" / "autotracking" / "item_mapping.lua").read_text(encoding="utf-8")
    assert "progressive_dash" in item_map
    assert "0x717287" in item_map or str(0x717287) in item_map
    ap_lua = (tracker / "scripts" / "autotracking" / "archipelago.lua").read_text(encoding="utf-8")
    assert "CHECKED_LOCATIONS" in ap_lua


def test_site_files_present() -> None:
    for rel in (
        "site/index.html",
        "site/style.css",
        "site/app.js",
        "site/tracker.js",
        "site/world_data.json",
        "site/assets/maps/landsend.png",
        "site/assets/maps/maps_meta.json",
    ):
        assert (ROOT / rel).exists(), f"Missing {rel}"
    tracker_js = (ROOT / "site" / "tracker.js").read_text(encoding="utf-8")
    assert "export class RoomTracker" in tracker_js
    assert "export function parseSpoiler" in tracker_js


def test_mod_features_and_cmake() -> None:
    cmake = (ROOT / "mod" / "CMakeLists.txt").read_text(encoding="utf-8")
    assert "SharedMemory.cpp" not in cmake
    assert "ApClient.cpp" in cmake
    assert "Overlay.cpp" in cmake
    assert "SaveManager.cpp" in cmake
    assert "PatternScan.cpp" in cmake
    assert not (ROOT / "mod" / "SharedMemory.cpp").exists()

    ap_cpp = (ROOT / "mod" / "ApClient.cpp").read_text(encoding="utf-8")
    assert "GetDataPackage" in ap_cpp
    assert "DataPackage" in ap_cpp
    assert "RoomUpdate" in ap_cpp
    assert "PushToast" in ap_cpp
    assert "GenerateUuid" in ap_cpp
    assert "completedLocationKeys_" in ap_cpp
    assert "autoConnectEnabled" in ap_cpp
    assert "enableYamlDeathLink" in ap_cpp

    ov_cpp = (ROOT / "mod" / "Overlay.cpp").read_text(encoding="utf-8")
    assert "RenderToastsToDib" in ov_cpp
    assert "RenderMiniHudToDib" in ov_cpp
    assert "ReadClipboardAscii" in ov_cpp
    assert "WriteClipboardAscii" in ov_cpp
    assert "VK_F2" in ov_cpp

    sm_cpp = (ROOT / "mod" / "SaveManager.cpp").read_text(encoding="utf-8")
    assert "RecoverInterruptedProfile" in sm_cpp
    assert "_active_profile.txt" in sm_cpp
    assert "_vanilla_initial" in sm_cpp

    rnd_cpp = (ROOT / "mod" / "Randomizer.cpp").read_text(encoding="utf-8")
    assert "HotReloadSlotData" in rnd_cpp
    assert "Utf8ToWide" in rnd_cpp
    assert "_apItemRowCache" in rnd_cpp

    er_py = (ROOT / "apworld" / "enderlilies" / "EntranceRandomizer.py").read_text(encoding="utf-8")
    assert "def timing(" not in er_py
    assert "self.visiting" in er_py
