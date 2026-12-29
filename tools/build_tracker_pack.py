"""Generate and package the IP-clean PopTracker auto-tracking pack from data/world_data.json."""

from __future__ import annotations

import argparse
import json
import shutil
import struct
import zlib
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
DATA_PATH = ROOT / "data" / "world_data.json"
MAPS_DIR = ROOT / "site" / "assets" / "maps"
TRACKER_DIR = ROOT / "tracker"
DEFAULT_OUTPUT = ROOT / "dist" / "enderlilies-poptracker.zip"


def write_badge_png(path: Path, rgb: tuple[int, int, int], accent: tuple[int, int, int]) -> None:
    """Write a minimal crisp 32x32 procedural PNG badge (no game assets)."""
    w, h = 32, 32
    rows = []
    for y in range(h):
        row = bytearray([0])
        for x in range(w):
            dx = abs(x - 15.5)
            dy = abs(y - 15.5)
            dist = (dx * dx + dy * dy) ** 0.5
            if dist > 14.5:
                row.extend((0, 0, 0, 0))
            elif dist > 12.0:
                row.extend((*accent, 255))
            elif (abs(x - y) <= 1 or abs((w - 1 - x) - y) <= 1) and dist < 7.0:
                row.extend((245, 248, 255, 255))
            else:
                row.extend((*rgb, 255))
        rows.append(bytes(row))
    raw = b"".join(rows)

    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)


TRACKED_ITEMS = [
    ("dodge", "Guardian's Wings", "toggle", (88, 130, 198), (170, 206, 255)),
    ("djump", "Guardian's Leap", "toggle", (92, 152, 210), (186, 224, 255)),
    ("dash", "Dash", "toggle", (112, 118, 212), (195, 200, 255)),
    ("pierce", "Piercing Spectral Lance", "toggle", (142, 102, 208), (218, 190, 255)),
    ("slam", "Giant's Hammer", "toggle", (176, 110, 90), (242, 186, 160)),
    ("swim", "Witch's Bubble", "toggle", (66, 156, 178), (168, 232, 245)),
    ("claw", "Bloody Knight's Claws", "toggle", (178, 68, 86), (245, 166, 178)),
    ("hook", "Executioner's Hook", "toggle", (128, 136, 154), (210, 218, 232)),
    ("unlock", "Unlock", "toggle", (196, 162, 78), (250, 230, 160)),
    ("ults", "Last Rites", "toggle", (156, 82, 168), (235, 180, 245)),
    ("silva", "Guardian Silva", "toggle", (196, 178, 118), (248, 236, 194)),
    ("champion", "Verboten Champion", "toggle", (116, 156, 110), (198, 235, 192)),
    ("sinner", "Incompetent Sinner", "toggle", (148, 116, 146), (225, 198, 224)),
    ("mask", "Heretic's Mask", "toggle", (96, 144, 124), (176, 224, 204)),
    ("heal1", "White Priestess Statue", "toggle", (200, 208, 224), (245, 248, 255)),
    ("heal2", "White Priestess' Earrings", "toggle", (200, 208, 224), (245, 248, 255)),
    ("heal3", "Priestess' Doll", "toggle", (200, 208, 224), (245, 248, 255)),
    ("tablet", "Stone Tablet Fragment", "consumable", (124, 154, 190), (206, 226, 250)),
]

ITEM_NAME_TO_CODE = {name: code for code, name, *_ in TRACKED_ITEMS}


def generate_tracker_sources(world_data: dict) -> None:
    TRACKER_DIR.mkdir(parents=True, exist_ok=True)
    for sub in ("images/items", "images/maps", "items", "layouts", "locations", "maps", "scripts/autotracking"):
        (TRACKER_DIR / sub).mkdir(parents=True, exist_ok=True)

    # Copy procedural atlas if generated
    map_png = MAPS_DIR / "landsend.png"
    map_meta_path = MAPS_DIR / "maps_meta.json"
    has_map = map_png.is_file() and map_meta_path.is_file()
    map_meta = json.loads(map_meta_path.read_text(encoding="utf-8")) if has_map else None
    if has_map:
        shutil.copy2(map_png, TRACKER_DIR / "images" / "maps" / "landsend.png")
        maps_json = [
            {
                "name": "landsend",
                "location_size": 16,
                "location_border_thickness": 2,
                "img": "images/maps/landsend.png",
            }
        ]
        (TRACKER_DIR / "maps" / "maps.json").write_text(json.dumps(maps_json, indent=2) + "\n", encoding="utf-8")

    # 1. Manifest
    manifest = {
        "name": "Ender Lilies Decrypted Tracker",
        "game_name": "Ender Lilies",
        "package_version": world_data["world_version"],
        "package_uid": "enderlilies_decrypted_tracker",
        "author": "Ender Lilies Decrypted contributors (informed by Lurch9229)",
        "platform": "PC",
        "variants": {
            "standard": {
                "display_name": "Archipelago Tracker",
                "flags": ["ap"],
            }
        },
    }
    (TRACKER_DIR / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")

    # 2. Procedural badges + items.json
    items_json = []
    for code, name, itype, rgb, accent in TRACKED_ITEMS:
        img_rel = f"images/items/{code}.png"
        write_badge_png(TRACKER_DIR / img_rel, rgb, accent)
        entry: dict = {
            "name": name,
            "type": itype,
            "img": img_rel,
            "codes": code,
        }
        if itype == "consumable":
            entry["max_quantity"] = 7
            entry["increment"] = 1
            entry["decrement"] = 1
        items_json.append(entry)
    (TRACKER_DIR / "items" / "items.json").write_text(json.dumps(items_json, indent=2) + "\n", encoding="utf-8")

    # 3. Layouts
    layouts = {
        "item_grid": {
            "type": "array",
            "orientation": "vertical",
            "margin": "4,4",
            "content": [
                {
                    "type": "itemgrid",
                    "h_alignment": "center",
                    "item_margin": "4,4",
                    "rows": [
                        ["dodge", "djump", "dash", "pierce", "slam", "swim"],
                        ["claw", "hook", "unlock", "ults", "silva", "champion"],
                        ["sinner", "mask", "heal1", "heal2", "heal3", "tablet"],
                    ],
                }
            ],
        },
        "tracker_default": {
            "type": "container",
            "background": "#10141E",
            "content": {
                "type": "dock",
                "dropshadow": True,
                "content": (
                    [
                        {"type": "layout", "dock": "left", "key": "item_grid"},
                        {"type": "map", "maps": ["landsend"]},
                    ]
                    if has_map
                    else [{"type": "layout", "key": "item_grid"}]
                ),
            },
        },
    }
    (TRACKER_DIR / "layouts" / "tracker.json").write_text(json.dumps(layouts, indent=2) + "\n", encoding="utf-8")

    # 4. Locations grouped by room (with exact atlas coordinates when available) or area
    loc_by_addr = {loc["address"]: loc for loc in world_data["locations"]}
    if has_map and map_meta:
        room_nodes = []
        loc_lines = ["LOCATION_MAPPING = {"]
        for room_id, room in sorted(map_meta["rooms"].items()):
            addrs = [a for a in room.get("checks", []) if a in loc_by_addr]
            if not addrs:
                continue
            label = room["label"]
            room_nodes.append(
                {
                    "name": label,
                    "map_locations": [{"map": "landsend", "x": round(room["x"]), "y": round(room["y"])}],
                    "sections": [{"name": loc_by_addr[a]["name"], "item_count": 1} for a in addrs],
                }
            )
            esc_room = label.replace('"', '\\"')
            for a in addrs:
                esc_name = loc_by_addr[a]["name"].replace('"', '\\"')
                loc_lines.append(f'    [{a}] = "@{esc_room}/{esc_name}",')
        loc_lines.append("}\n")
        (TRACKER_DIR / "locations" / "areas.json").write_text(json.dumps(room_nodes, indent=2) + "\n", encoding="utf-8")
        (TRACKER_DIR / "scripts" / "autotracking" / "location_mapping.lua").write_text("\n".join(loc_lines), encoding="utf-8")
    else:
        by_area: dict[str, list[dict]] = {}
        for loc in world_data["locations"]:
            by_area.setdefault(loc["area"], []).append(loc)

        area_nodes = []
        for area, locs in sorted(by_area.items()):
            area_nodes.append(
                {
                    "name": area,
                    "sections": [{"name": loc["name"], "item_count": 1} for loc in locs],
                }
            )
        (TRACKER_DIR / "locations" / "areas.json").write_text(json.dumps(area_nodes, indent=2) + "\n", encoding="utf-8")

        loc_lines = ["LOCATION_MAPPING = {"]
        for loc in world_data["locations"]:
            escaped_area = loc["area"].replace('"', '\\"')
            escaped_name = loc["name"].replace('"', '\\"')
            loc_lines.append(f'    [{loc["address"]}] = "@{escaped_area}/{escaped_name}",')
        loc_lines.append("}\n")
        (TRACKER_DIR / "scripts" / "autotracking" / "location_mapping.lua").write_text("\n".join(loc_lines), encoding="utf-8")

    # 5. Lua item mappings & AP autotracker
    item_lines = ["ITEM_MAPPING = {"]
    for item in world_data["items"]:
        code_name = ITEM_NAME_TO_CODE.get(item["name"])
        if item["name"] == "Progressive Dash":
            item_lines.append(f'    [{item["code"]}] = {{ "progressive_dash", "progressive" }}, -- Progressive Dash')
        elif code_name:
            itype = "consumable" if code_name == "tablet" else "toggle"
            item_lines.append(f'    [{item["code"]}] = {{ "{code_name}", "{itype}" }}, -- {item["name"]}')
    item_lines.append("}\n")
    (TRACKER_DIR / "scripts" / "autotracking" / "item_mapping.lua").write_text("\n".join(item_lines), encoding="utf-8")

    ap_lua = """ScriptHost:LoadScript("scripts/autotracking/item_mapping.lua")
ScriptHost:LoadScript("scripts/autotracking/location_mapping.lua")

CUR_INDEX = -1
PROGRESSIVE_DASH_COUNT = 0
CHECKED_LOCATIONS = {}

function onClear(slot_data)
    CUR_INDEX = -1
    PROGRESSIVE_DASH_COUNT = 0
    CHECKED_LOCATIONS = {}
    for _, v in pairs(ITEM_MAPPING) do
        if v[1] ~= "progressive_dash" then
            local obj = Tracker:FindObjectForCode(v[1])
            if obj then
                if v[2] == "toggle" then
                    obj.Active = false
                elseif v[2] == "consumable" then
                    obj.AcquiredCount = 0
                end
            end
        end
    end
    for _, loc_path in pairs(LOCATION_MAPPING) do
        local obj = Tracker:FindObjectForCode(loc_path)
        if obj then
            obj.AvailableChestCount = obj.ChestCount
        end
    end
end

function onItem(index, item_id, item_name, player_number)
    if index <= CUR_INDEX then
        return
    end
    CUR_INDEX = index
    local v = ITEM_MAPPING[item_id]
    if not v then
        return
    end
    if v[1] == "progressive_dash" then
        PROGRESSIVE_DASH_COUNT = PROGRESSIVE_DASH_COUNT + 1
        if PROGRESSIVE_DASH_COUNT == 1 then
            local d = Tracker:FindObjectForCode("dash")
            if d then d.Active = true end
        elseif PROGRESSIVE_DASH_COUNT >= 2 then
            local d = Tracker:FindObjectForCode("dash")
            local p = Tracker:FindObjectForCode("pierce")
            if d then d.Active = true end
            if p then p.Active = true end
        end
        return
    end
    local obj = Tracker:FindObjectForCode(v[1])
    if obj then
        if v[2] == "toggle" then
            obj.Active = true
        elseif v[2] == "consumable" then
            obj.AcquiredCount = obj.AcquiredCount + 1
        end
    end
end

function onLocation(location_id, location_name)
    if CHECKED_LOCATIONS[location_id] then
        return
    end
    CHECKED_LOCATIONS[location_id] = true
    local loc_path = LOCATION_MAPPING[location_id]
    if not loc_path then
        return
    end
    local obj = Tracker:FindObjectForCode(loc_path)
    if obj then
        obj.AvailableChestCount = math.max(0, obj.AvailableChestCount - 1)
    end
end

Archipelago:AddClearHandler("clear handler", onClear)
Archipelago:AddItemHandler("item handler", onItem)
Archipelago:AddLocationHandler("location handler", onLocation)
"""
    (TRACKER_DIR / "scripts" / "autotracking" / "archipelago.lua").write_text(ap_lua, encoding="utf-8")

    init_lua = (
        'Tracker:AddItems("items/items.json")\n'
        + ('Tracker:AddMaps("maps/maps.json")\n' if has_map else "")
        + 'Tracker:AddLayouts("layouts/tracker.json")\n'
        + 'Tracker:AddLocations("locations/areas.json")\n\n'
        + 'if PopVersion and PopVersion >= "0.18.0" then\n'
        + '    ScriptHost:LoadScript("scripts/autotracking/archipelago.lua")\n'
        + 'end\n'
    )
    (TRACKER_DIR / "scripts" / "init.lua").write_text(init_lua, encoding="utf-8")


def package_tracker(output: Path = DEFAULT_OUTPUT) -> Path:
    output.parent.mkdir(parents=True, exist_ok=True)
    count = 0
    with ZipFile(output, "w", ZIP_DEFLATED) as zf:
        for path in sorted(TRACKER_DIR.rglob("*")):
            if path.is_file() and path.name != ".gitkeep":
                zf.write(path, path.relative_to(TRACKER_DIR).as_posix())
                count += 1
    print(f"Built {output} ({count} files)")
    return output


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args()

    world_data = json.loads(DATA_PATH.read_text(encoding="utf-8"))
    generate_tracker_sources(world_data)
    package_tracker(args.output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
