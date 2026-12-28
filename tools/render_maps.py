"""Render the procedural Land's End room atlas from data/map_geometry.json.

Produces:
  - site/assets/maps/landsend.png     (high-res room-accurate gothic atlas)
  - site/assets/maps/maps_meta.json   (exact room, edge, & area pixel coordinates)

Both the Player Hub interactive SVG map and the IP-clean PopTracker pack share this exact
projection so room pins align with zero drift.

Usage:
    python tools/render_maps.py           # render map and metadata
    python tools/render_maps.py --check   # verify maps_meta.json is up to date
"""

from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
GEOMETRY_PATH = ROOT / "data" / "map_geometry.json"
DEFAULT_OUT_DIR = ROOT / "site" / "assets" / "maps"

CANVAS_W = 2200
CANVAS_H = 1320
PAD_X = 96
PAD_TOP = 92
PAD_BOTTOM = 76

# Muted Ender Lilies cathedral stone & moonlit biome accents:
# (room_fill, room_stroke, check_fill, label_rgb)
AREA_PALETTE: dict[str, tuple[tuple[int, int, int], tuple[int, int, int], tuple[int, int, int], tuple[int, int, int]]] = {
    "white_parish":     ((26, 32, 40),  (166, 178, 192), (38, 48, 60),  (220, 214, 200)),
    "cliffside_hamlet": ((24, 34, 40),  (132, 166, 178), (34, 50, 60),  (198, 210, 214)),
    "witchs_thicket":   ((22, 34, 32),  (124, 162, 146), (32, 52, 48),  (190, 210, 198)),
    "catacombs":        ((28, 27, 38),  (152, 146, 178), (42, 40, 58),  (204, 198, 218)),
    "ruined_castle":    ((38, 25, 29),  (178, 132, 138), (56, 36, 42),  (222, 194, 194)),
    "twin_spires":      ((24, 32, 44),  (138, 166, 194), (36, 48, 66),  (202, 212, 224)),
    "hinterlands":      ((38, 33, 24),  (188, 168, 126), (56, 48, 34),  (224, 208, 174)),
    "stockade":         ((34, 27, 32),  (168, 138, 152), (50, 40, 48),  (212, 194, 202)),
    "verboten_domain":  ((40, 22, 25),  (184, 108, 114), (60, 32, 36),  (224, 176, 178)),
    "the_abyss":        ((24, 22, 34),  (150, 132, 178), (38, 32, 54),  (204, 194, 220)),
}


def _load_font(size: int, bold: bool = False):
    from PIL import ImageFont

    candidates = (
        ("palab.ttf", "georgiab.ttf", "segoeuib.ttf", "DejaVuSerif-Bold.ttf")
        if bold
        else ("pala.ttf", "georgia.ttf", "segoeui.ttf", "DejaVuSerif.ttf")
    )
    for name in candidates:
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            continue
    return ImageFont.load_default()


def _draw_dashed_line(
    draw: Any,
    p0: tuple[float, float],
    p1: tuple[float, float],
    fill: tuple[int, int, int, int],
    width: int = 2,
    dash: float = 7.0,
    gap: float = 5.0,
) -> None:
    x0, y0 = p0
    x1, y1 = p1
    dist = math.hypot(x1 - x0, y1 - y0)
    if dist < 1.0:
        return
    dx = (x1 - x0) / dist
    dy = (y1 - y0) / dist
    pos = 0.0
    while pos < dist:
        end = min(dist, pos + dash)
        draw.line(
            ((x0 + dx * pos, y0 + dy * pos), (x0 + dx * end, y0 + dy * end)),
            fill=fill,
            width=width,
        )
        pos += dash + gap


def _draw_lily_diamond(draw: Any, cx: float, cy: float, r: float = 3.8) -> None:
    """Draw a tiny ivory-gold diamond for Respite rooms."""
    pts = [(cx, cy - r), (cx + r, cy), (cx, cy + r), (cx - r, cy)]
    draw.polygon(pts, fill=(235, 224, 200, 245))


def _rects_overlap(a: tuple[float, float, float, float], b: tuple[float, float, float, float], pad: float = 0.0) -> bool:
    return not (
        a[2] + pad <= b[0]
        or b[2] + pad <= a[0]
        or a[3] + pad <= b[1]
        or b[3] + pad <= a[1]
    )


def _place_area_labels(
    areas_meta: dict[str, Any],
    rooms_meta: dict[str, Any],
) -> None:
    """Place each biome label in guaranteed collision-free open space near its rooms."""
    room_rects = [
        (r["x"] - r["w"] * 0.5 - 6, r["y"] - r["h"] * 0.5 - 6, r["x"] + r["w"] * 0.5 + 6, r["y"] + r["h"] * 0.5 + 6)
        for r in rooms_meta.values()
    ]
    placed_rects: list[tuple[float, float, float, float]] = []

    # Preferred directional bias per biome so labels sit in natural open margins
    preferred: dict[str, tuple[float, float]] = {
        "white_parish": (0.0, -1.0),
        "cliffside_hamlet": (-0.6, -1.0),
        "witchs_thicket": (-0.6, 1.0),
        "catacombs": (0.0, 1.0),
        "ruined_castle": (-0.7, -1.0),
        "twin_spires": (0.7, -1.0),
        "hinterlands": (0.2, 1.0),
        "stockade": (0.7, 1.0),
        "verboten_domain": (-0.8, 0.2),
        "the_abyss": (-0.8, 0.2),
    }

    # Place smaller / more constrained interior biomes first
    order = [
        "catacombs",
        "cliffside_hamlet",
        "hinterlands",
        "ruined_castle",
        "twin_spires",
        "white_parish",
        "witchs_thicket",
        "stockade",
        "verboten_domain",
        "the_abyss",
    ]
    for area_id in [a for a in order if a in areas_meta] + [a for a in areas_meta if a not in order]:
        a = areas_meta[area_id]
        est_w = max(92.0, len(a["name"]) * 10.5 + 16.0)
        est_h = 24.0
        x0, y0, x1, y1 = a["x"], a["y"], a["x"] + a["w"], a["y"] + a["h"]
        cx, cy = a["cx"], a["cy"]
        pref_dx, pref_dy = preferred.get(area_id, (0.0, -1.0))

        # Generate a dense ring of candidate anchor centers around the biome box
        candidates: list[tuple[float, float]] = []
        for margin in (22.0, 38.0, 56.0, 76.0):
            for frac in (0.15, 0.35, 0.5, 0.65, 0.85):
                px = x0 + a["w"] * frac
                candidates.append((px, y0 - margin))
                candidates.append((px, y1 + margin))
            for frac in (0.2, 0.5, 0.8):
                py = y0 + a["h"] * frac
                candidates.append((x0 - est_w * 0.5 - margin * 0.6, py))
                candidates.append((x1 + est_w * 0.5 + margin * 0.6, py))

        best_pos = (cx, max(44.0, y0 - 26.0))
        best_score = float("inf")

        for cand_x, cand_y in candidates:
            # Keep comfortably inside canvas
            if cand_x - est_w * 0.5 < 24 or cand_x + est_w * 0.5 > CANVAS_W - 24:
                continue
            if cand_y - est_h * 0.5 < 24 or cand_y + est_h * 0.5 > CANVAS_H - 24:
                continue
            rect = (cand_x - est_w * 0.5, cand_y - est_h * 0.5, cand_x + est_w * 0.5, cand_y + est_h * 0.5)
            room_hits = sum(1 for rr in room_rects if _rects_overlap(rect, rr, pad=4.0))
            label_hits = sum(1 for lr in placed_rects if _rects_overlap(rect, lr, pad=10.0))
            dist = math.hypot(cand_x - cx, cand_y - cy)
            # Mild preference bonus for natural side of the biome
            nx = (cand_x - cx) / max(dist, 1.0)
            ny = (cand_y - cy) / max(dist, 1.0)
            dir_penalty = (1.0 - (nx * pref_dx + ny * pref_dy)) * 45.0
            score = room_hits * 100_000.0 + label_hits * 50_000.0 + dist + dir_penalty
            if score < best_score:
                best_score = score
                best_pos = (cand_x, cand_y)

        lx, ly = round(best_pos[0], 1), round(best_pos[1], 1)
        a["label_x"] = lx
        a["label_y"] = ly
        placed_rects.append((lx - est_w * 0.5, ly - est_h * 0.5, lx + est_w * 0.5, ly + est_h * 0.5))


def compute_projection(geom: dict[str, Any]) -> dict[str, Any]:
    bw = float(geom["bounds"]["width"])
    bh = float(geom["bounds"]["height"])
    avail_w = CANVAS_W - PAD_X * 2
    avail_h = CANVAS_H - PAD_TOP - PAD_BOTTOM
    scale = min(avail_w / max(bw, 1.0), avail_h / max(bh, 1.0))
    offset_x = (CANVAS_W - bw * scale) * 0.5
    offset_y = PAD_TOP + (avail_h - bh * scale) * 0.5

    def tx(wx: float) -> float:
        return round(offset_x + wx * scale, 1)

    def ty(wy: float) -> float:
        return round(offset_y + wy * scale, 1)

    areas_meta: dict[str, Any] = {}
    for area_id, a in geom["areas"].items():
        x0 = tx(a["x"])
        y0 = ty(a["y"])
        w = round(a["w"] * scale, 1)
        h = round(a["h"] * scale, 1)
        areas_meta[area_id] = {
            "id": area_id,
            "name": a["name"],
            "x": x0,
            "y": y0,
            "w": w,
            "h": h,
            "cx": round(x0 + w * 0.5, 1),
            "cy": round(y0 + h * 0.5, 1),
            "room_count": a["room_count"],
            "check_count": a["check_count"],
        }

    rooms_meta: dict[str, Any] = {}
    for room_id, r in geom["rooms"].items():
        cx = tx(r["x"])
        cy = ty(r["y"])
        rw = max(18.0, round(r["w"] * scale, 1))
        rh = max(13.0, round(r["h"] * scale, 1))
        rooms_meta[room_id] = {
            "id": room_id,
            "label": r["label"],
            "area": r["area"],
            "area_name": r["area_name"],
            "x": cx,
            "y": cy,
            "w": rw,
            "h": rh,
            "respite": r["respite"],
            "boss": r["boss"],
            "tablet": r["tablet"],
            "subspirit": r["subspirit"],
            "checks": r["checks"],
        }

    _place_area_labels(areas_meta, rooms_meta)

    edges_meta = [
        {"a": e["a"], "b": e["b"], "kind": e["kind"]}
        for e in geom["edges"]
        if e["a"] in rooms_meta and e["b"] in rooms_meta
    ]

    return {
        "game": geom["game"],
        "projection": {"width": CANVAS_W, "height": CANVAS_H, "scale": round(scale, 4)},
        "areas": areas_meta,
        "rooms": rooms_meta,
        "edges": edges_meta,
    }


def render_atlas(geom: dict[str, Any], meta: dict[str, Any]):
    from PIL import Image, ImageDraw

    base = Image.new("RGBA", (CANVAS_W, CANVAS_H), (10, 11, 14, 255))

    # Subtle architectural cathedral grid
    bg_layer = Image.new("RGBA", (CANVAS_W, CANVAS_H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(bg_layer)
    for x in range(64, CANVAS_W, 64):
        gd.line(((x, 16), (x, CANVAS_H - 16)), fill=(214, 206, 190, 9), width=1)
    for y in range(64, CANVAS_H, 64):
        gd.line(((16, y), (CANVAS_W - 16, y)), fill=(214, 206, 190, 9), width=1)
    base = Image.alpha_composite(base, bg_layer)

    # Room-to-room edges
    edge_layer = Image.new("RGBA", (CANVAS_W, CANVAS_H), (0, 0, 0, 0))
    ed = ImageDraw.Draw(edge_layer)
    rooms = meta["rooms"]
    for edge in meta["edges"]:
        ra, rb = rooms[edge["a"]], rooms[edge["b"]]
        p0 = (ra["x"], ra["y"])
        p1 = (rb["x"], rb["y"])
        if edge["kind"] == "area_transition":
            _draw_dashed_line(ed, p0, p1, fill=(214, 195, 150, 125), width=2, dash=7.0, gap=5.0)
        else:
            ed.line((p0, p1), fill=(196, 190, 178, 95), width=2)
    base = Image.alpha_composite(base, edge_layer)

    # Sharp architectural room boxes
    room_layer = Image.new("RGBA", (CANVAS_W, CANVAS_H), (0, 0, 0, 0))
    rd = ImageDraw.Draw(room_layer)
    for r in rooms.values():
        fill, stroke, check_fill, _ = AREA_PALETTE.get(r["area"], AREA_PALETTE["white_parish"])
        x0 = r["x"] - r["w"] * 0.5
        y0 = r["y"] - r["h"] * 0.5
        x1 = r["x"] + r["w"] * 0.5
        y1 = r["y"] + r["h"] * 0.5
        has_checks = len(r["checks"]) > 0
        if r["boss"]:
            body_fill = (54, 23, 26, 245)
            border = (196, 86, 90, 245)
            width = 2
        elif has_checks:
            body_fill = (*check_fill, 235)
            border = (*stroke, 225)
            width = 2
        else:
            body_fill = (*fill, 190)
            border = (*stroke, 115)
            width = 1
        rd.rectangle((x0, y0, x1, y1), fill=body_fill, outline=border, width=width)
        if r["respite"]:
            _draw_lily_diamond(rd, x0 + 5.5, y0 + 5.5, r=3.2)
    base = Image.alpha_composite(base, room_layer)

    # Clean serif biome labels in collision-free positions
    label_layer = Image.new("RGBA", (CANVAS_W, CANVAS_H), (0, 0, 0, 0))
    ld = ImageDraw.Draw(label_layer)
    font_zone = _load_font(16, bold=True)
    for area_id, a in meta["areas"].items():
        _, _, _, label_col = AREA_PALETTE.get(area_id, AREA_PALETTE["white_parish"])
        text = a["name"].upper()
        bbox = ld.textbbox((0, 0), text, font=font_zone)
        tw = bbox[2] - bbox[0]
        th = bbox[3] - bbox[1]
        lx = a["label_x"] - tw * 0.5
        ly = a["label_y"] - th * 0.5
        ld.text((lx, ly), text, fill=(*label_col, 235), font=font_zone)
        ld.line(((lx - 6, ly + th + 5), (lx + tw + 6, ly + th + 5)), fill=(214, 195, 150, 95), width=1)
    base = Image.alpha_composite(base, label_layer)

    return base


def main() -> int:
    parser = argparse.ArgumentParser(description="Render procedural Land's End map atlas.")
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT_DIR)
    parser.add_argument("--check", action="store_true", help="Verify maps_meta.json matches data/map_geometry.json")
    args = parser.parse_args()

    geom = json.loads(GEOMETRY_PATH.read_text(encoding="utf-8"))
    meta = compute_projection(geom)
    meta_path = args.out_dir / "maps_meta.json"
    rendered_meta = json.dumps(meta, indent=2) + "\n"

    if args.check:
        if not meta_path.is_file() or meta_path.read_text(encoding="utf-8") != rendered_meta:
            print(f"ERROR: {meta_path} is out of date. Run: python tools/render_maps.py")
            return 1
        print(f"OK: {meta_path} is up to date.")
        return 0

    args.out_dir.mkdir(parents=True, exist_ok=True)
    img = render_atlas(geom, meta)
    png_path = args.out_dir / "landsend.png"
    img.save(png_path, format="PNG", optimize=True)
    meta_path.write_text(rendered_meta, encoding="utf-8")
    print(f"Wrote {png_path} ({img.width}x{img.height}) and {meta_path} ({len(meta['rooms'])} rooms)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
