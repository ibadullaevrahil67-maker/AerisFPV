"""Embed a verified portable release using Windows Compression API buffer mode."""

import ctypes as win
import hashlib
import json
from pathlib import Path
import re
import sys


def compress(payload):
    cabinet = win.WinDLL("cabinet", use_last_error=True)
    cabinet.CreateCompressor.argtypes = [win.c_ulong, win.c_void_p, win.POINTER(win.c_void_p)]
    cabinet.Compress.argtypes = [
        win.c_void_p, win.c_void_p, win.c_size_t, win.c_void_p, win.c_size_t, win.POINTER(win.c_size_t)
    ]
    cabinet.CloseCompressor.argtypes = [win.c_void_p]
    handle = win.c_void_p()
    if not cabinet.CreateCompressor(5, None, win.byref(handle)):  # COMPRESS_ALGORITHM_LZMS
        raise win.WinError(win.get_last_error())
    try:
        data = win.c_char_p(payload)
        needed = win.c_size_t()
        if cabinet.Compress(handle, data, len(payload), None, 0, win.byref(needed)) or win.get_last_error() != 122:
            raise RuntimeError("Compression size query failed")
        output = win.create_string_buffer(needed.value)
        if not cabinet.Compress(handle, data, len(payload), output, len(output), win.byref(needed)):
            raise win.WinError(win.get_last_error())
        return output.raw[:needed.value]
    finally:
        cabinet.CloseCompressor(handle)


release, output = map(Path, sys.argv[1:])
manifest = json.loads((release / "build-manifest.json").read_text(encoding="utf-8-sig"))
revision = manifest["source_revision"]
if not re.fullmatch(r"[a-f0-9]{40}", revision) or release.name != f"AerisFPV-0.2.9-{revision[:12]}":
    raise RuntimeError("Expected a versioned Aeris FPV package with a valid source revision")
program = (release / "AerisFPV.exe").read_bytes()
digest = hashlib.sha256(program)
if digest.hexdigest().upper() != manifest["exe_sha256"].upper():
    raise RuntimeError("AerisFPV.exe does not match the package manifest")

output.mkdir(parents=True, exist_ok=True)
packed = output / f"{digest.hexdigest()}.lzms"
if not packed.is_file():
    packed.write_bytes(compress(program))
files = [packed, *(release / name for name in (
    "build-manifest.json", "THIRD_PARTY_NOTICES.md", "frida-COPYING", "nlohmann-LICENSE.MIT"
))]
if not all(file.is_file() for file in files):
    raise RuntimeError("Release package files are missing")
(output / "payload.rc").write_text(
    "#pragma code_page(65001)\n" +
    "".join(f'{index} RCDATA "{file.resolve().as_posix()}"\n' for index, file in enumerate(files, 101)),
    encoding="utf-8",
)
hash_values = ", ".join(f"0x{byte:02x}" for byte in digest.digest())
(output / "payload.h").write_text(
    f'inline constexpr wchar_t release_name[] = L"{release.name}";\n'
    f"inline constexpr size_t program_size = {len(program)};\n"
    f"inline constexpr std::array<unsigned char, 32> program_hash{{{hash_values}}};\n",
    encoding="ascii",
)
