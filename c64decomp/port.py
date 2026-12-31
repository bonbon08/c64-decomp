"""Baut aus einer Diskette ein Linux-Programm: messen, uebersetzen, neu bauen."""
from __future__ import annotations

import hashlib
import os
import shutil
import subprocess
import tarfile
import tempfile
import threading
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from . import explore, media, mos, recomp, targets

RUNTIME = Path(__file__).parent / "runtime"
CACHE = Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache")) / "c64decomp"
SOURCES = ["vic.c", "cia.c", "sid.c", "sound.c", "drive.c", "machine.c", "recomp.c", "script.c", "profile.c", "video.c", "pack.c",
           "input.c", "menu.c", "net.c", "learn.c", "zip.c", "mods.c", "saves.c", "platform.c", "oldsdl.c", "window.c", "record.c", "record_game.c", "perf.c", "main.c"]
TRANSLATOR = ["__init__.py", "nachbau.py", "explore.py", "recomp.py", "disasm.py", "mos.py"]     # traegt jedes Programm in sich, siehe nachbau.py
ROMS = {"basic.rom": ("C64/basic-901226-01.bin", "C64/basic", "c-64-basic.rom"),
        "kernal.rom": ("C64/kernal-901227-03.bin", "C64/kernal", "c-64-kernal.rom"),
        "char.rom": ("C64/chargen-901225-01.bin", "C64/chargen", "c-64-chargen.rom"),
        "drive.rom": ("DRIVES/dos1541-325302-01+901229-05.bin", "DRIVES/dos1541", "c-1541.rom")}


PROFILES = Path(__file__).parent / "profiles"
DEMOS = Path(__file__).parent / "demos"


class PortError(Exception):
    pass


def _tool(*names: str) -> str:
    for n in names:
        if p := shutil.which(n):
            return p
    raise PortError(f"{names[0]} fehlt")


def _write(path: Path, text: str) -> None:
    """Schreibt in einem Zug, damit gleichzeitige Laeufe nie halbe Dateien sehen"""
    tmp = path.with_name(f"{path.name}.{os.getpid()}.{threading.get_ident()}")
    tmp.write_text(text)
    tmp.replace(path)


def find_roms(folder: Path | None = None) -> dict[str, Path]:
    for base in [folder] if folder else [Path("/usr/share/vice"), Path("/usr/lib/vice"), Path("/usr/local/share/vice")]:
        got = {name: p for name, others in ROMS.items() for p in [next((base / o for o in (name, *others) if (base / o).is_file()), None)] if p}
        if len(got) == len(ROMS):
            return got
    raise PortError("C64-ROMs nicht gefunden: VICE installieren oder --roms ORDNER angeben (basic.rom, kernal.rom, char.rom, drive.rom)")


def compile_all(units: dict[str, str], flags: list[str], jobs: int = 3, tools: list[str] | None = None) -> list[Path]:
    """Uebersetzt C-Quellen parallel; unveraenderte Dateien kommen aus dem Cache."""
    cc = tools or [_tool("gcc", "clang")]
    CACHE.mkdir(parents=True, exist_ok=True)
    generated = {"mos_cases.h": mos.interpreter_cases(), "mos_cycles.h": mos.cycle_table()}
    common = "".join([*(p.read_text() for p in sorted(RUNTIME.glob("*.h"))), *generated.values()])
    inc = CACHE / f"inc-{hashlib.sha256(common.encode()).hexdigest()[:16]}"
    inc.mkdir(exist_ok=True)
    for name, text in generated.items():
        if not (inc / name).exists():
            _write(inc / name, text)

    def one(item: tuple[str, str]) -> Path:
        name, text = item
        opt = ["-O1"] if name.startswith("code") else ["-O3"]
        key = hashlib.sha256("\0".join([*cc, *flags, *opt, common, text]).encode()).hexdigest()[:24]
        obj = CACHE / f"{key}.o"
        if not obj.exists():
            tmp = CACHE / f"{key}.{os.getpid()}.{threading.get_ident()}.o"
            r = subprocess.run([*cc, *opt, "-w", *flags, f"-I{RUNTIME}", f"-I{inc}", "-xc", "-", "-c", "-o", str(tmp)], input=text, text=True, capture_output=True)
            if r.returncode:
                raise PortError(f"{name}: {r.stderr[:3000]}")
            tmp.replace(obj)
        return obj

    with ThreadPoolExecutor(jobs) as pool:
        return list(pool.map(one, units.items()))


def _embed_source(files: dict[str, Path], args: list[str], ids: dict[str, str]) -> str:
    """C-Datei mit eingebauten Dateien (.incbin), dem Uebersetzer fuers Weiterlernen, Startoptionen und Kennungen."""
    def text(s: str) -> str:
        return '"' + "".join(chr(b) if 32 <= b < 127 and b not in b'"\\\\?' else f"\\{b:03o}" for b in s.encode()) + '"'

    out = ['#include "recomp.h"']

    def table(kind: str, items: dict[str, Path]) -> None:
        rows = []
        for i, (name, path) in enumerate(items.items()):
            real = str(path.resolve())
            if any(c in real for c in '"\\\n'):
                raise PortError(f"Pfad mit Sonderzeichen: {real}")
            out.append(f"/* {hashlib.sha256(path.read_bytes()).hexdigest()} */")   # Inhalt gehoert zum Cache-Schluessel
            asm = f'.section .rodata\n.balign 16\n{kind}{i}:\n.incbin "{real}"\n{kind}{i}_end:\n.byte 0\n.previous\n'
            out.append(f"__asm__({text(asm)}); extern const u8 {kind}{i}[], {kind}{i}_end[];")
            rows.append(f"{{{text(name)}, {kind}{i}, {kind}{i}_end}}, ")
        out.append(f"const Embedded {kind}[] = {{{''.join(rows)}{{0, 0, 0}}}};")
    table("embedded", files)
    table("tools", {f"c64decomp/{n}": RUNTIME.parent / n for n in TRANSLATOR} | {n: RUNTIME / n for n in ("translated.h", "cpu.h", "c64.h", "recomp.h")})
    out.append(f"const char *const embedded_args[] = {{{''.join(text(a) + ', ' for a in args)}0}};")
    out += [f"const unsigned long long {name} = 0x{value}ull;" for name, value in ids.items()]
    return "\n".join(out) + "\n"


SDL_VERSION = "2.32.10"
SDL_SHA256 = "5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165"


def static_sdl(log=print) -> Path:
    """Baut SDL2 einmalig als statische Bibliothek in den Cache und liefert dessen sdl2-config."""
    root = CACHE / f"sdl2-{SDL_VERSION}"
    config = root / "bin" / "sdl2-config"
    if config.exists():
        return config
    cmake = _tool("cmake")
    work = CACHE / f"sdl2-bau.{os.getpid()}"
    work.mkdir(parents=True)
    try:
        log(f"Lade und baue SDL {SDL_VERSION} (nur beim ersten Mal) ...")
        url = f"https://github.com/libsdl-org/SDL/releases/download/release-{SDL_VERSION}/SDL2-{SDL_VERSION}.tar.gz"
        try:
            with urllib.request.urlopen(url, timeout=60) as r:
                data = r.read()
        except OSError as e:
            raise PortError(f"SDL nicht ladbar: {e}") from e
        if hashlib.sha256(data).hexdigest() != SDL_SHA256:
            raise PortError("SDL-Archiv hat die falsche Pruefsumme")
        (work / "sdl.tar.gz").write_bytes(data)
        with tarfile.open(work / "sdl.tar.gz") as t:
            t.extractall(work, filter="data")
        for cmd in ([cmake, "-S", str(work / f"SDL2-{SDL_VERSION}"), "-B", str(work / "b"), "-DCMAKE_BUILD_TYPE=Release",
                     "-DSDL_SHARED=OFF", "-DSDL_STATIC=ON", "-DSDL_TEST=OFF", f"-DCMAKE_INSTALL_PREFIX={root}"],
                    [cmake, "--build", str(work / "b"), "-j", str(max(1, (os.cpu_count() or 2) // 2))],
                    [cmake, "--install", str(work / "b")]):
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode:
                raise PortError(f"SDL-Bau: {(r.stdout + r.stderr)[-3000:]}")
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return config


def learned_layers(folder: Path, log=print) -> list[recomp.Layer]:
    """Ausgefuehrtes zuerst, dann was sich in den Speicherabbildern noch an Code findet."""
    text = "".join(p.read_text() for p in sorted(folder.glob("*.txt")))
    images = sorted(folder.glob("*.ram"))
    layers = recomp.load_trace(text)
    if images:
        more = recomp.load_trace(explore.explore(text, images))
        log(f"{sum(len(x.insns) for x in layers)} Befehle ausgefuehrt, {sum(len(x.insns) for x in more)} weitere im Speicher gefunden")
        layers += more
    return layers


def build(exe: Path, layers: list[recomp.Layer], embed: tuple[dict[str, Path], list[str]] | None = None, sdl_config: Path | None = None,
          target: targets.Target | None = None, title: str = "") -> recomp.Translator:
    tr = recomp.Translator()
    for lay in layers:
        tr.add(lay)
    sdl = [] if target else subprocess.run([str(sdl_config), "--cflags", "--static-libs"] if sdl_config else [_tool("sdl2-config"), "--cflags", "--libs"],
                         capture_output=True, text=True, check=True).stdout.split()
    units = {n: (RUNTIME / n).read_text() for n in SOURCES}
    code = tr.units()
    units |= code
    common = "".join(p.read_text() for p in sorted(RUNTIME.glob("*.[ch]"))) + mos.interpreter_cases()
    ids = {"runtime_id": hashlib.sha256(common.encode()).hexdigest()[:16],
           "build_id": hashlib.sha256("\0".join([*code.values(), *((RUNTIME / h).read_text() for h in ("translated.h", "cpu.h", "c64.h", "recomp.h"))]).encode()).hexdigest()[:16]}
    units["embed.c"] = _embed_source(*(embed or ({}, [])), ids)
    exe.parent.mkdir(parents=True, exist_ok=True)
    if embed is None and tr.chunks:
        src = exe.parent / "src"
        src.mkdir(exist_ok=True)
        for old in src.glob("code*.c"):
            old.unlink()
        for name, text in code.items():
            (src / name).write_text(text)
    objs = compile_all(units, target.cflags if target else [f for f in sdl if f[:2] in ("-I", "-D")], tools=target.cc if target else None)
    tmp = exe.with_name(f".{exe.name}.{os.getpid()}")       # ein laufendes Spiel nicht ueberschreiben
    if target:
        r = subprocess.run([*target.cc, "-s", *([] if "-DNO_LEARN=1" in target.cflags else ["-rdynamic"]), "-o", str(tmp), *map(str, objs), *target.libs],
                           capture_output=True, text=True, env={**os.environ, **target.env})
        if r.returncode:
            raise PortError(f"{target.name}: {r.stderr[-3000:]}")
        target.finish(tmp, exe, title)
        return tr
    r = subprocess.run([_tool("gcc", "clang"), *(["-s"] if embed else []), "-rdynamic", "-o", str(tmp), *map(str, objs),
                        *[f for f in sdl if f[:2] not in ("-I", "-D")], "-lm", "-lpthread", "-ldl"], capture_output=True, text=True)
    if r.returncode:
        raise PortError(r.stderr[-3000:])
    tmp.replace(exe)
    return tr


def remember(disks: list[Path], folder: Path) -> None:
    """Damit das Programm sein Spiel auch ohne Angabe findet (Doppelklick): Namen in der richtigen Reihenfolge neben dem Programm"""
    folder.mkdir(parents=True, exist_ok=True)
    names = []
    for d in disks:
        if d.resolve().parent != folder.resolve():
            data = d.read_bytes()
            name = f"{hashlib.sha256(data).hexdigest()[:8]}_{d.name}"
            if not (folder / name).exists():
                (folder / name).write_bytes(data)
            names.append(name)
        else:
            names.append(d.name)
    (folder / "liste.txt").write_text("".join(f"{n}\n" for n in names), encoding="utf-8")


def port(files: list[Path], out: Path, inputs: list[Path], frames: int, play: bool, roms: Path | None = None, args: list[str] = [], log=print,
         measure: bool = True) -> Path:
    """Messlaeufe mit dem Interpreter, danach Uebersetzung. Weitere Aufrufe ergaenzen das Gelernte. measure=False: nur uebersetzen, was schon bekannt ist"""
    learn = out / "learn"
    learn.mkdir(parents=True, exist_ok=True)
    disks = media.unpack_all(files, out / "medien")
    remember(disks, out / "medien")
    exe = out / files[0].stem.replace(" ", "_")

    def translate() -> Path:
        tr = build(exe, learned_layers(learn, log))
        log(f"{tr.count} Befehle in {len(tr.chunks)} C-Funktionen uebersetzt, {tr.skipped} bleiben beim Interpreter")
        return exe

    if not measure:
        return translate()
    build(exe, learned_layers(learn, log))
    base = [str(exe.resolve()), *(str(d.resolve()) for d in disks), *(["--roms", str(roms.resolve())] if roms else []), *args]
    n = len(list(learn.glob("*.txt")))
    runs = [["--frames", str(frames), "--input", str(i.resolve())] for i in inputs]
    if play:
        runs.append([])
    elif not inputs:
        runs.append(["--frames", str(frames)])

    def one(item: tuple[int, list[str]]) -> tuple[int, str]:
        i, extra = item
        with tempfile.TemporaryDirectory() as tmp:             # Messlaeufe sollen echte Spielstaende weder lesen noch aendern
            r = subprocess.run([*base, "--learn", str((learn / f"{i:03}.txt").resolve()), *extra], capture_output=True, text=True,
                               env={**os.environ, "XDG_DATA_HOME": tmp} if extra else None)
        return r.returncode, r.stdout + r.stderr

    with ThreadPoolExecutor(2) as pool:
        for code, text in pool.map(one, enumerate(runs, n)):
            log(text.strip())
            if code:
                raise PortError(f"Messlauf mit Rueckgabewert {code} beendet")
    return translate()


def disk_id(path: Path) -> str:
    """Kennung wie in der Laufzeit; so heissen auch die Spielstaende."""
    h = 1469598103934665603
    for b in path.read_bytes():
        h = (h ^ b) * 1099511628211 & 0xFFFFFFFFFFFFFFFF
    return f"{h:016x}"


def profile_for(disk: Path) -> Path | None:
    """Mitgeliefertes Profil, das dieses Medium nennt (Zeilen "id KENNUNG")"""
    profiles = {p: [z.split()[1] for z in p.read_text(encoding="utf-8").splitlines() if z.startswith("id ")] for p in sorted(PROFILES.glob("*.txt"))}
    want = disk_id(disk) if any(profiles.values()) else ""
    return next((p for p, ids in profiles.items() if want in ids), None)


def demo_for(disk: Path, profile: Path | None) -> tuple[Path, int] | None:
    """Eingabeskript der Vorfuehrung hinter dem Startmenue und das Bild, ab dem sie laeuft ("N start")"""
    if not any(DEMOS.glob("*.txt")):
        return None
    for name in (disk_id(disk), profile.stem if profile else ""):
        p = DEMOS / f"{name}.txt"
        if name and p.is_file():
            start = [int(z.split()[0]) for z in p.read_text().splitlines() if z.split()[1:] == ["start"]]
            return p, start[0] if start else 0
    return None


def title(profile: Path | None, media: Path) -> str:
    """Name des Spiels aus dem Profil, sonst der Dateiname."""
    for z in profile.read_text(encoding="utf-8").splitlines() if profile else []:
        if z.startswith("name "):
            return z[5:].strip()
    return media.stem


def bundle(files: list[Path], learned: Path, exe: Path, roms: Path | None, args: list[str], profile: Path | None = None, pack: Path | None = None,
           demo: Path | None = None, log=print, target: str | None = None) -> Path:
    """Eine einzige Programmdatei mit Diskette, ROMs, Profil, Grafikpaket, Vorfuehrung, Startoptionen und SDL.
    Fuer ein anderes Geraet spielt eine Fassung fuer diesen PC den Anfang der Vorfuehrung; der Speicherstand ist ueberall gleich aufgebaut."""
    if not list((learned / "learn").glob("*.txt")):
        raise PortError(f"{learned}/learn enthaelt keine Messlaeufe; zuerst 'c64decomp port' ausfuehren")
    device = targets.TARGETS[target](log) if target else None
    if device and exe.suffix != device.suffix:
        exe = exe.with_name(exe.name + device.suffix)
    disks = media.unpack_all(files, learned / "medien")
    inside = {f"@/{i}_{d.name}": d for i, d in enumerate(disks, 1)}
    opts = [*inside, "--roms", "@/roms"]
    inside |= {f"@/roms/{n}": p for n, p in find_roms(roms).items()}
    profile = profile or profile_for(disks[0])
    for option, path in (("--profile", profile), ("--pack", pack)):
        if path:
            inside[f"@/{option[2:]}"] = path
            opts += [option, f"@/{option[2:]}"]
    layers, name = learned_layers(learned / "learn", log), title(profile, files[0])
    show = (demo, next((int(z.split()[0]) for z in demo.read_text().splitlines() if z.split()[1:] == ["start"]), 0)) if demo else demo_for(disks[0], profile)
    exe.parent.mkdir(parents=True, exist_ok=True)

    def make(to: Path, dev: targets.Target | None) -> None:
        build(to, layers, (inside, [*opts, *args]), None if dev else static_sdl(log), dev, name)
    with tempfile.TemporaryDirectory(dir=exe.parent, prefix=".bau") as tmp:
        if show:
            script, start = show
            if start:
                here, state = Path(tmp) / "spiel" if device else exe, Path(tmp) / "anfang.state"
                make(here, None)
                log(f"Vorfuehrung: spiele bis Bild {start}")
                r = subprocess.run([str(here.resolve()), "--frames", str(start), "--input", str(script.resolve()), "--save-state", str(state)], capture_output=True, text=True,
                                   env={**os.environ, "XDG_DATA_HOME": tmp})
                if r.returncode or not state.is_file():
                    raise PortError(f"Vorfuehrung: {(r.stdout + r.stderr)[-500:]}")
                inside["@/demo/anfang.state"] = state
                opts += ["--demo-state", "@/demo/anfang.state"]
            inside["@/demo/eingabe.txt"] = script
            opts += ["--demo-input", "@/demo/eingabe.txt"]
        make(exe, device)
    return exe
