"""Baut Testprogramme und Disketten, damit keine fremden Daten noetig sind."""
from c64decomp.media import SECTORS


class Asm:
    def __init__(self, org=0x0810):
        self.org, self.code = org, bytearray()

    @property
    def pc(self):
        return self.org + len(self.code)

    def b(self, *x):
        self.code.extend(x)
        return self

    def w(self, op, addr):
        return self.b(op, addr & 255, addr >> 8)

    def poke(self, addr, v):
        return self.b(0xA9, v).w(0x8D, addr)

    def rel(self, op, to):
        return self.b(op, to - self.pc - 2 & 255)

    def prg(self):
        basic = bytes([0x0B, 0x08, 0x0A, 0x00, 0x9E]) + b"2064" + bytes(3)
        return bytes([1, 8]) + basic + bytes(self.org - 0x0801 - len(basic)) + bytes(self.code)


def name(text):
    return text.upper().encode().ljust(16, b"\xa0")


def d64(files, title="TEST"):
    """Diskette mit Dateien, BAM stimmt, damit die 1541 darauf schreiben kann"""
    start = [0]
    for t in range(1, 36):
        start.append(start[-1] + SECTORS[t - 1])
    img = bytearray(sum(SECTORS[1:36]) * 256)
    used = {(18, 0), (18, 1)}
    free = [(t, s) for t in [*range(17, 0, -1), *range(19, 36)] for s in range(SECTORS[t])]

    def put(t, s, data):
        img[(start[t] + s) * 256:(start[t] + s + 1) * 256] = data.ljust(256, b"\0")

    directory = bytearray(256)
    directory[1] = 0xFF
    for i, (n, data) in enumerate(files.items()):
        parts = [data[k:k + 254] for k in range(0, len(data), 254)]
        at = [free.pop(0) for _ in parts]
        used |= set(at)
        for k, part in enumerate(parts):
            link = bytes(at[k + 1]) if k + 1 < len(parts) else bytes([0, len(part) + 1])
            put(*at[k], link + part)
        directory[i * 32 + 2:i * 32 + 21] = bytes([0x82, *at[0]]) + name(n)
        directory[i * 32 + 30] = len(parts)
    bam = bytearray(256)
    bam[:4] = bytes([18, 1, 0x41, 0])
    for t in range(1, 36):
        bits = sum(1 << s for s in range(SECTORS[t]) if (t, s) not in used)
        bam[t * 4:t * 4 + 4] = bytes([bits.bit_count()]) + bits.to_bytes(3, "little")
    bam[0x90:0xAB] = name(title) + b"\xa0\xa0AB\xa02A" + b"\xa0" * 4
    put(18, 0, bytes(bam))
    put(18, 1, bytes(directory))
    return bytes(img)


def t64(files):
    head = bytearray(b"C64 tape image file".ljust(32, b"\0") + bytes([0, 1, len(files), 0, len(files), 0, 0, 0]) + b"TEST".ljust(24))
    at, rows, body = 64 + 32 * len(files), b"", b""
    for n, prg in files.items():
        start = prg[0] | prg[1] << 8
        rows += bytes([1, 0x82]) + prg[:2] + (start + len(prg) - 2).to_bytes(2, "little") + bytes(2) + (at + len(body)).to_bytes(4, "little") + bytes(4) + n.encode().ljust(16)
        body += prg[2:]
    return bytes(head) + rows + body


GCR = [0x0A, 0x0B, 0x12, 0x13, 0x0E, 0x0F, 0x16, 0x17, 0x09, 0x19, 0x1A, 0x1B, 0x0D, 0x1D, 0x1E, 0x15]


def gcr(data):
    bits = "".join(f"{GCR[b >> 4]:05b}{GCR[b & 15]:05b}" for b in data)
    return int(bits, 2).to_bytes(len(bits) // 8, "big")


def g64(img):
    """Wandelt ein D64 in Rohspuren, wie sie der Schreibkopf auf die Diskette legt"""
    ident = img[(sum(SECTORS[1:18])) * 256 + 0xA2:][:2]
    tracks, at = [], 0
    for t in range(1, 36):
        raw = b""
        for s in range(SECTORS[t]):
            block = img[at:at + 256]
            at += 256
            check = 0
            for b in block:
                check ^= b
            head = bytes([8, s ^ t ^ ident[0] ^ ident[1], s, t, ident[1], ident[0], 15, 15])
            raw += b"\xff" * 5 + gcr(head) + b"\x55" * 9 + b"\xff" * 5 + gcr(bytes([7]) + block + bytes([check, 0, 0])) + b"\x55" * 8
        tracks.append(raw)
    speed = [3 if t < 18 else 2 if t < 25 else 1 if t < 31 else 0 for t in range(1, 36)]
    size = [7692, 7142, 6666, 6250]
    out, body, first = b"GCR-1541\0\x54" + (7928).to_bytes(2, "little"), b"", 12 + 84 * 8
    where, zones = [0] * 84, [0] * 84
    for i, raw in enumerate(tracks):
        raw = raw.ljust(size[3 - speed[i]], b"\x55")
        where[2 * i], zones[2 * i] = first + len(body), speed[i]
        body += (len(raw).to_bytes(2, "little") + raw).ljust(7930, b"\xff")
    return out + b"".join(w.to_bytes(4, "little") for w in where + zones) + body
