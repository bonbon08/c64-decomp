"""6502-Disassembler mit Namen fuer Hardware und KERNAL, folgt dem Programmfluss ab bekannten Einspruengen."""
from __future__ import annotations

import re
from collections.abc import Iterable

from .mos import ENDS, LEGAL, LENGTH, OPS

HARDWARE = {0xD010: "SPR_X_HIGH", 0xD011: "VIC_CTRL1", 0xD012: "RASTER", 0xD015: "SPR_ENABLE", 0xD016: "VIC_CTRL2", 0xD017: "SPR_EXP_Y",
            0xD018: "VIC_MEM", 0xD019: "VIC_IRQ", 0xD01A: "VIC_IRQ_MASK", 0xD01B: "SPR_PRIO", 0xD01C: "SPR_MULTI", 0xD01D: "SPR_EXP_X",
            0xD01E: "SPR_SPR_COLL", 0xD01F: "SPR_BG_COLL", 0xD020: "BORDER", 0xD021: "BACKGROUND", 0xD022: "BACKGROUND1", 0xD023: "BACKGROUND2",
            0xD024: "BACKGROUND3", 0xD025: "SPR_MC1", 0xD026: "SPR_MC2", 0xD415: "SID_FILTER_LO", 0xD416: "SID_FILTER_HI",
            0xD417: "SID_RESONANCE", 0xD418: "SID_VOLUME", 0xD41B: "SID_OSC3", 0xD41C: "SID_ENV3", 0x0001: "CPU_PORT",
            0x0314: "IRQ_VECTOR", 0x0315: "IRQ_VECTOR_HI", 0x0318: "NMI_VECTOR", 0x0319: "NMI_VECTOR_HI"}
for _i in range(8):
    HARDWARE |= {0xD000 + 2 * _i: f"SPR{_i}_X", 0xD001 + 2 * _i: f"SPR{_i}_Y", 0xD027 + _i: f"SPR{_i}_COLOR"}
for _v in range(3):
    for _k, _n in enumerate(("FREQ_LO", "FREQ_HI", "PULSE_LO", "PULSE_HI", "CTRL", "ATTACK_DECAY", "SUSTAIN_RELEASE")):
        HARDWARE[0xD400 + 7 * _v + _k] = f"SID{_v + 1}_{_n}"
for _c, _base in ((1, 0xDC00), (2, 0xDD00)):
    for _k, _n in enumerate(("PORT_A", "PORT_B", "DDR_A", "DDR_B", "TIMER_A_LO", "TIMER_A_HI", "TIMER_B_LO", "TIMER_B_HI", "TOD_10",
                             "TOD_SEC", "TOD_MIN", "TOD_HOUR", "SERIAL", "IRQ_CTRL", "CTRL_A", "CTRL_B")):
        HARDWARE[_base + _k] = f"CIA{_c}_{_n}"
KERNAL = {0xFF81: "CINT", 0xFF84: "IOINIT", 0xFF87: "RAMTAS", 0xFF8A: "RESTOR", 0xFF90: "SETMSG", 0xFF93: "SECOND", 0xFF96: "TKSA",
          0xFF9F: "SCNKEY", 0xFFA5: "ACPTR", 0xFFA8: "CIOUT", 0xFFAB: "UNTLK", 0xFFAE: "UNLSN", 0xFFB1: "LISTEN", 0xFFB4: "TALK",
          0xFFB7: "READST", 0xFFBA: "SETLFS", 0xFFBD: "SETNAM", 0xFFC0: "OPEN", 0xFFC3: "CLOSE", 0xFFC6: "CHKIN", 0xFFC9: "CHKOUT",
          0xFFCC: "CLRCHN", 0xFFCF: "CHRIN", 0xFFD2: "CHROUT", 0xFFD5: "LOAD", 0xFFD8: "SAVE", 0xFFDB: "SETTIM", 0xFFDE: "RDTIM",
          0xFFE1: "STOP", 0xFFE4: "GETIN", 0xFFE7: "CLALL", 0xEA31: "IRQ_STANDARD", 0xEA81: "IRQ_ENDE"}
_FORMAT = {"imp": "", "acc": "A", "imm": "#${:02X}", "zp": "{}", "zpx": "{},X", "zpy": "{},Y", "inx": "({},X)", "iny": "({}),Y",
           "abs": "{}", "abx": "{},X", "aby": "{},Y", "ind": "({})", "rel": "{}"}


def target(addr: int, data: bytes) -> int | None:
    """Festes Sprungziel von JMP, JSR und Verzweigungen"""
    name, mode = OPS[data[0]]
    if mode == "rel":
        return addr + 2 + ((data[1] ^ 0x80) - 0x80) & 0xFFFF
    return data[1] | data[2] << 8 if name in ("JMP", "JSR") and mode == "abs" else None


def text_of(addr: int, data: bytes, labels: dict[int, str] | None = None) -> str:
    name, mode = OPS[data[0]]
    if len(data) == 1:
        return f"{addr:04x} {name} {_FORMAT[mode]}".rstrip()
    if mode == "imm":
        return f"{addr:04x} {name} {_FORMAT[mode].format(data[1])}"
    v = target(addr, data) if mode == "rel" else int.from_bytes(data[1:], "little")
    label = (labels or {}).get(v) or HARDWARE.get(v) or (KERNAL.get(v) if name in ("JMP", "JSR") else None)
    return f"{addr:04x} {name} {_FORMAT[mode].format(label or (f'${v:02X}' if len(data) == 2 and mode != 'rel' else f'${v:04X}'))}"


def basic_sys(mem: bytes, start: int = 0x0801) -> int | None:
    """Zieladresse der ersten SYS-Zeile eines BASIC-Vorspanns"""
    at = start
    for _ in range(20):
        link = mem[at] | mem[at + 1] << 8
        if not link or at > 0x9F00:
            return None
        k = at + 4
        while mem[k] and k < 0x9FFF:
            if mem[k] == 0x9E:
                digits = re.match(rb"[ (]*([0-9]+)", mem[k + 1:k + 12])
                return int(digits[1]) & 0xFFFF if digits else None
            k += 1
        at = k + 1
    return None


def flow(mem: bytes, starts: Iterable[int], low: int = 0, high: int = 0x10000, strict: bool = False) -> set[int]:
    """Alle vom Start aus erreichbaren Befehle; `strict` verwirft Wege, die auf illegale Opcodes stossen."""
    known: set[int] = set()
    todo = list(starts)
    while todo:
        a, path, more = todo.pop(), [], []
        ok = True
        mine: set[int] = set()
        while low <= a < high and a not in known and a not in mine and a + LENGTH[mem[a]] <= high:
            op = mem[a]
            name = OPS[op][0]
            if name in ("JAM", "BRK") or strict and not LEGAL[op]:
                ok = name == "BRK" and not strict
                break
            path.append(a)
            mine.add(a)
            t = target(a, mem[a:a + LENGTH[op]])
            if t is not None:
                more.append(t)
            if name in ENDS:
                break
            a += LENGTH[op]
        if ok or not strict:
            known.update(path)
            todo += more
    return known


def listing(mem: bytes, low: int, high: int, starts: Iterable[int]) -> str:
    """Lesbares Listing: Code mit Sprungmarken, der Rest als Daten"""
    starts = [s for s in starts if low <= s < high]
    code = flow(mem, starts, low, high)
    after = {a + LENGTH[mem[a]] for a in code if OPS[mem[a]][0] not in ENDS}
    jumps = {t for a in code if (t := target(a, mem[a:a + LENGTH[mem[a]]])) is not None} | set(starts) - after
    labels = {t: f"L{t:04X}" for t in jumps if low <= t < high and t in code}
    out, a = [], low
    while a < high:
        if a in code:
            if a in labels:
                out.append(f"\n{labels[a]}:")
            data = mem[a:a + LENGTH[mem[a]]]
            out.append(f"    {text_of(a, data, labels)[5:]:<28}; {a:04X}  {data.hex(' ')}" + ("" if LEGAL[data[0]] else "  (illegal)"))
            a += len(data)
        else:
            e = a
            while e < high and e not in code and e - a < 16:
                e += 1
            row = mem[a:e]
            out.append(f"    .byte {','.join(f'${b:02X}' for b in row):<64}; {a:04X}")
            a = e
    return "\n".join(out).lstrip("\n") + "\n"
