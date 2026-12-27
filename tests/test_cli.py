"""Integration checks for CI runners without attached mice."""
import json
from pathlib import Path
import resource
import signal
import subprocess
import sys
import tempfile


def restrict_file_size():
    signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
    resource.setrlimit(resource.RLIMIT_FSIZE, (16, 16))


def check_command(command):
    with tempfile.TemporaryDirectory() as work:
        def run(*args, limit=False):
            return subprocess.run([*command, *args], cwd=work, capture_output=True,
                                  preexec_fn=restrict_file_size if limit else None)

        for args in (["--out"], ["--out", "--json"], ["--unknown"], ["--out", "a", "--out", "b"]):
            assert run(*args).returncode == 2, args
        assert run("--out", "/dev/full").returncode == 1
        assert run("--out", "limited.json", limit=True).returncode == 1
        assert not list(Path(work).iterdir())

        target = Path(work) / "probe with spaces.json"
        saved = run("--out", target, "--json")
        assert saved.returncode == 0 and saved.stdout == target.read_bytes()
        doc = json.loads(saved.stdout)
        assert doc["devices"] == [] and doc["backup_complete"] is False
        target.write_bytes(b"previous backup")
        assert run("--out", target).returncode == 1
        assert target.read_bytes() == b"previous backup"


if __name__ == "__main__":
    build = Path(sys.argv[1]).resolve()
    check_command([build / "geartune-probe"])
    check_command([build / "geartune", "--probe"])
