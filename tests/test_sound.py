"""Klangausgabe mit einem eigenen kleinen Abspielprogramm"""
import os
import struct
import subprocess
import time
import wave
from array import array

import pytest
from mk import Asm

from c64decomp import sound

INIT, PLAY = 0x1000, 0x1003
SONG, POS, TICK, TABLE = 0x1200, 0x1201, 0x1202, 0x1210
NOTES = [[17, 21, 25, 34, 25, 21, 17, 13, 17, 19, 22, 25, 28, 25, 22, 19],
         [34, 32, 30, 28, 26, 24, 22, 20, 18, 20, 22, 24, 26, 28, 30, 32],
         [12, 24, 12, 24, 14, 28, 14, 28, 16, 32, 16, 32, 18, 36, 18, 36]]


def tune(how):
    """`how`: Schleife ruft die Routine auf, Interrupt ueber $0314 oder ueber $FFFE"""
    p = Asm(INIT)
    p.w(0x4C, INIT + 6).w(0x4C, 0)
    p.w(0x8D, SONG).b(0xA9, 0, 0xA2, 24)
    clear = p.pc
    p.w(0x9D, 0xD400).b(0xCA).rel(0x10, clear)
    p.w(0x8D, POS).w(0x8D, TICK).poke(0xD406, 0xF0).poke(0xD418, 15).b(0x60)
    play = p.pc
    p.code[4:6] = play.to_bytes(2, "little")
    if how == "fffe":
        p.b(0x48, 0x8A, 0x48)
    p.w(0xEE, TICK).w(0xAD, TICK).w(0x8D, 0xD402).b(0x29, 7)
    p.b(0xD0, 0)
    skip = [len(p.code)]
    p.w(0xAD, SONG).b(0xC9, 3).b(0xB0, 0)
    skip.append(len(p.code))
    p.b(0x0A, 0x0A, 0x0A, 0x0A).w(0x0D, POS).b(0xAA).w(0xBD, TABLE).w(0x8D, 0xD401).poke(0xD404, 0x10).poke(0xD404, 0x11)
    p.w(0xAE, POS).b(0xE8, 0x8A, 0x29, 15).w(0x8D, POS)
    for s in skip:
        p.code[s - 1] = len(p.code) - s
    if how == "jsr":
        p.b(0x60)
    else:
        p.poke(0xD019, 0xFF)
        p.w(0x4C, 0xEA31) if how == "0314" else p.b(0x68, 0xAA, 0x68, 0x40)
    p.code += bytes(TABLE - p.pc) + bytes(sum(NOTES, []))

    a = Asm()
    a.b(0x78, 0xA9, 1).w(0x20, INIT)
    if how == "jsr":
        wait = a.pc
        a.w(0xAD, 0xD012).b(0xC9, 200).rel(0xD0, wait).w(0x20, PLAY)
        leave = a.pc
        a.w(0xAD, 0xD012).b(0xC9, 200).rel(0xF0, leave)
        a.w(0x4C, wait)
    else:
        vector = 0x0314 if how == "0314" else 0xFFFE
        a.poke(0xDC0D, 0x7F).w(0xAD, 0xDC0D).poke(vector, play & 255).poke(vector + 1, play >> 8)
        a.poke(0xD012, 100).poke(0xD011, 0x1B).poke(0xD01A, 1)
        if how == "fffe":
            a.b(0xA9, 0x35, 0x85, 1)
        a.b(0x58)
        a.w(0x4C, a.pc)
    a.code += bytes(INIT - a.pc) + p.code
    return a.prg()


def level(path):
    with wave.open(str(path)) as w:
        s = array("h", w.readframes(w.getnframes()))
    later = s[sound.RATE:]                                  # das Einschalten der Lautstaerke knackt wie beim echten SID
    return max(later) - min(later), len(s) / sound.RATE


@pytest.mark.parametrize("how", ["jsr", "0314", "fffe"])
def test_export(roms, tmp_path, how):
    prg = tmp_path / "lied.prg"
    prg.write_bytes(tune(how))
    out, said = tmp_path / "klang", []
    n = sound.export([prg], out, 900, seconds=20, stems=how == "jsr", log=said.append)
    assert n["sid"] == 1 and n["lied"] == 3, said
    sid = (out / "musik01.sid").read_bytes()
    assert sid[:4] == b"PSID" and struct.unpack_from(">H", sid, 14)[0] == 3 and len(sid) < 1200
    height, seconds = level(out / "lied01.wav")
    assert height > 1000 and seconds > 4
    mid = (out / "lied01.mid").read_bytes()
    assert mid[:4] == b"MThd" and mid.count(b"MTrk") == 4
    if how == "jsr":
        assert "Start $1000" in said[1] and any("wiederholt sich" in s for s in said)
        assert level(out / "lied01_stimme1.wav")[0] > 1000 > 300 > level(out / "lied01_stimme2.wav")[0]


def test_packed_sid(roms, exe, tmp_path):
    """Reicht das Abbild ueber den ganzen Speicher, verteilt die Startroutine die Teile"""
    body = tune("jsr")[2 + INIT - 0x0801:]
    ram = bytearray(65536)
    ram[INIT:INIT + len(body)] = body
    touched = bytearray(65536)
    touched[INIT:INIT + len(body)] = b"\1" * len(body)
    for a in (0x0410, 0xCFF0):
        ram[a], touched[a] = 0x5A, 1
    p = sound.Player(PLAY, 0, sound.FRAME, bytes(ram) + bytes([0, 0, 0, 0x2F, 0x37]) + bytes(28), INIT, [0, 2])
    run = sound.Runner(exe, tmp_path, [])
    sid = sound.make_sid(p, bytes(touched), "Test")
    assert len(sid) < 1500 and sid[0x79] > 8
    for i, song in enumerate(p.songs):
        want = run.call(p, song, 10)["play"]
        assert len(want) > 300 and sound.verify_sid(run, sid, p, i, want)


def test_logging_changes_nothing(exe, tmp_path, run):
    """--sound-log und --wav aendern nichts am Lauf"""
    prg = tmp_path / "lied.prg"
    prg.write_bytes(tune("0314"))
    plain = run(exe, prg, "--frames", 400, "--hash", 20)
    logged = run(exe, prg, "--frames", 400, "--hash", 20, "--sound-log", tmp_path / "l", "--wav", tmp_path / "w.wav")
    assert plain.splitlines()[:-1] == logged.splitlines()[:-1]
    log = sound.read_log(tmp_path / "l")
    assert log and all(0 <= w.reg < 32 for w in log) and [w.clk for w in log] == sorted(w.clk for w in log)


def test_midi_pitch():
    freq = round(440 * 2 ** 24 / sound.CLOCK)
    w = [sound.Write(0, 24, 15, []), sound.Write(1, 0, freq & 255, []), sound.Write(2, 1, freq >> 8, []), sound.Write(3, 6, 0xF0, []),
         sound.Write(4, 4, 0x21, []), sound.Write(sound.CLOCK, 4, 0x20, [])]
    m = sound.midi(w, 0, sound.CLOCK * 2, "x")
    assert m.count(bytes([0x90, 69])) == 1 and m.count(bytes([0x80, 69])) == 1


def test_samples():
    w = [sound.Write(k * 200, 24, k // 4 % 16, []) for k in range(2000)]
    (rate, data), = sound.samples(w)
    assert abs(rate - sound.CLOCK / 200) < 5 and len(data) == 2000


def test_record_replays(exe, tmp_path, run):
    """Im Fenster gespielte Eingaben ergeben ohne Fenster denselben Lauf"""
    script, rec = tmp_path / "ein.txt", tmp_path / "mit.txt"
    script.write_text("60 key a\n80 joy2 left fire\n90 joy2\n100 type hi\n")
    window = subprocess.Popen([str(exe), "--input", str(script), "--record", str(rec)], stdout=subprocess.DEVNULL,
                              env={**os.environ, "SDL_VIDEODRIVER": "dummy", "SDL_AUDIODRIVER": "dummy", "XDG_DATA_HOME": str(tmp_path / "daten")})
    time.sleep(5)
    window.terminate()
    window.wait(10)
    lines = rec.read_text().splitlines()
    assert int(lines[-1].split()[0]) > 130 and any("joy2 left fire" in s for s in lines) and "disk" not in rec.read_text()
    a, b = (run(exe, "--frames", 130, "--hash", 10, "--input", f) for f in (script, rec))
    assert a.splitlines()[:-1] == b.splitlines()[:-1]
