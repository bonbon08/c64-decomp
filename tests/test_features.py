"""Startmenue, Einstellungen, Profile, Grafikpakete, Weiterlernen, Vorfuehrung und die uebrigen Werkzeuge"""
import os
import struct
import subprocess

import pytest
from mk import Asm, d64, g64, t64
from PIL import Image

from c64decomp import decompile, disasm, flux, media, pack, port, viewer
from c64decomp.cli import main


@pytest.fixture
def window(tmp_path):
    """Startet das Fenster ohne Bildschirm und bedient es aus einer Datei"""
    def go(exe, *args, keys, folder="daten"):
        f = tmp_path / "tasten.txt"
        f.write_text(keys)
        r = subprocess.run([str(exe), *map(str, args), "--keys", str(f)], capture_output=True, text=True, timeout=90,
                           env={**os.environ, "SDL_VIDEODRIVER": "dummy", "SDL_AUDIODRIVER": "dummy", "XDG_DATA_HOME": str(tmp_path / folder),
                                "XDG_CONFIG_HOME": str(tmp_path / "config")})
        assert r.returncode == 0, r.stderr
        return r.stdout + r.stderr
    return go


def loop_game(path, color=2, extra=()):
    a = Asm().poke(0xD020, color).poke(0xD011, 0x0B)
    loop = a.pc
    a.w(0xAD, 0xDC00).w(0x8D, 0xC000).w(0xEE, 0xC001).b(*extra).w(0x4C, loop)
    path.write_bytes(a.prg())
    return path


def middle(path):
    with Image.open(path) as im:
        return im.convert("RGB").getpixel((im.width // 2, im.height // 8))


RED, BLUE = (0x81, 0x33, 0x38), (0x70, 0x6D, 0xEB)


def test_start_menu_play_save_and_continue(exe, tmp_path, window):
    p = loop_game(tmp_path / "s.prg")
    window(exe, p, "--no-learn", keys=f"5 key Return\n400 shot {tmp_path}/a.ppm\n401 key F6\n2000 quit\n")
    assert middle(tmp_path / "a.ppm") == RED
    states = sorted(x.name for x in (tmp_path / "daten/c64decomp").glob("*.state"))
    assert [x.split(".")[1] for x in states] == ["0", "1"] and states[0].startswith(port.disk_id(p))
    # "Weitermachen" steht jetzt oben: das Bild ist sofort das des Spiels
    window(exe, p, "--no-learn", keys=f"5 key Return\n9 shot {tmp_path}/b.ppm\n12 quit\n")
    assert middle(tmp_path / "b.ppm") == RED


def test_built_program_finds_its_game(roms, tmp_path, run):
    """Per Doppelklick, also ohne Angabe und aus einem fremden Ordner"""
    p = loop_game(tmp_path / "s.prg")
    exe = port.port([p], tmp_path / "o", [], 300, False, log=lambda s: None)
    p.unlink()
    for args, there in (([], True), (["--basic"], False)):
        run(exe, "--frames", 400, "--dump", tmp_path / "d", *args)
        assert ((tmp_path / "d").read_bytes()[0xC001] != 0xFF and (tmp_path / "d").read_bytes()[0x0810:0x0815] == bytes([0xA9, 2, 0x8D, 0x20, 0xD0])) == there


def test_short_new_game_keeps_the_old_state(exe, tmp_path, window):
    p = loop_game(tmp_path / "s.prg")
    window(exe, p, "--no-learn", keys="5 key Return\n1600 quit\n")
    state = next((tmp_path / "daten/c64decomp").glob("*.0.state"))
    before = state.read_bytes()
    window(exe, p, "--no-learn", keys="5 key Down\n7 key Return\n100 quit\n")
    assert state.read_bytes() == before


def test_settings_are_kept(exe, tmp_path, window):
    p = loop_game(tmp_path / "s.prg")
    window(exe, p, "--no-learn", "--play", keys="20 key F10\n30 quit\n")
    text = (tmp_path / "config/c64decomp/einstellungen.txt").read_text()
    assert f"spiel {port.disk_id(p)} 0 1 " in text


@pytest.mark.parametrize("kind", ["prg", "t64", "d64", "g64"])
def test_disk_id_matches_the_runtime(exe, tmp_path, window, kind):
    prg = loop_game(tmp_path / "s.prg")
    disk = tmp_path / f"s.{kind}"
    if kind != "prg":
        img = d64({"SPIEL": prg.read_bytes()})
        disk.write_bytes(t64({"SPIEL": prg.read_bytes()}) if kind == "t64" else img if kind == "d64" else g64(img))
    window(exe, disk, "--no-learn", "--play", keys="20 key F6\n30 quit\n")
    assert next((tmp_path / "daten/c64decomp").glob("*.1.state")).name.startswith(port.disk_id(disk))


def test_profile_presses_and_hints(exe, tmp_path, run):
    a = Asm().poke(0xC010, 0x55)
    loop = a.pc
    a.w(0xAD, 0xDC01).b(0x29, 16).rel(0xD0, loop).poke(0xC010, 0x66)
    a.w(0x4C, a.pc)
    p = tmp_path / "s.prg"
    p.write_bytes(a.prg())
    (tmp_path / "p.txt").write_text("name Probe\nport 1\nhint C010 55 Warte\npress C010 55 fire1 20\n")
    run(exe, p, "--frames", 400, "--dump", tmp_path / "d")
    assert (tmp_path / "d").read_bytes()[0xC010] == 0x55
    run(exe, p, "--frames", 400, "--dump", tmp_path / "d", "--profile", tmp_path / "p.txt")
    assert (tmp_path / "d").read_bytes()[0xC010] == 0x66
    (tmp_path / "p.txt").write_text("quatsch\n")
    assert subprocess.run([str(exe), str(p), "--frames", "1", "--profile", str(tmp_path / "p.txt")], capture_output=True).returncode


def sprite_game(path):
    a = Asm()
    for i in range(63):
        a.poke(0x3000 + i, 0xFF if i % 3 else 0x3C)
    a.poke(0x07F8, 0xC0).poke(0xD000, 150).poke(0xD001, 120).poke(0xD027, 7).poke(0xD015, 1)
    a.w(0x4C, a.pc)
    path.write_bytes(a.prg())
    return path


def test_graphics_pack_round_trip(exe, tmp_path, run):
    p = sprite_game(tmp_path / "s.prg")
    run(exe, p, "--frames", 400, "--dump-gfx", tmp_path / "g.bin")
    assert main(["pack", str(tmp_path / "g.bin"), "-o", str(tmp_path / "bilder")]) == 0
    images = {x: Image.open(x).size for x in (tmp_path / "bilder/orig").glob("*.png")}
    (sprite,) = [x for x, size in images.items() if size == (24, 21)]
    assert set(images.values()) == {(24, 21), (8, 8)}
    # das Sprite gruen faerben und wieder einpacken: an seiner Stelle steht dann Gruen im Bild
    hd = tmp_path / "bilder/hd" / sprite.name
    with Image.open(hd) as im:
        assert im.size == (96, 84)
        green = Image.new("RGBA", im.size, (0, 255, 0, 255))
        green.putalpha(im.convert("RGBA").getchannel("A"))
        green.save(hd)
    assert main(["pack", "--hd", str(tmp_path / "bilder/hd"), "-o", str(tmp_path / "p.bin")]) == 0
    count = {}
    for name, extra in (("ohne", []), ("mit", ["--pack", tmp_path / "p.bin"])):
        (tmp_path / name).mkdir()
        run(exe, p, "--frames", 400, "--shots", tmp_path / name, "--every", 400, "--hd", 4, *extra)
        with Image.open(tmp_path / name / "000400.ppm") as im:
            assert im.size == (1536, 1088)
            count[name] = sum(n for n, c in im.convert("RGB").getcolors(1 << 20) if c == (0, 255, 0))
    assert count["ohne"] == 0 and count["mit"] > 4000
    assert main(["pack", str(tmp_path / "g.bin"), "--auto", "-o", str(tmp_path / "auto.bin")]) == 0
    with pytest.raises(pack.PackError):
        pack.read_dump(b"C6DP" + struct.pack("<I", 3))


@pytest.mark.parametrize("options", [["--aa", 2], ["--aa", 16, "--blend"], ["--smooth", "--crt"], ["--hd", 8, "--aa", 4]])
def test_picture_options_do_not_change_the_game(exe, tmp_path, run, options):
    p = sprite_game(tmp_path / "s.prg")
    want = run(exe, p, "--frames", 300, "--hash", 50)
    assert run(exe, p, "--frames", 300, "--hash", 50, "--shots", tmp_path, "--every", 300, *options) == want


def test_keep_learning_adds_code(roms, exe, tmp_path):
    """Beim ersten Mal interpretiert, beim zweiten Start uebersetzt, bei gleichem Ergebnis"""
    p = loop_game(tmp_path / "s.prg", extra=(0xE8, 0xC8, 0x8A, 0x65, 0xFB, 0x85, 0xFB))
    env = {**os.environ, "XDG_DATA_HOME": str(tmp_path / "daten"), "XDG_CACHE_HOME": str(tmp_path / "cache")}
    out = [subprocess.run([str(exe), str(p), "--frames", "500", "--hash", "100", "--keep-learning"], capture_output=True, text=True, env=env, timeout=90) for _ in range(2)]
    assert all(r.returncode == 0 for r in out), out
    lines = [[z for z in r.stdout.splitlines() if not z.startswith("Gelerntes")] for r in out]
    assert "Gelerntes" in out[1].stdout, out[1].stdout + out[1].stderr
    n = [int(x[-1].split("Interpreter ")[1].split()[0]) for x in lines]
    assert lines[0][:-1] == lines[1][:-1] and n[1] < n[0] / 5


def test_verify_finds_nothing(roms, tmp_path, run):
    p = loop_game(tmp_path / "s.prg")
    exe = port.port([p], tmp_path / "o", [], 400, False, log=lambda s: None)
    out = run(exe, p, "--frames", 400, "--verify", 3)
    assert int(out.split("Geprueft: ")[1].split()[0]) > 1000 and " 0 Abweichungen" in out


def test_bundle_with_profile_and_demo(roms, tmp_path, window):
    p = loop_game(tmp_path / "s.prg")
    port.port([p], tmp_path / "o", [], 400, False, log=lambda s: None)
    (tmp_path / "p.txt").write_text("name Probe\ninfo Hallo\n")
    (tmp_path / "demo.txt").write_text("300 start\n340 joy2 up\n600 end\n")
    exe = port.bundle([p], tmp_path / "o", tmp_path / "eins", None, [], tmp_path / "p.txt", None, tmp_path / "demo.txt", log=lambda s: None)
    data = exe.read_bytes()
    assert b"@/demo/anfang.state" in data and b"info Hallo" in data
    window(exe, "--no-learn", keys=f"3 shot {tmp_path}/a.ppm\n5 quit\n")
    assert middle(tmp_path / "a.ppm") == RED                                   # die Vorfuehrung laeuft gleich ab Bild 300


def scp(g, stride):
    """Macht aus einem G64 eine Rohabtastung mit einer Umdrehung je Spur"""
    table, body = [0] * 168, b""
    for i in range(42):
        at, speed = (struct.unpack_from("<I", g, 12 + 8 * i + k)[0] for k in (0, 336))
        if not at or i * stride >= 168:
            continue
        size = struct.unpack_from("<H", g, at)[0]
        bits = "".join(f"{b:08b}" for b in g[at + 2:at + 2 + size])
        cell = (16 - speed) * 10                                               # 25-ns-Schritte: 4,00 bis 3,25 us
        gaps = [len(z) + 1 for z in bits[:bits.rindex("1")].split("1")]
        times = [n * cell + (k * 7 % 21 - 10) for k, n in enumerate(gaps)]     # mit etwas Zittern
        table[i * stride] = 16 + 168 * 4 + len(body)
        body += b"TRK" + bytes([i * stride]) + struct.pack("<3I", 8000000, len(times), 16) + struct.pack(f">{len(times)}H", *times)
    return b"SCP" + bytes([0x24, 0, 1, 0, 167, 0, 0, 0, 0]) + bytes(4) + struct.pack("<168I", *table) + body


@pytest.mark.parametrize("stride", [4, 2, 1])
def test_flux_becomes_a_playable_disk(exe, tmp_path, run, stride):
    a = Asm().poke(0xC000, 0x47)
    a.w(0x4C, a.pc)
    a.b(*(i * 13 & 255 for i in range(1500)))
    (tmp_path / "x.scp").write_bytes(scp(g64(d64({"SPIEL": a.prg()})), stride))
    (disk,) = media.unpack_all([tmp_path / "x.scp"], tmp_path / "m")
    assert disk.suffix == ".g64"
    run(exe, disk, "--frames", 1500, "--dump", tmp_path / "d")
    d = (tmp_path / "d").read_bytes()
    assert d[0xC000] == 0x47 and d[0x0801:0x0801 + len(a.prg()) - 2] == a.prg()[2:]


def test_flux_errors(tmp_path):
    for data in (b"", b"SCP" + bytes(2000), b"SCP" + bytes([0, 0, 1, 0, 167, 0, 0, 0, 0]) + bytes(4 + 672)):
        with pytest.raises(flux.FluxError):
            flux.convert(data)


def test_viewer_page(tmp_path):
    p = sprite_game(tmp_path / "a<b.prg")
    assert main(["view", str(p), "-o", str(tmp_path / "v.html")]) == 0
    text = (tmp_path / "v.html").read_text()
    assert "a&lt;b.prg" in text and "__" not in text.replace("__proto__", "") and "let off=2049" in text
    assert len(viewer.build(bytes(65536), "x")) > 65536


def test_functions_and_decompiler(tmp_path):
    a = Asm()
    a.w(0x20, 0x0820).poke(0xD020, 5)
    a.w(0x4C, a.pc)
    a.b(*bytes(0x0820 - a.pc)).b(0xA2, 3).w(0x8E, 0xD021).b(0x60)
    prg = tmp_path / "p.prg"
    prg.write_bytes(a.prg())
    mem = bytes(0x0801) + a.prg()[2:]
    mem = mem.ljust(65536, b"\0")
    funcs, code = decompile.functions(mem, [disasm.basic_sys(mem)], 0x0801, 0x0900)
    assert funcs == [0x0810, 0x0820] and 0x0822 in code
    try:
        decompile.find_ghidra()
    except decompile.GhidraError:
        pytest.skip("kein Ghidra")
    assert main(["decompile", str(prg), "-o", str(tmp_path / "p.c")]) == 0
    text = (tmp_path / "p.c").read_text()
    assert "sub_0820" in text and "BORDER = 5" in text and "BACKGROUND = 3" in text
