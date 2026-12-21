"""Run the installed PlatformIO core using a separate dependency installation."""
import os
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[2]
if not Path("B:/").exists():
    subprocess.run(["subst", "B:", str(root)], check=True)
if not os.path.samefile("B:/", root):
    raise SystemExit("B: is in use by another directory; choose a free short build drive before building.")
python = Path(os.environ.get("TSTORE_PIO_PYTHON", str(root.parent / ".pio-core/penv/Scripts/python.exe")))
env = os.environ.copy()
env["PLATFORMIO_CORE_DIR"] = str(root / ".pio-tstore")
env["PLATFORMIO_PACKAGES_DIR"] = "B:/p"
env["PLATFORMIO_CACHE_DIR"] = "B:/c"
env["PLATFORMIO_BUILD_DIR"] = "B:/b"
env["PLATFORMIO_LIBDEPS_DIR"] = "B:/l"
env["BRUCE_OFFLINE_WEB_ASSETS"] = "1"
env["MQJS_HOST_CC"] = str(root / "tools/tstore/host-cc.cmd")
env["TSTORE_ZIG"] = os.environ.get("TSTORE_ZIG", str(root.parent / ".rgb-build/Flipper/build_tstore_host/tools/zig-windows-x86_64-0.13.0/zig.exe"))
args = sys.argv[1:] or ["run", "-e", "lilygo-t-embed-cc1101"]
subprocess.run([sys.executable, str(root / "tools/tstore/prepare_build.py")], cwd=root, check=True)
with (root / "tstore-build.log").open("w", encoding="utf-8") as log:
    process = subprocess.Popen([str(python), "-m", "platformio", *args], cwd=root, env=env,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    for line in process.stdout:
        log.write(line)
        log.flush()
        print(line, end="", flush=True)
    result = process.wait()
    if result == 0 and args[0] == "run" and "lilygo-t-embed-cc1101" in args and "-t" not in args:
        image = root / "b/lilygo-t-embed-cc1101/firmware.bin"
        if image.exists():
            remaining = 0x470000 - image.stat().st_size
            print("Verified application partition remaining bytes:", remaining)
            if remaining < 0:
                print("ERROR: PlatformIO linked successfully, but the application exceeds custom_16Mb.csv.")
                result = 1
    raise SystemExit(result)
