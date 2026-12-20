"""Compile actual backend against fake SD/HTTP using the optional portable Zig toolchain."""
from pathlib import Path
import os
import subprocess

here = Path(__file__).resolve().parent
project = here.parents[1]
idf = Path("C:/Espressif/frameworks/esp-idf-v5.4.1")
out = project / "build_tstore_host"
out.mkdir(exist_ok=True)
zig = out / "tools/zig-windows-x86_64-0.13.0/zig.exe"
if not zig.exists():
    raise SystemExit("Portable test compiler missing. setup_host_compiler.py requires explicit approval before network/install use.")
for name in ["furi.h", "storage/storage.h", "esp_http_client.h", "esp_crt_bundle.h",
             "mbedtls/sha256.h", "wlan_hal.h", "freertos/FreeRTOS.h", "freertos/task.h"]:
    header = out / "include" / name
    header.parent.mkdir(parents=True, exist_ok=True)
    header.write_text('#include "fake.h"\n', encoding="ascii")
json_dir = idf / "components/json/cJSON"
def q(p):
    return '"' + str(p) + '"'
script = out / "test.cmd"
script.write_text('@echo off\n' +
    q(zig) + ' cc -std=c11 -D_CRT_SECURE_NO_WARNINGS -I' + q(out / "include") +
    ' -I' + q(here / "host") + ' -I' + q(json_dir) + ' ' + q(here / "host_test.c") +
    ' ' + q(json_dir / "cJSON.c") + ' -o ' + q(out / "host_test.exe") +
    ' -lbcrypt || exit /b 1\n' + q(out / "host_test.exe") + '\n', encoding="ascii")
raise SystemExit(subprocess.call([os.environ.get("COMSPEC", "cmd.exe"), "/c", str(script)], cwd=out))
