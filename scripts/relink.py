"""Relink the supplied application objects with an original or modified Frida devkit."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import urllib.request
import winreg

root = Path(__file__).resolve().parent
library = root / "libraries/frida-core.lib"
if not library.exists():
    archive = root / "frida-devkit.tar.xz"
    url = "https://github.com/frida/frida/releases/download/17.18.0/frida-core-devkit-17.18.0-windows-x86_64.tar.xz"
    with urllib.request.urlopen(url, timeout=120) as remote, archive.open("wb") as local:
        shutil.copyfileobj(remote, local)
    with archive.open("rb") as stream:
        actual = hashlib.file_digest(stream, "sha256").hexdigest()
    if actual != "5fb67c41dae5a2ca78dc07e52280f23e80ebb9c71fcc9d4208fde3bb5f0b756c":
        raise RuntimeError("Official Frida devkit checksum mismatch")
    with tarfile.open(archive) as source:
        member = next(item for item in source.getmembers() if Path(item.name).name == "frida-core.lib")
        with source.extractfile(member) as remote, library.open("wb") as local:
            shutil.copyfileobj(remote, local)
    archive.unlink()

vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
visual_studio = Path(subprocess.check_output([
    str(vswhere), "-version", "[17.0,18.0)", "-products", "*", "-requires",
    "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"
], text=True, encoding="utf-8").splitlines()[0])
compiler_version = (visual_studio / "VC/Auxiliary/Build/Microsoft.VCToolsVersion.default.txt").read_text().strip()
compiler = visual_studio / "VC/Tools/MSVC" / compiler_version
with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\Microsoft\Windows Kits\Installed Roots") as key:
    sdk = Path(winreg.QueryValueEx(key, "KitsRoot10")[0])
versions = [path for path in (sdk / "Lib").iterdir() if (path / "um/x64").is_dir() and (path / "ucrt/x64").is_dir()]
sdk_lib = max(versions, key=lambda path: tuple(int(part) for part in path.name.split(".")))
command = [str(compiler / "bin/Hostx64/x64/link.exe"), "@link.rsp"]
command += [f"/LIBPATH:{path}" for path in [compiler / "lib/x64", sdk_lib / "um/x64", sdk_lib / "ucrt/x64"]]
environment = dict(os.environ)
environment["PATH"] = str(sdk / "bin" / sdk_lib.name / "x64") + os.pathsep + str(compiler / "bin/Hostx64/x64") + os.pathsep + environment.get("PATH", "")
subprocess.run(command, cwd=root, env=environment, check=True)
