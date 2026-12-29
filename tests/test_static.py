"""Alles, was ohne ROMs und Compiler auskommt"""
import zipfile

import pytest
from mk import Asm, d64, t64

from c64decomp import disasm, gfx, media, mos, recomp
from c64decomp.cli import main


def test_table_is_complete():
    assert all(n and m in mos.SIZE for n, m in mos.OPS)
    assert sum(mos.LEGAL) == 151


@pytest.mark.parametrize("op,want", [(0xA9, 2), (0xBD, 4), (0x9D, 5), (0xFE, 7), (0x91, 6), (0xB1, 5), (0x20, 6), (0x6C, 5), (0x00, 7), (0xD3, 8), (0x06, 5)])
def test_cycles(op, want):
    assert mos.cycles(op) == want


def test_d64_roundtrip():
    files = {"EINS": bytes([1, 8]) + bytes(range(256)) * 3, "ZWEI": bytes([0, 0x20]) + b"x" * 252}
    title, entries = media.read_d64(d64(files, "MEINE DISK"))
    assert title == "MEINE DISK"
    assert {e.name: e.data for e in entries} == files
    assert entries[1].start == 0x2000


def test_d64_broken_chain_ends():
    img = bytearray(d64({"A": bytes(600)}))
    first = next(i for i in range(0, len(img), 256) if img[i] == 17)
    img[first] = 99                                     # Verweis auf eine Spur, die es nicht gibt
    assert len(media.read_d64(bytes(img))[1][0].data) == 254


def test_t64_with_wrong_end_address():
    prg = bytes([1, 8]) + bytes(range(200))
    img = bytearray(t64({"A": prg, "B": prg}))
    img[64 + 4:64 + 6] = b"\xc6\xc3"
    assert [e.data for e in media.read_t64(bytes(img))[1]] == [prg, prg]


def test_zip_and_errors(tmp_path):
    z = tmp_path / "spiel.rp9"
    with zipfile.ZipFile(z, "w") as f:
        f.writestr("a/spiel.d64", d64({"A": b"\1\10abc"}))
        f.writestr("liesmich.txt", "x")
    (disk,) = media.unpack_all([z], tmp_path / "m")
    assert media.read(disk)[1][0].name == "A"
    with pytest.raises(media.MediaError):
        media.unpack_all([tmp_path / "fehlt.d64"], tmp_path)
    (tmp_path / "kaputt.d64").write_bytes(b"123")
    assert main(["info", str(tmp_path / "kaputt.d64")]) == 1


def test_listing_separates_code_and_data(tmp_path):
    a = Asm()
    a.poke(0xD020, 5).w(0x20, 0xFFD2).w(0x4C, a.org + 14).b(1, 2, 3).b(0x60)
    p = tmp_path / "x.prg"
    p.write_bytes(a.prg())
    assert main(["disasm", str(p), "-o", str(tmp_path / "x.asm")]) == 0
    text = (tmp_path / "x.asm").read_text()
    assert "STA BORDER" in text and "JSR CHROUT" in text and "JMP L081E" in text and "$01,$02,$03" in text


def test_labels_only_where_something_jumps():
    mem = bytes(0x1000) + bytes.fromhex("a9008d20d0d0f960").ljust(0xF000, b"\0")
    text = disasm.listing(mem, 0x1000, 0x1008, [0x1000, 0x1002, 0x1005, 0x1007])      # Messung nennt jeden gelaufenen Befehl
    assert text.count(":\n") == 1 and "BNE L1000" in text


def test_basic_sys():
    mem = bytes(0x0801) + Asm().prg()[2:]
    assert disasm.basic_sys(mem.ljust(0x10000, b"\0")) == 0x0810
    digit_behind = mem[:0x080D] + b"\x78\x30\x31"           # Programmbytes, die wie Ziffern aussehen
    assert disasm.basic_sys(digit_behind.ljust(0x10000, b"\0")) == 0x0810


def test_pictures():
    koala = bytes([0, 0x60]) + bytes([0b00011011]) * 8000 + bytes([0x23]) * 1000 + bytes([4]) * 1000 + bytes([1])
    im = gfx.picture(koala)
    assert [im.getpixel((x, 0)) for x in range(0, 8, 2)] == [1, 2, 3, 4]
    assert gfx.picture(bytes(100)) is None
    assert gfx.cells(bytes(640), 3, 21, 4).size == (4 * 25 + 1, 3 * 22 + 1)


def test_self_modified_operand_is_read_at_runtime():
    (lay,) = recomp.load_trace("c000 a901ea\nc000 a902ea\nc002 ea6060\n")
    assert lay.variable == {0xC001}
    tr = recomp.Translator()
    tr.add(lay)
    assert "V(0xc001)" in tr.code[0] and tr.count == 2


def test_self_modified_opcode_gets_its_own_chunk():
    layers = recomp.load_trace("c000 eac8ea\nc000 eacaea\nc001 c8ea60\nc001 caea60\nc002 ea60ff\nc003 60ffff\n")
    tr = recomp.Translator()
    for lay in layers:
        tr.add(lay)
    assert any(c.startswith("{0xc001,0xc002,") for c in tr.chunks)


def test_no_chunk_crosses_a_bank_border():
    tr = recomp.Translator()
    for lay in recomp.load_trace("9ffe eaeaea\n9fff eaeaea\na000 ea60ff\na001 60ffff\ncfff a901ea\n"):
        tr.add(lay)
    assert [c.split(",")[:2] for c in tr.chunks] == [["{0x9ffe", "0xa000"], ["{0xa000", "0xa002"]] and tr.skipped == 1
