"""Grafikpakete: vom Spiel benutzte Grafiken als PNG ablegen und HD-Fassungen wieder einpacken."""
from __future__ import annotations

import struct
import tempfile
from pathlib import Path

from PIL import Image, ImageFilter

MAX_SIDE = 4096


class PackError(Exception):
    pass


def read_dump(data: bytes) -> dict[int, Image.Image]:
    if data[:4] != b"C6DP":
        raise PackError("keine Grafik-Mitschrift")
    out, pos = {}, 8
    for _ in range(struct.unpack_from("<I", data, 4)[0]):
        if pos + 16 > len(data):
            raise PackError("Mitschrift ist abgeschnitten")
        key, w, h = struct.unpack_from("<QII", data, pos)
        pos += 16
        if not (0 < w <= MAX_SIDE and 0 < h <= MAX_SIDE) or pos + w * h * 4 > len(data):
            raise PackError("Mitschrift ist beschaedigt")
        out[key] = Image.frombytes("RGBA", (w, h), data[pos:pos + w * h * 4], "raw", "BGRA")
        pos += w * h * 4
    return out


def extract(dumps: list[Path], out: Path, min_pixels: int = 24) -> int:
    """Schreibt <hash>.png; mehrere Mitschriften und vorhandene Bilder ergaenzen sich."""
    out.mkdir(parents=True, exist_ok=True)
    merged: dict[int, Image.Image] = {}
    for d in dumps:
        for key, img in read_dump(d.read_bytes()).items():
            old = merged.get(key)
            if old is not None and old.size == img.size:
                img.alpha_composite(old)
            merged[key] = img
    n = 0
    for key, img in merged.items():
        path = out / f"{key:016x}.png"
        if path.exists():
            with Image.open(path) as old:
                if old.size == img.size:
                    img.alpha_composite(old.convert("RGBA"))
        if sum(img.getchannel("A").histogram()[1:]) >= min_pixels:
            img.save(path)
            n += 1
    return n


def _epx(img: Image.Image) -> Image.Image:
    w, h = img.size
    src = img.load()
    out = Image.new("RGBA", (w * 2, h * 2))
    dst = out.load()
    for y in range(h):
        for x in range(w):
            e = src[x, y]
            b, g = src[x, max(y - 1, 0)], src[x, min(y + 1, h - 1)]
            d, f = src[max(x - 1, 0), y], src[min(x + 1, w - 1), y]
            k = b != g and d != f
            dst[x * 2, y * 2] = d if k and d == b else e
            dst[x * 2 + 1, y * 2] = f if k and b == f else e
            dst[x * 2, y * 2 + 1] = d if k and d == g else e
            dst[x * 2 + 1, y * 2 + 1] = f if k and g == f else e
    return out


def upscale(src: Path, out: Path) -> int:
    """Automatische 4x-Fassung als Ausgangspunkt: Kanten geglaettet, Farbstufen weich."""
    out.mkdir(parents=True, exist_ok=True)
    n = 0
    for p in sorted(src.glob("*.png")):
        with Image.open(p) as i:
            big = _epx(_epx(i.convert("RGBA")))
        alpha = big.getchannel("A")
        soft = big.convert("RGB").filter(ImageFilter.GaussianBlur(1.6)).filter(ImageFilter.UnsharpMask(3, 90, 0))
        # Rand zu durchsichtigen Stellen nicht mit deren Schwarz mischen
        inner = alpha.filter(ImageFilter.MinFilter(9))
        rgb = Image.composite(soft, big.convert("RGB"), inner)
        rgb.putalpha(alpha)
        rgb.save(out / p.name)
        n += 1
    return n


def build(orig: Path, hd: Path, out: Path) -> tuple[int, int]:
    """Packt alle Bilder aus `hd`, zu denen es ein Original gibt; der Massstab muss einheitlich sein."""
    items, scale = [], 0
    for p in sorted(hd.glob("*.png")):
        ref = orig / p.name
        if not ref.exists():
            raise PackError(f"{p.name}: kein Original in {orig}")
        with Image.open(ref) as r, Image.open(p) as b:
            r, b = r.convert("RGBA"), b.convert("RGBA")
        s = b.width // r.width
        if not 1 <= s <= 6 or b.size != (r.width * s, r.height * s) or (scale and s != scale):
            raise PackError(f"{p.name}: Groesse {b.size} ist kein einheitliches Vielfaches von {r.size}")
        scale = s
        # nie gesehene Pixel bleiben durchsichtig, dort zeigt das Spiel sein eigenes Bild
        seen = r.getchannel("A").resize(b.size, Image.NEAREST)
        b.putalpha(Image.composite(b.getchannel("A"), Image.new("L", b.size, 0), seen))
        items.append(struct.pack("<QII", int(p.stem, 16), *r.size) + b.tobytes("raw", "BGRA"))
    if not items:
        raise PackError(f"keine PNG-Dateien in {hd}")
    out.write_bytes(b"C6PK" + struct.pack("<II", scale, len(items)) + b"".join(items))
    return len(items), scale


def automatic(dumps: list[Path], out: Path) -> tuple[int, int]:
    """Mitschrift, automatische Vergroesserung und Paket in einem Schritt"""
    with tempfile.TemporaryDirectory() as t:
        orig, hd = Path(t) / "orig", Path(t) / "hd"
        extract(dumps, orig)
        upscale(orig, hd)
        return build(orig, hd, out)
