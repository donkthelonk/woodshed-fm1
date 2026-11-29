#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""tests/woodshed_sim.c's screens: OUTDIR/*.ppm -> 2x PNGs and a contact sheet (sheet.png)."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw

out = Path(sys.argv[1] if len(sys.argv) > 1 else "build/woodshed")
shots = []
for f in sorted(out.glob("*.ppm")):
    img = Image.open(f).convert("RGB")
    img.resize((480, 480), Image.NEAREST).save(out / f"{f.stem}.png")
    shots.append((f.stem, img))
cols = 4
rows = (len(shots) + cols - 1) // cols
sheet = Image.new("RGB", (cols * 252 + 12, rows * 268 + 12), (24, 24, 24))
d = ImageDraw.Draw(sheet)
for i, (name, img) in enumerate(shots):
    x, y = 12 + (i % cols) * 252, 12 + (i // cols) * 268
    sheet.paste(img, (x, y))
    d.text((x, y + 243), name, fill=(200, 200, 200))
sheet.save(out / "sheet.png")
print(f"{len(shots)} screens -> {out}/sheet.png")
