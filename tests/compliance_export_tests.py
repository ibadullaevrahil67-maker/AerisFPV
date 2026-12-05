"""Exercise the EXE's offline export and reject damaged data without replacing the destination."""
import hashlib
from io import BytesIO
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import zipfile

binary, root = map(Path, sys.argv[1:])
root.mkdir(parents=True, exist_ok=True)
archive = BytesIO()
with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED) as z:
    z.writestr('licenses/notice.txt', 'Exact UTF-8 notice: авторы и лицензии\n')
payload = archive.getvalue()
footer = b'AERIS-COMPLY-v1\0' + struct.pack('<Q', len(payload)) + hashlib.sha256(payload).hexdigest().encode('ascii')
assert len(footer) == 88
copy = root / 'Проверка экспорта.exe'
shutil.copy2(binary, copy)
with copy.open('ab') as stream:
    stream.write(payload + footer)
destination = root / 'Исходники и лицензии.zip'
subprocess.run([str(copy), '--export-compliance', str(destination)], check=True, timeout=30)
assert destination.read_bytes() == payload
with copy.open('r+b') as stream:
    stream.seek(-88-len(payload), 2)
    stream.write(b'BROKEN')
result = subprocess.run([str(copy), '--export-compliance', str(destination)], timeout=30)
assert result.returncode == 2
assert destination.read_bytes() == payload
assert not list(root.glob('*.tmp-*'))
result = subprocess.run([str(binary), '--export-compliance', str(destination)], timeout=30)
assert result.returncode == 2
assert destination.read_bytes() == payload
print('Offline ZIP export, Cyrillic paths, checksum rejection and destination preservation passed')
