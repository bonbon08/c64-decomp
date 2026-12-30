"""Mods und Umzug von Spielstaenden"""
import io
import os
import subprocess
import zipfile

import pytest
from mk import Asm, d64, t64

from c64decomp import cli, media, mod, port


def program(seed=0):
    """Zaehlt in $C100; Farbe und Zieladresse lassen sich aendern"""
    a = Asm().poke(0xC200, seed)
    loop = a.pc
    a.w(0xEE, 0xC100).poke(0xC300, 0x11).w(0x4C, loop)
    return a.prg()


@pytest.fixture(params=["prg", "t64", "d64"])
def medium(request, tmp_path):
    p = tmp_path / f"spiel.{request.param}"
    p.write_bytes({"prg": lambda x: x, "t64": lambda x: t64({"SPIEL": x}), "d64": lambda x: d64({"SPIEL": x})}[request.param](program()))
    return p


@pytest.fixture
def disk(tmp_path):
    p = tmp_path / "a.d64"
    p.write_bytes(d64({"SPIEL": program()}))
    return p


def run(exe, game, home, *args, ok=True):
    r = subprocess.run([str(exe), str(game), *map(str, args)], capture_output=True, text=True, timeout=90,
                       env={**os.environ, "XDG_DATA_HOME": str(home), "HOME": str(home), "XDG_CONFIG_HOME": str(home / "cfg"), "SDL_VIDEODRIVER": "dummy", "SDL_AUDIODRIVER": "dummy"})
    assert (r.returncode == 0) == ok, r.stdout + r.stderr
    return r.stdout + r.stderr


def ram(exe, game, tmp, *args):
    run(exe, game, tmp / "h", "--frames", 500, "--dump", tmp / "ram", *args)
    return (tmp / "ram").read_bytes()


def make(root, game, *lines):
    root.mkdir(exist_ok=True)
    (root / "mod.txt").write_text("\n".join([f"name {root.name}", f"id {port.disk_id(game)}", *lines]) + "\n")
    return root


# -- Speicher und Medien ----------------------------------------------------
def test_poke_patch_and_condition(exe, tmp_path, disk):
    m = make(tmp_path / "m", disk, "# Hinweis", "poke c400 0102", "poke c410 aa wenn c400 0102", "poke c420 bb wenn c400 0909", "patch c401 02 07")
    r = ram(exe, disk, tmp_path, "--mod", m)
    assert r[0xC400] == 1 and r[0xC410] == 0xAA and r[0xC420] != 0xBB and r[0xC401] in (2, 7)
    assert ram(exe, disk, tmp_path)[0xC410] != 0xAA


def test_changed_medium(exe, tmp_path, medium):
    """Programm auf Diskette oder Kassette geaendert: ein anderer Wert landet im Speicher, das Original bleibt."""
    before = medium.read_bytes()
    raw = bytearray(before)
    raw[raw.index(bytes.fromhex("a9118d00c3")) + 1] = 0x22
    new = tmp_path / f"neu{medium.suffix}"
    new.write_bytes(raw)
    assert cli.main(["mod", str(tmp_path / "m"), "--medium", str(medium), "--changed", str(new), "--zip"]) == 0
    assert len((tmp_path / "m/medium1.patch").read_bytes()) == 16 + 8 + 1               # nur das eine geaenderte Byte
    assert ram(exe, medium, tmp_path, "--mod", tmp_path / "m")[0xC300] == 0x22
    assert ram(exe, medium, tmp_path)[0xC300] == 0x11 and medium.read_bytes() == before
    assert sorted(zipfile.ZipFile(tmp_path / "m.zip").namelist()) == ["m/medium1.patch", "m/mod.txt"]
    other = tmp_path / "anderes.prg"
    other.write_bytes(program(1))
    assert "anderen Spiel" in run(exe, other, tmp_path / "h", "--frames", 1, "--mod", tmp_path / "m", ok=False)


def test_saves_on_disk_stay_free_of_the_mod(exe, tmp_path):
    """Schreibt das Spiel auf eine geaenderte Diskette, steht in der gesicherten Kopie nur das Geschriebene, nicht die Aenderung"""
    a = Asm()
    a.b(0xA9, 5, 0xA2, 0, 0xA0, 0xC1).w(0x20, 0xFFBD).b(0xA9, 1, 0xA2, 8, 0xA0, 1).w(0x20, 0xFFBA)
    for i, c in enumerate(b"STAND"):
        a.poke(0xC100 + i, c)
    a.poke(0xFB, 0).poke(0xFC, 0xE0).b(0xA9, 0xFB, 0xA2, 0x00, 0xA0, 0xE3).w(0x20, 0xFFD8).poke(0xC300, 0x11)
    a.w(0x4C, a.pc)
    game, new = tmp_path / "a.d64", tmp_path / "b.d64"
    game.write_bytes(d64({"SPIEL": a.prg()}))
    raw = bytearray(game.read_bytes())
    raw[raw.index(bytes.fromhex("a9118d00c3")) + 1] = 0x22
    new.write_bytes(raw)
    mod.create(tmp_path / "m", [game], [new])
    run(exe, game, tmp_path / "h", "--frames", 2000, "--dump", tmp_path / "ram", "--mod", tmp_path / "m")
    assert (tmp_path / "ram").read_bytes()[0xC300] == 0x22
    own = (tmp_path / "h/c64decomp" / f"{port.disk_id(game)}.d64").read_bytes()
    entries = {e.name: e.data for e in media.read_d64(own)[1]}
    assert len(entries["STAND"]) == 0x302 and entries["SPIEL"] == a.prg()
    # und beim naechsten Mal wirkt der Mod trotz der gesicherten Kopie
    run(exe, game, tmp_path / "h", "--frames", 2000, "--dump", tmp_path / "ram", "--mod", tmp_path / "m")
    assert (tmp_path / "ram").read_bytes()[0xC300] == 0x22


@pytest.mark.parametrize("line", ["poke c400 abc", "poke ffff 0000", "patch c400 01 0203", "poke c400 01 wenn", "poke c400"])
def test_bad_lines_are_named(exe, tmp_path, disk, line):
    assert "Mod " in run(exe, disk, tmp_path / "h", "--frames", 1, "--mod", make(tmp_path / "m", disk, line), ok=False)


def test_broken_patch_is_refused(exe, tmp_path, disk):
    m = make(tmp_path / "m", disk)
    head = b"C6PATCH1" + int(port.disk_id(disk), 16).to_bytes(8, "little")
    for bad in (b"", b"C6PATCH1", head + b"\xff" * 8, head + bytes(4), head + bytes(4) + (99).to_bytes(4, "little") + b"x", b"C6PATCH1" + bytes(8)):
        (m / "medium1.patch").write_bytes(bad)
        assert "Medienänderung" in run(exe, disk, tmp_path / "h", "--frames", 1, "--mod", m, ok=False)


def test_mod_changes_translated_code(roms, tmp_path):
    p = tmp_path / "s.prg"
    p.write_bytes(program())
    exe = port.port([p], tmp_path / "o", [], 400, False, log=lambda s: None)
    m = make(tmp_path / "m", p, "patch " + f"{0x810 + 8:x}" + " a9118d00c3 a9228d00c3")
    assert ram(exe, p, tmp_path)[0xC300] == 0x11
    a = ram(exe, p, tmp_path, "--mod", m)
    assert a[0xC300] == 0x22 and a == ram(exe, p, tmp_path, "--mod", m, "--interp")


# -- Einrichten -------------------------------------------------------------
def test_install_from_zip_and_folder(exe, tmp_path, disk):
    home, m = tmp_path / "h", make(tmp_path / "Mein Mod", disk, "poke c400 01")
    root = home / "c64decomp/mods" / port.disk_id(disk)
    assert "Mein Mod" in run(exe, disk, home, "--install-mod", mod.pack(m))
    assert (root / "Mein_Mod/mod.txt").read_text() == (m / "mod.txt").read_text() and (root / "aktiv.txt").read_text() == "Mein_Mod\n"
    make(m, disk, "poke c400 02")
    run(exe, disk, home, "--install-mod", m)                             # neue Fassung ersetzt die alte
    assert "02" in (root / "Mein_Mod/mod.txt").read_text()
    assert sorted(p.name for p in root.iterdir()) == ["Mein_Mod", "aktiv.txt"]


def test_zip_cannot_leave_its_folder(exe, tmp_path, disk):
    home, z = tmp_path / "h", tmp_path / "boese.zip"
    outside = tmp_path / "ausserhalb.txt"
    with zipfile.ZipFile(z, "w") as f:
        f.writestr("mod.txt", "name x\n")
        for n in ("../raus.txt", str(outside), "a/../../raus.txt", ".versteckt", "a\\..\\raus.txt"):
            f.writestr(n, "x")
    run(exe, disk, home, "--install-mod", z)
    assert sorted(p.name for p in home.rglob("*") if p.is_file()) == ["aktiv.txt", "mod.txt"]
    assert not outside.exists() and not list(tmp_path.rglob("raus.txt"))
    z.write_bytes(z.read_bytes()[:-30])
    run(exe, disk, home, "--install-mod", z, ok=False)
    with zipfile.ZipFile(z, "w") as f:
        f.writestr("liesmich.txt", "x")
    assert "mod.txt fehlt" in run(exe, disk, home, "--install-mod", z, ok=False)


def test_menu_drop_toggle_and_export(exe, tmp_path, disk):
    """Mod ins Fenster ziehen, abschalten, wieder einschalten; Spielstand ausgeben und hereinziehen"""
    home, m = tmp_path / "h", make(tmp_path / "Mein Mod", disk, "poke c400 5a")
    (home / "Downloads").mkdir(parents=True)
    active = home / "c64decomp/mods" / port.disk_id(disk) / "aktiv.txt"
    keys = tmp_path / "k.txt"

    def go(text):
        keys.write_text(text)
        return run(exe, disk, home, "--no-learn", "--keys", keys)
    go(f"5 drop {mod.pack(m)}\n20 quit\n")
    assert active.read_text() == "Mein_Mod\n"
    # Spielen, Stand sichern: der Mod wirkt; danach im Menue "Mods" abschalten
    go("5 key Return\n600 key F6\n620 quit\n")
    state = next((home / "c64decomp").glob("*.1.state"))
    assert b"\x5a" in state.read_bytes()
    go("5 key Down\n6 key Down\n7 key Down\n8 key Down\n10 key Return\n12 key Up\n13 key Down\n14 key Return\n20 quit\n")
    assert active.read_text() == ""
    # "Export und Import" ist die vierte Zeile, "Exportieren" die erste darin
    go("5 key Down\n6 key Down\n7 key Down\n10 key Return\n12 key Return\n20 quit\n")
    (z,) = (home / "Downloads").glob("*_Spielstaende_*.zip")
    before = state.read_bytes()
    state.unlink()
    go(f"5 drop {z}\n20 quit\n")
    assert state.read_bytes() == before


# -- Spielstaende -----------------------------------------------------------
def test_saves_move_to_another_computer(exe, tmp_path, disk):
    a, b, z, i = tmp_path / "h1", tmp_path / "h2", tmp_path / "s.zip", port.disk_id(disk)
    assert "noch keine" in run(exe, disk, a, "--export-saves", z, ok=False) and not z.exists()
    one, two = a / "c64decomp", b / "c64decomp"
    run(exe, disk, a, "--frames", 5, "--save-state", tmp_path / "st")
    state = (tmp_path / "st").read_bytes()
    (one / f"{i}.3.state").write_bytes(state)
    (one / f"{i}.d64").write_bytes(disk.read_bytes())
    (one / "0123456789abcdef.1.state").write_bytes(b"anderes Spiel")
    run(exe, disk, a, "--export-saves", z)
    assert sorted(zipfile.ZipFile(z).namelist()) == sorted(["c64decomp-spielstaende.txt", f"{i}.3.state", f"{i}.d64"]) and zipfile.ZipFile(z).testzip() is None
    two.mkdir(parents=True)
    (two / f"{i}.5.state").write_bytes(state)
    old = bytearray(disk.read_bytes())
    old[500] ^= 1
    (two / f"{i}.d64").write_bytes(old)
    assert "Eingespielt" in run(exe, disk, b, "--import-saves", z)
    assert (two / f"{i}.3.state").read_bytes() == state and (two / f"{i}.5.state").exists() and (two / f"{i}.d64").read_bytes() == disk.read_bytes()
    (saved,) = two.glob("*sicherung-*.zip")
    assert zipfile.ZipFile(saved).read(f"{i}.d64") == old


def test_foreign_and_damaged_saves_change_nothing(exe, tmp_path, disk):
    home, z, i = tmp_path / "h", tmp_path / "s.zip", port.disk_id(disk)
    folder = home / "c64decomp"
    run(exe, disk, home, "--frames", 5, "--save-state", tmp_path / "st")
    state = (tmp_path / "st").read_bytes()
    (folder / f"{i}.1.state").write_bytes(state)
    run(exe, disk, home, "--export-saves", z)
    good = z.read_bytes()
    other = tmp_path / "b.d64"
    other.write_bytes(d64({"SPIEL": program(1)}))
    assert "anderen Spiel" in run(exe, other, home, "--import-saves", z, ok=False)
    bad = bytearray(good)
    bad[len(bad) // 2] ^= 1
    z.write_bytes(bad)
    assert "beschädigt" in run(exe, disk, home, "--import-saves", z, ok=False)
    label = zipfile.ZipFile(io.BytesIO(good)).read("c64decomp-spielstaende.txt")
    for name in (f"{i}.2.state", f"{i}.d64"):
        with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as f:         # von Hand neu gepackt, mit Unfug darin
            f.writestr("c64decomp-spielstaende.txt", label)
            f.writestr(name, b"Unsinn" * 9)
        assert "beschädigt" in run(exe, disk, home, "--import-saves", z, ok=False)
    assert [p.name for p in folder.glob("*.*")] == [f"{i}.1.state"]
    with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as f:
        f.writestr("c64decomp-spielstaende.txt", label)
        f.writestr("../x.2.state", b"x")
        f.writestr(f"{i}.2.state", state)
    run(exe, disk, home, "--import-saves", z)                            # Deflate wird gelesen
    assert (folder / f"{i}.2.state").read_bytes() == state and not (home / "x.2.state").exists()
