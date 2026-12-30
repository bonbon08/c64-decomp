"""Datentraeger: D64, G64, T64, PRG und die Behaelter .rp9 und .zip"""
from __future__ import annotations

import hashlib
import zipfile
from dataclasses import dataclass
from pathlib import Path

from . import flux

SECTORS = [0] + [21] * 17 + [19] * 7 + [18] * 6 + [17] * 12
KINDS = ("del", "seq", "prg", "usr", "rel")
ENDINGS = (".d64", ".g64", ".t64", ".prg", ".scp")


class MediaError(Exception):
    pass


@dataclass
class Entry:
    name: str
    kind: str
    data: bytes            # bei PRG einschliesslich Ladeadresse
    blocks: int = 0

    @property
    def start(self) -> int | None:
        return self.data[0] | self.data[1] << 8 if self.kind == "prg" and len(self.data) > 2 else None


def petscii(raw: bytes) -> str:
    return "".join(chr(b) if 32 <= b < 91 else chr(b - 128) if 0xC1 <= b <= 0xDA else chr(b + 32 - 128) if 0xE0 <= b < 0xFF and chr(b - 96).isalnum() else "_"
                   for b in raw.split(b"\xa0")[0].rstrip(b"\0"))


def read_d64(img: bytes) -> tuple[str, list[Entry]]:
    if len(img) not in (174848, 175531, 196608, 197376):
        raise MediaError(f"kein D64: {len(img)} Bytes")
    tracks = 40 if len(img) >= 196608 else 35
    start = [0]
    for t in range(1, tracks + 1):
        start.append(start[-1] + SECTORS[t - 1] * 256)

    def sector(t: int, s: int) -> bytes:
        if not 1 <= t <= tracks or s >= SECTORS[t]:
            raise MediaError(f"Verweis auf Spur {t}, Sektor {s}")
        return img[start[t] + s * 256:][:256]

    def chain(t: int, s: int) -> bytes:
        out, seen = b"", set()
        while t and (t, s) not in seen:
            seen.add((t, s))
            try:
                b = sector(t, s)
            except MediaError:
                break                     # beschaedigte oder absichtlich falsche Kette: was da ist, zaehlt
            t, s = b[0], b[1]
            out += b[2:] if t else b[2:s + 1]
        return out

    title = petscii(sector(18, 0)[0x90:0xA0])
    entries, t, s, seen = [], 18, 1, set()
    while t and (t, s) not in seen:
        seen.add((t, s))
        try:
            b = sector(t, s)
        except MediaError:
            break
        for i in range(8):
            e = b[i * 32:i * 32 + 32]
            if e[2] & 0x80 and e[2] & 7 < 5:
                entries.append(Entry(petscii(e[5:21]), KINDS[e[2] & 7], chain(e[3], e[4]), e[30] | e[31] << 8))
        t, s = b[0], b[1]
    return title, entries


def read_t64(img: bytes) -> tuple[str, list[Entry]]:
    if img[:3] != b"C64" or len(img) < 96:
        raise MediaError("kein T64")
    count = min(int.from_bytes(img[34:36], "little") or 64, 64)
    rows = [img[64 + 32 * i:96 + 32 * i] for i in range(count)]
    starts = sorted({int.from_bytes(r[8:12], "little") for r in rows if len(r) == 32 and r[0]} | {len(img)})
    out = []
    for r in rows:
        at = int.from_bytes(r[8:12], "little")
        if len(r) < 32 or r[0] not in (1, 3) or not 64 <= at < len(img):
            continue
        room = next(x for x in starts if x > at) - at
        size = (int.from_bytes(r[4:6], "little") - int.from_bytes(r[2:4], "little")) & 0xFFFF
        if not size or size > room or r[4:6] == b"\xc6\xc3":      # viele Archive nennen ein falsches Ende
            size = room
        out.append(Entry(petscii(r[16:32].rstrip()), "prg", r[2:4] + img[at:at + size], (size + 255) // 254))
    return petscii(img[40:64].rstrip()), out


def read(path: Path) -> tuple[str, list[Entry]]:
    data = path.read_bytes()
    if data[:3] == b"C64" and path.suffix.lower() == ".t64":
        return read_t64(data)
    if path.suffix.lower() == ".prg":
        return path.stem, [Entry(path.stem, "prg", data, (len(data) + 253) // 254)]
    if data[:8] == b"GCR-1541":
        raise MediaError("G64 laesst sich spielen, aber nicht als Dateien lesen")
    return read_d64(data)


def _flux(data: bytes, name: str, folder: Path) -> Path:
    """Rohabtastung als G64 ablegen"""
    to = folder / f"{hashlib.sha256(data).hexdigest()[:8]}_{name}.g64"
    if not to.exists():
        g64 = flux.convert(data)
        folder.mkdir(parents=True, exist_ok=True)
        to.write_bytes(g64)
    return to


def unpack_all(files: list[Path], folder: Path) -> list[Path]:
    """Loest .rp9 und .zip auf; einfache Abbilder bleiben, wo sie sind."""
    out: list[Path] = []
    for p in files:
        if not p.is_file():
            raise MediaError(f"{p} fehlt")
        if not zipfile.is_zipfile(p):
            out.append(_flux(p.read_bytes(), p.stem, folder) if p.suffix.lower() == ".scp" else p)
            continue
        with zipfile.ZipFile(p) as z:
            names = sorted(n for n in z.namelist() if n.lower().endswith(ENDINGS))
            if not names:
                raise MediaError(f"{p.name} enthaelt keine C64-Datentraeger")
            for n in names:
                if z.getinfo(n).file_size > (1 << 26 if n.lower().endswith(".scp") else 1 << 21):
                    raise MediaError(f"{n} ist zu gross")
                data = z.read(n)
                if n.lower().endswith(".scp"):
                    out.append(_flux(data, Path(n).stem, folder))
                    continue
                to = folder / f"{hashlib.sha256(data).hexdigest()[:8]}_{Path(n).name}"
                folder.mkdir(parents=True, exist_ok=True)
                if not to.exists():
                    to.write_bytes(data)
                out.append(to)
    return out
