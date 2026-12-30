"""Rohabtastungen (SuperCard Pro, .scp) in G64 mit bitgenauen GCR-Spuren umwandeln.

Aufbau SCP: Kopf (16 Bytes), Tabelle mit 168 Spuradressen, je Spur "TRK" und je Umdrehung Dauer, Anzahl, Lage (little-endian);
Messwerte big-endian in 25-ns-Schritten, 0 = Ueberlauf. Je nach Laufwerk steht jede vierte, zweite oder jede Spur der Tabelle
fuer eine der 1541; das wird an den Sektorkoepfen erkannt.
"""
from __future__ import annotations

import struct
from array import array

CELLS = (4000.0, 3750.0, 3500.0, 3250.0)       # ns je Bit in den Dichten 0 bis 3 (bei 300 U/min)
MAX_TRACK = 7928
SYNC = "1" * 10
GCR = {f"{v:05b}": i for i, v in enumerate((10, 11, 18, 19, 14, 15, 22, 23, 9, 25, 26, 27, 13, 29, 30, 21))}


class FluxError(Exception):
    pass


def speed_of(track: int) -> int:
    return 3 if track <= 17 else 2 if track <= 24 else 1 if track <= 30 else 0


def _bits(times: array, unit: float, want: float) -> tuple[str, int]:
    """Flusswechsel nach Bits mit einem Phasenregler; dazu die Zahl der in GCR unzulaessigen Abstaende"""
    out, bad, cell, phase, carry = [], 0, want, 0.0, 0
    for v in times:
        if not v:
            carry += 65536
            continue
        t = (v + carry) * unit + phase
        carry = 0
        n = int(t / cell + 0.5) or 1
        err = t - n * cell
        phase = err * 0.5
        cell = min(want * 1.08, max(want * 0.92, cell + err / n * 0.05))
        bad += n > 3
        out.append("0" * (n - 1) + "1")
    return "".join(out), bad


def _track(data: bytes, at: int, revs: int, unit: float, track: int) -> tuple[bytes, int] | None:
    """Sauberste Umdrehung in der passenden Dichte, an einer Synchronmarke ausgerichtet"""
    if data[at:at + 3] != b"TRK":
        raise FluxError(f"Spur {track}: Kopf fehlt")
    best = None
    for rev in range(revs):
        duration, count, off = struct.unpack_from("<3I", data, at + 4 + rev * 12)
        raw = data[at + off:at + off + count * 2]
        if len(raw) != count * 2:
            raise FluxError(f"Spur {track}: Datei ist abgeschnitten")
        times = array("H", struct.unpack(f">{count}H", raw))
        turn = duration * 25.0 / 200e6 or 1.0                       # Laufwerke mit 360 U/min liefern kuerzere Zeiten
        for speed in dict.fromkeys((speed_of(track), 3, 2, 1, 0)):
            bits, bad = _bits(times, unit, CELLS[speed] * turn)
            if len(bits) > 1000 and (best is None or bad < best[1]):
                best = bits, bad, speed
            if best and best[1] < len(best[0]) // 500:
                break
        if best and not best[1]:
            break
    if not best or best[1] > len(best[0]) // 8:                      # unbeschrieben: nur Rauschen
        return None
    bits, _, speed = best
    k = bits.find(SYNC)
    bits = (bits[k:] + bits[:k] if k > 0 else bits)[:MAX_TRACK * 8]
    bits += "1" * (-len(bits) % 8)                                   # G64 kennt nur ganze Bytes; der Rest verlaengert die Marke am Anfang
    return int(bits, 2).to_bytes(len(bits) // 8, "big"), speed


def _numbers(bits: str) -> set[int]:
    """Spurnummern aus den Sektorkoepfen (Marke, dann 08 Pruefsumme Sektor Spur in GCR)"""
    out, k = set(), 0
    while (k := bits.find(SYNC, k)) >= 0:
        k = bits.find("0", k)
        if k < 0:
            break
        nibbles = [GCR.get(bits[k + 5 * i:k + 5 * i + 5], 16) for i in range(8)]
        if nibbles[:2] == [0, 8] and max(nibbles) < 16:
            out.add(nibbles[6] << 4 | nibbles[7])
    return out


def _match(data: bytes, table: tuple[int, ...], unit: float, stride: int) -> int:
    """Wie viele Proben passen, wenn C64-Spuren im Abstand `stride` in der Tabelle stehen (je nach Laufwerk 4, 2 oder 1)"""
    good = 0
    for n in (2, 5, 10, 18, 20, 30):
        at = table[(n - 1) * stride]
        if at and data[at:at + 3] == b"TRK" and (t := _track(data, at, 1, unit, n)):
            good += n in _numbers("".join(f"{b:08b}" for b in t[0]))
    return good


def convert(data: bytes) -> bytes:
    if data[:3] != b"SCP" or len(data) < 16 + 168 * 4:
        raise FluxError("keine SCP-Datei")
    if not data[5]:
        raise FluxError("SCP-Datei ohne Umdrehungen")
    if data[9] not in (0, 16):
        raise FluxError(f"SCP mit {data[9]} Bit je Messwert wird nicht unterstuetzt")
    unit = 25.0 * (data[11] + 1)
    table = struct.unpack_from("<168I", data, 16)
    used = [i for i, at in enumerate(table) if at]
    stride = max((4, 2, 1), key=lambda n: _match(data, table, unit, n))
    halves = [table[i * stride] if i * stride < 168 else 0 for i in range(42)]
    tracks = [_track(data, at, data[5], unit, i + 1) if at else None for i, at in enumerate(halves)]
    if not any(tracks):
        raise FluxError("keine lesbare C64-Spur gefunden")
    head = bytearray(b"GCR-1541\0" + bytes([84]) + struct.pack("<H", MAX_TRACK))
    offsets, speeds, body = [0] * 84, [0] * 84, bytearray()
    for i, t in enumerate(tracks):
        speeds[i * 2] = t[1] if t else speed_of(i + 1)
        if t:
            offsets[i * 2] = 12 + 84 * 8 + len(body)
            body += struct.pack("<H", len(t[0])) + t[0].ljust(MAX_TRACK, b"\0")
    return bytes(head) + struct.pack("<84I", *offsets) + struct.pack("<84I", *speeds) + bytes(body)
