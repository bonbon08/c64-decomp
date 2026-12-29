"""Sucht in den Speicherabbildern der Messlaeufe nach Code, der nie gelaufen ist: die anderen Zweige und deren Ziele."""
from __future__ import annotations

from pathlib import Path

from .disasm import flow
from .mos import LENGTH
from .recomp import parse


def snapshots(path: Path):
    """Liefert nacheinander den vollstaendigen Speicher; im Protokoll stehen nur geaenderte Seiten"""
    mem = bytearray(65536)
    data = path.read_bytes()
    at = 0
    while at + 4 <= len(data):
        page = int.from_bytes(data[at:at + 4], "little")
        at += 4
        if page == 0xFFFFFFFF:
            yield bytes(mem)
        else:
            mem[page << 8:(page + 1) << 8] = data[at:at + 256]
            at += 256


def explore(text: str, images: list[Path], limit: int = 60) -> str:
    seen = parse(text)
    ram = {a: set(v) for a, v in seen.items() if a < 0x10000}
    found: dict[tuple[int, bytes], None] = {}
    for path in images:
        shots = list(snapshots(path))
        for mem in shots[::max(1, len(shots) // limit)] + shots[-1:]:
            starts = [a for a, forms in ram.items() if a < 0xFFFD and mem[a:a + 3] in forms]
            for a in flow(mem, starts, 2, 0xFFF0, strict=True):
                b = mem[a:a + 3]
                # Bereiche mit Ein-/Ausgabe und ROM nicht raten: dort liegt meist etwas anderes als im RAM
                if b not in ram.get(a, ()) and not 0xD000 <= a < 0xE000 and LENGTH[b[0]]:
                    found[a, b] = None
    return "".join(f"{a:x} {b.hex()}\n" for a, b in found)
