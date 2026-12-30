"""Uebergibt Maschinencode an Ghidra (ohne Fenster) und erhaelt Pseudo-C."""
from __future__ import annotations

import os
import shutil
import subprocess
import tempfile
from collections.abc import Iterable
from pathlib import Path

from .disasm import HARDWARE, KERNAL, flow, target
from .mos import LENGTH, OPS


class GhidraError(Exception):
    pass


def find_ghidra(explicit: Path | None = None) -> Path:
    """Ghidra-Ordner: Option, GHIDRA_INSTALL_DIR, .tools/ im Projekt oder daneben in amiga-decomp, /opt, PATH"""
    here = Path(__file__).resolve().parent.parent / ".tools"
    beside = here.parent.parent / "amiga-decomp" / ".tools"
    for c in [explicit] if explicit else [os.environ.get("GHIDRA_INSTALL_DIR"), *sorted(here.glob("ghidra_*"), reverse=True), *sorted(beside.glob("ghidra_*"), reverse=True), "/opt/ghidra"]:
        if c and (Path(c) / "support" / "analyzeHeadless").is_file():
            return Path(c)
    if not explicit and (exe := shutil.which("analyzeHeadless")):
        return Path(exe).resolve().parent.parent
    raise GhidraError("Ghidra nicht gefunden. Mit --ghidra oder GHIDRA_INSTALL_DIR angeben.")


def functions(mem: bytes, starts: Iterable[int], low: int, high: int) -> tuple[list[int], set[int]]:
    """Unterprogramme (Einspruenge und JSR-Ziele) und alle erreichbaren Befehle"""
    starts = [s for s in starts if low <= s < high]
    code = flow(mem, starts, low, high)
    calls = {target(a, mem[a:a + LENGTH[mem[a]]]) for a in code if OPS[mem[a]][0] == "JSR"}
    return sorted(c for c in calls | set(starts) if c in code), code


def decompile(mem: bytes, starts: Iterable[int], low: int, high: int, out: Path, title: str, ghidra: Path) -> str:
    funcs, code = functions(mem, starts, low, high)
    if not funcs:
        raise GhidraError("kein Code ab diesen Einspruengen")
    with tempfile.TemporaryDirectory(prefix="c64decomp-") as t:
        tmp = Path(t)
        (tmp / "speicher.bin").write_bytes(mem)
        (tmp / "code.txt").write_text("\n".join(
            [f"i {a:x}" for a in sorted(code)] + [f"f {a:x}" for a in funcs]
            + [f"n {a:x} {n}" for a, n in {**HARDWARE, **KERNAL}.items()]))
        scripts = tmp / "scripts"                    # kopieren, damit Ghidra nichts im Paketordner ablegt
        scripts.mkdir()
        shutil.copy(Path(__file__).parent / "ghidra" / "C64Decompile.java", scripts)
        part = tmp / "aus.c"
        r = subprocess.run([str(ghidra / "support" / "analyzeHeadless"), str(tmp), "c64decomp", "-import", str(tmp / "speicher.bin"), "-loader", "BinaryLoader",
                            "-processor", "6502:LE:16:default", "-noanalysis", "-scriptPath", str(scripts), "-postScript", "C64Decompile.java",
                            str(tmp / "code.txt"), str(part)], capture_output=True, text=True, errors="replace")
        status = [z[z.index("C64DECOMP"):] for z in (r.stdout + r.stderr).splitlines() if "C64DECOMP" in z]
        if not status or not part.is_file():
            raise GhidraError("Ghidra lieferte kein Ergebnis:\n" + "\n".join((r.stdout + r.stderr).splitlines()[-25:]))
        out.write_text(f"/* {title}\n *\n * Pseudo-C aus Ghidra, zum Lesen gedacht und nicht direkt kompilierbar.\n"
                       " * BORDER, SID1_FREQ_LO usw. sind Hardware-Register, CHROUT, LOAD usw. Aufrufe des KERNAL. */\n\n" + part.read_text())
    return status[-1].removeprefix("C64DECOMP ").split("(")[0].strip()
