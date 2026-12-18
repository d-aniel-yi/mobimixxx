#!/usr/bin/env python3
"""Makes the app icon and the start screen from docs/mobimixxx/logo/mobimixxx.svg.

The logo is black, so it stands on a white tile to show on dark backgrounds.
Small icons show the head only, because the decks would be a smudge.
Needs: pip install cairosvg pillow
"""

import io
import pathlib
import re

import cairosvg
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[2]
LOGO = ROOT / "docs/mobimixxx/logo/mobimixxx.svg"
ICON = ROOT / "res/images/icons/ic_mobimixxx.ico"
SKIN = ROOT / "res/skins/mobimixxx/images/logo.png"
TILE = ROOT / "docs/mobimixxx/logo/mobimixxx-tile.png"

ALL = "-263 -110 1460 1460"
HEAD = "97 -8 740 740"

source = re.sub(r"<metadata>.*?</metadata>", "", LOGO.read_text(), flags=re.S)
drawing = re.search(r"<svg[^>]*>(.*)</svg>", source, re.S).group(1)


def tile(view):
    return (
        '<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" '
        'viewBox="0 0 1024 1024">'
        '<clipPath id="tile"><rect width="1024" height="1024" rx="200"/></clipPath>'
        '<g clip-path="url(#tile)"><rect width="1024" height="1024" fill="#fff"/>'
        f'<svg width="1024" height="1024" viewBox="{view}">{drawing}</svg></g></svg>'
    )


def render(svg, width, height=None):
    data = cairosvg.svg2png(
        bytestring=svg.encode(),
        output_width=width * 4,
        output_height=(height or width) * 4,
    )
    image = Image.open(io.BytesIO(data)).convert("RGBA")
    return image.resize((width, height or width), Image.LANCZOS)


icons = [render(tile(ALL if size >= 64 else HEAD), size) for size in (256, 128, 64, 48, 32, 24, 16)]
icons[0].save(ICON, sizes=[i.size for i in icons], append_images=icons[1:])
render(tile(ALL), 512).save(TILE)

start = Image.new("RGBA", (960, 800), (0, 0, 0, 0))
start.alpha_composite(render(tile(ALL), 600), (180, 0))
name = (
    '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 960 160">'
    '<text x="480" y="118" text-anchor="middle" font-family="Open Sans, sans-serif" '
    'font-weight="700" font-size="112" fill="#eef2f8">mobimixxx</text></svg>'
)
start.alpha_composite(render(name, 960, 160), (0, 630))
start.save(SKIN)
