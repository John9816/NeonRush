#!/usr/bin/env python3
"""Prepare Kenney Racing Kit (CC0) 3D props and Track 3 card preview image.

Copies and validates curated self-contained Kenney Racing Kit GLB props into
app/src/main/assets/models/kenney/, writes the CC0 license notice, and renders
a vibrant neon-arcade Track 3 card preview (app/src/main/assets/images/track-circuit.jpg).

Usage:
    python3 scripts/prepare_kenney_track_assets.py \
        --src-dir ~/workspace/neonrush-assets/kenney/models \
        --out-models app/src/main/assets/models/kenney \
        --out-card app/src/main/assets/images/track-circuit.jpg
"""
import argparse
import json
import math
from pathlib import Path
import shutil
import struct
from PIL import Image, ImageDraw, ImageFilter


CURATED_PROPS = [
    "grandStandCovered.glb",
    "overheadLights.glb",
    "pitsOffice.glb",
    "bannerTowerRed.glb",
    "bannerTowerGreen.glb",
    "barrierRed.glb",
    "barrierWhite.glb",
    "lightPostModern.glb",
    "tentClosed.glb",
    "treeLarge.glb",
]

KENNEY_CC0_LICENSE = """Kenney Racing Kit — CC0 1.0 Universal (Public Domain Dedication)

Asset pack: Racing Kit by Kenney (https://kenney.nl/assets/racing-kit)
Author: Kenney Vleugels (https://kenney.nl)
License: Creative Commons Zero (CC0 1.0 Universal)
         https://creativecommons.org/publicdomain/zero/1.0/

You may copy, modify, distribute and perform the work, even for commercial
purposes, all without asking permission. Attribution is voluntarily included
in NeonRush's THIRD_PARTY_NOTICES.txt and documentation.
"""


def validate_glb(path: Path):
    raw = path.read_bytes()
    magic, ver, total = struct.unpack_from("<III", raw, 0)
    if magic != 0x46546C67 or ver != 2 or total != len(raw):
        raise ValueError(f"Invalid GLB: {path}")
    jlen, jtype = struct.unpack_from("<II", raw, 12)
    if jtype != 0x4E4F534A:
        raise ValueError(f"Missing JSON chunk: {path}")
    doc = json.loads(raw[20 : 20 + jlen])
    for buf in doc.get("buffers", []):
        if "uri" in buf:
            raise ValueError(f"External buffer URI not allowed: {path}")
    for img in doc.get("images", []):
        if "uri" in img:
            raise ValueError(f"External image URI not allowed: {path}")
    tris = 0
    for mesh in doc.get("meshes", []):
        for prim in mesh.get("primitives", []):
            acc = doc["accessors"][prim["indices"]] if "indices" in prim else doc["accessors"][prim["attributes"]["POSITION"]]
            tris += acc["count"] // 3
    return tris


def generate_track_card(out_path: Path, width: int = 768, height: int = 320):
    """Render a bright high-saturation neon stadium racing circuit preview card."""
    img = Image.new("RGB", (width, height), (14, 22, 54))
    draw = ImageDraw.Draw(img)

    # Vivid twilight-to-neon sky gradient
    for y in range(height):
        t = y / max(1, height - 1)
        if t < 0.56:
            k = t / 0.56
            r = int(20 + 70 * k + 150 * (k ** 2.4))
            g = int(28 + 52 * k + 62 * (k ** 2.0))
            b = int(88 + 68 * k + 40 * (1.0 - k))
        else:
            k = (t - 0.56) / 0.44
            r = int(28 + 18 * (1.0 - k))
            g = int(34 + 22 * (1.0 - k))
            b = int(62 + 32 * (1.0 - k))
        draw.line([(0, y), (width, y)], fill=(min(255, r), min(255, g), min(255, b)))

    # Glowing sun/moon halo on horizon
    glow = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    cx, cy = int(width * 0.68), int(height * 0.52)
    for rad, col in [
        (170, (255, 110, 175, 42)),
        (115, (255, 165, 90, 72)),
        (68, (255, 225, 140, 115)),
        (36, (255, 248, 210, 175)),
    ]:
        gd.ellipse([cx - rad, cy - rad, cx + rad, cy + rad], fill=col)

    # Distant neon stadium skyline + grandstands silhouettes
    hy = int(height * 0.56)
    buildings = [
        (18, 62, 74), (82, 95, 58), (148, 54, 82), (236, 112, 64),
        (308, 72, 90), (412, 86, 68), (500, 66, 98), (610, 108, 72), (694, 78, 66)
    ]
    for bx, bh, bw in buildings:
        draw.rectangle([bx, hy - bh, bx + bw, hy], fill=(24, 32, 72))
        # Neon roof accent
        accent = (0, 238, 255) if (bx // 40) % 2 == 0 else (255, 68, 196)
        draw.rectangle([bx + 2, hy - bh, bx + bw - 2, hy - bh + 3], fill=accent)
        # Lit window rows
        for wy in range(hy - bh + 12, hy - 8, 12):
            for wx in range(bx + 8, bx + bw - 10, 14):
                if (wx * 7 + wy * 3) % 5 != 0:
                    wcol = (255, 220, 110) if (wx + wy) % 3 == 0 else (120, 230, 255)
                    draw.rectangle([wx, wy, wx + 7, wy + 5], fill=wcol)

    # Perspective racing track sweeping into the horizon
    # Outer vibrant emerald turf edges
    draw.polygon([(0, hy), (width, hy), (width, height), (0, height)], fill=(20, 62, 68))
    # Asphalt track ribbon
    track_poly = [
        (int(width * 0.06), height),
        (int(width * 0.44), hy),
        (int(width * 0.59), hy),
        (int(width * 0.94), height),
    ]
    draw.polygon(track_poly, fill=(38, 44, 68))

    # Red-and-white Kenney-style racing kerbs along both edges
    steps = 14
    for i in range(steps):
        t0 = i / steps
        t1 = (i + 1) / steps
        # perspective foreshortening
        p0 = t0 ** 1.7
        p1 = t1 ** 1.7
        y0 = hy + (height - hy) * p0
        y1 = hy + (height - hy) * p1
        lx0 = width * (0.44 - 0.38 * p0)
        lx1 = width * (0.44 - 0.38 * p1)
        rx0 = width * (0.59 + 0.35 * p0)
        rx1 = width * (0.59 + 0.35 * p1)
        kw0 = 4 + 14 * p0
        kw1 = 4 + 14 * p1
        kcol = (255, 58, 86) if i % 2 == 0 else (246, 250, 255)
        draw.polygon([(lx0 - kw0, y0), (lx0, y0), (lx1, y1), (lx1 - kw1, y1)], fill=kcol)
        draw.polygon([(rx0, y0), (rx0 + kw0, y0), (rx1 + kw1, y1), (rx1, y1)], fill=kcol)

    # Neon center line & glowing boost chevrons on track
    for i in range(4):
        p = 0.25 + i * 0.19
        y = hy + (height - hy) * p
        half = 18 + 38 * p
        cx_t = width * (0.515 - 0.015 * p)
        gd.polygon(
            [(cx_t - half, y + 12 * p), (cx_t, y - 10 * p), (cx_t + half, y + 12 * p), (cx_t, y + 2 * p)],
            fill=(0, 248, 224, 210),
        )

    # Overhead Kenney start gantry arch + racing lights
    gy = int(height * 0.40)
    gx0, gx1 = int(width * 0.24), int(width * 0.78)
    draw.rectangle([gx0, gy, gx0 + 16, hy + 46], fill=(226, 234, 248))
    draw.rectangle([gx1 - 16, gy, gx1, hy + 46], fill=(226, 234, 248))
    draw.rectangle([gx0, gy, gx1, gy + 26], fill=(24, 34, 62))
    draw.rectangle([gx0, gy, gx1, gy + 5], fill=(0, 240, 255))
    draw.rectangle([gx0, gy + 22, gx1, gy + 26], fill=(255, 56, 184))
    for k in range(5):
        lx = gx0 + 68 + k * int((gx1 - gx0 - 136) / 4)
        gd.ellipse([lx - 14, gy + 2, lx + 14, gy + 26], fill=(255, 62, 82, 130))
        draw.ellipse([lx - 7, gy + 7, lx + 7, gy + 21], fill=(255, 92, 108))

    # Composite glow cleanly
    glow = glow.filter(ImageFilter.GaussianBlur(radius=6))
    img = Image.alpha_composite(img.convert("RGBA"), glow).convert("RGB")

    out_path.parent.mkdir(parents=True, exist_ok=True)
    img.save(out_path, format="JPEG", quality=88, optimize=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src-dir", type=Path, default=Path.home() / "workspace/neonrush-assets/kenney/models")
    ap.add_argument("--out-models", type=Path, default=Path("app/src/main/assets/models/kenney"))
    ap.add_argument("--out-card", type=Path, default=Path("app/src/main/assets/images/track-circuit.jpg"))
    args = ap.parse_args()

    args.out_models.mkdir(parents=True, exist_ok=True)
    total_bytes = 0
    total_tris = 0
    for name in CURATED_PROPS:
        src = args.src_dir / name
        if not src.is_file():
            raise FileNotFoundError(f"Missing Kenney prop: {src}")
        tris = validate_glb(src)
        dst = args.out_models / name
        shutil.copyfile(src, dst)
        sz = dst.stat().st_size
        total_bytes += sz
        total_tris += tris
        print(f"  copied {name:24s} ({sz:6d} B, {tris:4d} tris)")

    (args.out_models / "LICENSE.txt").write_text(KENNEY_CC0_LICENSE, encoding="utf-8")
    generate_track_card(args.out_card)
    print(f"Kenney kit ready: {len(CURATED_PROPS)} GLBs ({total_bytes / 1024:.1f} KB, {total_tris} tris)")
    print(f"Generated track card: {args.out_card} ({args.out_card.stat().st_size / 1024:.1f} KB)")


if __name__ == "__main__":
    main()
