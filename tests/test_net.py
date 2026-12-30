"""Netzwerkspiel im Gleichschritt, zwei bis vier Prozesse auf diesem Rechner"""
import os
import re
import socket
import subprocess
import threading
import time

from mk import Asm

END = re.compile(r"Netz: Platz (\d) von (\d), Bild (\d+), Verzoegerung (\d+), Abgleiche (\d+), Speicher (\w+)")


def game(path, seed=0):
    """Verrechnet laufend beide Joysticks und die Tastatur im Speicher"""
    a = Asm()
    a.poke(0xC0FF, seed)
    loop = a.pc
    a.w(0xAD, 0xDC00).w(0x6D, 0xC000).w(0x8D, 0xC000)
    a.w(0xAD, 0xDC01).w(0x4D, 0xC001).b(0x2A).w(0x8D, 0xC001)
    a.b(0xA5, 0xC5).w(0x6D, 0xC002).w(0x8D, 0xC002).w(0xEE, 0xC003).w(0x4C, loop)
    path.write_bytes(a.prg())
    return path


def free_port():
    with socket.socket() as s:
        s.bind(("", 0))
        return s.getsockname()[1]


def play(exe, tmp_path, scripts, disks, frames=700, via=None):
    """scripts[0] ist der Gastgeber; via: Anschluss, ueber den die Mitspieler gehen"""
    p, procs = free_port(), []
    way = via(p) if via else p
    for i, text in enumerate(scripts):
        f = tmp_path / f"{i}.txt"
        f.write_text(text)
        who = ["--net-host", str(len(scripts) - 1)] if not i else ["--net-join", f"127.0.0.1:{way}"]
        procs.append(subprocess.Popen([str(exe), str(disks[i % len(disks)]), "--frames", str(frames), "--input", str(f), "--net-port", str(p), *who],
                                      stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env={**os.environ, "XDG_DATA_HOME": str(tmp_path / f"d{i}")}))
        if not i:
            time.sleep(.3)
    try:
        out = [q.communicate(timeout=60) for q in procs]
    finally:
        for q in procs:
            q.kill()
    return [(END.search(o), e, q.returncode) for (o, e), q in zip(out, procs)]


def test_four_players_stay_equal(exe, tmp_path):
    keys = [f"{300 + 7 * i} joy2 {('up', 'down', 'left', 'fire')[i]}\n{340 + i} joy2 none\n{360 + 9 * i} key {'ABCD'[i]}\n" for i in range(4)]
    g = game(tmp_path / "a.prg")
    got = play(exe, tmp_path, keys, [g])
    assert all(m and rc == 0 for m, _, rc in got), got
    assert {m[1] for m, *_ in got} == set("0123") and {m[2] for m, *_ in got} == {"4"}
    assert len({m[6] for m, *_ in got}) == 1 and all(m[5] == "0" for m, *_ in got)
    alone = play(exe, tmp_path, ["", ""], [g])
    assert alone[0][0][6] == alone[1][0][6] != got[0][0][6]          # die Eingaben haben gewirkt


def slow_line(delay):
    """Weiterleitung, die jede Richtung um `delay` Sekunden verzoegert"""
    def start(to):
        srv = socket.create_server(("127.0.0.1", 0))

        def pump(a, b):
            queue = []
            a.settimeout(.002)
            try:
                while True:
                    try:
                        d = a.recv(65536)
                        if not d:
                            break
                        queue.append((time.monotonic() + delay, d))
                    except TimeoutError:
                        pass
                    while queue and queue[0][0] <= time.monotonic():
                        b.sendall(queue.pop(0)[1])
            except OSError:
                pass
            b.close()

        def serve():
            c, _ = srv.accept()
            s = socket.create_connection(("127.0.0.1", to))
            for x, y in ((c, s), (s, c)):
                threading.Thread(target=pump, args=(x, y), daemon=True).start()
        threading.Thread(target=serve, daemon=True).start()
        return srv.getsockname()[1]
    return start


def test_slow_line_raises_the_delay(exe, tmp_path):
    got = play(exe, tmp_path, ["300 joy2 up\n", "310 joy2 fire\n"], [game(tmp_path / "a.prg")], 400, slow_line(.04))
    assert all(m and rc == 0 for m, _, rc in got), got
    assert got[0][0][6] == got[1][0][6] and got[0][0][5] == "0"


def test_difference_is_repaired(exe, tmp_path):
    """Ein absichtlich verfaelschtes Byte beim Mitspieler faellt auf und wird abgeglichen"""
    got = play(exe, tmp_path, ["", "350 poke 5000 77\n"], [game(tmp_path / "a.prg")])
    assert all(m and rc == 0 for m, _, rc in got), got
    assert got[0][0][6] == got[1][0][6] and int(got[1][0][5]) >= 1


def test_other_game_is_refused(exe, tmp_path):
    p = free_port()
    a, b = game(tmp_path / "a.prg"), game(tmp_path / "b.prg", 9)
    host = subprocess.Popen([str(exe), str(a), "--frames", "50", "--net-port", str(p), "--net-host", "1"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        time.sleep(.3)
        r = subprocess.run([str(exe), str(b), "--frames", "50", "--net-join", f"127.0.0.1:{p}"], capture_output=True, text=True, timeout=30)
    finally:
        host.kill()
        host.wait()
    assert r.returncode and "Netz:" in r.stderr
