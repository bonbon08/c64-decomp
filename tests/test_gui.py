import os
import time

import pytest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
pytest.importorskip("PySide6")
from PySide6.QtCore import QSettings
from PySide6.QtWidgets import QApplication

from c64decomp import gui
from mk import d64
from test_features import loop_game


@pytest.fixture
def window(tmp_path):
    app = QApplication.instance() or QApplication([])
    s = QSettings(str(tmp_path / "gui.ini"), QSettings.Format.IniFormat)
    s.setValue("root", str(tmp_path / "projekt"))
    w = gui.Window(s)
    yield w
    if w.process:
        w.cancel()
        wait(w, 10)
    w.deleteLater()
    app.processEvents()


def wait(w, seconds=60):
    end = time.monotonic() + seconds
    while w.process and time.monotonic() < end:
        QApplication.processEvents()
        time.sleep(0.01)
    assert not w.process, w.log.toPlainText()


def test_names_and_options(tmp_path):
    from pathlib import Path
    assert gui.game_name(Path("Turrican (Disk 1).d64")) == gui.game_name(Path("Turrican_side_B.d64")) == "Turrican"
    assert gui.game_name(Path("Sidewinder 2.d64")) == "Sidewinder 2"
    assert gui.Options().args() == []
    assert gui.Options(4, 8, True, True, 1).args() == ["--hd", "4", "--aa", "8", "--blend", "--crt", "--port", "1"]


def test_list_groups_sides_and_keeps_games(window, tmp_path):
    files = [tmp_path / n for n in ("Zwei Side A.d64", "Zwei Side B.d64", "Eins.prg", "liesmich.pdf")]
    for f in files:
        f.write_bytes(b"\x01\x08\0\0")
    window.add(files)
    assert [window.games.item(i).text() for i in range(window.games.count())] == ["Eins", "Zwei"]
    assert "liesmich.pdf" in window.log.toPlainText()
    window.games.setCurrentRow(1)
    assert [m.name for m in window.game.media] == ["Zwei Side A.d64", "Zwei Side B.d64"]
    assert not window.play_button.isEnabled() and window.learn_button.isEnabled()
    window.remove_game()
    assert window.games.count() == 1 and (tmp_path / "projekt" / "Zwei").is_dir()


def test_job_log_and_result(window, tmp_path):
    disk = tmp_path / "Probe.d64"
    disk.write_bytes(d64({"HALLO": b"\x01\x08" + b"abc" * 100}))
    window.add([disk])
    window.analyse("dateien")
    assert not window.files_button.isEnabled() and window.cancel_button.isEnabled()
    wait(window)
    assert "fertig" in window.status.text(), window.log.toPlainText()
    assert list((window.game.folder / "zerlegt" / "dateien").glob("*.prg"))


def test_translate_button(window, tmp_path, roms):
    p = tmp_path / "mein spiel (1990).prg"
    loop_game(p)
    window.add([p])
    window.seconds.setValue(5)
    assert "Noch nicht übersetzt" in window.state.text() and window.translate_button.isEnabled() and not window.play_button.isEnabled()
    window.translate()                                               # ohne Lauf: lernt vorher kurz
    assert not window.translate_button.isEnabled()
    wait(window, 120)
    assert "Übersetzt aus 1 Messlauf" in window.state.text() and window.play_button.isEnabled(), window.log.toPlainText()
    learn = window.game.folder / "learn" / "000.txt"
    later = window.game.exe.stat().st_mtime + 0.5                    # Lauf, nach dem abgebrochen wurde
    os.utime(learn, (later, later))
    window.refresh()
    assert "noch nicht übersetzt" in window.state.text() and window.play_button.isEnabled()
    time.sleep(0.6)
    window.translate()
    wait(window, 120)
    assert "Übersetzt aus 1 Messlauf" in window.state.text() and window.game.runs == 1, window.log.toPlainText()


def test_cancel_and_failure(window):
    import sys
    window.run([[sys.executable, "-c", "import time; print('los', flush=True); time.sleep(60)"]], "Warten")
    end = time.monotonic() + 20
    while "los" not in window.log.toPlainText() and time.monotonic() < end:
        QApplication.processEvents()
    window.cancel()
    wait(window, 10)
    assert "abgebrochen" in window.status.text()
    window.run([["/gibt/es/nicht"], ["/auch/nicht"]], "Fehler")
    wait(window, 10)
    assert "fehlgeschlagen" in window.status.text() and not window.queue


def test_counter_and_recording_are_optional():
    assert gui.Options(fps=2, record=True).args() == ["--fps", "2", "--rec"]
    assert not {"--fps", "--rec"} & set(gui.Options().args())


def test_bundle_for_a_device_leaves_out_the_expensive_options(tmp_path):
    g = gui.Game(tmp_path)
    assert g.bundle(tmp_path / "x", gui.Options(4, 8, True, True, 1), target="switch")[-3:] == ["--target", "switch", "--options=--port 1"]
    assert "--target" not in g.bundle(tmp_path / "x", gui.Options())
