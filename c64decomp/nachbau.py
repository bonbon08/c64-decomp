"""Weiterlernen im fertigen Spiel: uebersetzt beim Start nur, was der Interpreter beim letzten Spielen noch ausfuehren musste.

Das Spiel traegt dieses Modul samt Uebersetzer in sich und ruft es mit python3 auf. Jeder Zuwachs wird eine eigene Bibliothek
(`teilN.so`), die das Programm dazulaedt. Programmdatei und Spielstaende bleiben, wie sie sind.

Ordner `gelernt/`:   neu/*.txt, *.ram     Mitschriften, die noch nicht eingebaut sind (*.warten: Einbau gescheitert)
                     KENNUNG/teilN.txt    ausgefuehrte Befehle, .mehr: dazu gefundene, .so: uebersetzt fuer genau dieses Programm
"""
from __future__ import annotations

import fcntl
import os
import shutil
import struct
import subprocess
import sys
from array import array
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from . import explore, recomp
from .mos import LENGTH

FLAGS = ["-w", "-fPIC", "-shared"]


def say(text: str) -> None:
    print(text, flush=True)


class Base:
    """Was das Programm schon enthaelt, geschrieben von learn.c."""

    def __init__(self, path: Path):
        data, at = path.read_bytes(), 4
        self.chunks: list[tuple[int, bytes, set[int]]] = []
        self.at: dict[int, list[int]] = {}
        for _ in range(struct.unpack_from("<I", data)[0]):
            start, size, n = struct.unpack_from("<III", data, at)
            at += 12
            var = set(struct.unpack_from(f"<{n}H", data, at + size))
            self.chunks.append((start, data[at:at + size], var))
            at += size + n * 2
        pairs = array("I", data[at:])
        for addr, chunk in zip(pairs[::2], pairs[1::2]):
            self.at.setdefault(addr, []).append(chunk)

    def has(self, addr: int, code: bytes) -> bool:
        for i in self.at.get(addr, ()):
            start, data, var = self.chunks[i]
            o = addr - start
            if len(data) >= o + len(code) and all(data[o + k] == c or o + k in var for k, c in enumerate(code)):
                return True
        return False


def lines(path: Path) -> set[str]:
    return set(path.read_text().splitlines()) if path.exists() else set()


def address(line: str) -> str:
    return line.partition(" ")[0]


def compile_part(units: dict[str, str], out: Path, headers: Path) -> None:
    cc = next((p for n in ("gcc", "clang", "cc") if (p := shutil.which(n))), None)
    if not cc:
        raise RuntimeError("gcc fehlt")
    work = out.with_suffix(".bau")
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir()
    done = 0

    def one(item: tuple[str, str]) -> str:
        name, text = item
        obj = work / f"{name}.o"
        r = subprocess.run([cc, "-O1" if len(text) > 200_000 else "-O2", *FLAGS[:-1], f"-I{headers}", "-xc", "-", "-c", "-o", str(obj)],
                           input=text, text=True, capture_output=True)
        if r.returncode:
            raise RuntimeError(r.stderr[:2000])
        return str(obj)
    try:
        objs = []
        with ThreadPoolExecutor(os.cpu_count() or 1) as pool:
            for obj in pool.map(one, units.items()):
                objs.append(obj)
                done += 1
                say(f"Übersetze ({done} von {len(units)})")
        tmp = work / "fertig.so"
        r = subprocess.run([cc, *FLAGS, "-o", str(tmp), *objs], text=True, capture_output=True)
        if r.returncode:
            raise RuntimeError(r.stderr[:2000])
        tmp.replace(out)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def build(root: Path, build_id: str, headers: Path) -> int:
    """Baut den Zuwachs ein; liefert die Zahl der dazugekommenen Befehle."""
    here, fresh = root / build_id, root / "neu"
    parts = sorted(here.glob("teil*.so"), key=lambda p: int(p.stem[4:]))
    known = {p: lines(p.with_suffix(".txt")) for p in parts}
    more = {p: lines(p.with_suffix(".mehr")) for p in parts}
    pending = [p for p in sorted(fresh.glob("*")) if p.suffix in (".txt", ".warten")] if fresh.is_dir() else []
    new = set().union(*map(lines, pending))
    if not parts:                                        # neue Programmfassung: von den alten uebernehmen
        for p in root.glob("*/teil*.txt"):
            new |= lines(p)
        old_more = set().union(*(lines(p) for p in root.glob("*/teil*.mehr")))
    else:
        old_more = set()
    for p in here.glob("teil*.txt"):                   # Teil liess sich nicht laden: noch einmal bauen
        if p not in {q.with_suffix(".txt") for q in parts}:
            new |= lines(p)
    images = [q for p in pending if (q := p.with_suffix(".ram")).exists()]

    def finish() -> None:
        for p in (*pending, *images):
            p.unlink(missing_ok=True)

    if not new - set().union(*known.values()):
        (here / "geprueft").touch()
        finish()
        return 0
    # Befehle mit wechselnden Operanden: alle bekannten Fassungen derselben Adresse dazunehmen. Kleine Teile gehen im neuen auf
    where = {address(z) for z in new}
    absorbed: list[Path] = []
    for p in reversed(parts):
        if len(known[p]) > 2 * len(new) and len(parts) - len(absorbed) < 8:
            break
        absorbed.append(p)
        new |= known[p]
        old_more |= more[p]
    for p in parts:
        new |= {z for z in known[p] if address(z) in where}
    text = "\n".join(sorted(new)) + "\n"
    say("Suche zugehörigen Code")
    base = Base(here / "basis.bin")
    have = new.union(*(known[p] | more[p] for p in parts if p not in absorbed))
    found = []
    for z in sorted(old_more | set(explore.explore(text, images).splitlines() if images else ())):
        a, _, b = z.partition(" ")
        code = bytes.fromhex(b)
        if LENGTH[code[0]] and z not in have and not base.has(int(a, 16), code[:LENGTH[code[0]]]):
            found.append(z)
    tr = recomp.Translator()
    for layer in recomp.load_trace(text) + recomp.load_trace("\n".join(found)):
        tr.add(layer)
    out = here / f"teil{max([int(p.stem[4:]) for p in parts], default=0) + 1}.so"
    out.with_suffix(".txt").write_text(text)
    out.with_suffix(".mehr").write_text("\n".join(found))
    compile_part(tr.units(), out, headers)          # .so zuletzt: erst damit gilt der Teil
    for p in here.glob("teil*.txt"):
        if not p.with_suffix(".so").exists():
            absorbed.append(p)
    for p in absorbed:
        for s in (".so", ".txt", ".mehr", ".kaputt"):
            p.with_suffix(s).unlink(missing_ok=True)
    (here / "geprueft").touch()
    finish()
    return tr.count


def main(root: str, build_id: str, headers: str) -> int:
    folder = Path(root)
    with (folder / "sperre").open("w") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            say("Ein anderes Fenster baut gerade")
            return 0
        try:
            say(f"{build(folder, build_id, Path(headers))} Befehle eingebaut")
            return 0
        except Exception as e:                           # nicht bei jedem Start erneut scheitern, erst wieder mit Neuem
            for p in (folder / "neu").glob("*.txt"):
                p.replace(p.with_suffix(".warten"))
            (folder / build_id / "geprueft").touch()
            print(f"{type(e).__name__}: {e}", file=sys.stderr)
            say("Einbauen ging nicht: " + (str(e).splitlines() or ["?"])[0][:80])
            return 1
