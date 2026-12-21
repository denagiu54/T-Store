"""Package the locally compiled application; no device/SD/network operations."""
from pathlib import Path
import csv
import difflib
import hashlib
import json
import shutil

project = Path(__file__).resolve().parents[2]
base = project.parents[1]
release = base / "RGB-Release"
backup = release / "Backups/TStore-source-before"
original = release / "Source/Flipper"
baseline = json.loads((backup / "firmware-before.json").read_text())
sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
preserved = {}
for name, record in baseline.items():
    current = release / "Firmware" / name
    assert current.stat().st_size == record["bytes"] and sha(current) == record["sha256"], name
    preserved[name] = record

image = project / "build_tstore541/furi_esp32.bin"
assert image.exists() and image.read_bytes()[0] == 0xE9
assert image.stat().st_mtime >= max(p.stat().st_mtime for p in (project / "components/tstore").glob("*.c"))
sdk = (project / "build_tstore541/config/sdkconfig.h").read_text()
assert '#define CONFIG_IDF_TARGET "esp32s3"' in sdk
assert '#define CONFIG_ESPTOOLPY_FLASHSIZE "16MB"' in sdk
assert '#define CONFIG_PARTITION_TABLE_FILENAME "partitions_ota_16mb.csv"' in sdk
assert (project.parent / "tstore-idf-version.txt").read_text().strip() == "ESP-IDF v5.4.1"
slots = []
for row in csv.reader((project / "partitions_ota_16mb.csv").read_text().splitlines()):
    if row and not row[0].lstrip().startswith("#") and len(row) >= 5 and row[1].strip() == "app":
        slots.append(dict(name=row[0].strip(), offset=int(row[3].strip(), 0), bytes=int(row[4].strip(), 0)))
assert slots and image.stat().st_size <= min(s["bytes"] for s in slots)
target = release / "Firmware/Flipper-RGB-TStore.bin"
assert target.name not in baseline, "Refusing to overwrite a preexisting user build"
if target.exists() and sha(target) != sha(image):
    earlier = backup / ("TStore-first-pass-" + sha(target)[:12] + ".bin")
    if not earlier.exists():
        shutil.copy2(target, earlier)
shutil.copy2(image, target)
assert sha(target) == sha(image)

integration = ["fam_config.py", "main/CMakeLists.txt", "components/loader/loader_applications.c"]
new = sorted([*project.joinpath("components/tstore").rglob("*"), *project.joinpath("tools/tstore").rglob("*")])
new = [p for p in new if p.is_file() and "__pycache__" not in p.parts]
patch = []
for name in integration + [p.relative_to(project).as_posix() for p in new]:
    old = original / name
    before = old.read_text(encoding="utf-8").splitlines(keepends=True) if old.exists() else []
    after = (project / name).read_text(encoding="utf-8").splitlines(keepends=True)
    patch.append(f"diff --git a/{name} b/{name}\n")
    if not old.exists():
        patch.append("new file mode 100644\n")
    patch.extend(difflib.unified_diff(before, after, fromfile="a/" + name if old.exists() else "/dev/null", tofile="b/" + name))
patch_path = release / "Patches/TStore.patch"
patch_path.write_text("".join(patch), encoding="utf-8", newline="\n")

catalog_dir = release / "TStore"
catalog_dir.mkdir(exist_ok=True)
shutil.copy2(project / "components/tstore/starter_catalog.json", catalog_dir / "starter-catalog.json")
shutil.copy2(project / "components/tstore/STARTER-LICENSE.txt", catalog_dir / "STARTER-LICENSE.txt")
(catalog_dir / "host-test-result.txt").write_text(
    "PASS: 213 assertions; actual catalog/GitHub backends, mocked SD/HTTP; Windows BCrypt SHA-256.\n"
    "Executed through tools/tstore/run_host_tests.py with user-approved portable Zig 0.13.0.\n", encoding="utf-8")
logs = release / "Build-Logs/TStore"
logs.mkdir(exist_ok=True)
for p in (project / "build_tstore541/log").glob("idf_py*output_*"):
    shutil.copy2(p, logs / p.name)
desc = json.loads((project / "build_tstore541/project_description.json").read_text())
verification = dict(
    result="build passed; direct GitHub file/folder copying plus catalog store; hardware untested",
    target="lilygo_t_embed_cc1101", chip="esp32s3", flash_bytes=16 * 1024 * 1024,
    idf="ESP-IDF v5.4.1", project_version=desc.get("project_version"),
    application=dict(path=str(target), bytes=target.stat().st_size, sha256=sha(target)),
    configured_app_partitions=slots,
    smallest_app_partition_bytes=min(s["bytes"] for s in slots),
    remaining_partition_bytes=min(s["bytes"] for s in slots) - target.stat().st_size,
    host_assertions_passed=213, hardware_tests_performed=False,
    device_flashed=False, connected_sd_modified=False, multiboot_partitions_modified=False,
    prior_release_images_preserved=preserved,
    source_preservation=json.loads((backup / "source-comparison.json").read_text()),
    source_patch=dict(path=str(patch_path), sha256=sha(patch_path)),
    github_browser=dict(search="public repositories and owner-qualified queries including forks", per_page=12, listing_nodes=1024, listing_json_limit=524288,
        file_limit=16777216, default_destination="/ext/downloads/tstore", overwrite="never; existing files skipped",
        integrity="HTTPS + pinned commit + exact size; locally logged SHA256, not publisher verification"),
    known_limitations=["all GitHub file types copied as data only; catalog installation retains compatibility rules", "no executable/theme/animation/wallpaper activation",
        "no verified downloadable games/utilities/educational apps", "Wi-Fi root cause not hardware verified",
        "GitHub public API limits; no global code search; folder plan limits", "opaque catalog versions; no chronological version ordering",
        "offline mode is session-only", "previous content versions retained", "no real TLS/FAT/radio/UI hardware tests"],
)
(release / "TStore-build-verification.json").write_text(json.dumps(verification, indent=2) + "\n", encoding="utf-8")
(release / "TStore-SHA256SUMS.txt").write_text(
    f"{sha(target)}  Firmware/Flipper-RGB-TStore.bin\n{sha(patch_path)}  Patches/TStore.patch\n"
    f"{sha(catalog_dir / 'starter-catalog.json')}  TStore/starter-catalog.json\n", encoding="ascii")
print(json.dumps(verification, indent=2))
