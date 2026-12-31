"""Befehlszeile"""
from __future__ import annotations

import argparse
import os
import re
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

from . import decompile, disasm, flux, gfx, media, mod, pack, port, sound, targets, viewer


def _safe(name: str) -> str:
    return re.sub(r"[^\w.+-]+", "_", name).strip("._") or "datei"


def _number(text: str) -> int:
    return int(text.lstrip("$"), 16) if text.startswith("$") else int(text, 0)


def _files(paths: list[Path], tmp: Path) -> list[Path]:
    return media.unpack_all(paths, tmp)


def cmd_info(a) -> None:
    with tempfile.TemporaryDirectory() as t:
        for p in _files(a.medien, Path(t)):
            title, entries = media.read(p)
            print(f'{p.name}: "{title}"')
            for e in entries:
                at = f"${e.start:04X}-${e.start + len(e.data) - 3:04X}" if e.start is not None else ""
                print(f"  {e.blocks:4} {e.kind}  {e.name:<18} {at}")


def cmd_extract(a) -> None:
    a.o.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as t:
        disks = _files(a.medien, Path(t))
        for p in disks:
            _, entries = media.read(p)
            folder = a.o / _safe(p.stem) if len(disks) > 1 else a.o
            folder.mkdir(exist_ok=True)
            for i, e in enumerate(entries):
                name = f"{i:02}_{_safe(e.name)}"
                (folder / f"{name}.{e.kind}").write_bytes(e.data)
                if e.kind == "prg" and len(e.data) > 2 and (im := gfx.picture(e.data)):
                    im.save(folder / f"{name}.png")
                    print(f"Bild: {folder / name}.png")
            print(f"{len(entries)} Dateien nach {folder}")


def _memory(path: Path) -> tuple[bytes, int, int]:
    """PRG oder 64-KB-Abbild als vollstaendiger Speicher mit belegtem Bereich"""
    data = path.read_bytes()
    if len(data) == 0x10000:
        return data, 0, 0x10000
    if not 3 <= len(data) <= 0x10002:
        raise media.MediaError(f"{path}: weder PRG noch 64-KB-Abbild")
    at = data[0] | data[1] << 8
    body = data[2:2 + 0x10000 - at]
    return bytes(at) + body + bytes(0x10000 - at - len(body)), at, at + len(body)


def cmd_disasm(a) -> None:
    mem, low, high = _memory(a.datei)
    if a.range:
        low, _, end = a.range.partition("-")
        low, high = _number(low), _number(end) + 1
    starts = [_number(s) for s in a.start]
    if not starts:
        sys_at = disasm.basic_sys(mem)
        starts = [sys_at if sys_at is not None else low]
    text = disasm.listing(mem, low, high, starts)
    if a.o:
        a.o.write_text(text)
        print(f"{a.o}: Einspruenge {', '.join(f'${s:04X}' for s in starts)}")
    else:
        sys.stdout.write(text)


def cmd_gfx(a) -> None:
    mem, _, _ = _memory(a.datei)
    if not a.at:
        for p in gfx.sheets(mem, a.o):
            print(p)
        return
    a.o.mkdir(parents=True, exist_ok=True)
    at = _number(a.at)
    shape = {"zeichen": (1, 8, 32, 8), "sprites": (3, 21, 8, 64)}[a.art]
    p = a.o / f"{at:04x}_{a.art}.png"
    gfx.cells(mem[at:at + a.count * shape[3]], *shape[:3], multi=a.multi).save(p)
    print(p)


def cmd_port(a) -> None:
    out = a.o or Path("out/port") / _safe(a.medien[0].stem)
    exe = port.port(a.medien, out, a.input, a.frames, a.play, a.roms, measure=not a.translate)
    print(f"Programm: {exe}\nC-Quelltext: {out / 'src'}")


def cmd_snapshot(a) -> None:
    """Laesst das Spiel laufen und legt Speicher, Bild und Listing des entpackten Zustands ab."""
    ghidra = decompile.find_ghidra(a.ghidra) if a.c else None
    a.o.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as t:
        exe = Path(t) / "c64"
        port.build(exe, [])
        disks = _files(a.medien, Path(t) / "m")
        cmd = [str(exe), *map(str, disks), "--frames", str(a.frames), "--dump", str(a.o / "speicher.bin"), "--shots", t, "--every", str(a.frames),
               "--learn", str(Path(t) / "l.txt")]
        if a.roms:
            cmd += ["--roms", str(a.roms)]
        if a.input:
            cmd += ["--input", str(a.input)]
        r = subprocess.run(cmd, capture_output=True, text=True, env={**os.environ, "XDG_DATA_HOME": t})
        if r.returncode:
            raise port.PortError(r.stderr.strip())
        from PIL import Image
        for p in Path(t).glob("*.ppm"):
            Image.open(p).save(a.o / "bild.png")
        mem = (a.o / "speicher.bin").read_bytes()
        from .recomp import parse
        ran = parse((Path(t) / "l.txt").read_text())
        starts = [x for x, forms in ran.items() if x < 0xFFFD and mem[x:x + 3] in forms]
        (a.o / "code.asm").write_text(disasm.listing(mem, 0x0200, 0x10000, starts))
    gfx.sheets(mem, a.o / "grafik")
    if ghidra:
        print(decompile.decompile(mem, [x for x in starts if x < 0xD000], 0x0200, 0xD000, a.o / "code.c", a.medien[0].name, ghidra) + " in code.c")
    print(f"{a.o}: speicher.bin, code.asm ({len(starts)} gelaufene Befehle), bild.png, grafik/")


def cmd_decompile(a) -> None:
    mem, low, high = _memory(a.datei)
    starts = [_number(s) for s in a.start] or [s if (s := disasm.basic_sys(mem)) is not None else low]
    print(decompile.decompile(mem, starts, low, high, a.o, a.datei.name, decompile.find_ghidra(a.ghidra)) + f" in {a.o}")


def cmd_view(a) -> None:
    mem, low, high = _memory(a.datei)
    a.o.write_text(viewer.build(mem, a.datei.name, low), encoding="utf-8")
    print(f"{a.o}: im Browser oeffnen")


def cmd_flux(a) -> None:
    data = flux.convert(a.datei.read_bytes())
    a.o.write_bytes(data)
    print(f"{a.o}: {sum(1 for i in range(84) if data[12 + 4 * i:16 + 4 * i] != bytes(4))} Spuren")


def cmd_pack(a) -> None:
    if a.auto:
        n, scale = pack.automatic(a.mitschriften, a.o)
    elif a.hd:
        n, scale = pack.build(a.orig or a.hd.parent / "orig", a.hd, a.o)
    else:
        n = pack.extract(a.mitschriften, a.o / "orig")
        pack.upscale(a.o / "orig", a.o / "hd")
        print(f"{n} Grafiken in {a.o / 'orig'}, vergroesserte Fassungen zum Bearbeiten in {a.o / 'hd'}")
        return
    print(f"{a.o}: {n} Grafiken, {scale}fach")


def cmd_mod(a) -> None:
    root = a.ordner.resolve()
    with tempfile.TemporaryDirectory() as t:
        if a.medium:
            for line in mod.create(root, _files(a.medium, Path(t)), a.changed, a.name, a.info):
                print(line)
        elif a.changed or not (root / "mod.txt").is_file():
            raise ValueError("--medium ORIGINAL fehlt")
    if a.zip:
        print(mod.pack(root))


def cmd_gui(a) -> None:
    try:
        from . import gui
    except ImportError as e:
        raise port.PortError(str(e)) from e
    raise SystemExit(gui.main(a.medien, a.ordner))


def cmd_sound(a) -> None:
    sound.export(a.medien, a.o, a.frames, a.input, a.play, a.roms, a.sid == "8580", a.stems, a.length)


def cmd_bundle(a) -> None:
    exe = port.bundle(a.medien, a.learned, a.o, a.roms, [*shlex.split(a.options), *a.optionen], a.profile, a.pack, a.demo, target=a.target)
    print(f"{exe}: {exe.stat().st_size / 1e6:.1f} MB. Enthaelt Spiel und ROMs, nicht weitergeben.")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="c64decomp", description="C64-Disketten zerlegen und Spiele nach C uebersetzen")
    sub = ap.add_subparsers(dest="cmd", required=True)

    def add(name: str, run, text: str, many: bool = True):
        p = sub.add_parser(name, help=text, description=text)
        p.set_defaults(run=run)
        if many:
            p.add_argument("medien", nargs="+", type=Path, help="D64, G64, T64, PRG, RP9 oder ZIP")
        else:
            p.add_argument("datei", type=Path, help="PRG oder 64-KB-Speicherabbild")
        return p

    add("info", cmd_info, "Inhalt anzeigen")
    p = add("extract", cmd_extract, "Dateien herausholen, bekannte Bilder als PNG")
    p.add_argument("-o", type=Path, required=True)
    p = add("disasm", cmd_disasm, "Assembler-Listing", False)
    p.add_argument("--start", action="append", default=[], help="Einsprung, etwa $0810; mehrfach moeglich")
    p.add_argument("--range", help="Bereich, etwa $0800-$CFFF")
    p.add_argument("-o", type=Path)
    p = add("gfx", cmd_gfx, "Zeichen und Sprites als PNG-Boegen", False)
    p.add_argument("-o", type=Path, required=True)
    p.add_argument("--at", help="nur ab dieser Adresse")
    p.add_argument("--art", choices=("zeichen", "sprites"), default="sprites")
    p.add_argument("--count", type=int, default=64)
    p.add_argument("--multi", action="store_true", help="mehrfarbig")
    p = add("snapshot", cmd_snapshot, "Spiel laufen lassen und den entpackten Speicher zerlegen")
    p.add_argument("-o", type=Path, required=True)
    p.add_argument("--frames", type=int, default=1500, help="50 Bilder sind eine Sekunde")
    p.add_argument("--input", type=Path)
    p.add_argument("--roms", type=Path)
    p.add_argument("--c", action="store_true", help="auch Pseudo-C mit Ghidra")
    p.add_argument("--ghidra", type=Path, help="Ghidra-Ordner")
    p = add("decompile", cmd_decompile, "Pseudo-C mit Ghidra", False)
    p.add_argument("--start", action="append", default=[], help="Einsprung, etwa $0810; mehrfach moeglich")
    p.add_argument("-o", type=Path, required=True)
    p.add_argument("--ghidra", type=Path, help="Ghidra-Ordner")
    p = add("view", cmd_view, "HTML-Seite zum Suchen von Grafik im Speicher", False)
    p.add_argument("-o", type=Path, required=True)
    p = add("flux", cmd_flux, "Rohabtastung (.scp) in G64 umwandeln", False)
    p.add_argument("-o", type=Path, required=True)
    p = sub.add_parser("pack", help="Grafikpaket aus einer Mitschrift (--dump-gfx) bauen")
    p.set_defaults(run=cmd_pack)
    p.add_argument("mitschriften", nargs="*", type=Path)
    p.add_argument("-o", type=Path, required=True, help="Ordner fuer die Bilder, mit --auto oder --hd die Paketdatei")
    p.add_argument("--auto", action="store_true", help="automatisch vergroessern und gleich packen")
    p.add_argument("--hd", type=Path, help="Ordner mit bearbeiteten Bildern packen")
    p.add_argument("--orig", type=Path, help="Ordner der Originale (sonst neben --hd)")
    p = sub.add_parser("mod", help="Mod fuer ein Spiel anlegen und als ZIP packen")
    p.set_defaults(run=cmd_mod)
    p.add_argument("ordner", type=Path)
    p.add_argument("--medium", action="append", default=[], type=Path, help="Original, bei mehreren in der Reihenfolge des Spiels")
    p.add_argument("--changed", action="append", default=[], type=Path, help="geaenderte Fassung dazu (gleiche Reihenfolge)")
    p.add_argument("--name", help="Anzeigename")
    p.add_argument("--info", help="Beschreibung in einem Satz")
    p.add_argument("--zip", action="store_true", help="ZIP zum Weitergeben schreiben")
    p = sub.add_parser("gui", help="grafische Oberflaeche")
    p.set_defaults(run=cmd_gui)
    p.add_argument("--ordner", type=Path, help="Projektordner, sonst der zuletzt benutzte")
    p.add_argument("medien", nargs="*", type=Path)
    p = add("sound", cmd_sound, "Musik und Klaenge als SID, WAV und MIDI")
    p.add_argument("-o", type=Path, required=True)
    p.add_argument("--play", action="store_true", help="selbst spielen; alles Gehoerte wird ausgegeben")
    p.add_argument("--input", type=Path, help="Eingabeskript")
    p.add_argument("--frames", type=int, default=6000, help="50 Bilder sind eine Sekunde")
    p.add_argument("--length", type=float, default=300, help="hoechstens so viele Sekunden je Lied")
    p.add_argument("--stems", action="store_true", help="auch jede Stimme einzeln als WAV")
    p.add_argument("--sid", choices=("6581", "8580"), default="6581")
    p.add_argument("--roms", type=Path)
    p = add("port", cmd_port, "Spiel messen und nach C uebersetzen")
    p.add_argument("-o", type=Path)
    how = p.add_mutually_exclusive_group()
    how.add_argument("--play", action="store_true", help="selbst spielen, dabei wird gelernt")
    how.add_argument("--translate", action="store_true", help="nicht spielen, nur uebersetzen, was schon gelernt ist")
    p.add_argument("--input", type=Path, action="append", default=[], help="Eingabeskript")
    p.add_argument("--frames", type=int, default=3000)
    p.add_argument("--roms", type=Path)
    p = add("bundle", cmd_bundle, "alles in eine Programmdatei packen")
    p.add_argument("--learned", type=Path, required=True, help="Ordner von 'port'")
    p.add_argument("-o", type=Path, required=True)
    p.add_argument("--roms", type=Path)
    p.add_argument("--profile", type=Path, help="sonst das mitgelieferte, wenn es eins gibt")
    p.add_argument("--pack", type=Path, help="Grafikpaket")
    p.add_argument("--demo", type=Path, help="Eingabeskript fuer die Vorfuehrung hinter dem Startmenue")
    p.add_argument("--target", choices=sorted(targets.TARGETS), help="fuer ein anderes Geraet: pi (Raspberry Pi, 32 Bit), rg350 (RG350M, OpenDingux), switch (Homebrew)")
    p.add_argument("--options", default="", help="Startoptionen in einem Wort, etwa --options='--hd 4 --aa 8'")
    p.add_argument("--optionen", nargs=argparse.REMAINDER, default=[], help="Startoptionen fuer das Programm (als Letztes)")
    a = ap.parse_args(argv)
    try:
        a.run(a)
    except (media.MediaError, port.PortError, targets.TargetError, decompile.GhidraError, flux.FluxError, pack.PackError, OSError, ValueError) as e:
        print(f"Fehler: {e}", file=sys.stderr)
        return 1
    except BrokenPipeError:
        return 0
    return 0
