import os
import subprocess
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).parent.parent))
from c64decomp import port  # noqa: E402


@pytest.fixture(scope="session")
def roms():
    try:
        return port.find_roms()
    except port.PortError:
        pytest.skip("keine C64-ROMs (VICE) installiert")


@pytest.fixture(scope="session")
def exe(roms, tmp_path_factory):
    """Laufzeit ohne uebersetzten Code"""
    p = tmp_path_factory.mktemp("exe") / "c64"
    port.build(p, [])
    return p


@pytest.fixture
def run(tmp_path):
    def go(exe, *args, ok=True):
        r = subprocess.run([str(exe), *map(str, args)], capture_output=True, text=True, timeout=100,
                           env={**os.environ, "XDG_DATA_HOME": str(tmp_path / "daten")})
        assert not ok or r.returncode == 0, r.stderr
        return r.stdout
    return go
