import hashlib
import json
from pathlib import Path
import sys

root = Path(sys.argv[1])
folder = root / "licenses"
catalog = json.loads((folder / "catalog.json").read_text(encoding="utf-8"))
ids = [component["id"] for component in catalog]
assert len(ids) == len(set(ids)) and len(ids) >= 30
required = {"aeris", "frida-core", "frida-gum", "glib", "libgee", "libnice", "libusb", "libsoup",
            "tinycc", "openssl", "libpsl", "publicsuffix", "nlohmann-json", "freetype", "imgui", "stb", "proggy", "windows", "v8", "source-map-support"}
assert required <= set(ids), required - set(ids)
for component in catalog:
    assert component["name"] and component["license"] and component["authors"] and len(component["text"]) > 50
assert "Ole André Vadla Ravnås" in next(item for item in catalog if item["id"] == "frida-core")["text"]
inventory = json.loads((folder / "inventory.json").read_text(encoding="utf-8"))
for name, expected in inventory["files"].items():
    assert hashlib.sha256((folder / name).read_bytes()).hexdigest() == expected, name
for component, source in [("imgui", "third_party/nebula/imgui/LICENSE.txt"),
                          ("nlohmann-json", "third_party/nlohmann-LICENSE.MIT"),
                          ("freetype", "third_party/nebula/freetype/docs/FTL.TXT")]:
    entry = next(item for item in catalog if item["id"] == component)
    assert (root / source).read_text(encoding="utf-8") in entry["text"]
manifest = json.loads((folder / "source-manifest.json").read_text(encoding="utf-8"))
assert len({item["name"] for item in manifest}) == len(manifest)
for item in manifest:
    assert item["source_url"].startswith("https://codeload.github.com/")
    assert len(item["sha256"]) == 64 and item["revision"]
assert not list((root / "aeris/assets").glob("*.png"))
assert (root / "aeris/assets/aeris-fpv.ico").is_file()
print(f"{len(catalog)} components, {len(inventory['files'])} notice files, {len(manifest)} source archives verified")
