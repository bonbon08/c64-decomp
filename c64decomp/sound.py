"""Musik und Klaenge: schneidet SID-Zugriffe mit, findet die Abspielroutine des Spiels und schreibt SID, WAV und MIDI."""
from __future__ import annotations

import math
import os
import struct
import subprocess
import tempfile
import wave
from array import array
from bisect import bisect_left
from collections import Counter
from dataclasses import dataclass, field
from pathlib import Path

from . import media, port

CLOCK, RATE, FRAME = 985248, 48000, 19656
WINDOW = RATE // 50
SNAP = 65536 + 33                        # Abbild: Speicher, A X Y, $00 $01, X Y fuer die Startroutine, SID-Register, P; danach die letzten Aufrufe
CHECK = 10 * CLOCK                      # so viel Musik wird mit dem Original verglichen


# Ohne eigene Eingaben: durch Vorspann, Fragen und Titelbild tippen, dazwischen Zeit zum Zuhoeren
AUTO = """1500 key space
2000 key n
2100 key space
2600 joy2 fire
2610 joy2
2900 key n
3000 key return
3600 key f1
3700 joy2 fire
3710 joy2
4300 key space
4400 joy2 fire
4410 joy2
"""


@dataclass
class Write:
    clk: int
    reg: int
    val: int
    calls: list[tuple[int, int, int]]   # (Routine, Art, Takt beim Aufruf), innerste zuerst; Art 0 JSR, 1 IRQ direkt, 2 IRQ ueber $0314


@dataclass
class Player:
    """Abspielroutine mit Speicherabbild; `init` 0 heisst: spielt den Zustand des Abbilds weiter"""
    play: int
    kind: int
    delta: int
    snap: bytes
    init: int = 0
    songs: list[int] = field(default_factory=lambda: [0])


def read_log(path: Path) -> list[Write]:
    data, at, out = path.read_bytes(), 0, []
    while at + 12 <= len(data):
        clk, reg, val, n = struct.unpack_from("<QBBB", data, at)
        at += 12
        calls = []
        for _ in range(n):
            ago, target, irq = struct.unpack_from("<IH3xB", data, at)
            calls.append((target, irq, clk - ago))
            at += 10
        out.append(Write(clk, reg, val, calls))
    return out


# --- Stuecke im Mitschnitt finden ---
def loud_parts(path: Path, gap: float = 0.5) -> list[tuple[int, int]]:
    """Hoerbare Abschnitte als Takte; `gap` Sekunden Stille trennen"""
    parts: list[list[int]] = []
    with wave.open(str(path)) as w:
        i = 0
        while data := w.readframes(WINDOW):
            s = array("h", data)
            if max(s) - min(s) > 300:
                if parts and i - parts[-1][1] <= gap * 50:
                    parts[-1][1] = i + 1
                else:
                    parts.append([i, i + 1])
            i += 1
    return [(a * WINDOW * CLOCK // RATE, b * WINDOW * CLOCK // RATE) for a, b in parts]


def restarts(log: list[Write]) -> list[int]:
    """Takte, an denen alle SID-Register geloescht werden: dort faengt meist ein neues Stueck an"""
    out, group = [], []
    for w in log:
        if w.val or group and w.clk - group[0].clk > 3000:
            if len({g.reg for g in group}) >= 18 and (not out or group[0].clk - out[-1] > CLOCK // 2):
                out.append(group[0].clk)
            group = []
        if not w.val:
            group.append(w)
    return out


def split(parts: list[tuple[int, int]], cuts: list[int]) -> list[tuple[int, int]]:
    out = []
    for a, b in parts:
        for c in cuts:
            if a + CLOCK // 4 < c < b - CLOCK // 4:
                out.append((a, c))
                a = c
        out.append((a, b))
    return out


# --- Abspielroutine ---
def candidates(log: list[Write]) -> list[tuple[int, int, int, int]]:
    """Routinen, die fast alle Zugriffe machen und regelmaessig laufen: (Routine, Art, Abstand, erster Aufruf), innerste zuerst"""
    count: Counter = Counter()
    level: Counter = Counter()
    entries: dict[tuple[int, int], list[int]] = {}
    for w in log:
        mine = set()
        for d, (target, kind, clk) in enumerate(w.calls):
            key = target, kind
            if key in mine:
                continue
            mine.add(key)
            count[key] += 1
            level[key] += d
            e = entries.setdefault(key, [])
            if not e or e[-1] != clk:
                e.append(clk)
    out = []
    for key, n in count.items():
        e = entries[key]
        if n < 0.8 * len(log) or len(e) < 25:
            continue
        steps = sorted(b - a for a, b in zip(e, e[1:]))
        steps = [x for x in steps if x < 5 * steps[len(steps) // 2]]                  # Pausen zaehlen nicht
        if steps[len(steps) // 2] < 2000:                                             # Unterprogramm je Stimme
            continue
        delta = sum(steps) / len(steps)
        whole = max(1, round(FRAME / delta))                                          # so oft je Bild, auch in ungleichen Abstaenden
        if abs(delta * whole - FRAME) < 0.06 * FRAME:
            delta = FRAME / whole
        delta = round(delta)
        if delta > 65535:
            continue
        out.append((level[key] / n, (*key, delta, e[0])))
    return [c for _, c in sorted(out)][:6]


def by_call(log: list[Write], play: int, kind: int) -> list[Write]:
    """Zugriffe, die von der Routine kommen"""
    return [w for w in log if any(c[0] == play and c[1] == kind for c in w.calls)]


def agree(a: list, b: list) -> int:
    """Laenge des gleichen Anfangs"""
    n = min(len(a), len(b))
    return next((i for i in range(n) if a[i] != b[i]), n)


class Runner:
    def __init__(self, exe: Path, tmp: Path, args: list[str]):
        self.exe, self.tmp, self.args = exe, tmp, args

    def run(self, *args) -> str:
        r = subprocess.run([str(self.exe), *map(str, args), *self.args], capture_output=True, text=True,
                           env={**os.environ, "XDG_DATA_HOME": str(self.tmp / "daten")})
        if r.returncode:
            raise port.PortError(r.stderr.strip() or f"Rueckgabewert {r.returncode}")
        return r.stdout

    def call(self, p: Player, song: int, seconds: float) -> dict:
        """Laesst nur die Abspielroutine laufen und liefert ihre SID-Zugriffe"""
        snap, log, touched = self.tmp / "ruf.snap", self.tmp / "ruf.log", self.tmp / "ruf.map"
        snap.write_bytes(p.snap)
        touched.write_bytes(bytes(65536))
        text = self.run("--sound-log", log, "--sound-call", snap, f"{p.init:x}", song, f"{p.play:x}", p.kind, p.delta, int(seconds * CLOCK / p.delta), touched)
        got = {k: list(map(int, v)) for k, *v in (row.split() for row in text.splitlines()) if k in ("start", "schleife", "aufrufe", "ende")}
        ok = "fehler" not in text
        writes = read_log(log) if "start" in got else []
        start = got.get("start", [0])[0]
        return {"ok": ok, "start": start, "end": got.get("ende", [0])[0], "loop": got.get("schleife"), "calls": got.get("aufrufe", [0])[0],
                "log": writes, "play": [w for w in writes if w.clk >= start], "map": (m := touched.read_bytes())[:65536], "ram": m[65536:], "path": log}

    def render(self, log: Path, out: Path, start: int, end: int, voices: int = 7) -> None:
        self.run("--sound-render", log, out, voices, start, end)


def audible(log: list[Write]) -> bool:
    """Mindestens drei Toene mit Frequenz und Wellenform bei aufgedrehter Lautstaerke"""
    r = [0] * 32
    hits = 0
    for w in log:
        if w.reg < 21 and w.reg % 7 == 4 and w.val & 1 and not r[w.reg] & 1 and w.val >> 4:
            hits += bool(r[w.reg - 4] | r[w.reg - 3]) and r[24] & 15 > 0
        r[w.reg] = w.val
    return hits >= 3


def matching(run: Runner, p: Player, song: int, original: list) -> tuple[bool, int]:
    """Spielt die Routine dasselbe wie im Spiel? Dazu die Zahl der uebereinstimmenden Zugriffe"""
    r = run.call(p, song, CHECK / CLOCK + 1)
    mine = [(w.reg, w.val) for w in r["play"]]
    if p.init:                              # manche Spiele starten ein Lied kurz hintereinander zweimal
        starts = [k for k in range(min(400, len(original))) if original[k:k + 8] == mine[:8]]
        original = original[max(starts, key=lambda k: agree(original[k:], mine), default=0):]
    n, same = min(len(original), len(mine)), agree(original, mine)
    # vier von zehn Sekunden ohne eine Abweichung reichen: danach greift oft das Spiel ein
    return r["ok"] and n > 100 and same >= 0.4 * n, same


def starters(p: Player) -> list[tuple[int, int, int, int]]:
    """Moegliche Startroutinen mit A, X, Y: Sprungtabelle neben der Abspielroutine und seltene Aufrufe kurz vor dem ersten Ton"""
    mem, out = p.snap[:65536], []
    for at in (p.play - 3, p.play + 3, p.play - 6):
        if 0 <= at < 65533 and mem[p.play] == mem[at] == 0x4C:
            out += [(at, a, 0, 0) for a in range(4)]
    past = [struct.unpack_from("<IHBBB", p.snap, k) for k in range(SNAP, len(p.snap) - 9, 10)]
    often = Counter(t for _, t, *_ in past)
    for _, t, a, x, y in past:
        if often[t] <= 4 and t != p.play and (t, a, x, y) not in out and not (0xA000 <= t < 0xC000 or t >= 0xE000) | (t < 0x200):
            out.append((t, a, x, y))
    return out[:24]


def find_songs(run: Runner, p: Player, original: list) -> Player | None:
    """Sucht die Startroutine und probiert Liednummern durch. Sie gilt nur, wenn sie das gehoerte Stueck auch dann
    von vorn beginnt, wenn vorher schon ein paar Sekunden gespielt wurden."""
    later = run.call(p, 0, 7)["ram"] + p.snap[65536:SNAP]
    for init, a, x, y in starters(p):
        regs = bytes([x, y])
        q = Player(p.play, p.kind, p.delta, later[:65536 + 5] + regs + later[65536 + 7:], init, [a])
        if not matching(run, q, a, original)[0]:
            continue
        q.snap = p.snap[:65536 + 5] + regs + p.snap[65536 + 7:SNAP]
        seen, songs, missed = [[(w.reg, w.val) for w in run.call(q, a, 4)["play"]]], [a], 0
        for s in range(32):
            if s == a:
                continue
            r = run.call(q, s, 4)
            music = [(w.reg, w.val) for w in r["play"]]
            if not r["ok"] or not audible(r["log"]) or any(agree(music, o) >= 0.9 * min(len(music), len(o)) for o in seen):
                missed += 1
                if s > a and missed > 2:
                    break
                continue
            missed = 0
            songs.append(s)
            seen.append(music)
        q.songs = sorted(songs)
        return q
    return None


# --- SID-Datei ---
def _text(s: str) -> bytes:
    return s.encode("latin-1", "replace")[:31].ljust(32, b"\0")


# php sei / $01 sichern, ueberall RAM / je Tabellenzeile: Quelle, Ziel, Laenge (hoeherwertiges Byte zuerst), 0 beendet
_UNPACK = bytes.fromhex(
    "08 78 a5 01 48 a9 34 85 01 a2 00"
    "bd 00 00 d0 03 4c 00 00 85 fc e8 bd 00 00 85 fb e8 bd 00 00 85 fe e8 bd 00 00 85 fd e8 bd 00 00 85 ff e8 bd 00 00 85 02 e8 a0 00"
    "b1 fb 91 fd c8 d0 04 e6 fc e6 fe a5 02 d0 02 c6 ff c6 02 a5 02 05 ff d0 e7 4c 00 00")
_TABLE_USES = [k + 1 for k in range(len(_UNPACK)) if _UNPACK[k:k + 3] == b"\xbd\0\0"]
_DONE = _UNPACK.index(b"\x4c\0\0") + 1


def make_sid(p: Player, touched: bytes, title: str, model_8580: bool = False) -> bytes:
    """PSID mit eigenem Vorspann. Enthalten sind nur Bytes, die beim Abspielen gelesen wurden; der Rest ist 0."""
    mem = bytearray(65536)
    for a in range(65536):
        if touched[a] & 1:
            mem[a] = p.snap[a]
    a0, x0, y0, ddr, bank, xi, yi = p.snap[65536:65543]
    bank = bank & ddr | ~ddr & 0x37                                     # Eingaenge liegen auf 1
    regs, flags = p.snap[65536 + 7:65536 + 32], p.snap[65536 + 32]
    low = [a for a in range(2, 0x400) if touched[a] & 1 and not 0x100 <= a < 0x200]
    used = [a for a in range(0x400, 65536) if touched[a] & 1]
    if not used:
        raise ValueError("Abspielroutine liegt ausserhalb des Speichers")

    taken = bytearray(1 if t else 0 for t in touched)
    taken[:0x400] = b"\1" * 0x400
    taken[0xD000:] = b"\1" * 0x3000

    def free_pages(blocked: bytes) -> tuple[int, int]:
        """groesste freie Folge ganzer Seiten: dort legt ein Abspielprogramm seinen Treiber ab"""
        best = first = 0, 0
        for page in range(4, 0xD0):
            if any(blocked[page * 256:page * 256 + 256]) or 0xA0 <= page < 0xC0:
                first = page + 1, 0
            else:
                first = first[0] or page, first[1] + 1
                best = max(best, first, key=lambda b: b[1])
        return best

    def code(at: int, parts: list[list[int]] = [], packed_at: int = 0) -> tuple[bytes, int]:
        c = bytearray(b"\x8d\0\0")                                       # Liednummer merken
        if parts:                                                       # gepackte Teile an ihren Platz kopieren
            c += _UNPACK
            table = len(c)
            for k in _TABLE_USES:
                c[3 + k:5 + k] = (at + table).to_bytes(2, "little")
            source = packed_at
            for a, b in parts:
                c += source.to_bytes(2, "big") + a.to_bytes(2, "big") + (b - a).to_bytes(2, "big")
                source += b - a
            c += b"\0"
            c[3 + _DONE:5 + _DONE] = (at + len(c)).to_bytes(2, "little")
            c[table - 2:table] = (at + 3 + _TABLE_USES[0] - 1).to_bytes(2, "little")
            c += b"\x68\x85\x01\x28"
        for a in low:
            c += bytes([0xA9, mem[a]]) + (bytes([0x85, a]) if a < 256 else bytes([0x8D, a & 255, a >> 8]))
        if not p.init:
            for r, v in enumerate(regs):
                c += bytes([0xA9, v, 0x8D, r, 0xD4])
        if p.delta != FRAME:
            c += bytes([0xA9, p.delta - 1 & 255, 0x8D, 4, 0xDC, 0xA9, p.delta - 1 >> 8, 0x8D, 5, 0xDC])
        if p.init:
            c += bytes([0xA5, 1, 0x48, 0xA9, bank, 0x85, 1, 0xA2])
            c[1:3] = (at + len(c)).to_bytes(2, "little")
            table = len(c) + 1
            c += bytes([0, 0xBD, 0, 0, 0xA2, xi, 0xA0, yi, 0x20, p.init & 255, p.init >> 8, 0x68, 0x85, 1, 0x60])
            c[table + 1:table + 3] = (at + len(c)).to_bytes(2, "little")
            c += bytes(p.songs)
        else:
            c[:3] = b"\xea\xea\xea"
            c.append(0x60)
        start = len(c)
        c += bytes([0xA5, 1, 0x48, 0xA9, bank, 0x85, 1])
        if p.kind:
            back = at + len(c) + 7 + (9 if p.kind == 2 else 0) + 7
            c += bytes([0xA9, back >> 8, 0x48, 0xA9, back & 255, 0x48, 0x08]) + bytes([0xA9, 0, 0x48]) * (3 if p.kind == 2 else 0)
            c += bytes([0xA9, flags, 0x48, 0x28, 0x4C, p.play & 255, p.play >> 8])
        else:
            c += bytes([0xA9, flags, 0x48, 0xA9, a0, 0xA2, x0, 0xA0, y0, 0x28, 0x20, p.play & 255, p.play >> 8])
        return bytes(c + b"\x68\x85\x01\x60"), start

    def place(size: int) -> int | None:
        """freie Stelle, moeglichst dicht an den benutzten Teilen"""
        lo, hi = used[0], used[-1] + 1
        areas = [(max(lo, 0x400), min(hi, 0xA000)), (max(lo, 0xC000), min(hi, 0xD000)), (hi, 0xA000), (max(hi, 0xC000), 0xD000), (0x400, min(lo, 0xA000)), (0xC000, 0xD000)]
        return next((k for a, b in areas if b - a >= size and (k := taken.find(bytes(size), a, b)) >= 0), None)

    size = len(code(0)[0])
    at = place(size)
    if at is not None:
        stub, start = code(at)
        lo, hi = min(used[0], at), max(used[-1] + 1, at + size)
        pages = free_pages(bytes(1 if lo <= a < hi else taken[a] for a in range(65536)))
        mem[at:at + size] = stub
    if at is None or not pages[1]:
        # Das Abbild reicht ueber den ganzen Speicher: nur die benutzten Teile ablegen, die Startroutine verteilt sie
        gap = 8
        while True:
            parts = [[used[0], used[0] + 1]]
            for a in used[1:]:
                if a - parts[-1][1] <= gap:
                    parts[-1][1] = a + 1
                else:
                    parts.append([a, a + 1])
            if len(parts) <= 40:
                break
            gap *= 2
        for a, b in parts:
            taken[a:b] = b"\1" * (b - a)
        packed = b"".join(bytes(mem[a:b]) for a, b in parts)
        size = len(code(0, parts)[0])
        if (at := place(size + len(packed))) is None:
            raise ValueError("kein Platz fuer den Vorspann")
        stub, start = code(at, parts, at + size)
        lo, hi = at, at + size + len(packed)
        mem[lo:hi] = stub + packed
        taken[lo:hi] = b"\1" * (hi - lo)
        pages = free_pages(taken)
        if not pages[1]:
            raise ValueError("kein Platz fuer den Treiber eines Abspielprogramms")
    speed = 0xFFFFFFFF if p.delta != FRAME else 0
    head = struct.pack(">4sHHHHHHHI", b"PSID", 2, 0x7C, 0, at, at + start, len(p.songs), 1, speed)
    head += _text(title) + _text("?") + _text("?") + struct.pack(">HBBH", 0x24 if model_8580 else 0x14, *pages, 0)
    return head + lo.to_bytes(2, "little") + bytes(mem[lo:hi])


def load_sid(data: bytes) -> tuple[bytes, int, int]:
    """Abbild, Start- und Abspieladresse einer PSID-Datei"""
    if data[:4] != b"PSID":
        raise ValueError("keine PSID-Datei")
    skip, load, init, play = struct.unpack_from(">HHHH", data, 6)
    body = data[skip:]
    if not load:
        load, body = body[0] | body[1] << 8, body[2:]
    mem = (bytes(load) + body)[:65536].ljust(65536, b"\0")
    return mem + bytes([0, 0, 0, 0x2F, 0x37]) + bytes(28), init or load, play


def verify_sid(run: Runner, data: bytes, p: Player, index: int, want: list[Write]) -> bool:
    """Spielt die fertige Datei ab: sie muss dieselben Zugriffe machen wie die Routine im vollen Speicher"""
    snap, init, play = load_sid(data)
    r = run.call(Player(play, 4 if p.kind else 0, p.delta, snap, init), index, CHECK / CLOCK)
    a, b = [(w.reg, w.val) for w in r["play"]], [(w.reg, w.val) for w in want]
    n = min(len(a), len(b))
    return r["ok"] and n > 0 and a[:n] == b[:n]


# --- MIDI ---
def _varlen(n: int) -> bytes:
    out = bytes([n & 127])
    while n := n >> 7:
        out = bytes([n & 127 | 128]) + out
    return out


def midi(log: list[Write], start: int, end: int, title: str) -> bytes:
    """Drei Spuren aus Tonhoehe und Huellkurve; Rauschen wird Schlagzeug. 480 Schritte je Halbsekunde."""
    def tick(clk: int) -> int:
        return round((clk - start) * 960 / CLOCK)

    regs, on, chan = [0] * 32, [None] * 3, [-1] * 3
    tracks: list[list[tuple[int, bytes]]] = [[], [], []]
    struck = [False] * 3
    programs = {1: 73, 2: 81, 4: 80}

    def settle(clk: int) -> None:
        for v in range(3):
            r = regs[7 * v:7 * v + 7]
            wave_, freq = r[4] >> 4, r[0] | r[1] << 8
            alive = r[4] & 1 and wave_ and not r[4] & 8 and freq and regs[24] & 15
            note = 69 + 12 * math.log2(freq * CLOCK / 2 ** 24 / 440) if freq else 0
            drum = wave_ == 8
            if on[v] and (not alive or struck[v] or drum != on[v][2] or not drum and abs(note - on[v][1]) > 0.7):
                tracks[v].append((clk, bytes([0x80 | on[v][3], on[v][0], 0])))
                on[v] = None
            if alive and on[v] is None and (0 <= round(note) <= 127):
                ch = 9 if drum else v
                key = (36 if note < 60 else 38 if note < 84 else 42) if drum else round(note)
                program = programs.get(wave_ & -wave_, 80)
                if not drum and chan[v] != program:
                    chan[v] = program
                    tracks[v].append((clk, bytes([0xC0 | ch, program])))
                loud = 64 + 4 * max(r[6] >> 4, 8 if r[5] & 15 else 0)
                tracks[v].append((clk, bytes([0x90 | ch, key, min(127, loud)])))
                on[v] = key, note, drum, ch
            struck[v] = False

    last = None
    for w in log:
        if w.clk >= end:
            break
        if last is not None and w.clk - last > 1500 and last >= start:
            settle(last)
        if w.reg < 21 and w.reg % 7 == 4 and w.val & 1 and not regs[w.reg] & 1:
            struck[w.reg // 7] = True
        regs[w.reg] = w.val
        last = w.clk
    if last is not None:
        settle(last)
    for v in range(3):
        if on[v]:
            tracks[v].append((end, bytes([0x80 | on[v][3], on[v][0], 0])))
    chunks = []
    name = title.encode("latin-1", "replace")[:100]
    first = b"\0\xff\x03" + _varlen(len(name)) + name + b"\0\xff\x51\x03\x07\xa1\x20"
    for v, t in enumerate([None, *tracks]):
        body, now = (first if t is None else b"\0\xff\x03\x08Stimme " + str(v).encode()), 0
        for clk, msg in t or []:
            at = max(now, tick(clk))
            body += _varlen(at - now) + msg
            now = at
        body += b"\0\xff\x2f\0"
        chunks.append(b"MTrk" + len(body).to_bytes(4, "big") + body)
    return b"MThd" + struct.pack(">IHHH", 6, 1, len(chunks), 480) + b"".join(chunks)


# --- Digitalisierte Klaenge ueber das Lautstaerkeregister ---
def samples(log: list[Write]) -> list[tuple[int, bytes]]:
    """(Rate, 8-Bit-Daten) je Folge schneller Zugriffe auf $D418"""
    out, run = [], []

    def flush() -> None:
        if len(run) >= 500 and len({v for _, v in run}) >= 4:
            out.append((round((len(run) - 1) * CLOCK / (run[-1][0] - run[0][0])), bytes(v * 17 for _, v in run)))

    for w in log:
        if w.reg == 24:
            if run and w.clk - run[-1][0] > 600:
                flush()
                run = []
            run.append((w.clk, w.val & 15))
    flush()
    unique: dict[bytes, int] = {}
    for rate, data in out:
        unique.setdefault(data, rate)
    return [(r, d) for d, r in unique.items()]


# --- Ablauf ---
def find_players(run: Runner, base: list, pieces: list[list[Write]]) -> list[tuple[Player | None, list]]:
    """Abspielroutine je Stueck samt den Zugriffen, die sie im Spiel machte. Manche Spiele starten die Musik erst nach dem
    ersten Aufruf neu; dann wird das Abbild hinter der ersten Abweichung noch einmal gemacht."""
    out: list[tuple[Player | None, list]] = [(None, [])] * len(pieces)
    todo = {i: candidates(p) for i, p in enumerate(pieces)}
    for _ in range(3):
        wanted = {(clk, play): run.tmp / f"{clk}_{play:04x}.snap" for c in todo.values() for play, _, _, clk in c}
        if not wanted:
            break
        (run.tmp / "snaps.txt").write_text("".join(f"{clk} {pc:x} {p}\n" for (clk, pc), p in sorted(wanted.items())))
        run.run(*base, "--snaps", run.tmp / "snaps.txt")
        later: dict[int, list] = {}
        for i, cand in todo.items():
            retry = []
            for play, kind, delta, clk in cand:
                if not (path := wanted[clk, play]).exists():
                    continue
                mine = by_call(pieces[i], play, kind)
                heard = [w for w in mine if clk <= w.clk < clk + CHECK]
                original = [(w.reg, w.val) for w in heard]
                p = Player(play, kind, delta, path.read_bytes())
                ok, same = matching(run, p, 0, original)
                if ok:
                    out[i] = p, original
                    break
                if same < len(heard):
                    after = next((c[2] for w in mine if w.clk > heard[same].clk for c in w.calls if c[0] == play and c[1] == kind and c[2] > heard[same].clk), None)
                    if after:
                        retry.append((play, kind, delta, after))
            else:
                later[i] = retry
        todo = later
    return out


def export(files: list[Path], out: Path, frames: int = 6000, script: Path | None = None, play: bool = False, roms: Path | None = None,
           sid_8580: bool = False, stems: bool = False, seconds: float = 300, log=print) -> Counter:
    out.mkdir(parents=True, exist_ok=True)
    count: Counter = Counter()
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        exe = tmp / "c64"
        port.build(exe, [])
        opts = (["--roms", str(roms.resolve())] if roms else []) + (["--sid", "8580"] if sid_8580 else [])
        run = Runner(exe, tmp, opts)
        disks = media.unpack_all(files, tmp / "medien")
        title = files[0].stem
        base: list = [*disks]
        if play:
            before, script = ["--input", script.resolve()] if script else [], out / "eingabe.txt"
            run.run(*disks, *before, "--record", script)
            frames = max(50, int(script.read_text().splitlines()[-1].split()[0]))       # die letzte Zeile nennt das Ende
        elif not script:
            script = tmp / "auto.txt"
            script.write_text(AUTO)
        base += ["--frames", frames] + ["--input", script]
        run.run(*base, "--sound-log", tmp / "spiel.log", "--wav", out / "mitschnitt.wav")
        whole = read_log(tmp / "spiel.log")
        parts = split(loud_parts(out / "mitschnitt.wav"), restarts(whole))
        if not parts:
            log("Nichts zu hoeren. Mit --play selbst spielen oder mit --input ein Eingabeskript angeben.")
        log(f"{frames / 50:.0f} s mitgeschnitten, {len(whole)} SID-Zugriffe, {len(parts)} Abschnitte")

        music = [(a, b) for a, b in parts if b - a >= 5 * CLOCK]
        clocks = [w.clk for w in whole]
        pieces = [whole[bisect_left(clocks, a - CLOCK // 10):bisect_left(clocks, b)] for a, b in music]
        players = find_players(run, base, pieces)

        done: list[list] = []                   # Anfaenge schon ausgegebener Stuecke
        for (a, b), piece, (player, heard) in zip(music, pieces, players):
            opening = [(w.reg, w.val) for w in piece[:3000]]
            if any(agree(opening, d) >= 0.9 * min(len(opening), len(d)) for d in done):
                continue
            if player:
                player = find_songs(run, player, heard) or player
            if player is None:
                done.append(opening)
                count["lied"] += 1
                name = f"lied{count['lied']:02}"
                _files(run, tmp / "spiel.log", whole, out / name, a, b, f"{title} {name}", stems)
                log(f"{name}: {(b - a) / CLOCK:.0f} s aus dem Mitschnitt, Abspielroutine nicht einzeln lauffaehig")
                continue
            results = []
            touched = bytearray(65536)
            for s in player.songs:
                r = run.call(player, s, seconds)
                (r["path"]).rename(keep := tmp / f"lied_{s}.log")
                music_ = [(w.reg, w.val) for w in r["play"][:3000]]
                results.append((s, r, keep, music_))
                for i, x in enumerate(r["map"]):
                    if x:
                        touched[i] |= x
            fresh = [x for x in results if not any(agree(x[3], d) >= 0.9 * min(len(x[3]), len(d)) for d in done if d and x[3])]
            done.append(opening)
            if not fresh:
                continue
            sid = None
            try:
                sid = make_sid(player, bytes(touched), title, sid_8580)
                if not all(verify_sid(run, sid, player, i, [w for w in r["play"] if w.clk < r["start"] + CHECK - 2 * player.delta]) for i, (_, r, _, _) in enumerate(results)):
                    sid = None
                    log("SID: die Datei allein spielt nicht dasselbe, deshalb nur WAV und MIDI")
            except ValueError as e:
                log(f"SID: {e}")
            if sid:
                count["sid"] += 1
                (out / f"musik{count['sid']:02}.sid").write_bytes(sid)
                log(f"musik{count['sid']:02}.sid: {len(player.songs)} Lied(er), Abspielroutine ${player.play:04X}, "
                    + (f"Start ${player.init:04X}, " if player.init else "") + f"{CLOCK / player.delta:.0f}-mal je Sekunde, {len(sid)} Bytes")
            for s, r, path, music_ in fresh:
                done.append(music_)
                count["lied"] += 1
                name = f"lied{count['lied']:02}"
                _files(run, path, r["log"], out / name, r["start"], r["end"], f"{title} {name}", stems)
                loop = ""
                if r["loop"]:
                    first, last = (n * player.delta / CLOCK for n in r["loop"])
                    loop = f", wiederholt sich ab {first:.0f} s" if last - first > 1 else ", endet dort"
                log(f"{name}: {(r['end'] - r['start']) / CLOCK:.0f} s{loop}")
                path.unlink()

        heard_: list[list] = []
        for a, b in parts:
            if b - a >= 5 * CLOCK:
                continue
            piece = [(w.reg, w.val) for w in whole[bisect_left(clocks, a - 2000):bisect_left(clocks, b)]]
            if not piece or piece in heard_:
                continue
            heard_.append(piece)
            count["klang"] += 1
            run.render(tmp / "spiel.log", out / f"klang{count['klang']:03}.wav", a, b + CLOCK // 10)
        for i, (rate, data) in enumerate(samples(whole), 1):
            count["sample"] = i
            with wave.open(str(out / f"sample{i:03}.wav"), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(1)
                w.setframerate(rate)
                w.writeframes(data)
    log(f"{out}: {count['sid']} SID-Dateien, {count['lied']} Lieder (WAV, MIDI), {count['klang']} kurze Klaenge, {count['sample']} Samples")
    return count


def _files(run: Runner, log: Path, events: list[Write], base: Path, a: int, b: int, title: str, stems: bool) -> None:
    run.render(log, base.with_suffix(".wav"), a, b)
    base.with_suffix(".mid").write_bytes(midi(events, a, b, title))
    for v in range(3) if stems else ():
        run.render(log, base.with_name(f"{base.name}_stimme{v + 1}.wav"), a, b, 1 << v)
