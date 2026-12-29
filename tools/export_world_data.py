"""Export structured metadata (items, locations, regions, starting locations, options) from apworld/enderlilies/ into data/world_data.json."""

from __future__ import annotations

import ast
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APWORLD = ROOT / "apworld" / "enderlilies"
OUT_PATH = ROOT / "data" / "world_data.json"


def parse_items() -> list[dict]:
    src = (APWORLD / "Items.py").read_text(encoding="utf-8")
    pattern = re.compile(
        r'"([^"]+)"\s*:\s*ItemData\(\'([^\']+)\',\s*code=(0x[0-9a-fA-F]+),\s*count=(\d+)\s*,\s*group=ItemGroup\.(\w+)\s*,\s*classification=IC\.(\w+)(?:,\s*unused=(True|False))?\)'
    )
    items = []
    for m in pattern.finditer(src):
        items.append(
            {
                "name": m.group(1),
                "key": m.group(2),
                "code": int(m.group(3), 16),
                "count": int(m.group(4)),
                "group": m.group(5),
                "classification": m.group(6),
                "unused": m.group(7) == "True",
            }
        )
    return items


def parse_locations() -> list[dict]:
    src = (APWORLD / "Locations.py").read_text(encoding="utf-8")
    pattern = re.compile(
        r'["\']([^"\']+)["\']\s*:\s*LocationData\(address=(0x[0-9a-fA-F]+),\s*key=\'([^\']+)\',\s*group=([^,]+),\s*content=(?:\'([^\']*)\'|None)\)'
    )
    locs = []
    for m in pattern.finditer(src):
        name = m.group(1)
        group_raw = m.group(4).strip()
        group = group_raw.replace("LocationGroup.", "") if "LocationGroup." in group_raw else "Standard"
        region = name.split(" - ")[0] if " - " in name else "Menu"
        area = re.sub(r"\s+\d+(?:_\d+)?$", "", region)
        locs.append(
            {
                "name": name,
                "address": int(m.group(2), 16),
                "key": m.group(3),
                "group": group,
                "vanilla_content": m.group(5) or "",
                "room": region,
                "area": area,
            }
        )
    return locs


def parse_options() -> list[dict]:
    src = (APWORLD / "Options.py").read_text(encoding="utf-8")
    tree = ast.parse(src)
    options = []
    for node in tree.body:
        if not isinstance(node, ast.ClassDef):
            continue
        opt_name = None
        for dec in node.decorator_list:
            if isinstance(dec, ast.Call) and getattr(dec.func, "id", None) == "option":
                if dec.args and isinstance(dec.args[0], ast.Constant):
                    opt_name = dec.args[0].value
        if not opt_name:
            continue
        base_name = node.bases[0].id if node.bases and isinstance(node.bases[0], ast.Name) else "Option"
        doc = ast.get_docstring(node) or ""
        display_name = opt_name.replace("_", " ").title()
        default_val = None
        choices: list[str] = []
        range_start = None
        range_end = None
        for stmt in node.body:
            if isinstance(stmt, ast.Assign) and len(stmt.targets) == 1 and isinstance(stmt.targets[0], ast.Name):
                t = stmt.targets[0].id
                if t == "display_name" and isinstance(stmt.value, ast.Constant):
                    display_name = stmt.value.value
                elif t.startswith("option_"):
                    choices.append(t[len("option_"):])
                elif t == "default":
                    if isinstance(stmt.value, ast.Constant):
                        default_val = stmt.value.value
                    elif isinstance(stmt.value, ast.Name) and stmt.value.id.startswith("option_"):
                        default_val = stmt.value.id[len("option_"):]
                elif t == "range_start" and isinstance(stmt.value, ast.Constant):
                    range_start = stmt.value.value
                elif t == "range_end" and isinstance(stmt.value, ast.Constant):
                    range_end = stmt.value.value
        if base_name == "Toggle":
            default_val = False
        elif base_name == "DefaultOnToggle":
            default_val = True
        options.append(
            {
                "name": opt_name,
                "display_name": display_name,
                "type": base_name,
                "default": default_val,
                "choices": choices,
                "range_start": range_start,
                "range_end": range_end,
                "description": " ".join(line.strip() for line in doc.splitlines() if line.strip()),
            }
        )
    options.append(
        {
            "name": "death_link",
            "display_name": "Death Link",
            "type": "Toggle",
            "default": False,
            "choices": [],
            "range_start": None,
            "range_end": None,
            "description": "When you die, everyone who enabled death link dies. Of course, the reverse is true too.",
        }
    )
    return options


def main() -> int:
    manifest = json.loads((APWORLD / "archipelago.json").read_text(encoding="utf-8"))
    items = parse_items()
    locations = parse_locations()
    options = parse_options()

    areas: dict[str, int] = {}
    for loc in locations:
        areas[loc["area"]] = areas.get(loc["area"], 0) + 1

    payload = {
        "game": manifest["game"],
        "world_version": manifest["world_version"],
        "minimum_ap_version": manifest["minimum_ap_version"],
        "summary": {
            "unique_items": len(items),
            "addressable_locations": len(locations),
            "areas": areas,
        },
        "options": options,
        "items": items,
        "locations": locations,
    }
    OUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    rendered = json.dumps(payload, indent=2) + "\n"
    OUT_PATH.write_text(rendered, encoding="utf-8")
    site_data = ROOT / "site" / "world_data.json"
    site_data.parent.mkdir(parents=True, exist_ok=True)
    site_data.write_text(rendered, encoding="utf-8")
    print(f"Wrote {OUT_PATH} and {site_data} ({len(items)} items, {len(locations)} locations, {len(options)} options)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
