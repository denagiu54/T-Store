"""Optional, user-approved portable test toolchain. Does not alter system settings."""
import hashlib
import json
from pathlib import Path
import urllib.request
import zipfile

project = Path(__file__).resolve().parents[2]
dest = project / "build_tstore_host" / "tools"
dest.mkdir(parents=True, exist_ok=True)
info = json.load(urllib.request.urlopen("https://ziglang.org/download/index.json", timeout=30))["0.13.0"]["x86_64-windows"]
archive = dest / "zig-0.13.0.zip"
if not archive.exists():
    with urllib.request.urlopen(info["tarball"], timeout=30) as response, archive.open("wb") as output:
        while chunk := response.read(1024 * 1024):
            output.write(chunk)
assert archive.stat().st_size == int(info["size"])
assert hashlib.sha256(archive.read_bytes()).hexdigest() == info["shasum"]
with zipfile.ZipFile(archive) as source:
    for member in source.infolist():
        path = (dest / member.filename).resolve()
        assert path.is_relative_to(dest.resolve())
    source.extractall(dest)
(dest / "zig-provenance.json").write_text(json.dumps(info, indent=2), encoding="utf-8")
print(dest / "zig-windows-x86_64-0.13.0" / "zig.exe")
