"""Regenerates icon.png (Linux) and icon.ico (Windows) from icon.svg.

Needs cairosvg and Pillow (pip install cairosvg pillow; cairosvg uses the
system libcairo). Run from any folder: python3 make_icons.py
"""

import io
import pathlib

import cairosvg
from PIL import Image

HERE = pathlib.Path(__file__).resolve().parent
SVG = (HERE / "icon.svg").read_bytes()


def render(size: int) -> Image.Image:
    png = cairosvg.svg2png(bytestring=SVG, output_width=size, output_height=size)
    return Image.open(io.BytesIO(png)).convert("RGBA")


render(512).save(HERE / "icon.png", optimize=True)
sizes = [16, 24, 32, 48, 64, 128, 256]
render(256).save(HERE / "icon.ico", sizes=[(s, s) for s in sizes])
