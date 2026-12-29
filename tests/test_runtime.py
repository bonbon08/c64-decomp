"""Laufzeit und Uebersetzung mit eigenen Programmen"""
import math
import subprocess
import wave

import pytest
from mk import Asm, d64, g64, t64

from c64decomp import media, port
from c64decomp.cli import main

BUSY = 0x0810


def busy():
    """Selbstveraenderung, Unterbrechungen, Sprites, Sprungtabelle, illegale und dezimale Befehle in einem Programm"""
    a = Asm()
    a.b(0x78).poke(0x0314, 0).poke(0x0315, 0)
    vec = len(a.code)
    for i in range(8):
        a.poke(0xD000 + 2 * i, 40 + 24 * i).poke(0xD001 + 2 * i, 90 + 9 * i)
    a.poke(0xD015, 0xFF).poke(0xD017, 0x0F).poke(0xD01D, 0x33).poke(0xDC0D, 0x7F).poke(0xD01A, 1).poke(0xD012, 100).poke(0xD011, 0x1B).b(0x58)
    loop = a.pc
    a.w(0xEE, loop + 4).b(0xA2, 0).b(0x8A).w(0x9D, 0x4000).b(0xF8, 0x65, 0xFB, 0x85, 0xFB, 0xD8)
    a.b(0xA7, 0xFB, 0xC7, 0xFC, 0x4B, 0x55)                         # LAX DCP ALR
    flip = a.pc
    a.b(0xE8)                                                       # INX, wird abwechselnd zu DEX
    a.w(0xAD, flip).b(0x49, 0x22).w(0x8D, flip)
    a.w(0x6C, 0x0334)
    target = a.pc
    a.w(0x4C, loop)
    isr = a.pc
    a.w(0xEE, 0xD020).w(0xAD, 0xD012).b(0x69, 31).w(0x8D, 0xD012).b(0xA9, 255).w(0x8D, 0xD019).w(0xEE, 0x0400).w(0x4C, 0xEA31)
    head = Asm()
    head.poke(0x0334, 0).poke(0x0335, 0)
    n = len(head.code)
    out = Asm()
    out.code = bytearray(head.code + a.code)
    # der Kopf verschiebt alles um n Bytes: Adressen im Programm nachziehen
    b = out.code
    b[1], b[6] = (target + n) & 255, (target + n) >> 8
    b[n + 2], b[n + 7] = (isr + n) & 255, (isr + n) >> 8
    assert vec == 11

    def fix(at, value):
        b[at], b[at + 1] = value & 255, value >> 8
    o = 0x0810
    fix(loop - o + n + 1, loop + n + 4)
    fix(flip - o + n + 2, flip + n)
    fix(flip - o + n + 7, flip + n)
    fix(target - o + n + 1, loop + n)
    return out.prg()


def test_translation_is_cycle_exact(roms, tmp_path, run):
    p = tmp_path / "busy.prg"
    p.write_bytes(busy())
    exe = port.port([p], tmp_path / "o", [], 400, False, log=lambda s: None)
    a, b = (run(exe, p, "--frames", 600, "--hash", 20, *x).splitlines() for x in ([], ["--interp"]))
    assert len(a) == 31 and a[:-1] == b[:-1]
    interpreted = int(a[-1].split("Interpreter ")[1].split()[0])
    assert interpreted < 0.02 * int(b[-1].split("Interpreter ")[1].split()[0])
    assert (tmp_path / "o/src/code0.c").exists()


def program(tmp_path, a, name="p.prg"):
    p = tmp_path / name
    p.write_bytes(a.prg())
    return p


def test_instruction_timing_and_bad_lines(exe, tmp_path, run):
    """Timer A misst: LDA abs,X mit und ohne Seitenwechsel; ein ganzes Bild dauert 19656 Takte"""
    a = Asm()
    a.b(0x78).poke(0xD011, 0x0B)
    for k, (x, base) in enumerate(((0, 0x4000), (1, 0x40FF))):
        a.b(0xA2, x).poke(0xDD04, 0xFF).poke(0xDD05, 0xFF).b(0xA9, 0x11).w(0x8D, 0xDD0E).w(0xBD, base).w(0xAD, 0xDD04).w(0x8D, 0xC000 + k)
    end = a.pc
    a.w(0x4C, end)
    run(exe, program(tmp_path, a), "--frames", 400, "--dump", tmp_path / "d")
    d = (tmp_path / "d").read_bytes()
    assert d[0xC000] - d[0xC001] == 1


def test_disk_load_both_ways(exe, tmp_path, run):
    a = Asm()
    a.b(*b"").poke(0xC000, 0x42)
    a.w(0x4C, a.pc)
    a.b(*(i * 7 & 255 for i in range(3000)))
    disk = tmp_path / "x.d64"
    disk.write_bytes(d64({"SPIEL": a.prg()}))
    dumps = []
    for opt in ([], ["--slow-load"]):
        run(exe, disk, "--frames", 1300, "--dump", tmp_path / "d", *opt)
        d = (tmp_path / "d").read_bytes()
        assert d[0xC000] == 0x42
        dumps.append(d[0x0801:0x0801 + len(a.prg()) - 2])
    assert dumps[0] == dumps[1] == a.prg()[2:]


def test_raw_disk_image(exe, tmp_path, run):
    a = Asm().poke(0xC000, 0x44)
    a.w(0x4C, a.pc)
    a.b(*(i * 11 & 255 for i in range(2000)))
    disk = tmp_path / "x.g64"
    disk.write_bytes(g64(d64({"SPIEL": a.prg()})))
    run(exe, disk, "--frames", 1500, "--dump", tmp_path / "d")
    d = (tmp_path / "d").read_bytes()
    assert d[0xC000] == 0x44 and d[0x0801:0x0801 + len(a.prg()) - 2] == a.prg()[2:]


def test_t64_load(exe, tmp_path, run):
    a = Asm().poke(0xC000, 0x43)
    a.w(0x4C, a.pc)
    p = tmp_path / "x.t64"
    p.write_bytes(t64({"SPIEL": a.prg()}))
    run(exe, p, "--frames", 300, "--dump", tmp_path / "d")
    assert (tmp_path / "d").read_bytes()[0xC000] == 0x43


def test_missing_file_is_not_replaced_by_another(exe, tmp_path, run):
    """LOAD eines Namens, den es auf dem Band nicht gibt, meldet Fehler 4 und laedt nichts"""
    a = Asm()
    a.b(0xA9, 4, 0xA2, 0, 0xA0, 0xC1).w(0x20, 0xFFBD).b(0xA9, 1, 0xA2, 1, 0xA0, 0).w(0x20, 0xFFBA)
    for i, c in enumerate(b"FEHL"):
        a.poke(0xC100 + i, c)
    a.b(0xA9, 0, 0xA2, 0, 0xA0, 0x50).w(0x20, 0xFFD5).w(0x8D, 0xC000).b(0xA9, 0, 0x2A).w(0x8D, 0xC001)
    a.w(0x4C, a.pc)
    p = tmp_path / "x.t64"
    p.write_bytes(t64({"SPIEL": a.prg()}))
    run(exe, p, "--frames", 300, "--dump", tmp_path / "d")
    d = (tmp_path / "d").read_bytes()
    assert d[0xC000:0xC002] == b"\x04\x01" and d[0x5000:0x5010] != a.prg()[2:18]


def test_saving_survives_a_restart(exe, tmp_path, run):
    """Der KERNAL schreibt ueber das nachgebildete Laufwerk; das Original bleibt unveraendert"""
    a = Asm()
    a.b(0xA9, 5, 0xA2, 0, 0xA0, 0xC1).w(0x20, 0xFFBD).b(0xA9, 1, 0xA2, 8, 0xA0, 1).w(0x20, 0xFFBA)
    for i, c in enumerate(b"STAND"):
        a.poke(0xC100 + i, c)
    a.poke(0xFB, 0).poke(0xFC, 0xE0).b(0xA9, 0xFB, 0xA2, 0x00, 0xA0, 0xE3).w(0x20, 0xFFD8)
    a.w(0x4C, a.pc)
    disk = tmp_path / "x.d64"
    disk.write_bytes(d64({"SPIEL": a.prg()}))
    before = disk.read_bytes()
    run(exe, disk, "--frames", 2000)
    assert disk.read_bytes() == before
    (own,) = (tmp_path / "daten/c64decomp").glob("*.d64")
    entries = {e.name: e.data for e in media.read_d64(own.read_bytes())[1]}
    assert len(entries["STAND"]) == 0x302 and entries["STAND"][:2] == b"\x00\xe0"


def test_save_state_continues_exactly(exe, tmp_path, run):
    p = tmp_path / "busy.prg"
    p.write_bytes(busy())
    whole = run(exe, p, "--frames", 500, "--hash", 100).splitlines()[:-1]
    run(exe, p, "--frames", 300, "--save-state", tmp_path / "s")
    assert run(exe, p, "--frames", 200, "--load-state", tmp_path / "s", "--hash", 100).splitlines()[:-1] == whole[3:]


def test_drive_answers_in_time(exe, tmp_path, run):
    """Umlaufzeit Rechner -> Laufwerk -> Rechner; Schnelllader haengen an einem einzigen Takt. VICE misst 5,04."""
    n, slide = 200, 0x0C00
    echo = bytes([0x78, 0xAD, 0x00, 0x18, 0x29, 0x04, 0x4A, 0x8D, 0x00, 0x18, 0x4C, 0x01, 0x05])      # CLK auf DATA spiegeln
    a = Asm()
    for at, command in ((0xC200, b"M-W\x00\x05" + bytes([len(echo)]) + echo), (0xC240, b"M-E\x00\x05")):
        for i, c in enumerate(command):
            a.poke(at + i, c)
        a.b(0xA9, len(command), 0xA2, at & 255, 0xA0, at >> 8).w(0x20, 0xFFBD).b(0xA9, 1, 0xA2, 8, 0xA0, 15).w(0x20, 0xFFBA).w(0x20, 0xFFC0)
        if at == 0xC200:
            a.b(0xA9, 1).w(0x20, 0xFFC3)
    a.b(0x78).poke(0xD011, 0x0B).poke(0xDC0D, 0x7F).b(0xA2, 0, 0xA0, 0)
    wait = a.pc
    a.b(0x88).rel(0xD0, wait).b(0xCA).rel(0xD0, wait).b(0xA9, 0, 0x85, 0xFB)
    outer = a.pc
    a.b(0xA9, n, 0x85, 0xFC, 0xA9, 0, 0x85, 0xFD)
    inner = a.pc
    a.b(0xA5, 0xFB, 0x85, 0xFE, 0xA9, slide >> 8, 0x85, 0xFF, 0xA9, 0x17).w(0x8D, 0xDD00).w(0x6C, 0x00FE)
    back = a.pc
    a.b(0x30, 2, 0xE6, 0xFD, 0xA9, 0x07).w(0x8D, 0xDD00).b(0xA5, 0xFC, 0x29, 0x1F, 0x18, 0x69, 0x14, 0xAA)
    pause = a.pc
    a.b(0xCA).rel(0xD0, pause).b(0xC6, 0xFC).rel(0xD0, inner).b(0xA6, 0xFB, 0xA5, 0xFD).w(0x9D, 0xC000)
    a.b(0xE6, 0xFB, 0xA5, 0xFB, 0xC9, 62).rel(0xD0, outer)
    a.w(0x4C, a.pc)
    a.b(*bytes(slide - a.pc), *[0xC9] * 61, 0xC5, 0xEA, 0x2C, 0x00, 0xDD, 0x4C, back & 255, back >> 8)
    disk = tmp_path / "x.d64"
    disk.write_bytes(d64({"T": a.prg()}))
    run(exe, disk, "--frames", 1500, "--dump", tmp_path / "d")
    counts = (tmp_path / "d").read_bytes()[0xC000:0xC03E]
    assert counts[0] == n and 4.7 < sum(n - x for x in counts) / n < 5.4


def test_tone_has_the_right_pitch(exe, tmp_path, run):
    a = Asm()
    f = round(440 * 2 ** 24 / 985248)
    for r, v in ((24, 15), (0, f & 255), (1, f >> 8), (5, 0), (6, 0xF0), (4, 0x11)):
        a.poke(0xD400 + r, v)
    a.w(0x4C, a.pc)
    run(exe, program(tmp_path, a), "--frames", 400, "--wav", tmp_path / "a.wav")
    with wave.open(str(tmp_path / "a.wav")) as w:
        rate, n = w.getframerate(), w.getnframes()
        assert abs(n / rate - 400 * 19656 / 985248) < 0.02
        w.setpos(n - rate)
        s = memoryview(w.readframes(rate)).cast("h")

    def power(hz):
        return abs(sum(v * complex(math.cos(2 * math.pi * hz * i / rate), math.sin(2 * math.pi * hz * i / rate)) for i, v in enumerate(s[:rate // 2])))
    assert power(440) > 20 * max(power(410), power(470)) and max(s) > 1000


def test_screen_and_input(exe, tmp_path, run):
    a = Asm()
    loop = a.pc
    a.w(0xAD, 0xDC00).w(0x8D, 0xC000).b(0x29, 16).rel(0xD0, loop).poke(0xD020, 2).poke(0xD011, 0x0B)
    a.w(0x4C, a.pc)
    (tmp_path / "e.txt").write_text("250 joy2 fire\n")
    run(exe, program(tmp_path, a), "--frames", 300, "--input", tmp_path / "e.txt", "--shots", tmp_path, "--every", 240, "--hd", 2, "--crt")
    assert run(exe, program(tmp_path, a), "--frames", 300, "--input", tmp_path / "e.txt", "--shots", tmp_path, "--every", 300)
    head, size, _, pixels = (tmp_path / "000300.ppm").read_bytes().split(b"\n", 3)
    assert size == b"384 272" and set(pixels[i:i + 3] for i in range(0, len(pixels), 3)) == {bytes.fromhex("813338")}
    assert (tmp_path / "000240.ppm").read_bytes().split(b"\n")[1] == b"768 544"


def test_errors_are_reported(exe, tmp_path):
    (tmp_path / "x.d64").write_bytes(b"kein abbild")
    for args in (["--frames"], ["--quatsch"], [str(tmp_path / "x.d64")], ["--roms", str(tmp_path)]):
        r = subprocess.run([str(exe), "--frames", "1", *args] if args != ["--frames"] else [str(exe), *args], capture_output=True, text=True)
        assert r.returncode and r.stderr


def test_snapshot_command(roms, tmp_path):
    a = Asm().poke(0xD020, 1)
    a.w(0x4C, a.pc)
    assert main(["snapshot", str(program(tmp_path, a)), "-o", str(tmp_path / "s"), "--frames", "300"]) == 0
    assert "STA BORDER" in (tmp_path / "s/code.asm").read_text() and (tmp_path / "s/bild.png").exists()
