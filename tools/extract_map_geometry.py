"""Extract Land's End room graph, room coordinates, and check-to-room mappings into data/map_geometry.json.

Combines:
  - Room list, room-to-room transitions, and check-to-room ownership from apworld/enderlilies/
  - Addressable location metadata from data/world_data.json
  - Room world-map layout coordinates from local/reference/ender-lilies-poptracker/locations/world_map.json
    (falling back to existing data/map_geometry.json coordinates when local/ is absent)

No retail game textures, meshes, or prose are copied — only numeric room coordinates,
graph edges, and Archipelago location IDs.

Usage:
    python tools/extract_map_geometry.py
"""

from __future__ import annotations

import importlib.util
import json
import math
import re
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
APWORLD = ROOT / "apworld" / "enderlilies"
WORLD_DATA_PATH = ROOT / "data" / "world_data.json"
POPTRACKER_MAP_PATH = ROOT / "local" / "reference" / "ender-lilies-poptracker" / "locations" / "world_map.json"
OUT_PATH = ROOT / "data" / "map_geometry.json"

PREFIX_TO_AREA: dict[str, tuple[str, str]] = {
    "Church":    ("white_parish",     "White Parish"),
    "Village":   ("cliffside_hamlet", "Cliffside Hamlet"),
    "Forest":    ("witchs_thicket",   "Witch's Thicket"),
    "Cave":      ("catacombs",        "Catacombs"),
    "Castle":    ("ruined_castle",    "Ruined Castle"),
    "Fort":      ("twin_spires",      "Twin Spires"),
    "Outside":   ("hinterlands",      "Hinterlands"),
    "Oubliette": ("stockade",         "Stockade"),
    "Swamp":     ("verboten_domain",  "Verboten Domain"),
    "Abyss":     ("the_abyss",        "The Abyss"),
}

# Known respite (rest point) rooms across Land's End
RESPITE_ROOMS: set[str] = {
    "Church_01", "Church_03", "Church_06", "Church_08", "Church_10",
    "Village_01", "Village_04", "Village_07", "Village_11", "Village_13",
    "Forest_02", "Forest_07", "Forest_10", "Forest_14",
    "Cave_02", "Cave_06", "Cave_13", "Cave_16", "Cave_20",
    "Castle_02", "Castle_06", "Castle_11", "Castle_15", "Castle_19",
    "Fort_01", "Fort_05", "Fort_10", "Fort_14", "Fort_17", "Fort_19",
    "Outside_01",
    "Oubliette_01", "Oubliette_06", "Oubliette_11", "Oubliette_15",
    "Swamp_02", "Swamp_06", "Swamp_11", "Swamp_15",
    "Abyss_01",
}

# Directional offsets (in raw world_map units) for 1-neighbor rooms missing from PopTracker coordinates
SINGLE_NEIGHBOR_OFFSETS: dict[str, tuple[float, float]] = {
    "Church_01":  (-420.0, 0.0),
    "Abyss_03":   (0.0, 420.0),
    "Outside_01": (420.0, -180.0),
    "Outside_02": (420.0, 0.0),
}


def _load_py_module(name: str, path: Path) -> Any:
    spec = importlib.util.spec_from_file_location(name, path)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _parse_location_contents() -> dict[str, str]:
    """Parse location name -> vanilla content (used to identify portal transitions)."""
    src = (APWORLD / "Locations.py").read_text(encoding="utf-8")
    pattern = re.compile(
        r'"([^"]+)"\s*:\s*LocationData\([^\n]*?content=\'([^\']+)\''
    )
    out: dict[str, str] = {}
    for m in pattern.finditer(src):
        out[m.group(1)] = m.group(2)
    return out


def _area_for_room(room_id: str) -> tuple[str, str]:
    prefix = room_id.split("_", 1)[0]
    return PREFIX_TO_AREA.get(prefix, ("other", prefix))


def _friendly_room_label(room_id: str) -> str:
    _, area_name = _area_for_room(room_id)
    parts = room_id.split("_", 1)
    num = parts[1] if len(parts) > 1 else ""
    return f"{area_name} {num}".strip()


def _load_raw_coords() -> dict[str, tuple[float, float]]:
    coords: dict[str, tuple[float, float]] = {}
    if POPTRACKER_MAP_PATH.is_file():
        pop = json.loads(POPTRACKER_MAP_PATH.read_text(encoding="utf-8"))
        for child in pop[0].get("children", []):
            ml = child.get("map_locations") or []
            if ml and "x" in ml[0] and "y" in ml[0]:
                coords[child["name"]] = (float(ml[0]["x"]), float(ml[0]["y"]))
        return coords

    if OUT_PATH.is_file():
        existing = json.loads(OUT_PATH.read_text(encoding="utf-8"))
        for room_id, r in existing.get("rooms", {}).items():
            if "raw_x" in r and "raw_y" in r:
                coords[room_id] = (float(r["raw_x"]), float(r["raw_y"]))
    return coords


def build_geometry() -> dict[str, Any]:
    reg_mod = _load_py_module("_el_regions", APWORLD / "Regions.py")
    regions: dict[str, list[str]] = reg_mod.regions
    entrances: dict[str, str] = reg_mod.entrances
    loc_contents = _parse_location_contents()
    world_data = json.loads(WORLD_DATA_PATH.read_text(encoding="utf-8"))

    # Map location name -> world_data entry
    loc_by_name: dict[str, dict[str, Any]] = {loc["name"]: loc for loc in world_data["locations"]}

    # Build room-to-room edges and room-to-checks mapping
    edge_set: set[tuple[str, str]] = set()
    neighbors: dict[str, set[str]] = {r: set() for r in regions}
    room_checks: dict[str, list[dict[str, Any]]] = {r: [] for r in regions}

    for room_id, entries in regions.items():
        for entry in entries:
            if entry in loc_by_name:
                room_checks[room_id].append(loc_by_name[entry])
            content = loc_contents.get(entry)
            if content and content in entrances:
                target = entrances[content]
                if target in regions and target != room_id:
                    a, b = (room_id, target) if room_id < target else (target, room_id)
                    edge_set.add((a, b))
                    neighbors[room_id].add(target)
                    neighbors[target].add(room_id)

    raw_coords = _load_raw_coords()

    # Fill missing room coordinates iteratively from graph neighbors
    for _ in range(6):
        unresolved = [r for r in regions if r not in raw_coords]
        if not unresolved:
            break
        for room_id in unresolved:
            known_nb = [raw_coords[nb] for nb in sorted(neighbors[room_id]) if nb in raw_coords]
            if not known_nb:
                continue
            cx = sum(p[0] for p in known_nb) / len(known_nb)
            cy = sum(p[1] for p in known_nb) / len(known_nb)
            if len(known_nb) == 1:
                dx, dy = SINGLE_NEIGHBOR_OFFSETS.get(room_id, (320.0, 0.0))
                cx += dx
                cy += dy
            raw_coords[room_id] = (cx, cy)

    # Normalize into clean logical coordinates (width=1200, aspect-preserving)
    xs = [p[0] for p in raw_coords.values()]
    ys = [p[1] for p in raw_coords.values()]
    min_x, max_x = min(xs), max(xs)
    min_y, max_y = min(ys), max(ys)
    span_x = max(max_x - min_x, 1.0)
    span_y = max(max_y - min_y, 1.0)

    logical_w = 1200.0
    scale = logical_w / span_x
    logical_h = round(span_y * scale, 1)

    rooms_out: dict[str, dict[str, Any]] = {}
    area_rooms: dict[str, list[dict[str, Any]]] = {}

    for room_id in sorted(regions.keys()):
        area_id, area_name = _area_for_room(room_id)
        rx, ry = raw_coords[room_id]
        lx = round((rx - min_x) * scale, 1)
        ly = round((ry - min_y) * scale, 1)
        checks = room_checks[room_id]
        has_boss = any(c["group"] == "Boss" for c in checks)
        has_tablet = any(c["group"] == "Tablet" for c in checks)
        has_subspirit = any(c["group"] == "SubSpirit" for c in checks)

        # Size room rectangle based on check count & role
        rw = 22.0 if len(checks) >= 4 else (18.0 if len(checks) >= 1 else 13.0)
        rh = 15.0 if len(checks) >= 4 else (13.0 if len(checks) >= 1 else 10.0)
        if has_boss:
            rw = max(rw, 22.0)
            rh = max(rh, 16.0)

        room_obj = {
            "id": room_id,
            "label": _friendly_room_label(room_id),
            "area": area_id,
            "area_name": area_name,
            "x": lx,
            "y": ly,
            "w": rw,
            "h": rh,
            "raw_x": round(rx, 1),
            "raw_y": round(ry, 1),
            "respite": room_id in RESPITE_ROOMS,
            "boss": has_boss,
            "tablet": has_tablet,
            "subspirit": has_subspirit,
            "checks": [c["address"] for c in checks],
            "check_names": [c["name"] for c in checks],
        }
        rooms_out[room_id] = room_obj
        area_rooms.setdefault(area_id, []).append(room_obj)

    areas_out: dict[str, dict[str, Any]] = {}
    for area_id, rlist in sorted(area_rooms.items()):
        ax0 = min(r["x"] - r["w"] * 0.5 for r in rlist)
        ay0 = min(r["y"] - r["h"] * 0.5 for r in rlist)
        ax1 = max(r["x"] + r["w"] * 0.5 for r in rlist)
        ay1 = max(r["y"] + r["h"] * 0.5 for r in rlist)
        areas_out[area_id] = {
            "id": area_id,
            "name": rlist[0]["area_name"],
            "x": round(ax0, 1),
            "y": round(ay0, 1),
            "w": round(ax1 - ax0, 1),
            "h": round(ay1 - ay0, 1),
            "room_count": len(rlist),
            "check_count": sum(len(r["checks"]) for r in rlist),
        }

    edges_out = []
    for a, b in sorted(edge_set):
        cross = rooms_out[a]["area"] != rooms_out[b]["area"]
        edges_out.append({
            "a": a,
            "b": b,
            "kind": "area_transition" if cross else "corridor",
        })

    # Verify check-to-room coverage (note: Starting Spirit lives in Menu, not a physical room)
    mapped_addrs = {addr for r in rooms_out.values() for addr in r["checks"]}
    unmapped = [loc["name"] for loc in world_data["locations"] if loc["address"] not in mapped_addrs]

    return {
        "game": world_data["game"],
        "bounds": {"width": logical_w, "height": logical_h},
        "summary": {
            "rooms": len(rooms_out),
            "edges": len(edges_out),
            "mapped_checks": len(mapped_addrs),
            "unmapped_checks": unmapped,
        },
        "areas": areas_out,
        "rooms": rooms_out,
        "edges": edges_out,
    }


def main() -> int:
    geom = build_geometry()
    OUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    OUT_PATH.write_text(json.dumps(geom, indent=2) + "\n", encoding="utf-8")
    s = geom["summary"]
    print(
        f"Wrote {OUT_PATH} ({s['rooms']} rooms, {s['edges']} edges, "
        f"{s['mapped_checks']} mapped checks, {len(s['unmapped_checks'])} menu/global checks)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
