"""Grafik aus dem Speicher als PNG: Zeichensaetze, Sprites, Bitmaps und bekannte Bildformate."""
from __future__ import annotations

from pathlib import Path

from PIL import Image

PALETTE = [0x000000, 0xFFFFFF, 0x813338, 0x75CEC8, 0x8E3C97, 0x56AC4D, 0x2E2C9B, 0xEDF171, 0x8E5029, 0x553800, 0xC46C71, 0x4A4A4A, 0x7B7B7B, 0xA9FF9F, 0x706DEB, 0xB2B2B2]


def _image(w: int, h: int, pixels: bytearray) -> Image.Image:
    im = Image.frombytes("P", (w, h), bytes(pixels))
    im.putpalette([c >> s & 255 for c in PALETTE for s in (16, 8, 0)])
    return im


def cells(data: bytes, width: int, height: int, columns: int, multi: bool = False, colors: tuple[int, int, int, int] = (0, 11, 1, 15)) -> Image.Image:
    """Bogen aus Zellen: `width` Bytes breit, `height` Zeilen hoch. colors: Hintergrund, 01, 10 (bzw. gesetzt), 11"""
    size = 64 if (width, height) == (3, 21) else width * height
    n = len(data) // size
    if not n:
        raise ValueError("zu wenig Daten")
    rows = (n + columns - 1) // columns
    pw, ph = width * 8 + 1, height + 1
    W, H = columns * pw + 1, rows * ph + 1
    out = bytearray([6]) * (W * H)
    for i in range(n):
        x0, y0 = i % columns * pw + 1, i // columns * ph + 1
        for y in range(height):
            for b in range(width):
                v = data[i * size + y * width + b]
                for x in range(8):
                    c = colors[v >> (6 - (x & 6)) & 3] if multi else colors[2] if v >> (7 - x) & 1 else colors[0]
                    out[(y0 + y) * W + x0 + b * 8 + x] = c
    return _image(W, H, out)


def bitmap(bits: bytes, screen: bytes, color: bytes | None = None, background: int = 0) -> Image.Image:
    """Vollbild 320x200; mit Farb-RAM im Mehrfarbenmodus"""
    out = bytearray(320 * 200)
    for cell in range(1000):
        s = screen[cell]
        cx, cy = cell % 40 * 8, cell // 40 * 8
        table = (background & 15, s >> 4, s & 15, color[cell] & 15) if color else (s & 15, s >> 4)
        for y in range(8):
            v = bits[cell * 8 + y]
            for x in range(8):
                out[(cy + y) * 320 + cx + x] = table[v >> (6 - (x & 6)) & 3] if color else table[v >> (7 - x) & 1]
    return _image(320, 200, out)


def picture(data: bytes) -> Image.Image | None:
    """Erkennt Koala, Art Studio und Doodle an Laenge und Ladeadresse (Daten einschliesslich Ladeadresse)"""
    start, body = data[0] | data[1] << 8, data[2:]
    if start == 0x6000 and len(body) in range(10001, 10008):
        return bitmap(body[:8000], body[8000:9000], body[9000:10000], body[10000])
    if start == 0x2000 and len(body) in range(9000, 9010):
        return bitmap(body[:8000], body[8000:9000])
    if start == 0x5C00 and len(body) in range(9200, 9220):
        return bitmap(body[1024:9024], body[:1000])
    if start == 0x5800 and len(body) in range(10240, 10243):       # Advanced Art Studio / Vidcom
        return bitmap(body[0x800:0x800 + 8000], body[0x400:0x400 + 1000], body[:1000], 0)
    return None


def sheets(mem: bytes, folder: Path) -> list[Path]:
    """Uebersicht ueber das ganze RAM: je 16 KB ein Bogen als Zeichen und als Sprites, einfarbig und mehrfarbig"""
    folder.mkdir(parents=True, exist_ok=True)
    out = []
    for bank in range(0, 0x10000, 0x4000):
        part = mem[bank:bank + 0x4000]
        if len(set(part)) < 3:
            continue
        for multi in (False, True):
            tag = "mehrfarbig" if multi else "einfarbig"
            for name, args in (("zeichen", (1, 8, 64)), ("sprites", (3, 21, 16))):
                p = folder / f"{bank:04x}_{name}_{tag}.png"
                cells(part, *args, multi=multi).save(p)
                out.append(p)
    return out
