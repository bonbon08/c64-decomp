"""Statischer Uebersetzer: 6510-Maschinencode nach C.

Eingabe ist das Protokoll der Laufzeit (Adresse und drei Bytes je ausgefuehrtem Befehl). Ein uebersetztes Stueck
gilt zur Laufzeit nur, solange der Speicher noch genau diese Bytes enthaelt; sonst uebernimmt der Interpreter.
Nachgeladener und selbstveraendernder Code braucht so keine Sonderfaelle.
"""
from __future__ import annotations

import re
from dataclasses import dataclass, field

from .disasm import text_of
from .mos import ENDS, LENGTH, OPS, Known, emit

MAX_CHUNK = 250                 # Befehle je C-Funktion, haelt den Compiler schnell


@dataclass
class Layer:
    """Eine Fassung des Speichers"""
    mem: dict[int, int] = field(default_factory=dict)
    insns: set[int] = field(default_factory=set)
    variable: set[int] = field(default_factory=set)            # Operandenbytes, die sich zur Laufzeit aendern
    ahead: dict[int, set[int]] = field(default_factory=dict)   # Bytes, die hinter Befehlen gesehen wurden
    alone: set[int] = field(default_factory=set)               # selbstveraendernde Befehle: eigenes Stueck


def parse(text: str) -> dict[int, dict[bytes, None]]:
    seen: dict[int, dict[bytes, None]] = {}
    for line in text.splitlines():
        a, _, b = line.partition(" ")
        if len(b) == 6:
            seen.setdefault(int(a, 16), {})[bytes.fromhex(b)] = None
    return seen


def load_trace(text: str) -> list[Layer]:
    seen = parse(text)
    layers: list[Layer] = []
    for addr in sorted(seen):
        forms: dict[int, list[bytes]] = {}
        for b in seen[addr]:
            forms.setdefault(b[0], []).append(b)
        for op, variants in forms.items():
            if OPS[op][0] == "JAM":
                continue
            size = LENGTH[op]
            data = variants[0][:size]
            var = {addr + i for i in range(1, size) if len({v[i] for v in variants}) > 1}
            best, rank = None, -1
            for lay in layers:
                if any(lay.mem.get(addr + i, v) != v and not (i and addr + i in var) for i, v in enumerate(data)):
                    continue
                ahead = [lay.ahead.get(addr + i) for i in range(size)]
                if any(h and data[i] not in h and addr + i not in var for i, h in enumerate(ahead)):
                    continue
                r = sum(1 for h in ahead if h)
                if r > rank:
                    best, rank = lay, r
            if best is None:
                best = Layer()
                layers.append(best)
            for v in variants:
                for i in range(size, 3):
                    best.ahead.setdefault(addr + i, set()).add(v[i])
            best.mem.update(enumerate(data, addr))
            best.insns.add(addr)
            best.variable |= var
    _isolate(layers)
    return layers


def _isolate(layers: list[Layer]) -> None:
    """Hat ein Befehl mehrere Fassungen, seine Nachbarn aber nicht, macht er sonst jedes Mal das ganze Stueck ungueltig."""
    where: dict[int, list[Layer]] = {}
    for lay in layers:
        for a in lay.insns:
            where.setdefault(a, []).append(lay)
    alone: set[int] = set()
    for a, group in where.items():
        if len(group) > 1:
            before = [(lay.mem.get(a - 2), lay.mem.get(a - 1)) for lay in group]
            after = [lay.ahead.get(a + 3) or set() for lay in group]
            # die anderen Fassungen sind meist Einzelstuecke ohne eigene Nachbarn
            if any(b == (None, None) for b in before) or len(set(before)) < len(before) or any(x & y for i, x in enumerate(after) for y in after[:i]):
                alone.add(a)
    for lay in layers:
        lay.alone = alone


class Translator:
    def __init__(self) -> None:
        self.code: list[str] = []
        self.chunks: list[str] = []
        self.entries: list[str] = []
        self.count = self.skipped = 0

    def add(self, layer: Layer) -> None:
        run: list[int] = []
        end = -1
        for a in sorted(layer.insns):
            op = layer.mem[a]
            stop = a + LENGTH[op]
            # Ein Befehl darf nicht ueber eine 4-KB-Grenze reichen: dahinter kann anderer Speicher eingeblendet sein
            if a < end or a in layer.variable or a >> 12 != stop - 1 >> 12 or a & 0xFFFF < 2:
                self.skipped += 1
                continue
            if run and (a != end or len(run) >= MAX_CHUNK or a & 0xFFF == 0 or a in layer.alone or run[-1] in layer.alone):
                self._chunk(layer, run)
                run = []
            run.append(a)
            end = stop
        if run:
            self._chunk(layer, run)

    def _chunk(self, layer: Layer, run: list[int]) -> None:
        n, high, inside = len(self.chunks), run[0] & 0x10000, set(run)
        body = []
        for i, a in enumerate(run):
            op = layer.mem[a]
            data = bytes(layer.mem[a + k] for k in range(LENGTH[op]))
            out = " ".join(s for s in emit(op, Known(a & 0xFFFF, data, {v & 0xFFFF for v in layer.variable if a <= v < a + 3})) if s)

            def go(m: re.Match) -> str:
                t = int(m.group(1), 16)
                return f"GOTO({t:#x}, L{t:x});" if t | high in inside else f"c->pc = {t:#x}; return;"
            out = re.sub(r"@(0x[0-9a-f]+)@", go, out)
            body.append(f"L{a & 0xFFFF:x}: TA({a & 0xFFFF:#x}); {out} /* {text_of(a & 0xFFFF, data)} */")
        last = run[-1]
        end = last + LENGTH[layer.mem[last]]
        if OPS[layer.mem[last]][0] not in ENDS:
            body.append(f"c->pc = {end & 0xFFFF:#x};")
        cases = " ".join(f"case {a & 0xFFFF:#x}: goto L{a & 0xFFFF:x};" for a in run)
        self.code.append(f"void f{n}(Cpu *c) {{ /* {run[0]:x}-{end:x} */\nu16 ea, base; u8 lo, v;\nswitch (c->pc) {{ {cases} default: return; }}\n"
                         + "\n".join(body) + "\n}\n"
                         + f"const u8 b{n}[] = {{{','.join(str(layer.mem[a]) for a in range(run[0], end))}}};\n"
                         + f"const u16 v{n}[] = {{{','.join(map(str, [*sorted(a - run[0] for a in range(run[0], end) if a in layer.variable), 0xFFFF]))}}};")
        self.chunks.append(f"{{{run[0]:#x},{end:#x},f{n},b{n},v{n}}}")
        self.entries += [f"{{{a:#x},{n}}}" for a in run]
        self.count += len(run)

    def units(self, size: int = 400_000) -> dict[str, str]:
        """Die Quelle in Stuecken, die sich gleichzeitig uebersetzen lassen."""
        head = '/* Automatisch uebersetzt von c64decomp, nicht bearbeiten */\n#include "translated.h"\n'
        parts: list[list[str]] = [[]]
        length = 0
        for text in self.code:
            if length > size:
                parts.append([])
                length = 0
            parts[-1].append(text)
            length += len(text)
        out = {f"code{i}.c": head + "\n".join(p) + "\n" for i, p in enumerate(parts) if p}
        out["code.c"] = "\n".join([
            '#include "recomp.h"', *(f"void f{n}(Cpu *c); extern const u8 b{n}[]; extern const u16 v{n}[];" for n in range(len(self.chunks))),
            "const Chunk chunks[] = {" + ",\n".join([*self.chunks, "{0,0,0,0,0}"]) + "};", f"const int n_chunks = {len(self.chunks)};",
            "const Entry entries[] = {" + ",".join([*self.entries, "{0,0}"]) + "};", f"const int n_entries = {len(self.entries)};", ""])
        return out
