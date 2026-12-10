"""Package notices, corresponding dependency sources, and a tested static relink kit."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import urllib.request
import sys
import struct
import zipfile


def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def package(project, build, destination, devkit):
    compliance = destination / "compliance"
    compliance.mkdir(parents=True, exist_ok=True)
    shutil.copytree(project / "licenses", destination / "licenses", dirs_exist_ok=True)
    manifest = json.loads((project / "licenses/source-manifest.json").read_text(encoding="utf-8"))
    cache = project / "build/license-sources"
    cache.mkdir(parents=True, exist_ok=True)
    sources = compliance / "sources"
    sources.mkdir(exist_ok=True)
    for item in manifest:
        archive = cache / item["archive"]
        if not archive.exists():
            temporary = archive.with_suffix(".download")
            with urllib.request.urlopen(item["source_url"], timeout=120) as remote, temporary.open("wb") as local:
                shutil.copyfileobj(remote, local)
            if sha256(temporary) != item["sha256"]:
                raise RuntimeError(f"Source archive hash mismatch: {item['name']}")
            temporary.replace(archive)
        if sha256(archive) != item["sha256"]:
            raise RuntimeError(f"Cached source hash mismatch: {item['name']}")
        shutil.copy2(archive, sources / archive.name)
    shutil.copy2(project / "licenses/source-manifest.json", compliance / "source-manifest.json")
    source_zip = compliance / "AerisFPV-source.zip"
    subprocess.run(["git", "archive", "--format=zip", "--prefix=Aeris-FPV/", f"--output={source_zip}", "HEAD"],
                   cwd=project, check=True)
    relink = compliance / "relink"
    objects = relink / "objects"
    libraries = relink / "libraries"
    objects.mkdir(parents=True, exist_ok=True)
    libraries.mkdir(exist_ok=True)
    object_files = sorted((build / "AerisFPV.dir/Release").glob("*.obj"))
    object_files += sorted((build / "AerisFPV.dir/Release").glob("*.res"))
    if not object_files:
        raise RuntimeError("Application object files unavailable")
    for source in object_files:
        shutil.copy2(source, objects / source.name)
    library_files = [build / "Release" / name for name in ("FpvCore.lib", "AerisMenu.lib", "NebulaMenu.lib", "GlassMaterial.lib")]
    library_files += [build / "third_party/nebula/freetype/Release/freetype.lib", devkit / "frida-core.lib"]
    for source in library_files:
        shutil.copy2(source, libraries / source.name)
    shutil.copy2(devkit / "frida-core.h", libraries / "frida-core.h")
    system_libraries = """user32 gdi32 gdiplus dwmapi shell32 ole32 advapi32 winmm setupapi
        d3d11 dxgi dcomp dbghelp d2d1 dwrite bcrypt psapi version d3dcompiler
        kernel32 winspool oleaut32 uuid comdlg32 uxtheme""".split()
    arguments = ["/OUT:AerisFPV-relinked.exe", "/NOLOGO", "/INCREMENTAL:NO", "/SUBSYSTEM:CONSOLE",
                 "/MACHINE:X64", "/DYNAMICBASE", "/NXCOMPAT", "/HIGHENTROPYVA", "/MANIFEST:EMBED",
                 "/MANIFESTUAC:\"level='asInvoker' uiAccess='false'\""]
    arguments += [f'"objects/{source.name}"' for source in object_files]
    arguments += [f'"libraries/{source.name}"' for source in library_files]
    arguments += [name + ".lib" for name in system_libraries]
    (relink / "link.rsp").write_text("\n".join(arguments), encoding="utf-8")
    batch = '@echo off\npython "%~dp0relink.py"\nexit /b %errorlevel%\n'
    (relink / "relink.cmd").write_text(batch, encoding="ascii")
    shutil.copy2(project / "scripts/relink.py", relink / "relink.py")
    subprocess.run([sys.executable, str(relink / "relink.py")], cwd=relink, check=True)
    binary = relink / "AerisFPV-relinked.exe"
    subprocess.run([str(binary), "--probe", "1", "--no-connect", "--root", str(build / "relink-check")],
                   check=True, timeout=30, stdout=subprocess.DEVNULL)
    renderer = build / "relink-renderer-check"
    subprocess.run([str(binary), "--renderer-check", str(renderer)], check=True, timeout=60)
    subprocess.run([str(binary), "--instrumentation-check", str(build / "relink-instrumentation-check")],
                   check=True, timeout=60)
    result = {"source_archives": len(manifest), "application_objects": len(object_files),
              "relink_exit_code": 0, "relinked_startup_exit_code": 0, "relinked_renderer_exit_code": 0,
              "relinked_instrumentation_exit_code": 0,
              "relinked_exe_sha256": sha256(binary)}
    binary.unlink()
    for suffix in (".lib", ".exp"):
        (relink / ("AerisFPV-relinked" + suffix)).unlink(missing_ok=True)
    # The complete SDK also contains unused compiler objects. Consumers obtain
    # the official devkit directly when relinking, or supply their modified build.
    (libraries / "frida-core.lib").unlink()
    (compliance / "verification.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    shutil.copy2(project / "licenses/COMPLIANCE_RU.txt", compliance / "READ_FIRST_RU.txt")
    # Keep the redistributable materials inside a single EXE. The ZIP is opaque
    # data in the PE overlay and is read only when the user explicitly exports it.
    payload = destination / "AerisFPV-compliance.zip"
    with zipfile.ZipFile(payload, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
        for folder in (compliance, destination / "licenses"):
            for path in sorted(folder.rglob("*")):
                if path.is_file():
                    archive.write(path, path.relative_to(destination).as_posix())
        archive.write(project / "THIRD_PARTY_NOTICES.md", "THIRD_PARTY_NOTICES.md")
    executable = destination / "AerisFPV.exe"
    digest = sha256(payload)
    with executable.open("ab") as output, payload.open("rb") as source:
        shutil.copyfileobj(source, output)
        output.write(b"AERIS-COMPLY-v1\0" + struct.pack("<Q", payload.stat().st_size) + digest.encode("ascii"))
    exported = build / "exported-compliance.zip"
    subprocess.run([str(executable), "--export-compliance", str(exported)], check=True, timeout=60)
    if sha256(exported) != digest:
        raise RuntimeError("Embedded compliance archive export mismatch")
    with zipfile.ZipFile(exported) as archive:
        if archive.testzip() is not None:
            raise RuntimeError("Embedded compliance archive is damaged")
    subprocess.run([str(executable), "--probe", "1", "--no-connect", "--root", str(build / "single-exe-check")],
                   check=True, timeout=30, stdout=subprocess.DEVNULL)
    subprocess.run([str(executable), "--renderer-check", str(build / "single-exe-renderer-check")],
                   check=True, timeout=60)
    build_manifest = destination / "build-manifest.json"
    metadata = json.loads(build_manifest.read_text(encoding="utf-8-sig"))
    metadata.update({"exe_sha256": sha256(executable), "embedded_compliance_sha256": digest,
                     "embedded_compliance_bytes": payload.stat().st_size})
    build_manifest.write_text(json.dumps(metadata, indent=2), encoding="utf-8")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--project", type=Path, required=True)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--destination", type=Path, required=True)
    parser.add_argument("--devkit", type=Path, required=True)
    options = parser.parse_args()
    package(options.project.resolve(), options.build.resolve(), options.destination.resolve(), options.devkit.resolve())
