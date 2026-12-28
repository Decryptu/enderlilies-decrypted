"""Render the procedural Land's End room atlas from data/map_geometry.json.

Produces:
  - site/assets/maps/landsend.png     (high-res room-accurate gothic atlas)
  - site/assets/maps/maps_meta.json   (exact room & area pixel coordinates)

Both the Player Hub interactive map and the IP-clean PopTracker pack share this exact
projection so room pins align with zero drift.

Usage:
    python tools/render_maps.py           # render map and metadata
    python tools/render_maps.py --check   # verify maps_meta.json is up to date
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import random
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
GEOMETRY_PATH = ROOT / "data" / "map_geometry.json"
DEFAULT_OUT_DIR = ROOT / "site" / "assets" / "maps"

CANVAS_W = 2200
CANVAS_H = 1320
PAD_X = 96
PAD_TOP = 128
PAD_BOTTOM = 84

# Ender Lilies moonlit biome palettes:
# (room_fill, room_stroke, check_fill, zone_wash, label_rgb)
AREA_PALETTE: dict[str, tuple[tuple[int, int, int], tuple[int, int, int], tuple[int, int, int], tuple[int, int, int], tuple[int, int, int]]] = {
    "white_parish":     ((36, 44, 62),  (196, 218, 250), (54, 68, 96),  (138, 174, 232), (226, 238, 255)),
    "cliffside_hamlet": ((26, 46, 56),  (118, 198, 216), (38, 68, 84),  (74, 152, 176),  (164, 224, 240)),
    "witchs_thicket":   ((24, 48, 44),  (108, 214, 176), (36, 74, 64),  (66, 168, 134),  (154, 238, 206)),
    "catacombs":        ((34, 30, 56),  (168, 152, 236), (54, 48, 88),  (124, 108, 202), (206, 194, 252)),
    "ruined_castle":    ((56, 28, 36),  (236, 146, 156), (86, 40, 54),  (192, 86, 102),  (252, 186, 194)),
    "twin_spires":      ((28, 42, 64),  (136, 196, 252), (42, 66, 100), (88, 148, 216),  (184, 222, 255)),
    "hinterlands":      ((52, 42, 26),  (236, 198, 122), (80, 64, 38),  (192, 152, 78),  (250, 222, 164)),
    "stockade":         ((48, 32, 42),  (212, 138, 174), (74, 48, 64),  (164, 96, 132),  (238, 178, 208)),
    "verboten_domain":  ((54, 24, 28),  (238, 104, 118), (84, 34, 42),  (196, 62, 78),   (255, 148, 158)),
    "the_abyss":        ((24, 20, 42),  (184, 124, 248), (42, 30, 72),  (134, 72, 204),  (216, 176, 255)),
}


def _seed_rng(key: str) -> random.Random:
    digest = hashlib.sha256(key.encode("utf-8")).digest()
    return random.Random(int.from_bytes(digest[:8], "big"))


def _load_font(size: int, bold: bool = False):
    from PIL import ImageFont

    candidates = (
        ("segoeuib.ttf", "consolab.ttf", "DejaVuSans-Bold.ttf", "arialbd.ttf")
        if bold
        else ("segoeui.ttf", "consola.ttf", "DejaVuSans.ttf", "arial.ttf")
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
    dash: float = 8.0,
    gap: float = 6.0,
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


def _draw_lily_diamond(draw: Any, cx: float, cy: float, r: float = 4.2) -> None:
    """Draw a tiny moonlit white-lily diamond for Respite rooms."""
    pts = [(cx, cy - r), (cx + r, cy), (cx, cy + r), (cx - r, cy)]
    draw.polygon(pts, fill=(242, 248, 255, 245))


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
        rw = max(16.0, round(r["w"] * scale, 1))
        rh = max(12.0, round(r["h"] * scale, 1))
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

    return {
        "game": geom["game"],
        "projection": {"width": CANVAS_W, "height": CANVAS_H, "scale": round(scale, 4)},
        "areas": areas_meta,
        "rooms": rooms_meta,
    }


def render_atlas(geom: dict[str, Any], meta: dict[str, Any]):
    from PIL import Image, ImageDraw

    base = Image.new("RGBA", (CANVAS_W, CANVAS_H), (9, 12, 19, 255))

    # Subtle gothic blueprint grid & drifting rain/petals
    bg_layer = Image.new("RGBA", (CANVAS_W, CANVAS_H), (0, 0, 0, 0))
    gd = ImageDraw.Draw(bg_layer)
    for x in range(56, CANVAS_W, 56):
        gd.line(((x, 22), (x, CANVAS_H - 22)), fill=(160, 185, 230, 10), width=1)
    for y in range(56, CANVAS_H, 56):
        gd.line(((22, y), (CANVAS_W - 22, y)), fill=(160, 185, 230, 10), width=1)

    rng = _seed_rng("enderlilies-landsend-petals")
    for _ in range(180):
        px = rng.randint(28, CANVAS_W - 28)
        py = rng.randint(28, CANVAS_H - 28)
        alpha = rng.randint(26, 85)
        gd.line(((px, py), (px - 2, py + 7)), fill=(190, 210, 245, alpha), width=1)
    base = Image.alpha_composite(base, bg_layer)

    # Biome area washes (boxes only; labels are drawn on top of edges/rooms for legibility)
    zone_layer = Image.new("RGBA", (CANVAS_W, CANVAS_H), (0, 0, 0, 0))
    zd = ImageDraw.Draw(zone_layer)
    font_zone = _load_font(16, bold=True)
    font_title = _load_font(24, bold=True)
    font_sub = _load_font(14, bold=False)

    zone_boxes: dict[str, tuple[float, float, float, float]] = {}
    for area_id, a in meta["areas"].items():
        _, stroke, _, wash, _ = AREA_PALETTE.get(area_id, AREA_PALETTE["white_parish"])
        pad = 22
        x0 = a["x"] - pad
        y0 = a["y"] - pad - 24
        x1 = a["x"] + a["w"] + pad
        y1 = a["y"] + a["h"] + pad
        zone_boxes[area_id] = (x0, y0, x1, y1)
        zd.rounded_rectangle(
            (x0, y0, x1, y1),
            radius=14,
            fill=(wash[0], wash[1], wash[2], 20),
            outline=(stroke[0], stroke[1], stroke[2], 120),
            width=2,
        )
    base = Image.alpha_composite(base, zone_layer)

    # Room-to-room edges
    edge_layer = Image.new("RGBA", (CANVAS_W, CANVAS_H), (0, 0, 0, 0))
    ed = ImageDraw.Draw(edge_layer)
    rooms = meta["rooms"]
    for edge in geom["edges"]:
        a_id, b_id, kind = edge["a"], edge["b"], edge["kind"]
        if a_id not in rooms or b_id not in rooms:
            continue
        ra, rb = rooms[a_id], rooms[b_id]
        p0 = (ra["x"], ra["y"])
        p1 = (rb["x"], rb["y"])
        if kind == "area_transition":
            _draw_dashed_line(ed, p0, p1, fill=(190, 206, 238, 105), width=2, dash=7.0, gap=6.0)
        else:
            _, stroke, _, _, _ = AREA_PALETTE.get(ra["area"], AREA_PALETTE["white_parish"])
            ed.line((p0, p1), fill=(stroke[0], stroke[1], stroke[2], 145), width=2)
    base = Image.alpha_composite(base, edge_layer)

    # Rooms
    room_layer = Image.new("RGBA", (CANVAS_W, CANVAS_H), (0, 0, 0, 0))
    rd = ImageDraw.Draw(room_layer)
    for room_id, r in rooms.items():
        fill, stroke, check_fill, _, _ = AREA_PALETTE.get(r["area"], AREA_PALETTE["white_parish"])
        x0 = r["x"] - r["w"] * 0.5
        y0 = r["y"] - r["h"] * 0.5
        x1 = r["x"] + r["w"] * 0.5
        y1 = r["y"] + r["h"] * 0.5
        has_checks = len(r["checks"]) > 0
        body_fill = (*check_fill, 235) if has_checks else (*fill, 195)
        border = (255, 214, 120, 250) if r["boss"] else (*stroke, 225 if has_checks else 140)
        width = 2 if (has_checks or r["boss"]) else 1
        rd.rounded_rectangle((x0, y0, x1, y1), radius=4, fill=body_fill, outline=border, width=width)
        if r["respite"]:
            _draw_lily_diamond(rd, x0 + 6, y0 + 6, r=3.5)
    base = Image.alpha_composite(base, room_layer)

    # Crisp area label pills on top so no biome name is ever obscured
    label_layer = Image.new("RGBA", (CANVAS_W, CANVAS_H), (0, 0, 0, 0))
    ld = ImageDraw.Draw(label_layer)
    # Corner placement per biome: "tl" (top-left), "tr" (top-right), "bl" (bottom-left), "br" (bottom-right)
    label_anchor = {
        "white_parish": "tl",
        "cliffside_hamlet": "tl",
        "witchs_thicket": "bl",
        "catacombs": "tl",
        "ruined_castle": "tl",
        "twin_spires": "tr",
        "hinterlands": "br",
        "stockade": "br",
        "verboten_domain": "bl",
        "the_abyss": "bl",
    }
    for area_id, a in meta["areas"].items():
        _, stroke, _, _, label_col = AREA_PALETTE.get(area_id, AREA_PALETTE["white_parish"])
        x0, y0, x1, y1 = zone_boxes[area_id]
        text = a["name"].upper()
        bbox = ld.textbbox((0, 0), text, font=font_zone)
        tw = bbox[2] - bbox[0]
        th = bbox[3] - bbox[1]
        anchor = label_anchor.get(area_id, "tl")
        px = (x1 - tw - 24) if anchor in ("tr", "br") else (x0 + 10)
        py = (y1 - th - 14) if anchor in ("bl", "br") else (y0 + 5)
        ld.rounded_rectangle(
            (px - 6, py - 3, px + tw + 8, py + th + 6),
            radius=6,
            fill=(10, 14, 22, 215),
            outline=(stroke[0], stroke[1], stroke[2], 140),
            width=1,
        )
        ld.text((px + 1, py), text, fill=(*label_col, 250), font=font_zone)
    base = Image.alpha_composite(base, label_layer)

    # Header & subtle legend
    hdr = ImageDraw.Draw(base)
    hdr.rectangle((0, 0, CANVAS_W, 54), fill=(11, 15, 24, 235))
    hdr.line(((0, 54), (CANVAS_W, 54)), fill=(64, 84, 124, 180), width=1)
    hdr.text((28, 12), "LAND'S END — ARCHIPELAGO ROOM ATLAS", fill=(232, 240, 255, 245), font=font_title)
    summary_text = f"{len(rooms)} rooms • {geom['summary']['mapped_checks']} room checks • procedural map"
    hdr.text((CANVAS_W - 490, 18), summary_text, fill=(154, 174, 208, 220), font=font_sub)

    # Footer legend
    ly = CANVAS_H - 34
    _draw_lily_diamond(hdr, 36, ly + 8, r=4.5)
    hdr.text((48, ly), "Respite", fill=(195, 210, 235, 220), font=font_sub)
    hdr.rounded_rectangle((128, ly + 2, 146, ly + 14), radius=3, fill=(86, 40, 54, 235), outline=(255, 214, 120, 250), width=2)
    hdr.text((154, ly), "Boss Room", fill=(255, 220, 140, 230), font=font_sub)
    hdr.line(((258, ly + 8), (288, ly + 8)), fill=(190, 206, 238, 155), width=2)
    hdr.text((296, ly), "Room Connection", fill=(180, 196, 224, 210), font=font_sub)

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
