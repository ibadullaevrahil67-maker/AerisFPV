import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def digest(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


fixture, release, build = map(Path, sys.argv[1:])
names = ("AerisFPV.exe", "build-manifest.json", "THIRD_PARTY_NOTICES.md", "frida-COPYING", "nlohmann-LICENSE.MIT")
expected = {name: digest(release / name) for name in names}
with tempfile.TemporaryDirectory(prefix="setup-", dir=build) as directory:
    root = Path(directory)
    base = root / "Programs" / "AerisFPV"
    installed = base / release.name
    config = root / "AerisFPV" / "config.json"
    config.parent.mkdir()
    config.write_bytes(b'{"schema":1,"esp_drone_crates":true}')
    older = base / "AerisFPV-0.2.9-previous"
    older.mkdir(parents=True)
    (older / "AerisFPV.exe").write_bytes(b"previous release")
    shortcut = root / "Start Menu" / "Aeris FPV.lnk"
    shortcut.parent.mkdir()
    shortcut_env = {
        **os.environ,
        "AERIS_SETUP_TEST_SHORTCUT": str(shortcut),
        "AERIS_SETUP_OLD_EXE": str(older / "AerisFPV.exe"),
    }
    subprocess.run([
        "powershell.exe", "-NoProfile", "-NonInteractive", "-Command",
        "$shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($env:AERIS_SETUP_TEST_SHORTCUT);"
        " $shortcut.TargetPath = $env:AERIS_SETUP_OLD_EXE; $shortcut.Arguments = '--probe 1'; $shortcut.Save()",
    ], env=shortcut_env, check=True, timeout=20)

    def run_installer():
        subprocess.run([fixture, root], check=True, timeout=50)
        assert {name: digest(installed / name) for name in names} == expected
        assert config.read_bytes() == b'{"schema":1,"esp_drone_crates":true}'
        assert (older / "AerisFPV.exe").read_bytes() == b"previous release"
        assert shortcut.is_file()
        assert not list(base.rglob("*.tmp")) and not (base / ".setup.lock").exists()

    run_installer()
    shortcut_target = subprocess.check_output([
        "powershell.exe", "-NoProfile", "-NonInteractive", "-Command",
        "$shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($env:AERIS_SETUP_TEST_SHORTCUT);"
        " if ($shortcut.Arguments) { exit 1 }; [Console]::OutputEncoding = [Text.Encoding]::UTF8; $shortcut.TargetPath",
    ], env=shortcut_env, encoding="utf-8", timeout=20).strip()
    assert Path(shortcut_target) == installed / "AerisFPV.exe"
    timestamps = {path: path.stat().st_mtime_ns for path in [shortcut, *(installed / name for name in names)]}
    run_installer()
    assert all(path.stat().st_mtime_ns == stamp for path, stamp in timestamps.items())

    with (installed / "AerisFPV.exe").open("r+b") as file:
        offset = 16384
        file.seek(offset)
        byte = file.read(1)
        file.seek(offset)
        file.write(bytes([byte[0] ^ 0xFF]))
    (installed / "frida-COPYING").unlink()
    run_installer()

    state = root / "app-startup"
    subprocess.run([installed / "AerisFPV.exe", "--probe", "1", "--no-connect", "--root", state],
                   cwd=installed, check=True, capture_output=True, timeout=12)
    report = json.loads((state / "last-check.json").read_bytes())
    assert report["state"] == "connection_disabled" and report["probe_only"]
    print("Install, shortcut, repeat run, repair and installed startup passed.")
